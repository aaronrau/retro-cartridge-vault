#!/usr/bin/env python3
"""Test Chomp's recognizers on the real board with audio streamed from the PC.

Clips from resources/s2i/test.npz (speakers never used in training, plus the unseen lessac
voice) are sent over USB with the console `pcm` command. The board plays them into its
recognizer exactly as if the button were held while someone spoke, then answers. The log
says what MultiNet and the speech-to-intent model (s2i) each heard and how long it took.

    .venv-tools/bin/python -I tools/s2i/device_test.py [--n 200] [--mode compare|hybrid|off]

compare: both models decide every clip (MultiNet answers): accuracy of each and of the hybrid.
hybrid:  the shipping behaviour: real release->decision latency.
"""
import argparse
import json
import os
import re
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common as C  # noqa: E402

RE_S2I = re.compile(r"s2i: (\S+) p=([\d.]+) \(2nd (\S+) ([\d.]+), 3rd (\S+), unknown ([\d.]+)\) "
                    r"(CONFIDENT|unsure); inference ([\d.]+) ms, ready (\d+) ms after release")
RE_MN = re.compile(r"multinet: (\S+) p=([\d.]+)")
RE_UTT = re.compile(r"utterance: (\d+) ms, peak ([-\d.]+) dBFS, (\w+);.*release->decision (\d+) ms")
RE_SAY = re.compile(r'say "(.*)": (\d+) ms audio')
RE_LAT = re.compile(r"latency: release -> first audio queued (\d+) ms")


def board_noise():
    d = C.DATA / "noise"
    files = sorted(d.glob("*.npy")) if d.exists() else []
    return np.concatenate([np.load(f) for f in files]) if files else None


class Board:
    def __init__(self, port):
        self.s = C.open_board(port)
        self.buf = b""

    def cmd(self, line):
        self.s.write(line.encode() + b"\n")
        self.s.flush()

    def lines(self, timeout):
        end = time.time() + timeout
        while time.time() < end:
            self.buf += self.s.read(4096)
            while b"\n" in self.buf:
                ln, self.buf = self.buf.split(b"\n", 1)
                yield ln.decode(errors="replace").strip()

    def drain(self, t=0.3):
        for _ in self.lines(t):
            pass


def run_clip(b, pcm, timeout=8.0):
    b.cmd(f"pcm {len(pcm)}")
    time.sleep(0.02)
    b.s.write(pcm.astype("<i2").tobytes())
    b.s.flush()
    r = {}
    for ln in b.lines(timeout):
        if m := RE_S2I.search(ln):
            r["s2i"], r["s2i_p"], r["s2i_2nd"], r["s2i_3rd"], r["s2i_unk"] = m[1], float(m[2]), m[3], m[5], float(m[6])
            r["s2i_conf"], r["s2i_ms"], r["s2i_ready"] = m[7] == "CONFIDENT", float(m[8]), int(m[9])
        elif m := RE_MN.search(ln):
            r["mn"], r["mn_p"] = m[1], float(m[2])
        elif "s2i vetoes multinet" in ln:
            r["vetoed"] = True
        elif "s2i fallback" in ln:
            r["fallback"] = True
        elif m := RE_UTT.search(ln):
            r["source"], r["decision_ms"] = m[3], int(m[4])
        elif (m := RE_SAY.search(ln)) and "source" in r:   # lines said before the decision are not the reply
            r.setdefault("reply", m[1])
            r["reply_ms"] = r.get("reply_ms", 0) + int(m[2])
        elif m := RE_LAT.search(ln):
            r["first_audio_ms"] = int(m[1])
        elif "pcm:" in ln and "E (" in ln:
            r["error"] = ln
            break
        if "first_audio_ms" in r and "source" in r and "reply_ms" in r:
            # wait for the rest of the reply (and any follow-up sentence) to be spoken
            for ln2 in b.lines(r["reply_ms"] / 1000 + 0.6):
                if m := RE_SAY.search(ln2):
                    r["reply_ms"] += int(m[2])
            break
    if "mn" not in r:
        r["mn"] = "-"
    return r


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--n", type=int, default=200)
    ap.add_argument("--mode", default="compare", choices=["compare", "hybrid", "off"])
    ap.add_argument("--peak", type=float, default=-14.0, help="speech peak level, dBFS")
    ap.add_argument("--hold", type=float, default=0.25, help="seconds held after the speech ends")
    ap.add_argument("--port", default="/dev/ttyACM0")
    ap.add_argument("--seed", type=int, default=5)
    ap.add_argument("--out", default=str(C.DATA / "device_test.json"))
    ap.add_argument("--no-noise", action="store_true", help="do not mix in the recorded board-mic noise")
    a = ap.parse_args()

    names = list(C.intents()) + [C.UNKNOWN]
    d = np.load(C.DATA / "test.npz")
    audio, off, labels, spk, texts = d["audio"], d["offsets"], d["labels"], d["speakers"], d["texts"]
    rng = np.random.default_rng(a.seed)
    pos = np.where(labels != len(names) - 1)[0]
    neg = np.where(labels == len(names) - 1)[0]
    n_neg = a.n // 5
    pick = np.concatenate([rng.choice(pos, a.n - n_neg, replace=False), rng.choice(neg, n_neg, replace=False)])
    rng.shuffle(pick)
    noise = None if a.no_noise else board_noise()

    b = Board(a.port)
    b.drain(7.0)                     # opening the port may restart the board: let it boot
    b.cmd(f"s2i {a.mode}")
    b.drain(0.5)
    results = []
    for k, i in enumerate(pick):
        if k % 15 == 0:              # the pet firmware: keep him awake and fed, or he sleeps through the test
            for c in ("pet set zip 100", "pet set tummy 90", "pet set fun 90"):
                b.cmd(c)
            b.drain(0.3)
        x = audio[off[i]:off[i + 1]].astype(np.float32)
        x *= 10 ** (a.peak / 20) * 32767 / (np.abs(x).max() + 1e-9)
        tail = np.zeros(int(a.hold * C.SR), np.float32)
        x = np.concatenate([np.zeros(int(0.1 * C.SR), np.float32), x, tail])
        if noise is not None:
            st = rng.integers(0, len(noise) - len(x))
            x += noise[st:st + len(x)] * 32767
        pcm = np.clip(np.round(x), -32768, 32767).astype(np.int16)
        r = run_clip(b, pcm)
        r.update(truth=names[labels[i]], text=str(texts[i]), speaker=int(spk[i]))
        results.append(r)
        ok_s = r.get("s2i") == r["truth"]
        ok_m = r["mn"] == r["truth"] or (r["mn"] == "-" and r["truth"] == C.UNKNOWN)
        print(f"{k + 1:4d}/{len(pick)} {r['truth']:>12s} | s2i {r.get('s2i', '?'):>12s} {r.get('s2i_p', 0):.2f}"
              f"{'*' if r.get('s2i_conf') else ' '} {'ok ' if ok_s else 'BAD'} | mn {r['mn']:>12s} "
              f"{'ok ' if ok_m else 'BAD'} | {r.get('source', '?'):>10s} {r.get('decision_ms', -1):4d} ms | "
              f"\"{r['text']}\"", flush=True)
    b.cmd("s2i hybrid")
    json.dump(results, open(a.out, "w"), indent=1)
    summarize(results)


def answered(r):
    """What the board actually answered with (hybrid mode)."""
    if r.get("source") == "s2i" or r.get("fallback"):
        return r.get("s2i", "?")
    if r.get("source") == "recognized" and not r.get("vetoed"):
        return r.get("mn", "?")
    return "-"


def summarize(res):
    unk = C.UNKNOWN
    if res and "vetoed" in json.dumps(res) or any(r.get("source") == "s2i" for r in res):
        pos = [r for r in res if r["truth"] != unk]
        neg = [r for r in res if r["truth"] == unk]
        ok = sum(answered(r) == r["truth"] for r in pos)
        fa = sum(answered(r) != "-" for r in neg)
        by = {k: sum(r.get("source") == k for r in res) for k in ("s2i", "recognized", "nothing")}
        print(f"\nas shipped (hybrid): phrases correct {100 * ok / max(len(pos), 1):.1f}% of {len(pos)}, "
              f"non-phrases answered {100 * fa / max(len(neg), 1):.1f}% of {len(neg)} | decided by s2i {by['s2i']}, "
              f"MultiNet {by['recognized']}, nothing {by['nothing']}")
        lat = [r["decision_ms"] for r in res if r.get("decision_ms", 0) > 0]
        fa_ms = [r["first_audio_ms"] for r in res if r.get("first_audio_ms", 0) > 0]
        if lat:
            print(f"release->decision: median {np.median(lat):.0f} ms, p90 {np.percentile(lat, 90):.0f} ms; "
                  f"release->first audio: median {np.median(fa_ms):.0f} ms, p90 {np.percentile(fa_ms, 90):.0f} ms")
        return
    pos = [r for r in res if r["truth"] != unk]
    neg = [r for r in res if r["truth"] == unk]
    pct = lambda n, d: f"{100 * n / max(d, 1):5.1f}%"
    mn_ok = sum(r["mn"] == r["truth"] for r in pos)
    s2_ok = sum(r.get("s2i") == r["truth"] for r in pos)
    conf = [r for r in pos if r.get("s2i_conf")]
    conf_ok = sum(r["s2i"] == r["truth"] for r in conf)
    def hybrid(r):                       # the firmware's rule (voice.c)
        if r.get("s2i_conf"):
            return r["s2i"]
        top3 = (r.get("s2i"), r.get("s2i_2nd"), r.get("s2i_3rd"))
        if r["mn"] != "-" and r["mn"] in top3 and r.get("s2i_unk", 1) <= r.get("s2i_p", 0):
            return r["mn"]
        if r["mn"] == "-" and r.get("s2i_p", 0) >= 0.6 and r.get("s2i_unk", 1) < r.get("s2i_p", 0):   # fallback
            return r["s2i"]
        return "-"
    hyb_ok = sum(hybrid(r) == r["truth"] for r in pos)
    print(f"\nphrases ({len(pos)} clips, held-out voices):")
    print(f"  MultiNet7 alone      correct {pct(mn_ok, len(pos))}")
    print(f"  s2i alone (top-1)    correct {pct(s2_ok, len(pos))}")
    print(f"  s2i confident        on {pct(len(conf), len(pos))} of clips, of which correct {pct(conf_ok, len(conf))}")
    print(f"  hybrid               correct {pct(hyb_ok, len(pos))}")
    if neg:
        mn_fa = sum(r["mn"] != "-" for r in neg)
        s2_fa = sum(bool(r.get("s2i_conf")) for r in neg)
        hy_fa = sum(hybrid(r) != "-" for r in neg)
        print(f"non-phrases ({len(neg)} clips): MultiNet answers {pct(mn_fa, len(neg))}, "
              f"s2i confident {pct(s2_fa, len(neg))}, hybrid answers {pct(hy_fa, len(neg))}")
    lat = [r["decision_ms"] for r in res if "decision_ms" in r]
    rdy = [r["s2i_ready"] for r in res if "s2i_ready" in r]
    inf = [r["s2i_ms"] for r in res if "s2i_ms" in r]
    if lat:
        print(f"release->decision: median {np.median(lat):.0f} ms, p90 {np.percentile(lat, 90):.0f} ms")
    if rdy:
        print(f"s2i result ready: median {np.median(rdy):.0f} ms after release (inference {np.median(inf):.1f} ms)")


if __name__ == "__main__":
    main()
