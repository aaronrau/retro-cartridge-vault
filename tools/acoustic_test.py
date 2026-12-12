#!/usr/bin/env python3
"""Acoustic end-to-end test: PC speaker -> board mics -> MultiNet -> dialog -> SAM -> board speaker -> PC mic.

For each phrase: synthesize it with Piper (a neural TTS with many speakers), start recording the
PC microphone, hold Chomp's virtual talk button over the serial console, play the phrase through
the PC speaker, let go, and read the device log. The recording then gives the latency a person
actually experiences: from the end of their speech to Chomp's voice coming out of the board.

Run with the tools venv (piper-tts, numpy, pyserial) and serial access:
    sg dialout -c ".venv-tools/bin/python -I tools/acoustic_test.py"
    ... tools/acoustic_test.py --speakers 0 100 400 "what is your name" "tell me a joke"

Needs pw-play / pw-record (PipeWire) and a voice from tools/fetch_resources.sh piper.
"""
import argparse
import os
import pathlib
import re
import signal
import subprocess
import tempfile
import time
import wave

import numpy as np
import serial

try:
    from piper_tts import PiperVoice, SynthesisConfig
except ImportError:  # piper-tts < 1.9
    from piper import PiperVoice, SynthesisConfig

ROOT = pathlib.Path(__file__).resolve().parent.parent
DEFAULT_VOICE = ROOT / "resources/piper/en_US-libritts_r-medium.onnx"
DEFAULT_PHRASES = ["hello chomp", "what is your name", "how old are you", "tell me a joke", "who is there",
                   "lettuce who", "are you hungry", "yes", "what is your favorite color", "thank you",
                   "go to sleep", "wake up"]
REC_RATE = 16000
ANSI = re.compile(r"\x1b\[[0-9;]*m")


def synth(voice, text, speaker, path):
    cfg = SynthesisConfig(speaker_id=speaker)
    audio, rate = [], voice.config.sample_rate
    for chunk in voice.synthesize(text, syn_config=cfg):
        audio.append(chunk.audio_int16_array)
        rate = chunk.sample_rate
    pcm = np.concatenate(audio)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(pcm.tobytes())
    return len(pcm) / rate


def envelope_db(path, hop=0.01):
    with wave.open(str(path)) as w:
        x = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16).astype(np.float32)
        rate = w.getframerate()
    n = int(rate * hop)
    frames = x[: len(x) // n * n].reshape(-1, n)
    return 20 * np.log10(np.sqrt((frames ** 2).mean(axis=1)) / 32768 + 1e-9), hop


def segments(db, thresh, min_len=5, max_gap=25):
    """[start, end) frame runs above thresh, merging gaps shorter than max_gap frames."""
    on = db > thresh
    runs, i = [], 0
    while i < len(on):
        if on[i]:
            j = i
            while j < len(on) and on[j]:
                j += 1
            if runs and i - runs[-1][1] <= max_gap:
                runs[-1][1] = j
            else:
                runs.append([i, j])
            i = j
        else:
            i += 1
    return [r for r in runs if r[1] - r[0] >= min_len]


def read_log(ser, seconds, until=None):
    lines, end = [], time.time() + seconds
    buf = b""
    while time.time() < end:
        buf += ser.read(ser.in_waiting or 1)
        while b"\n" in buf:
            line, buf = buf.split(b"\n", 1)
            text = ANSI.sub("", line.decode(errors="replace")).strip()
            lines.append((time.time(), text))
            if until and until(text):
                end = min(end, time.time() + 0.5)
    return lines


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("phrases", nargs="*", default=DEFAULT_PHRASES)
    ap.add_argument("--port", default="/dev/ttyACM0")
    ap.add_argument("--voice", default=str(DEFAULT_VOICE))
    ap.add_argument("--speakers", type=int, nargs="+", default=[0])
    ap.add_argument("--volume", type=float, default=1.0, help="pw-play volume")
    ap.add_argument("--hold-tail", type=float, default=0.35, help="s to keep holding after playback ends")
    ap.add_argument("--keep", help="directory to keep the recordings in")
    args = ap.parse_args()

    voice = PiperVoice.load(args.voice)
    tmp = pathlib.Path(args.keep or tempfile.mkdtemp(prefix="chomp-acoustic-"))
    tmp.mkdir(parents=True, exist_ok=True)
    ser = serial.Serial()
    ser.port, ser.baudrate, ser.timeout = args.port, 115200, 0.05
    ser.dtr = ser.rts = False          # don't reset the board (opening the port may still do it)
    ser.open()
    read_log(ser, 6.0, until=lambda t: "up and running" in t)   # boot, if it restarted
    read_log(ser, 2.5)                 # his first line
    ser.write(b"release\n")

    rows = []
    for speaker in args.speakers:
        for k, text in enumerate(args.phrases):
            say = tmp / f"say_{speaker}_{k}.wav"
            rec = tmp / f"rec_{speaker}_{k}.wav"
            dur = synth(voice, text, speaker, say)
            recp = subprocess.Popen(["pw-record", "--rate", str(REC_RATE), "--channels", "1", "--format", "s16", str(rec)],
                                    stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            time.sleep(0.6)                                   # recorder warm-up + room noise floor
            ser.write(b"press\n")
            time.sleep(0.3)
            subprocess.run(["pw-play", "--volume", str(args.volume), str(say)], check=False)
            time.sleep(args.hold_tail)
            ser.write(b"release\n")
            log = read_log(ser, 9.0, until=lambda t: "-> \"" in t and "dialog" in t)
            # let Chomp finish speaking: wait for the last "say" line's audio length
            spoken_ms = sum(int(m.group(1)) for _, t in log for m in [re.search(r"(?:tts|audio): say .*: (\d+) ms audio", t)] if m)
            log += read_log(ser, spoken_ms / 1000 + 1.2)
            recp.send_signal(signal.SIGINT)
            recp.wait(timeout=5)

            text_log = "\n".join(t for _, t in log)
            get = lambda pat, d=None: (lambda m: m.group(1) if m else d)(re.search(pat, text_log))
            heard = get(r'voice:\s+#0 "([^"]*)"', "")
            row = {
                "speaker": speaker, "phrase": text, "heard": heard or "(nothing)",
                "ok": heard == text.upper(),
                "peak_dbfs": float(get(r"peak (-?[\d.]+) dBFS", "nan")),
                "decide_ms": int(get(r"release->decision (\d+) ms", "-1")),
                "first_audio_ms": int(get(r"release -> first audio queued (\d+) ms", "-1")),
                "reply": get(r'dialog: -> "([^"]*)"', ""),
            }
            # acoustic timing from the PC recording: phrase segment, then Chomp's reply segment
            db, hop = envelope_db(rec)
            floor = np.percentile(db[: int(0.5 / hop)], 50) if len(db) > 60 else -70
            segs = segments(db, floor + 15)
            row["noise_floor_db"] = round(float(floor), 1)
            if len(segs) >= 2:
                said_end, reply_start = segs[0][1], segs[1][0]
                row["speech_end_to_reply_ms"] = int((reply_start - said_end) * hop * 1000)
                row["reply_level_db"] = round(float(db[segs[1][0]:segs[1][1]].mean() - floor), 1)
            else:
                row["speech_end_to_reply_ms"] = -1
                row["reply_level_db"] = None
            rows.append(row)
            print(f"[spk {speaker:3d}] {text!r:32} heard {row['heard']!r:30} {'OK ' if row['ok'] else 'MISS'} "
                  f"mic peak {row['peak_dbfs']:6.1f} dBFS | release->decision {row['decide_ms']:4d} ms, "
                  f"->first audio {row['first_audio_ms']:4d} ms | speech end -> Chomp's voice "
                  f"{row['speech_end_to_reply_ms']:5d} ms (reply {row['reply_level_db']} dB over room) | {row['reply']!r}",
                  flush=True)
            time.sleep(0.5)

    ok = sum(r["ok"] for r in rows)
    lat = [r["speech_end_to_reply_ms"] for r in rows if r["speech_end_to_reply_ms"] > 0]
    dec = [r["decide_ms"] for r in rows if r["decide_ms"] >= 0]
    print(f"\n{ok}/{len(rows)} recognized exactly"
          + (f" | release->decision median {int(np.median(dec))} ms" if dec else "")
          + (f" | speech end -> reply median {int(np.median(lat))} ms (min {min(lat)}, max {max(lat)})" if lat else ""))
    print(f"recordings: {tmp}")
    ser.close()


if __name__ == "__main__":
    main()
