"""Shared definitions for Chomp's speech-to-intent (s2i) model: features, model, int8 reference.

The device (games/virtual-pet/chomp/main/s2i.c) implements exactly the same feature pipeline and the
same int8 arithmetic as `QuantModel.run` below, so the PC can predict the board's output.
"""
import pathlib
import sys

import numpy as np

ROOT = pathlib.Path(__file__).resolve().parents[2]
DIALOG = ROOT / "games/virtual-pet/chomp/main/dialog.chomp"
DATA = ROOT / "resources/s2i"          # git-ignored: generated audio, checkpoints

# ------------------------------------------------------------------ features
SR = 16000
N_FFT = 512
WIN = 400            # 25 ms Hann window, zero-padded to N_FFT
HOP = 160            # 10 ms
N_MELS = 40
FMIN, FMAX = 60.0, 7600.0
LOG_EPS = 1e-8       # below the board's mic noise floor; digital zeros map to ln(1e-8)
T = 200              # frames per model input (2.0 s)
WINDOW_SAMPLES = (T - 1) * HOP + WIN
UNKNOWN = "_UNKNOWN"


def intents():
    """Intent names and phrases from dialog.chomp, in file order."""
    sys.path.insert(0, str(ROOT / "tools"))
    from compile_dialog import parse  # noqa: E402
    return parse(DIALOG)["intents"]


def hann():
    n = np.arange(WIN, dtype=np.float64)
    return (0.5 - 0.5 * np.cos(2 * np.pi * n / WIN)).astype(np.float32)   # periodic Hann


def mel_matrix():
    """[N_MELS, N_FFT//2+1] triangular HTK-mel filters (peak 1)."""
    mel = lambda f: 2595.0 * np.log10(1.0 + f / 700.0)
    inv = lambda m: 700.0 * (10 ** (m / 2595.0) - 1.0)
    pts = inv(np.linspace(mel(FMIN), mel(FMAX), N_MELS + 2))
    freqs = np.arange(N_FFT // 2 + 1) * SR / N_FFT
    m = np.zeros((N_MELS, len(freqs)), dtype=np.float32)
    for b in range(N_MELS):
        lo, mid, hi = pts[b], pts[b + 1], pts[b + 2]
        up = (freqs - lo) / (mid - lo)
        down = (hi - freqs) / (hi - mid)
        m[b] = np.clip(np.minimum(up, down), 0, None)
    return m


def logmel_np(x):
    """x: float32 samples in [-1, 1) (len >= WIN). Returns [frames, N_MELS] natural-log mel power."""
    n = 1 + (len(x) - WIN) // HOP
    idx = np.arange(WIN)[None, :] + HOP * np.arange(n)[:, None]
    frames = x[idx] * hann()[None, :]
    spec = np.fft.rfft(frames, n=N_FFT, axis=1)
    power = (spec.real ** 2 + spec.imag ** 2).astype(np.float32)
    return np.log(power @ mel_matrix().T + LOG_EPS).astype(np.float32)


def logmel_torch(x, mel=None, win=None):
    """Batched torch version of logmel_np: x [B, L] float -> [B, frames, N_MELS]."""
    import torch
    mel = torch.from_numpy(mel_matrix()) if mel is None else mel
    win = torch.from_numpy(hann()) if win is None else win
    frames = x.unfold(-1, WIN, HOP) * win
    spec = torch.fft.rfft(frames, n=N_FFT, dim=-1)
    power = spec.real ** 2 + spec.imag ** 2
    return torch.log(power @ mel.T + LOG_EPS)


# ------------------------------------------------------------------ model

def build_model(n_classes, widths=(32, 48, 64, 64, 96)):
    import torch.nn as nn

    def dw_block(cin, cout, stride):
        return nn.Sequential(
            nn.Conv2d(cin, cin, 3, stride, 1, groups=cin, bias=False), nn.BatchNorm2d(cin), nn.ReLU(),
            nn.Conv2d(cin, cout, 1, 1, 0, bias=False), nn.BatchNorm2d(cout), nn.ReLU())

    c1, c2, c3, c4, c5 = widths
    return nn.Sequential(
        nn.Conv2d(1, c1, (5, 3), (2, 2), (2, 1), bias=False), nn.BatchNorm2d(c1), nn.ReLU(),   # 100 x 20
        dw_block(c1, c2, (2, 2)),                                                             # 50 x 10
        dw_block(c2, c3, (2, 1)),                                                             # 25 x 10
        dw_block(c3, c4, (2, 2)),                                                             # 13 x 5
        dw_block(c4, c5, (1, 1)),                                                             # 13 x 5
        nn.AdaptiveAvgPool2d(1), nn.Flatten(), nn.Linear(c5, n_classes))


# ------------------------------------------------------------------ int8 reference

def to_mult_shift(m):
    """Per-channel float multipliers (0 < m < 0.25) -> int32 mult, and one shift for the whole layer,
    with m ~= mult / 2^(32+rsh). The largest m gets mult in [2^30, 2^31); a single shift lets the
    device keep the rounding constant and shift in registers (smaller m keep >= ~20 bits)."""
    m = np.asarray(m, np.float64)
    assert (m > 0).all() and (m < 0.25).all(), f"requant multiplier out of range: {m.min()}..{m.max()}"
    rsh = int(-np.floor(np.log2(m.max())) - 2)
    mult = np.round(m * 2.0 ** (32 + rsh)).astype(np.int64)
    if mult.max() >= 2 ** 31:                             # the largest rounded up to 2^31
        rsh -= 1
        mult = np.round(m * 2.0 ** (32 + rsh)).astype(np.int64)
    assert 1 <= rsh <= 31 and mult.min() >= 2 ** 12, (rsh, mult.min())
    return mult.astype(np.int32), np.full(len(m), rsh, np.int32)


def rnd(x):
    """floor(x + 0.5) in float32: exactly what the C side does (not numpy round-half-even)."""
    return np.floor(x + np.float32(0.5))


class QuantModel:
    """Integer model as stored in s2i.bin. Layers are dicts:
       conv: {type: 'conv'|'dw', w int8 [Cout,kh,kw,Cin] (dw: [C,kh,kw]), b int32 [Cout],
              mult int32 [Cout], rsh int32 [Cout] (see requant), stride (sh, sw), pad (ph, pw), relu}
       gap:  {type: 'gap'}
       fc:   {type: 'fc', w int8 [Cout, Cin], b int32 [Cout], m float32 [Cout]}  (m gives float logits)
    Activations are int8 HWC with zero point 0; after ReLU they are 0..127."""

    def __init__(self, layers, in_scale, mean, inv_std):
        self.layers, self.in_scale, self.mean, self.inv_std = layers, np.float32(in_scale), mean, inv_std

    def quantize_input(self, logmel):
        z = (logmel - self.mean) * self.inv_std                       # float32
        return np.clip(rnd(z / self.in_scale), -127, 127).astype(np.int8)

    @staticmethod
    def requant(acc, mult, rsh, relu):
        """Integer requantisation, q ~= acc * mult / 2^(32 + rsh), rounded half up:
        hi = (acc * mult) >> 32 (one MULSH on the ESP32-S3), q = (hi + 2^(rsh-1)) >> rsh. Exact."""
        hi = (acc.astype(np.int64) * mult.astype(np.int64)) >> 32
        y = (hi + (np.int64(1) << (rsh.astype(np.int64) - 1))) >> rsh.astype(np.int64)
        return np.clip(y, 0 if relu else -127, 127).astype(np.int8)

    def run(self, q):
        """q: int8 [T, F] (one example). Returns float32 logits."""
        x = q[:, :, None].astype(np.int32)                             # HWC
        for L in self.layers:
            if L["type"] in ("conv", "dw"):
                w = L["w"].astype(np.int32)
                kh, kw = w.shape[1], w.shape[2]
                (sh, sw), (ph, pw) = L["stride"], L["pad"]
                H, W, C = x.shape
                xp = np.zeros((H + 2 * ph, W + 2 * pw, C), np.int32)
                xp[ph:ph + H, pw:pw + W] = x
                oh, ow = (H + 2 * ph - kh) // sh + 1, (W + 2 * pw - kw) // sw + 1
                # patches [oh, ow, kh, kw, C]
                pat = np.stack([np.stack([xp[i:i + sh * oh:sh, j:j + sw * ow:sw] for j in range(kw)], 2)
                                for i in range(kh)], 2)
                if L["type"] == "conv":
                    acc = np.einsum("hwijc,oijc->hwo", pat, w)
                else:
                    acc = np.einsum("hwijc,cij->hwc", pat, w)
                acc = acc + L["b"][None, None, :]
                x = self.requant(acc, L["mult"], L["rsh"], L["relu"]).astype(np.int32)
            elif L["type"] == "gap":
                n = x.shape[0] * x.shape[1]
                s = x.reshape(-1, x.shape[2]).sum(0)                   # >= 0 after ReLU
                x = ((s + n // 2) // n).astype(np.int32)
            elif L["type"] == "fc":
                acc = L["w"].astype(np.int32) @ x + L["b"]
                return (acc.astype(np.float32) * L["m"]).astype(np.float32)
        raise ValueError("model has no fc layer")


# ------------------------------------------------------------------ board connection

def open_board(port="/dev/ttyACM0", timeout=20.0):
    """Open the USB console without toggling reset if possible; if the board rebooted anyway,
    wait until its console answers (and the boot greeting is over)."""
    import time
    import serial
    s = serial.Serial()
    s.port, s.baudrate, s.timeout = port, 115200, 0.1
    s.dtr = False
    s.rts = False
    s.open()
    end, buf, booted = time.time() + timeout, b"", False
    last_try = 0.0
    while time.time() < end:
        if time.time() - last_try > 1.0:
            s.write(b"state\n")
            last_try = time.time()
        buf += s.read(4096)
        if b"boot:" in buf:
            booted = True
        if b"dialog state" in buf:
            if booted:
                time.sleep(4.0)               # let the greeting finish
            s.reset_input_buffer()
            return s
    raise TimeoutError("board console did not answer")
