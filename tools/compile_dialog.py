#!/usr/bin/env python3
"""Compile Chomp's dialogue script (dialog.chomp) into the packed binary the firmware reads.

  compile_dialog.py <dialog.chomp> <phonemes.tsv> <out.bin> [--update-phonemes]

Runs automatically from the firmware build (standard library only). Phonemes for MultiNet7
come from phonemes.tsv (PHRASE<TAB>phonemes). When you add new phrases, refresh the cache once
with the tools venv, which has g2p_en:

  .venv-tools/bin/python -I tools/compile_dialog.py games/virtual-pet/chomp/main/dialog.chomp \
      games/virtual-pet/chomp/main/phonemes.tsv /tmp/dialog.bin --update-phonemes

Binary layout (little-endian; the C mirror is games/virtual-pet/chomp/main/dialog_bin.h):
  header   64 B   magic "CHDL", version, counts, voice, offsets, CRC32 of everything after it
  intents  6 B    name, first_phrase, n_phrases
  phrases  6 B    text, phonemes, intent
  states   10 B   name, first_rule, n_rules, wildcard_rule, fallback_rule
  rules    10 B   intent, first_opt, n_opts, expr, action, pad, next
  opts     6 B    text, expr, action, next
  strings         NUL-terminated, deduplicated; every "text/name" above is a u16 offset into here
0xFFFF means "none"/"default" for indices, 0xFF means "inherit" for option expr/action.
"""
import re
import struct
import sys
import zlib

MAGIC, VERSION, HDR_SIZE = b"CHDL", 1, 64
NONE16, INHERIT8 = 0xFFFF, 0xFF
EXPRS = ["neutral", "happy", "sad", "scared", "sleepy", "love"]
ACTIONS = ["none", "volume_up", "volume_down", "brighter", "dimmer", "sleep", "wake", "point", "reset_score"]
MAX_PHRASES = 200

# ARPAbet (with stress) -> MultiNet7 phoneme letters. From espressif/esp-sr tool/multinet_g2p.py.
ARPA = {
    "AE1": "a", "N": "N", " ": " ", "OW1": "b", "V": "V", "AH0": "c", "L": "L", "F": "F", "EY1": "d",
    "S": "S", "B": "B", "R": "R", "AO1": "e", "D": "D", "AH1": "c", "EH1": "f", "OW0": "b", "IH0": "g",
    "G": "G", "HH": "h", "K": "K", "IH1": "g", "W": "W", "AY1": "i", "T": "T", "M": "M", "Z": "Z",
    "DH": "j", "ER0": "k", "P": "P", "NG": "l", "IY1": "m", "AA1": "n", "Y": "Y", "UW1": "o", "IY0": "m",
    "EH2": "f", "CH": "p", "AE0": "a", "JH": "q", "ZH": "r", "AA2": "n", "SH": "s", "AW1": "t", "OY1": "u",
    "AW2": "t", "IH2": "g", "AE2": "a", "EY2": "d", "ER1": "k", "TH": "v", "UH1": "w", "UW2": "o",
    "OW2": "b", "AY2": "i", "UW0": "o", "AH2": "c", "EH0": "f", "AW0": "t", "AO2": "e", "AO0": "e",
    "UH0": "w", "UH2": "w", "AA0": "n", "AY0": "i", "IY2": "m", "EY0": "d", "ER2": "k", "OY2": "u",
    "OY0": "u",
}


class ScriptError(Exception):
    pass


def parse_mods(text, where):
    """'[happy] -> quiz1 !point' -> (expr, next, action); missing ones are None."""
    expr = nxt = act = None
    rest = text
    for m in re.finditer(r"\[(\w+)\]|->\s*(\w+)|!(\w+)", text):
        if m.group(1):
            if m.group(1) not in EXPRS:
                raise ScriptError(f"{where}: unknown expression [{m.group(1)}] (use {', '.join(EXPRS)})")
            expr = m.group(1)
        elif m.group(2):
            nxt = m.group(2)
        else:
            if m.group(3) not in ACTIONS[1:]:
                raise ScriptError(f"{where}: unknown action !{m.group(3)} (use {', '.join(ACTIONS[1:])})")
            act = m.group(3)
        rest = rest.replace(m.group(0), "", 1)
    if rest.strip():
        raise ScriptError(f"{where}: don't understand '{rest.strip()}'")
    return expr, nxt, act


def parse_options(text, where):
    opts = []
    for raw in text.split("|"):
        raw = raw.strip()
        if not raw:
            continue
        mods = (None, None, None)
        m = re.match(r"\{([^}]*)\}\s*(.*)$", raw)
        if m:
            mods = parse_mods(m.group(1), where)
            raw = m.group(2)
        if len(raw) > 250:
            raise ScriptError(f"{where}: reply longer than 250 characters")
        opts.append({"text": raw, "expr": mods[0], "next": mods[1], "do": mods[2]})
    if not opts:
        raise ScriptError(f"{where}: no replies")
    return opts


def parse(path):
    lines = []
    for n, raw in enumerate(open(path, encoding="utf-8"), 1):
        s = raw.strip()
        if not s or s.startswith("#"):
            continue
        if s.startswith("|"):
            if not lines:
                raise ScriptError(f"line {n}: continuation with nothing to continue")
            lines[-1] = (lines[-1][0], lines[-1][1] + " " + s)
        else:
            lines.append((n, s))

    d = {"voice": [72, 64, 128, 128], "min_prob": 0.12, "intents": {}, "states": {"global": {}, "idle": {}},
         "greeting": None, "fallback": None}
    state = None
    for n, s in lines:
        where = f"line {n}"
        word = s.split()[0]
        if word == "voice":
            kv = dict(re.findall(r"(\w+)=(\d+)", s))
            d["voice"] = [int(kv.get(k, dv)) for k, dv in zip(("speed", "pitch", "throat", "mouth"), d["voice"])]
        elif word == "min_prob":
            d["min_prob"] = float(s.split()[1])
        elif word == "intent":
            m = re.match(r"intent\s+(\w+)\s*=\s*(.+)$", s)
            if not m:
                raise ScriptError(f"{where}: expected 'intent NAME = PHRASE | PHRASE'")
            phrases = [p.strip() for p in m.group(2).split("|") if p.strip()]
            for p in phrases:
                if not re.fullmatch(r"[A-Z]+( [A-Z]+)*", p) or len(p) > 63:
                    raise ScriptError(f"{where}: phrase '{p}' must be A-Z words separated by single spaces, <= 63 chars")
            d["intents"][m.group(1)] = phrases
        elif word == "state":
            state = s.split()[1]
            d["states"].setdefault(state, {})
        elif word in ("greeting", "fallback") and state is None:
            mods, _, text = s[len(word):].partition(":")
            e, nx, a = parse_mods(mods, where)
            d[word] = {"expr": e, "next": nx, "do": a, "opts": parse_options(text, where), "line": n}
        else:
            if state is None:
                raise ScriptError(f"{where}: reply outside a state block")
            head, sep, text = s.partition(":")
            if not sep:
                raise ScriptError(f"{where}: expected 'INTENT <mods> : reply | reply'")
            key, _, mods = head.strip().partition(" ")
            e, nx, a = parse_mods(mods, where)
            d["states"][state][key] = {"expr": e, "next": nx, "do": a, "opts": parse_options(text, where), "line": n}
    if not d["greeting"] or not d["fallback"]:
        raise ScriptError("script needs a top-level 'greeting' and 'fallback'")
    return d


def g2p_phrases(phrases):
    import nltk
    for pkg in ("averaged_perceptron_tagger", "averaged_perceptron_tagger_eng", "cmudict"):
        nltk.download(pkg, quiet=True)
    from g2p_en import G2p
    g2p = G2p()
    out = {}
    for p in phrases:
        labels = g2p(p)
        bad = [x for x in labels if x not in ARPA]
        if bad:
            raise ScriptError(f"phrase '{p}': phonemes {bad} have no MultiNet equivalent")
        out[p] = "".join(ARPA[x] for x in labels).strip()
        print(f"  g2p {p:<28} {out[p]}")
    return out


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    update = "--update-phonemes" in sys.argv
    src, ph_path, out_path = args
    d = parse(src)

    cache = {}
    try:
        for row in open(ph_path, encoding="utf-8"):
            if "\t" in row:
                k, v = row.rstrip("\n").split("\t", 1)
                cache[k] = v
    except FileNotFoundError:
        pass
    all_phrases = [p for ps in d["intents"].values() for p in ps]
    missing = [p for p in all_phrases if p not in cache]
    if missing:
        if not update:
            raise ScriptError(f"{len(missing)} phrase(s) have no phonemes yet (e.g. '{missing[0]}'). Run:\n"
                              f"  .venv-tools/bin/python -I tools/compile_dialog.py {src} {ph_path} /tmp/dialog.bin --update-phonemes")
        cache.update(g2p_phrases(missing))
    if update:
        with open(ph_path, "w", encoding="utf-8") as f:
            f.write("".join(f"{k}\t{cache[k]}\n" for k in sorted(set(all_phrases))))
    if len(all_phrases) > MAX_PHRASES:
        raise ScriptError(f"{len(all_phrases)} phrases; MultiNet7 handles about {MAX_PHRASES}")

    # ---- string table (deduplicated) ----
    strings, str_off = bytearray(), {}

    def s(text):
        if text not in str_off:
            str_off[text] = len(strings)
            strings.extend(text.encode("utf-8") + b"\0")
            if len(strings) > 0xFFFF:
                raise ScriptError("string table over 64 KB")
        return str_off[text]

    intent_ids = {name: i for i, name in enumerate(d["intents"])}
    state_names = ["global", "idle"] + [k for k in d["states"] if k not in ("global", "idle")]
    state_ids = {name: i for i, name in enumerate(state_names)}

    intents, phrases = bytearray(), bytearray()
    for name, ps in d["intents"].items():
        intents += struct.pack("<HHH", s(name), len(phrases) // 6, len(ps))
        for p in ps:
            phrases += struct.pack("<HHH", s(p), s(cache[p]), intent_ids[name])

    rules, opts = bytearray(), bytearray()

    def state_ref(name, where):
        if name is None:
            return NONE16
        if name not in state_ids or name == "global":
            raise ScriptError(f"{where}: '-> {name}' is not a state")
        return state_ids[name]

    def emit_rule(intent_idx, r):
        where = f"line {r['line']}"
        first = len(opts) // 6
        for o in r["opts"]:
            opts.extend(struct.pack("<HBBH", s(o["text"]),
                                    INHERIT8 if o["expr"] is None else EXPRS.index(o["expr"]),
                                    INHERIT8 if o["do"] is None else ACTIONS.index(o["do"]),
                                    state_ref(o["next"], where)))
        idx = len(rules) // 10
        rules.extend(struct.pack("<HHBBBBH", intent_idx, first, len(r["opts"]),
                                 EXPRS.index(r["expr"] or "neutral"), ACTIONS.index(r["do"] or "none"), 0,
                                 state_ref(r["next"], where)))
        return idx

    states = bytearray()
    for name in state_names:
        body = d["states"].get(name, {})
        first = len(rules) // 10
        n = 0
        for key, r in body.items():
            if key in ("*", "fallback"):
                continue
            if key not in intent_ids:
                raise ScriptError(f"line {r['line']}: unknown intent '{key}'")
            emit_rule(intent_ids[key], r)
            n += 1
        wild = emit_rule(NONE16, body["*"]) if "*" in body else NONE16
        fb = emit_rule(NONE16, body["fallback"]) if "fallback" in body else NONE16
        if name == "global" and (wild != NONE16 or fb != NONE16):
            raise ScriptError("state global cannot have '*' or 'fallback' (use the top-level fallback)")
        states += struct.pack("<HHHHH", s(name), first, n, wild, fb)
    greeting = emit_rule(NONE16, d["greeting"])
    fallback = emit_rule(NONE16, d["fallback"])

    # ---- assemble ----
    body = bytearray()
    offs = []
    for part in (intents, phrases, states, rules, opts, strings):
        while (HDR_SIZE + len(body)) % 4:
            body.append(0)
        offs.append(HDR_SIZE + len(body))
        body += part
    min_prob = max(0, min(100, round(d["min_prob"] * 100)))
    hdr = struct.pack("<4sHH7H4BBB8I", MAGIC, VERSION, HDR_SIZE,
                      len(intents) // 6, len(phrases) // 6, len(states) // 10, len(rules) // 10, len(opts) // 6,
                      greeting, fallback, *d["voice"], min_prob, 0, *offs, len(strings), zlib.crc32(bytes(body)))
    hdr += b"\0" * (HDR_SIZE - len(hdr))
    with open(out_path, "wb") as f:
        f.write(hdr + body)
    print(f"dialog.bin: {len(hdr) + len(body)} bytes  ({len(intents)//6} intents, {len(phrases)//6} phrases, "
          f"{len(states)//10} states, {len(rules)//10} rules, {len(opts)//6} replies, {len(strings)} B strings)")


if __name__ == "__main__":
    try:
        main()
    except ScriptError as e:
        sys.exit(f"dialog.chomp error: {e}")
