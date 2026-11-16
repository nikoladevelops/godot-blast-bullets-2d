"""Music loops (shared/sound/music/<name>.ogg), stereo, seamless: every note is
placed modulo the loop length, so tails wrap into the start. SoundCraft masters
two passes of the loop (compressor, plate reverb, limiter); the second pass is
kept, so the processing is seamless too. ffmpeg encodes Ogg Vorbis.

  menu      96 bpm, A minor: pad, slow arpeggio, soft pulse
  bastion  112 bpm, D minor: the tower defense: steady groove, plucked ostinato
  starfall 150 bpm, E minor: the bullet hell: driving bass, fast arps, a lead
  runner   132 bpm, C minor: the shmup: synthwave bass octaves, gated pad, lead

    python3 test_project/shared/art_src/make_music.py [names]
"""
import os
import shutil
import sys
import tempfile

import numpy as np

import synth as S
from synth import RATE, ins

OUT = os.path.join(S.OUT, "music")
MINOR, MAJOR = (0, 3, 7), (0, 4, 7)


class Loop:
    def __init__(self, bpm, bars):
        self.step = 60.0 / bpm / 4.0  # a sixteenth
        self.bars = bars
        self.n = int(round(bars * 16 * self.step * RATE))
        self.buf = np.zeros((self.n, 2))

    def put(self, x, step, gain=1.0, pan=0.0):
        """Mix a mono sound at a sixteenth-step position (wraps past the end)."""
        at = int(round(step * self.step * RATE)) % self.n
        l, r = gain * np.cos((pan + 1) * np.pi / 4), gain * np.sin((pan + 1) * np.pi / 4)
        while len(x):
            k = min(len(x), self.n - at)
            self.buf[at:at + k, 0] += x[:k] * l
            self.buf[at:at + k, 1] += x[:k] * r
            x, at = x[k:], 0

    def dur(self, steps):
        return steps * self.step


def bass(m, seconds, bright=900.0):
    n = int(seconds * RATE)
    f = S.note(m)
    y = S.saw(f, n) * 0.7 + S.square(f * 0.5, n) * 0.5
    return 0.55 * S.sweep_lowpass(y, bright * 2.2, bright * 0.45, 10) * S.env(n, 0.004, seconds * 0.6, 0.35, min(0.04, seconds * 0.3))


def pluck(m, seconds, bright=3200.0):
    n = int(seconds * RATE)
    f = S.note(m)
    y = S.square(f, n, 0.35) * 0.6 + S.saw(f * 1.005, n) * 0.4
    return 1.7 * S.band(y, 120, bright) * S.env(n, 0.002, seconds * 0.35, 0.0, 0.02)


def pad(notes, seconds, detune, bright=1700.0):
    n = int(seconds * RATE)
    y = np.zeros(n)
    for m in notes:
        f = S.note(m)
        y += S.saw(f * (1 + detune), n, 24) + S.saw(f * (1 - detune * 0.7), n, 24)
    return 1.5 * S.band(y, 150, bright) * S.env(n, seconds * 0.25, seconds, 0.85, seconds * 0.3) / len(notes)


def lead(m, seconds, vibrato=5.5):
    n = int(seconds * RATE)
    t = np.arange(n) / RATE
    f = S.note(m) * (1 + 0.006 * np.sin(2 * np.pi * vibrato * t) * np.clip(t / 0.15, 0, 1))
    y = S.saw(f, harmonics=30) * 0.6 + S.square(f, width=0.4, harmonics=30) * 0.4
    return 2.0 * S.band(y, 250, 4200) * S.env(n, 0.012, seconds, 0.75, min(0.08, seconds * 0.3))


def drums(loop, kick_steps, snare_steps, hat_steps, kick_gain=0.9, snare_gain=0.5, hat_gain=0.16):
    k, s, h, o = S.kick(), S.snare(), S.hat(), S.hat(0.14, 5, 6000.0)
    for bar in range(loop.bars):
        for st in kick_steps:
            loop.put(k, bar * 16 + st, kick_gain * 0.6)
        for st in snare_steps:
            loop.put(s, bar * 16 + st, snare_gain)
        for st in hat_steps:
            open_hat = st % 4 == 2 and (bar % 2 == 1)
            loop.put(o if open_hat else h, bar * 16 + st, hat_gain * 0.75 * (1.0 if st % 4 == 0 else 0.7), 0.25 if st % 2 else -0.25)


def chords_of(prog, bars):
    """One (root, quality) per bar, the progression repeating."""
    return [prog[b % len(prog)] for b in range(bars)]


def menu():
    L = Loop(96, 8)
    prog = [(57, MINOR), (53, MAJOR), (48, MAJOR), (55, MAJOR)]  # Am F C G
    for bar, (root, q) in enumerate(chords_of(prog, L.bars)):
        notes = [root + i for i in q] + [root + 12]
        L.put(pad(notes, L.dur(18), 0.004), bar * 16, 0.30, -0.45)
        L.put(pad([m + 12 for m in notes[:3]], L.dur(18), 0.006, 2400), bar * 16, 0.16, 0.45)
        L.put(bass(root - 24, L.dur(14), 500), bar * 16, 0.42)
        arp = [root + 12 + q[0], root + 12 + q[1], root + 12 + q[2], root + 24, root + 12 + q[2], root + 12 + q[1]]
        for i in range(8):
            L.put(S.delay(pluck(arp[i % len(arp)] + 12, L.dur(3), 2600), L.dur(3), 0.4, 0.35), bar * 16 + i * 2, 0.20, 0.6 if i % 2 else -0.6)
    drums(L, (0, 10), (), (4, 12), kick_gain=0.5, hat_gain=0.10)
    return L


def bastion():
    L = Loop(112, 16)
    prog = [(50, MINOR), (50, MINOR), (46, MAJOR), (48, MAJOR), (50, MINOR), (53, MAJOR), (48, MAJOR), (45, MAJOR)]  # Dm Dm Bb C | Dm F C A
    ost = [0, 12, 7, 12, 0, 12, 3, 12, 0, 12, 7, 12, 10, 12, 7, 3]
    for bar, (root, q) in enumerate(chords_of(prog, L.bars)):
        third = q[1]
        for i in (0, 3, 6, 8, 11, 14):
            L.put(bass(root - 24 + (12 if i in (6, 14) else 0), L.dur(2.2), 700), bar * 16 + i, 0.50)
        for i, off in enumerate(ost):
            off = third if off == 3 else off
            L.put(pluck(root + 12 + off, L.dur(1.6), 3000), bar * 16 + i, 0.17 if i % 4 else 0.24, 0.5 if i % 2 else -0.5)
        L.put(pad([root + 12, root + 12 + third, root + 19], L.dur(17), 0.005), bar * 16, 0.20, 0.0)
    mel = [(0, 74, 6), (6, 77, 2), (8, 76, 4), (12, 74, 4), (16, 72, 6), (22, 74, 2), (24, 69, 8),
           (32, 70, 6), (38, 74, 2), (40, 72, 4), (44, 70, 4), (48, 72, 8), (56, 76, 8),
           (64, 77, 6), (70, 81, 2), (72, 79, 4), (76, 77, 4), (80, 81, 6), (86, 77, 2), (88, 76, 8),
           (96, 79, 6), (102, 76, 2), (104, 72, 4), (108, 76, 4), (112, 73, 8), (120, 76, 4), (124, 73, 4)]
    for st, m, ln in mel:  # the lead enters for the second half
        L.put(S.delay(lead(m, L.dur(ln) * 0.95), L.dur(3), 0.35, 0.25), 128 + st, 0.15, 0.1)
    drums(L, (0, 8), (4, 12), (2, 6, 10, 14))
    return L


def starfall():
    L = Loop(150, 16)
    prog = [(52, MINOR), (48, MAJOR), (55, MAJOR), (50, MAJOR)]  # Em C G D, two bars each
    for bar in range(L.bars):
        root, q = prog[(bar // 2) % len(prog)]
        for i in range(16):
            L.put(bass(root - 24 + (12 if i % 4 == 2 else 0), L.dur(0.9), 950), bar * 16 + i, 0.40 if i % 4 else 0.52)
        tones = [root + 12 + q[0], root + 12 + q[1], root + 12 + q[2], root + 24]
        order = (0, 1, 2, 3, 2, 1, 2, 3) if bar % 2 == 0 else (3, 2, 1, 0, 1, 2, 3, 2)
        for i in range(16):
            L.put(pluck(tones[order[i % 8]] + 12, L.dur(1.2), 4200), bar * 16 + i, 0.14, 0.65 if i % 2 else -0.65)
        if bar % 2 == 0:
            L.put(pad([root + 12, root + 12 + q[1], root + 19, root + 24], L.dur(33), 0.006, 2200), bar * 16, 0.20, 0.0)
    mel = [(0, 76, 6), (6, 79, 2), (8, 83, 8), (16, 81, 4), (20, 79, 4), (24, 76, 8),
           (32, 79, 6), (38, 76, 2), (40, 72, 8), (48, 76, 4), (52, 79, 4), (56, 84, 8),
           (64, 83, 6), (70, 79, 2), (72, 74, 8), (80, 79, 4), (84, 83, 4), (88, 86, 8),
           (96, 81, 6), (102, 78, 2), (104, 74, 8), (112, 78, 4), (116, 81, 4), (120, 83, 4), (124, 78, 4)]
    for rep in (0, 128):
        for st, m, ln in mel:
            mm = m if rep == 0 else (m + 12 if st % 32 >= 16 else m)  # the second pass climbs an octave in its answers
            L.put(S.delay(lead(mm, L.dur(ln) * 0.92), L.dur(3), 0.4, 0.28), rep + st, 0.15, -0.1)
    drums(L, (0, 4, 8, 12), (4, 12), tuple(range(0, 16, 2)), kick_gain=0.95, snare_gain=0.5, hat_gain=0.15)
    c = S.clap()
    for bar in range(3, L.bars, 4):  # a fill before every fourth bar ends
        for st in (10, 13, 14, 15):
            L.put(c, bar * 16 + st, 0.35)
    return L


def runner():
    L = Loop(132, 16)
    prog = [(48, MINOR), (44, MAJOR), (51, MAJOR), (46, MAJOR)]  # Cm Ab Eb Bb, two bars each
    for bar in range(L.bars):
        root, q = prog[(bar // 2) % len(prog)]
        for i in range(16):  # octave-bouncing eighths
            if i % 2 == 0:
                L.put(bass(root - 24 + (12 if (i // 2) % 2 else 0), L.dur(1.7), 800), bar * 16 + i, 0.52)
        chord = [root + 12, root + 12 + q[1], root + 19]
        for i in (0, 3, 6, 10, 12):  # a gated pad: stabs on a syncopated rhythm
            L.put(pad(chord, L.dur(2.4), 0.006, 2600), bar * 16 + i, 0.30, 0.3 if i % 2 else -0.3)
        tones = [root + 24, root + 24 + q[1], root + 31, root + 36]
        for i in range(0, 16, 2):
            L.put(S.delay(pluck(tones[(i // 2 + bar) % 4], L.dur(1.5), 3600), L.dur(3), 0.4, 0.3), bar * 16 + i + 1, 0.11, 0.7 if (i // 2) % 2 else -0.7)
    mel = [(0, 75, 8), (8, 79, 4), (12, 77, 4), (16, 75, 12), (28, 72, 4),
           (32, 72, 8), (40, 75, 4), (44, 80, 4), (48, 79, 12), (60, 77, 4),
           (64, 79, 8), (72, 82, 4), (76, 79, 4), (80, 75, 12), (92, 79, 4),
           (96, 77, 8), (104, 74, 4), (108, 77, 4), (112, 82, 8), (120, 80, 4), (124, 77, 4)]
    for rep in (0, 128):
        for st, m, ln in mel:
            if rep == 0 and st >= 64:
                continue  # the lead rests through the second quarter: the groove breathes
            L.put(S.delay(lead(m, L.dur(ln) * 0.95, 5.0), L.dur(3), 0.4, 0.3), rep + st, 0.16, 0.0)
    drums(L, (0, 4, 8, 12), (4, 12), (2, 6, 10, 14), kick_gain=0.95, snare_gain=0.55, hat_gain=0.17)
    return L


TRACKS = {"menu": menu, "bastion": bastion, "starfall": starfall, "runner": runner}
MASTER = [ins("eq_7band", hpf_on=1, hpf_freq=35, high_shelf_freq=9000, high_shelf_gain=1.5, output_gain=0),
          ins("compressor", threshold=-16, ratio=2.5, attack=15, release=160, makeup=2),
          ins("plate_reverb", mix=10, decay=1.1, size=45, damping=9000, low_cut=300),
          ins("maximizer", threshold=-4, ceiling=-1.0, release=120)]


def main(only=()):
    os.makedirs(OUT, exist_ok=True)
    work = tempfile.mkdtemp(prefix="music_")
    try:
        for name, make in TRACKS.items():
            if only and name not in only:
                continue
            loop = make()
            twice = np.concatenate([loop.buf, loop.buf])
            x = S.master(name, S.norm(twice), MASTER, work, stereo=True)[loop.n:]
            x = S.norm(x, 10 ** (-1.5 / 20.0))
            wav = os.path.join(work, name + ".wav")
            S.write_wav(wav, x)
            S.to_ogg(wav, os.path.join(OUT, name + ".ogg"))
            print(f"{name}.ogg  {loop.n / RATE:.2f} s  jump at the loop point {np.abs(x[0] - x[-1]).max():.4f}")
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main(sys.argv[1:])
