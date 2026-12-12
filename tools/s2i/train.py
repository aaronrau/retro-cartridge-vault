#!/usr/bin/env python3
"""Train Chomp's speech-to-intent model, quantize it to int8 and export games/virtual-pet/chomp/main/s2i.bin.

    .venv-tools/bin/python -I tools/s2i/train.py [--epochs 40] [--widths 32 48 64 64 96]

Augmentation imitates what the board hears: random level, the board mic's own noise (if
recorded with tools/s2i/record_noise.py) or coloured noise, room reverb, EQ, babble, a random
release delay after the speech, and digital silence before the press pre-roll (exactly what
the firmware feeds after s2i_reset()).
"""
import argparse
import json
import math
import os
import struct
import sys
import time
import zlib

import numpy as np
import torch
import torch.nn as nn
from scipy.signal import butter, fftconvolve, sosfilt

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402

OUT_BIN = C.ROOT / "games/virtual-pet/chomp/main/s2i.bin"
MAGIC, VERSION = 0x49325343, 2
L_CONV, L_DW, L_GAP, L_FC = 1, 2, 3, 4
MAX_ERR = 0.01          # threshold: at most 1% wrong answers among the ones s2i takes


# ------------------------------------------------------------------ data + augmentation

class Clips:
    def __init__(self, path):
        d = np.load(path)
        self.audio, self.off = d["audio"], d["offsets"]
        self.labels = d["labels"].astype(np.int64)
        self.speakers, self.texts = d["speakers"], d["texts"]

    def __len__(self):
        return len(self.labels)

    def clip(self, i):
        return self.audio[self.off[i]:self.off[i + 1]].astype(np.float32) / 32768.0


def noise_bank():
    """Board-mic recordings (float32 arrays at 16 kHz) from resources/s2i/noise/*.npy."""
    d = C.DATA / "noise"
    return [np.load(f).astype(np.float32) for f in sorted(d.glob("*.npy"))] if d.exists() else []


_EQ = [butter(2, f, "highpass", fs=C.SR, output="sos") for f in (80, 150, 250, 350)] + \
      [butter(o, f, "lowpass", fs=C.SR, output="sos") for f in (3400, 4500, 6000, 7000) for o in (2, 4)]


def colored_noise(n, rng):
    kind = rng.integers(3)
    spec = np.fft.rfft(rng.standard_normal(n))
    f = np.maximum(np.arange(len(spec)), 1)
    spec /= (1, np.sqrt(f), f)[kind]
    x = np.fft.irfft(spec, n)
    return (x / (np.sqrt((x ** 2).mean()) + 1e-12)).astype(np.float32)


class Augment:
    def __init__(self, clips, noises, unknown, train):
        self.c, self.noises, self.unknown, self.train = clips, noises, unknown, train
        self.neg = np.where(clips.labels == unknown)[0]

    def noise(self, n, rng):
        out = np.zeros(n, np.float32)
        if self.noises and rng.random() < 0.7:
            src = self.noises[rng.integers(len(self.noises))]
            reps = int(np.ceil(n / len(src))) + 1
            start = rng.integers(len(src))
            seg = np.tile(src, reps)[start:start + n]
            out += seg * 10 ** (rng.uniform(-6, 6) / 20)
        if not self.noises or rng.random() < 0.5:
            out += colored_noise(n, rng) * 10 ** (rng.uniform(-80, -48) / 20)
        return out

    def speech(self, i, rng):
        s = self.c.clip(i)
        if rng.random() < 0.4:                                    # room reverb
            t60 = rng.uniform(0.15, 0.8)
            n = int(min(t60, 0.5) * C.SR)
            tail = rng.standard_normal(n) * np.exp(-6.9 * np.arange(n) / (t60 * C.SR))
            rir = tail / np.sqrt((tail ** 2).sum()) * rng.uniform(0.1, 0.7)
            rir[0] += 1.0
            s = fftconvolve(s, rir)[: len(s) + n // 3].astype(np.float32)
        if rng.random() < 0.5:                                    # mic / speaker colouring
            s = sosfilt(_EQ[rng.integers(len(_EQ))], s).astype(np.float32)
        return s

    def make(self, i, rng, silence_only=False):
        L = C.WINDOW_SAMPLES
        x = np.zeros(L, np.float32)
        if silence_only:
            speech_start = int(rng.uniform(0.2, 1.8) * C.SR)
            peak = 10 ** (rng.uniform(-36, -6) / 20)
        else:
            s = self.speech(i, rng)
            peak = 10 ** (rng.uniform(-36, -6) / 20)
            s *= peak / (np.abs(s).max() + 1e-9)
            end_gap = int(rng.uniform(0.06, 0.65) * C.SR)        # release delay after the last word
            start = L - end_gap - len(s)
            a, b = max(0, start), min(L, start + len(s))
            x[a:b] += s[a - start:b - start]
            speech_start = a
        lead = rng.uniform(0.1, 1.0) + 0.32                       # press -> speech, plus 320 ms pre-roll
        real_from = max(0, int(speech_start - lead * C.SR))
        x[real_from:] += self.noise(L - real_from, rng)
        if rng.random() < 0.2 and len(self.neg):                  # someone else talking softly
            o = self.c.clip(self.neg[rng.integers(len(self.neg))])
            o *= peak * 10 ** (rng.uniform(-30, -15) / 20) / (np.abs(o).max() + 1e-9)
            p = rng.integers(real_from, L)
            n = min(len(o), L - p)
            x[p:p + n] += o[:n]
        x[:real_from] = 0.0                                       # before the pre-roll: digital silence
        return np.clip(x, -1, 1)


class TrainSet(torch.utils.data.Dataset):
    def __init__(self, aug, n, epoch_seed):
        self.aug, self.n, self.seed = aug, n, epoch_seed
        labels = aug.c.labels
        counts = np.bincount(labels, minlength=aug.unknown + 1)
        w = 1.0 / counts[labels]
        w[labels == aug.unknown] *= 1.5
        self.p = w / w.sum()

    def __len__(self):
        return self.n

    def __getitem__(self, k):
        rng = np.random.default_rng((self.seed, k))
        if rng.random() < 0.05:
            return self.aug.make(0, rng, silence_only=True), self.aug.unknown
        i = rng.choice(len(self.p), p=self.p)
        return self.aug.make(i, rng), self.aug.c.labels[i]


class FixedSet(torch.utils.data.Dataset):
    def __init__(self, aug, seed=7):
        self.aug, self.seed = aug, seed

    def __len__(self):
        return len(self.aug.c)

    def __getitem__(self, i):
        return self.aug.make(i, np.random.default_rng((self.seed, i))), self.aug.c.labels[i]


def waves_to_features(waves, norm=None):
    f = C.logmel_torch(waves)
    if norm is not None:
        f = (f - norm[0]) * norm[1]
    return f


def spec_augment(z, rng):
    B, T, F = z.shape
    for b in range(B):
        for _ in range(2):
            t = rng.integers(0, 12); t0 = rng.integers(0, T - t)
            z[b, t0:t0 + t] = 0
            f = rng.integers(0, 5); f0 = rng.integers(0, F - f)
            z[b, :, f0:f0 + f] = 0
    return z


# ------------------------------------------------------------------ training

def evaluate(model, feats, labels):
    model.eval()
    with torch.no_grad():
        logits = torch.cat([model(feats[i:i + 512, None]) for i in range(0, len(feats), 512)])
    return logits.softmax(-1).numpy(), (logits.argmax(-1).numpy() == labels).mean()


def precompute(aug_set, norm, workers):
    dl = torch.utils.data.DataLoader(aug_set, batch_size=256, num_workers=workers)
    feats, labels = [], []
    for w, y in dl:
        feats.append(waves_to_features(w, norm))
        labels.append(y)
    return torch.cat(feats), torch.cat(labels).numpy()


def train(args, names, tr, va, noises):
    unknown = len(names) - 1
    aug_tr, aug_va = Augment(tr, noises, unknown, True), Augment(va, noises, unknown, False)

    # feature normalisation from real (non-padding) frames
    w = torch.from_numpy(np.stack([aug_tr.make(i, np.random.default_rng(i)) for i in range(0, len(tr), 40)]))
    f = waves_to_features(w)
    real = f[(f > math.log(C.LOG_EPS) + 1.0).all(-1)]
    mean, std = real.mean(0), real.std(0) + 1e-3
    norm = (mean, 1.0 / std)
    print(f"normalisation from {len(real)} frames", flush=True)

    va_feats, va_labels = precompute(FixedSet(aug_va), norm, args.workers)
    model = C.build_model(len(names), tuple(args.widths))
    n_params = sum(p.numel() for p in model.parameters())
    print(f"model: {n_params} parameters, widths {args.widths}", flush=True)
    steps = args.epochs * (args.per_epoch // args.batch)
    opt = torch.optim.AdamW(model.parameters(), lr=args.lr, weight_decay=1e-2)
    sched = torch.optim.lr_scheduler.OneCycleLR(opt, max_lr=args.lr, total_steps=steps, pct_start=0.15)
    lossf = nn.CrossEntropyLoss(label_smoothing=0.05)
    best, best_state = -1, None
    for ep in range(args.epochs):
        t0 = time.time()
        model.train()
        dl = torch.utils.data.DataLoader(TrainSet(aug_tr, args.per_epoch, ep), batch_size=args.batch,
                                         num_workers=args.workers, drop_last=True, persistent_workers=False)
        rng = np.random.default_rng(ep)
        tot = n = 0
        for wv, y in dl:
            z = spec_augment(waves_to_features(wv, norm), rng)
            loss = lossf(model(z[:, None]), y)
            opt.zero_grad()
            loss.backward()
            opt.step()
            sched.step()
            tot += loss.item() * len(y)
            n += len(y)
        _, acc = evaluate(model, va_feats, va_labels)
        if acc > best:
            best, best_state = acc, {k: v.clone() for k, v in model.state_dict().items()}
        print(f"epoch {ep + 1:2d}/{args.epochs}: loss {tot / n:.4f}, val acc {acc * 100:.2f}% "
              f"({time.time() - t0:.0f} s)", flush=True)
    model.load_state_dict(best_state)
    return model, norm, va_feats, va_labels


# ------------------------------------------------------------------ BN folding + int8

def fold(model):
    """nn.Sequential -> list of float layers with BatchNorm folded in."""
    mods = [m for m in model.modules() if not isinstance(m, nn.Sequential)]
    layers, i = [], 0
    while i < len(mods):
        m = mods[i]
        if isinstance(m, nn.Conv2d):
            bn = mods[i + 1]
            g = (bn.weight / torch.sqrt(bn.running_var + bn.eps)).detach()
            W = (m.weight.detach() * g[:, None, None, None]).numpy()
            b = (bn.bias.detach() - bn.running_mean * g).numpy()
            relu = i + 2 < len(mods) and isinstance(mods[i + 2], nn.ReLU)
            layers.append(dict(type="dw" if m.groups > 1 else "conv", W=W, b=b, stride=m.stride, pad=m.padding, relu=relu))
            i += 3 if relu else 2
        elif isinstance(m, nn.AdaptiveAvgPool2d):
            layers.append(dict(type="gap"))
            i += 1
        elif isinstance(m, nn.Linear):
            layers.append(dict(type="fc", W=m.weight.detach().numpy(), b=m.bias.detach().numpy()))
            i += 1
        else:
            i += 1
    return layers


def float_forward(layers, z):
    """z: torch [B, T, F] -> per-layer outputs (for calibration) and logits."""
    x = z[:, None]
    outs = []
    for L in layers:
        if L["type"] in ("conv", "dw"):
            x = nn.functional.conv2d(x, torch.from_numpy(L["W"]), torch.from_numpy(L["b"]), L["stride"], L["pad"],
                                     groups=x.shape[1] if L["type"] == "dw" else 1)
            if L["relu"]:
                x = torch.relu(x)
        elif L["type"] == "gap":
            x = x.mean((2, 3))
        else:
            x = x @ torch.from_numpy(L["W"]).T + torch.from_numpy(L["b"])
        outs.append(x)
    return outs


def quantize(layers, calib):
    with torch.no_grad():
        outs = float_forward(layers, calib)
    s_in = float(np.percentile(np.abs(calib.numpy()), 99.99)) / 127
    q, s = [], s_in
    for L, o in zip(layers, outs):
        if L["type"] == "gap":
            q.append(dict(type="gap"))
            continue
        W = L["W"].astype(np.float32)
        flat = W.reshape(W.shape[0], -1)
        sw = np.maximum(np.abs(flat).max(1), 1e-8) / 127
        Wq = np.clip(np.round(flat / sw[:, None]), -127, 127).astype(np.int8).reshape(W.shape)
        bq = np.round(L["b"] / (s * sw)).astype(np.int32)
        if L["type"] == "fc":
            q.append(dict(type="fc", w=Wq, b=bq, m=(s * sw).astype(np.float32)))
            continue
        s_out = float(np.percentile(o.numpy(), 99.99)) / 127
        w = Wq.transpose(0, 2, 3, 1) if L["type"] == "conv" else Wq[:, 0]        # [Cout,kh,kw,Cin] | [C,kh,kw]
        mult, rsh = C.to_mult_shift(s * sw / s_out)
        q.append(dict(type=L["type"], w=w, b=bq, mult=mult, rsh=rsh,
                      stride=tuple(L["stride"]), pad=tuple(L["pad"]), relu=L["relu"]))
        s = s_out
    return q, s_in


def pick_threshold(probs, labels, unknown):
    top = probs.argmax(1)
    p = probs.max(1)
    best = None
    for t in np.arange(0.30, 0.995, 0.01):
        take = (top != unknown) & (p >= t)
        if take.sum() == 0:
            continue
        err = (top[take] != labels[take]).mean()
        cover = take[labels != unknown].mean() if (labels != unknown).any() else 0
        if err <= MAX_ERR:
            best = (float(t), float(err), float(cover))
            break
    return best or (0.99, float("nan"), 0.0)


def report(name, probs, labels, unknown, thr):
    top = probs.argmax(1)
    acc = (top == labels).mean()
    take = (top != unknown) & (probs.max(1) >= thr)
    err = (top[take] != labels[take]).mean() if take.any() else float("nan")
    cover = take[labels != unknown].mean()
    fa = take[labels == unknown].mean() if (labels == unknown).any() else 0
    print(f"{name}: accuracy {acc * 100:.2f}% | at threshold {thr:.2f}: answers {cover * 100:.1f}% of real phrases "
          f"instantly with {err * 100:.2f}% wrong; accepts {fa * 100:.2f}% of non-phrases", flush=True)
    return dict(accuracy=float(acc), instant_coverage=float(cover), instant_error=float(err), false_accept=float(fa))


# ------------------------------------------------------------------ export

def export(qlayers, s_in, norm, names, thr, test_q, test_logits):
    F_, T_ = C.N_MELS, C.T
    blob = bytearray(68)

    def align(n=16):
        while len(blob) % n:
            blob.append(0)

    def put(b, a=16):
        align(a)
        off = len(blob)
        blob.extend(b)
        return off

    off_norm = put(norm[0].numpy().astype("<f4").tobytes() + norm[1].numpy().astype("<f4").tobytes())
    mel = C.mel_matrix()
    idx, wts = [], []
    for b in range(F_):
        nz = np.nonzero(mel[b])[0]
        first, last = int(nz[0]), int(nz[-1])
        idx += [first, last - first + 1]
        wts.append(mel[b, first:last + 1])
    off_mel = put(np.array(idx, "<u2").tobytes() + np.concatenate(wts).astype("<f4").tobytes())

    # shapes
    h, w, c = T_, F_, 1
    recs, sizes = [], []
    for L in qlayers:
        if L["type"] in ("conv", "dw"):
            kh, kw = (L["w"].shape[1], L["w"].shape[2])
            (sh, sw), (ph, pw) = L["stride"], L["pad"]
            oh, ow = (h + 2 * ph - kh) // sh + 1, (w + 2 * pw - kw) // sw + 1
            oc = L["w"].shape[0]
            recs.append([L_CONV if L["type"] == "conv" else L_DW, int(L["relu"]), kh, kw, sh, sw, ph, pw, h, w, c, oh, ow, oc])
        elif L["type"] == "gap":
            oh, ow, oc = 1, 1, c
            recs.append([L_GAP, 0, 1, 1, 1, 1, 0, 0, h, w, c, 1, 1, c])
        else:
            oh, ow, oc = 1, 1, L["w"].shape[0]
            recs.append([L_FC, 0, 1, 1, 1, 1, 0, 0, 1, 1, c, 1, 1, oc])
        sizes.append(oh * ow * oc)
        h, w, c = oh, ow, oc
    act_a = max(s for i, s in enumerate(sizes[:-1]) if i % 2 == 0)
    act_b = max(s for i, s in enumerate(sizes[:-1]) if i % 2 == 1)

    off_layers = put(bytes(32 * len(qlayers)))
    off_names = put(b"".join(n.encode() + b"\0" for n in names))
    for k, L in enumerate(qlayers):
        offs = [0, 0, 0]
        if L["type"] != "gap":
            wbin = L["w"].transpose(1, 2, 0) if L["type"] == "dw" else L["w"]        # dw stored [kh][kw][C]
            # requant: fc keeps float m (logits); conv/dw store int32 mult[C] then int32 rsh[C]
            mbin = L["m"].astype("<f4").tobytes() if L["type"] == "fc" else \
                L["mult"].astype("<i4").tobytes() + L["rsh"].astype("<i4").tobytes()
            offs = [put(np.ascontiguousarray(wbin).astype(np.int8).tobytes()),
                    put(L["b"].astype("<i4").tobytes()), put(mbin)]
        struct.pack_into("<8B6H3I", blob, off_layers + 32 * k, *recs[k], *offs)
    off_test = put(test_q.astype(np.int8).tobytes())
    align(4)
    blob.extend(test_logits.astype("<f4").tobytes())
    align(16)
    crc = zlib.crc32(bytes(blob[68:]))
    struct.pack_into("<IHHHHHHHHHHfffIIIIIIII", blob, 0, MAGIC, VERSION, 68, len(names), len(qlayers), T_, F_,
                     C.SR, C.N_FFT, C.WIN, C.HOP, C.LOG_EPS, s_in, thr, off_norm, off_mel, off_layers, off_names,
                     off_test, act_a, act_b, crc)
    OUT_BIN.write_bytes(bytes(blob))
    print(f"wrote {OUT_BIN} ({len(blob)} bytes; activations {act_a} + {act_b} B)", flush=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--epochs", type=int, default=40)
    ap.add_argument("--per-epoch", type=int, default=32768)
    ap.add_argument("--batch", type=int, default=256)
    ap.add_argument("--lr", type=float, default=3e-3)
    ap.add_argument("--widths", type=int, nargs=5, default=[32, 48, 64, 64, 96])
    ap.add_argument("--workers", type=int, default=24)
    ap.add_argument("--export-only", action="store_true", help="quantize + export the saved resources/s2i/s2i.pt")
    args = ap.parse_args()
    torch.set_num_threads(16)

    names = list(C.intents()) + [C.UNKNOWN]
    tr, va, te = (Clips(C.DATA / f"{s}.npz") for s in ("train", "val", "test"))
    noises = noise_bank()
    print(f"{len(names) - 1} intents + unknown | clips: train {len(tr)}, val {len(va)}, test {len(te)} | "
          f"board noise recordings: {len(noises)}", flush=True)
    unknown = len(names) - 1
    if args.export_only:
        ck = torch.load(C.DATA / "s2i.pt")
        assert ck["names"] == names, "dialog.chomp intents changed since training: retrain"
        model = C.build_model(len(names), tuple(ck["widths"]))
        model.load_state_dict(ck["state"])
        args.widths = ck["widths"]
        norm = (ck["mean"], ck["inv_std"])
        va_feats, va_labels = precompute(FixedSet(Augment(va, noises, unknown, False)), norm, args.workers)
    else:
        model, norm, va_feats, va_labels = train(args, names, tr, va, noises)
        torch.save({"state": model.state_dict(), "widths": args.widths, "names": names,
                    "mean": norm[0], "inv_std": norm[1]}, C.DATA / "s2i.pt")
    te_feats, te_labels = precompute(FixedSet(Augment(te, noises, unknown, False), seed=11), norm, args.workers)

    # float results
    pv, _ = evaluate(model, va_feats, va_labels)
    thr_f = pick_threshold(pv, va_labels, unknown)[0]
    pt, _ = evaluate(model, te_feats, te_labels)
    res = {"float_test": report("float test", pt, te_labels, unknown, thr_f)}

    # int8
    layers = fold(model)
    rng = np.random.default_rng(3)
    calib = torch.cat([waves_to_features(torch.from_numpy(np.stack(
        [Augment(tr, noises, unknown, True).make(int(i), rng) for i in rng.integers(0, len(tr), 256)])), norm)
        for _ in range(6)])
    qlayers, s_in = quantize(layers, calib)
    qm = C.QuantModel(qlayers, s_in, norm[0].numpy(), norm[1].numpy())
    t0 = time.time()

    def qprobs(feats):
        lg = np.stack([qm.run(np.clip(C.rnd(f.numpy() / np.float32(s_in)), -127, 127).astype(np.int8)) for f in feats])
        e = np.exp(lg - lg.max(1, keepdims=True))
        return e / e.sum(1, keepdims=True), lg
    qv, _ = qprobs(va_feats)
    thr, err, cover = pick_threshold(qv, va_labels, unknown)
    print(f"int8 threshold {thr:.2f} (val: {err * 100:.2f}% wrong, {cover * 100:.1f}% answered instantly); "
          f"int8 reference {len(va_feats) / (time.time() - t0):.0f} clips/s", flush=True)
    qt, qlogits = qprobs(te_feats)
    res["int8_val"] = report("int8 val ", qv, va_labels, unknown, thr)
    res["int8_test"] = report("int8 test", qt, te_labels, unknown, thr)
    lessac = te.speakers == -1
    res["int8_test_lessac_voice"] = report("int8 unseen lessac voice", qt[lessac], te_labels[lessac], unknown, thr)
    res["threshold"] = thr
    res["params"] = int(sum(p.numel() for p in model.parameters()))

    k = int(np.where(te_labels != unknown)[0][0])
    test_q = np.clip(C.rnd(te_feats[k].numpy() / np.float32(s_in)), -127, 127).astype(np.int8)
    export(qlayers, s_in, norm, names, thr, test_q, qm.run(test_q))
    (C.DATA / "report.json").write_text(json.dumps(res, indent=2))


if __name__ == "__main__":
    main()
