"""Gameplay and interface sounds (shared/sound/game), mono 44.1 kHz 16-bit WAV.
Each sound is synthesized here (synth.py) and mastered through a SoundCraft
insert chain (saturation, EQ, compression, a touch of reverb, a limiter).
make_sounds.py makes the impact, laser and explosion sets.

  shot_rapid_01-04   the player's light gun: a short bright zap
  shot_spread_01-03  a wider, lower blast
  shot_homing_01-03  a missile leaving: whoosh with a rising tone
  shot_nova_01-02    a ring burst: thump and shimmer
  enemy_shot_01-04   soft, dull pulses (many play at once: kept quiet and short)
  graze_01-04        a tiny glassy tick
  coin_01-03, powerup, bomb, heart
  ui_hover, ui_click, ui_back, ui_error
  build, upgrade, sell
  wave_start, boss_warning, phase_break, victory, defeat
  laser_charge       a 1 s rising whine
  laser_hum          a 2 s seamless loop (a followed beam's hum)

    python3 test_project/shared/art_src/make_game_sounds.py [names]
"""
import os
import shutil
import sys
import tempfile

import numpy as np

import synth as S
from synth import RATE, ins

OUT = os.path.join(S.OUT, "game")

CLEAN = [ins("eq_7band", hpf_on=1, hpf_freq=90, output_gain=0),
         ins("compressor", threshold=-16, ratio=3, attack=3, release=80, makeup=2),
         ins("maximizer", threshold=-3, ceiling=-1.0, release=60)]
ROOMY = CLEAN[:2] + [ins("plate_reverb", mix=12, decay=0.6, size=35, damping=9000, low_cut=250), CLEAN[2]]
GRIT = [ins("saturator", drive=10, bias=4, tone=10000, mix=100, output=-2)] + CLEAN
BIG = [ins("saturator", drive=8, bias=0, tone=9000, mix=100, output=-2), ins("eq_7band", hpf_on=1, hpf_freq=45, output_gain=0),
       ins("compressor", threshold=-18, ratio=4, attack=5, release=140, makeup=3),
       ins("room_reverb", mix=16, decay=1.2, size=55, damping=8000, low_cut=180), ins("maximizer", threshold=-4, ceiling=-1.0, release=90)]


def n_of(seconds):
    return int(seconds * RATE)


def shot_rapid(v):
    n = n_of(0.11)
    f = S.glide(2300 + 180 * v, 520 + 40 * v, n, 0.55)
    y = S.square(f, width=0.3) * 0.6 + S.sine(f * 0.5) * 0.5
    y = y * S.env(n, 0.001, 0.035, 0, 0.02)
    y += S.band(S.noise(n, 10 + v), 3000, 12000) * np.exp(-np.arange(n) / (0.006 * RATE)) * 0.35
    return y, GRIT


def shot_spread(v):
    n = n_of(0.20)
    f = S.glide(900 + 90 * v, 140, n, 0.5)
    y = S.saw(f) * S.env(n, 0.001, 0.06, 0, 0.04)
    y += S.band(S.noise(n, 20 + v), 500, 6000) * np.exp(-np.arange(n) / (0.03 * RATE)) * 0.7
    y += S.sine(S.glide(160, 60, n)) * np.exp(-np.arange(n) / (0.05 * RATE)) * 0.8
    return y, GRIT


def shot_homing(v):
    n = n_of(0.36)
    t = np.arange(n) / RATE
    whoosh = S.sweep_lowpass(S.noise(n, 30 + v), 600, 5200 + 400 * v) * S.env(n, 0.03, 0.2, 0.2, 0.1)
    tone = S.sine(S.glide(240 + 30 * v, 760 + 60 * v, n, 1.6)) * S.env(n, 0.02, 0.25, 0.1, 0.08) * 0.5
    thump = S.sine(S.glide(180, 70, n)) * np.exp(-t / 0.03) * 0.9
    return whoosh * 0.8 + tone + thump, ROOMY


def shot_nova(v):
    n = n_of(0.5)
    t = np.arange(n) / RATE
    thump = S.sine(S.glide(220, 48, n, 0.4)) * np.exp(-t / 0.09)
    shimmer = sum(S.sine(S.glide(f * (1 + 0.04 * v), f * 0.5, n)) for f in (1320, 1980, 2640, 3520)) * np.exp(-t / 0.16) * 0.14
    ring = S.sweep_lowpass(S.noise(n, 40 + v), 9000, 700) * np.exp(-t / 0.12) * 0.5
    return thump + shimmer + ring, BIG


def enemy_shot(v):
    n = n_of(0.13)
    f = S.glide(520 + 70 * v, 240 + 20 * v, n, 0.7)
    y = (S.sine(f) + 0.3 * S.sine(f * 2.01)) * S.env(n, 0.004, 0.045, 0, 0.03)
    return S.band(y, 150, 3500), CLEAN


def graze(v):
    n = n_of(0.09)
    t = np.arange(n) / RATE
    f = 3100 + 420 * v
    y = (S.sine(f, n) + 0.5 * S.sine(f * 1.5, n) + 0.25 * S.sine(f * 2.76, n)) * np.exp(-t / 0.018)
    return y, CLEAN


def chime(notes, step, length, decay=0.16, bright=1.0, seed=0):
    """A little arpeggio of bell-like notes (pickups, UI, stingers)."""
    n = n_of(step * (len(notes) - 1) + length)
    y = np.zeros(n)
    for i, m in enumerate(notes):
        k = n_of(length)
        t = np.arange(k) / RATE
        f = S.note(m)
        v = (np.sin(2 * np.pi * f * t) + 0.45 * bright * np.sin(2 * np.pi * f * 2.0 * t) * np.exp(-t / (decay * 0.5))
             + 0.2 * bright * np.sin(2 * np.pi * f * 3.01 * t) * np.exp(-t / (decay * 0.3))) * np.exp(-t / decay) * np.clip(t / 0.002, 0, 1)
        S.place(y, v, i * step * RATE)
    return y


def coin(v):
    return chime([83 + v, 88 + v], 0.055, 0.28, 0.10, 1.2), ROOMY


def powerup(_v):
    return chime([64, 68, 71, 76, 80], 0.06, 0.45, 0.2, 1.0), ROOMY


def heart(_v):
    return chime([72, 76, 79], 0.09, 0.5, 0.25, 0.6), ROOMY


def bomb(_v):
    n = n_of(1.4)
    t = np.arange(n) / RATE
    suck = S.sweep_lowpass(S.noise(n, 60), 300, 7000, 30) * np.clip(t / 0.22, 0, 1) ** 2 * (t < 0.22)
    k = n_of(0.22)
    boom = np.zeros(n)
    tb = t[k:] - 0.22
    boom[k:] = S.sine(S.glide(130, 30, n - k, 0.4)) * np.exp(-tb / 0.35) * 1.2 + S.band(S.noise(n - k, 61), 60, 2400) * np.exp(-tb / 0.28) * 0.9
    wash = np.zeros(n)
    wash[k:] = S.sweep_lowpass(S.noise(n - k, 62), 12000, 500, 30) * np.exp(-tb / 0.45) * 0.5
    return suck * 0.6 + boom + wash, BIG


def ui(kind):
    def make(_v):
        if kind == "hover":
            n = n_of(0.05)
            return S.sine(1500, n) * S.env(n, 0.002, 0.014, 0, 0.01) * 0.6, CLEAN
        if kind == "click":
            n = n_of(0.09)
            return (S.sine(S.glide(900, 1400, n)) + 0.4 * S.sine(S.glide(1800, 2800, n))) * S.env(n, 0.001, 0.025, 0, 0.02), CLEAN
        if kind == "back":
            n = n_of(0.12)
            return S.sine(S.glide(1100, 520, n)) * S.env(n, 0.001, 0.04, 0, 0.03), CLEAN
        n = n_of(0.22)  # error: two low buzzes
        y = S.square(150, n, 0.4) * (S.env(n, 0.002, 0.3, 0.8, 0.02) * ((np.arange(n) / RATE) % 0.11 < 0.075))
        return S.band(y, 80, 2400), CLEAN
    return make


def build(_v):
    n = n_of(0.45)
    t = np.arange(n) / RATE
    clank = sum(S.sine(f, n) * np.exp(-t / d) for f, d in ((340, 0.08), (811, 0.05), (1730, 0.03))) * 0.5
    servo = S.saw(S.glide(160, 420, n, 0.8)) * S.env(n, 0.03, 0.2, 0.3, 0.1) * 0.25
    y = clank + S.band(servo, 100, 3000)
    S.place(y, chime([76, 83], 0.07, 0.22, 0.09), 0.16 * RATE)
    return y, ROOMY


def upgrade(_v):
    y = chime([69, 73, 76, 81, 85], 0.05, 0.4, 0.18, 1.1)
    n = len(y)
    y += S.sweep_lowpass(S.noise(n, 70), 800, 9000) * S.env(n, 0.05, 0.3, 0, 0.1) * 0.25
    return y, ROOMY


def sell(_v):
    y = chime([85, 81, 76], 0.05, 0.25, 0.09, 1.3)
    n = len(y)
    y += S.saw(S.glide(420, 150, n)) * S.env(n, 0.01, 0.12, 0, 0.05) * 0.2
    return y, ROOMY


def wave_start(_v):
    n = n_of(0.9)
    t = np.arange(n) / RATE
    horn = sum(S.saw(S.note(m), n) for m in (50, 57, 62)) * S.env(n, 0.03, 0.5, 0.5, 0.25)
    return S.sweep_lowpass(horn, 600, 2600) * (1 + 0.1 * np.sin(2 * np.pi * 6 * t)), BIG


def boss_warning(_v):
    n = n_of(1.6)
    t = np.arange(n) / RATE
    gate = (t % 0.4) < 0.26
    siren = S.saw(S.note(57) * (1 + 0.5 * ((t % 0.4) / 0.4)), None) * gate
    sub = S.sine(S.note(33), n) * gate * 0.8
    return S.band(siren, 200, 3200) * 0.8 + sub, BIG


def phase_break(_v):
    n = n_of(1.0)
    t = np.arange(n) / RATE
    crack = S.band(S.noise(n, 80), 800, 12000) * np.exp(-t / 0.02)
    drop = S.sine(S.glide(600, 40, n, 0.5)) * np.exp(-t / 0.3)
    glass = sum(S.sine(f, n) * np.exp(-t / d) for f, d in ((2093, 0.25), (2794, 0.2), (3520, 0.16), (4699, 0.12))) * 0.15
    return crack + drop + glass, BIG


def victory(_v):
    y = chime([60, 64, 67, 72, 76, 79, 84], 0.11, 1.2, 0.5, 0.9)
    pad_n = len(y)
    pad = sum(S.saw(S.note(m), pad_n) for m in (48, 55, 60, 64)) * S.env(pad_n, 0.4, 1.0, 0.6, 0.6)
    return y + S.band(pad, 120, 1800) * 0.12, ROOMY


def defeat(_v):
    notes = [64, 60, 57, 52]
    n = n_of(0.3 * len(notes) + 1.0)
    y = np.zeros(n)
    for i, m in enumerate(notes):
        k = n_of(0.9)
        v = (S.saw(S.note(m), k) + S.saw(S.note(m) * 1.007, k)) * S.env(k, 0.01, 0.4, 0.1, 0.3)
        S.place(y, S.band(v, 80, 1500), i * 0.3 * RATE)
    return y, BIG


def laser_charge(_v):
    n = n_of(1.0)
    t = np.arange(n) / RATE
    whine = S.saw(S.glide(180, 1400, n, 2.2)) * 0.5 + S.sine(S.glide(360, 2800, n, 2.2)) * 0.4
    y = S.sweep_lowpass(whine, 500, 9000) * (t / 1.0) ** 1.5
    y *= 1 + 0.25 * np.sin(2 * np.pi * (6 + 22 * t) * t)
    return y * S.env(n, 0.05, 2.0, 1.0, 0.03), CLEAN


def laser_hum(_v):
    """A seamless loop: every partial and wobble completes whole cycles in 2 s."""
    n = n_of(2.0)
    t = np.arange(n) / RATE
    y = sum(a * np.sin(2 * np.pi * f * t + p) for f, a, p in ((110, 1.0, 0), (220, 0.6, 1), (330.5, 0.35, 2), (441, 0.2, 3), (880.5, 0.1, 4)))
    y *= 1 + 0.2 * np.sin(2 * np.pi * 7 * t) + 0.1 * np.sin(2 * np.pi * 13.5 * t)
    hiss = S.band(S.noise(n, 90), 3000, 9000) * 0.08
    hiss = hiss * np.clip(np.minimum(t, 2.0 - t) / 0.05, 0, 1)  # the noise fades through the loop point
    return y + hiss, None  # no chain: a compressor's attack would break the loop


SOUNDS = [
    ("shot_rapid", 4, shot_rapid), ("shot_spread", 3, shot_spread), ("shot_homing", 3, shot_homing), ("shot_nova", 2, shot_nova),
    ("enemy_shot", 4, enemy_shot), ("graze", 4, graze), ("coin", 3, coin), ("powerup", 1, powerup), ("heart", 1, heart), ("bomb", 1, bomb),
    ("ui_hover", 1, ui("hover")), ("ui_click", 1, ui("click")), ("ui_back", 1, ui("back")), ("ui_error", 1, ui("error")),
    ("build", 1, build), ("upgrade", 1, upgrade), ("sell", 1, sell),
    ("wave_start", 1, wave_start), ("boss_warning", 1, boss_warning), ("phase_break", 1, phase_break),
    ("victory", 1, victory), ("defeat", 1, defeat), ("laser_charge", 1, laser_charge), ("laser_hum", 1, laser_hum),
]


def main(only=()):
    os.makedirs(OUT, exist_ok=True)
    work = tempfile.mkdtemp(prefix="game_sounds_")
    try:
        for stem, count, make in SOUNDS:
            if only and stem not in only:
                continue
            for v in range(count):
                name = f"{stem}_{v + 1:02d}" if count > 1 else stem
                dry, chain = make(v)
                if chain is None:
                    x = S.norm(dry - np.mean(dry), 0.7)
                else:
                    tail = np.zeros(int(0.35 * RATE))  # room for the reverb to ring out
                    x = S.finish(S.master(name, np.concatenate([S.norm(dry), tail]), chain, work))
                    quiet = np.flatnonzero(np.abs(x) > 10 ** (-54 / 20.0))
                    x = S.finish(x[:int(quiet[-1]) + int(0.02 * RATE)] if len(quiet) else x)
                    x = S.norm(x, 10 ** (-1.0 / 20.0))
                S.write_wav(os.path.join(OUT, name + ".wav"), x)
                print(f"{name}.wav  {len(x) / RATE:.2f} s")
    finally:
        shutil.rmtree(work, ignore_errors=True)


if __name__ == "__main__":
    main(sys.argv[1:])
