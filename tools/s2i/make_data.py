#!/usr/bin/env python3
"""Synthesize the s2i training set with Piper (en_US-libritts_r-medium, 904 speakers).

Every phrase in dialog.chomp is spoken by many speakers with varied speed and prosody, plus
'unknown' speech (other sentences, including near-misses built from the same words). Speakers
are split so validation and test voices are never heard in training; the lessac voice is an
extra unseen test voice.

    .venv-tools/bin/python -I tools/s2i/make_data.py            # -> resources/s2i/{train,val,test}.npz
"""
import math
import multiprocessing as mp
import os
import random
import sys
import time

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import common  # noqa: E402

LIBRITTS = common.ROOT / "resources/piper/en_US-libritts_r-medium.onnx"
LESSAC = common.ROOT / "resources/piper/en_US-lessac-medium.onnx"
N_SPEAKERS = 904
PER_INTENT_TRAIN = 600

NEGATIVE = """
turn on the lights | turn off the light | play some music | open the door | close the window
what is the weather | is it going to rain | set a timer | call my mom | where are my keys | I need a coffee
the cat is sleeping | my dog likes to run | let us go outside | I am going home | see you tomorrow morning
can you hear me | is anybody there | testing testing | one two three four | the quick brown fox
I like pizza | do you like cheese | the sky is grey today | it is very cold | it is too hot in here
what is this | who is that | where is the bathroom | how much is it | what are you doing
I do not know | maybe later | let me think | hold on a second | just a minute | never mind
tell me a story | tell me about dogs | dance for me | jump up and down
what is your phone number | what is your address | how tall are you | how heavy are you | how far is it
what is my name | who am I | where do I live | what did I eat | do you remember me
are you a robot | are you alive | are you a computer | can you fly | can you swim | do you sleep
eat your vegetables | have some water | drink some milk | here is a sandwich | have an apple
what is the color of grass | is the sky green | how many cats | how many wheels does a car have
seven | nine | ten | twelve | red | yellow | purple | orange | apple | banana | grape | lemon
good afternoon | good day | howdy | greetings | farewell | cheerio | thanks a lot buddy
louder please | make it bright | turn it down | volume | screen | light | dark | quiet
wake | sleep | night | morning | game | play | quiz | question | answer | joke | funny
I am happy | I am tired | I am hungry too | I feel great | I had a good day | I am bored
the meeting starts at noon | please send the report | we are out of milk | the train is late
open the garage | start the car | lock the front door | feed the fish | water the plants
what is two plus two | spell your name | count to ten | say the alphabet | read me a book
hello world | hello mister | hey there buddy | hi everyone | yo | sup | ahoy | knock knock
excuse me | pardon | bless you | cheers | oops | uh oh | hmm | um | uh
""".replace("\n", " ").split("|")

VOCAB = """what is your name how are you old who made eat favorite food color tell me a joke play game
yes no thank you go to sleep wake up hello hi hey chomp bye good see later the of and it do want have
snack cherry melon blue green six eight legs boo watch out look ghost love cute friend sad bad day help
can I say louder quieter brighter dimmer screen light take nap rise shine time repeat that again lettuce
olive there spin around roll over bow sing song silly face sorry apologize well done job nice""".split()


def neg_texts(rng, phrases, n, pool):
    out = list(pool)
    banned = {p.lower() for p in phrases}
    while len(out) < n:
        k = rng.randint(1, 5)
        s = " ".join(rng.choice(VOCAB) for _ in range(k))
        if s not in banned and not any(s in b or b in s for b in banned if len(s) > 3):
            out.append(s)
    rng.shuffle(out)
    return out


def jobs_for(rng, intents, speakers, per_phrase, neg_n, neg_per_text, voice, neg_pool):
    """(voice, text, label, speaker, length_scale, noise_scale, noise_w) tuples."""
    names = list(intents)
    jobs = []
    for label, name in enumerate(names):
        for p in intents[name]:
            count = per_phrase(len(intents[name]))
            for _ in range(count):
                txt = p.lower() + rng.choice(["", ".", "?", "!", ""])
                jobs.append((voice, txt, label, rng.choice(speakers) if voice == "libritts" else -1, rng.uniform(0.8, 1.35),
                             rng.uniform(0.4, 0.9), rng.uniform(0.5, 1.0)))
    phrases = [p for v in intents.values() for p in v]
    for txt in neg_texts(rng, phrases, neg_n, neg_pool):
        for _ in range(neg_per_text):
            jobs.append((voice, txt, len(names), rng.choice(speakers) if voice == "libritts" else -1, rng.uniform(0.8, 1.35),
                         rng.uniform(0.4, 0.9), rng.uniform(0.5, 1.0)))
    return jobs


_voices = {}


def _init():
    import onnxruntime as ort
    orig = ort.SessionOptions

    def few_threads():
        o = orig()
        o.intra_op_num_threads = 2
        o.inter_op_num_threads = 1
        return o
    ort.SessionOptions = few_threads


def _synth(job):
    from piper_tts import PiperVoice, SynthesisConfig
    from scipy.signal import resample_poly
    voice, text, label, spk, ls, ns, nw = job
    if voice not in _voices:
        _voices[voice] = PiperVoice.load(str(LIBRITTS if voice == "libritts" else LESSAC))
    v = _voices[voice]
    cfg = SynthesisConfig(speaker_id=spk if spk >= 0 else None, length_scale=ls, noise_scale=ns, noise_w_scale=nw)
    pcm = np.concatenate([c.audio_int16_array for c in v.synthesize(text, syn_config=cfg)]).astype(np.float32)
    pcm = resample_poly(pcm, 320, 441).astype(np.float32)                 # 22050 -> 16000 Hz
    a = np.abs(pcm)
    on = np.where(a > 0.02 * a.max())[0]
    if len(on):                                                            # trim to the speech +- 30 ms
        pcm = pcm[max(0, on[0] - 480): on[-1] + 480]
    pcm = pcm / (np.abs(pcm).max() + 1e-6) * 0.5 * 32767                    # peak -6 dBFS; gain is augmented later
    return pcm.astype(np.int16), label, spk


def run(jobs, path, pool):
    t = time.time()
    res = pool.map(_synth, jobs, chunksize=8)
    audio = [r[0] for r in res]
    off = np.cumsum([0] + [len(a) for a in audio])
    np.savez(path, audio=np.concatenate(audio), offsets=off, labels=np.array([r[1] for r in res], np.int16),
             speakers=np.array([r[2] for r in res], np.int16), texts=np.array([j[1] for j in jobs]))
    print(f"{path.name}: {len(jobs)} clips, {off[-1] / common.SR / 3600:.2f} h audio, {time.time() - t:.0f} s", flush=True)


def main():
    rng = random.Random(1234)
    intents = common.intents()
    spk = list(range(N_SPEAKERS))
    test_spk = [s for s in spk if s % 8 == 0]
    val_spk = [s for s in spk if s % 8 == 4]
    train_spk = [s for s in spk if s % 8 not in (0, 4)]
    common.DATA.mkdir(parents=True, exist_ok=True)

    # hand-written non-phrases: 70% for training, the rest only ever heard in val/test
    pool = [s.strip() for s in NEGATIVE if s.strip()]
    rng.shuffle(pool)
    cut = int(len(pool) * 0.7)
    neg_tr, neg_ev = pool[:cut], pool[cut:]
    per_train = lambda n: max(40, min(400, math.ceil(PER_INTENT_TRAIN / n)))
    train = jobs_for(rng, intents, train_spk, per_train, 700, 8, "libritts", neg_tr)
    val = jobs_for(rng, intents, val_spk, lambda n: max(6, math.ceil(40 / n)), 150, 2, "libritts", neg_ev)
    test = jobs_for(rng, intents, test_spk, lambda n: max(8, math.ceil(60 / n)), 150, 3, "libritts", neg_ev)
    test += jobs_for(rng, intents, [0], lambda n: 3, 80, 1, "lessac", neg_ev)   # unseen voice (speaker id -1)
    print(f"jobs: train {len(train)}, val {len(val)}, test {len(test)}", flush=True)
    with mp.get_context("spawn").Pool(16, initializer=_init) as pool:
        run(val, common.DATA / "val.npz", pool)
        run(test, common.DATA / "test.npz", pool)
        run(train, common.DATA / "train.npz", pool)


if __name__ == "__main__":
    main()
