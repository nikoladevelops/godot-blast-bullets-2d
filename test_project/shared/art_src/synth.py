"""A small offline synthesizer (numpy) shared by make_game_sounds.py and
make_music.py: oscillators, envelopes, FFT filters, drums, and the SoundCraft
mastering pass (headless `soundcraft-cli script`: inserts on a track, bounce).
Everything is deterministic (seeded noise)."""
import json
import os
import subprocess
import wave

import numpy as np

RATE = 44100
HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.normpath(os.path.join(HERE, "..", "sound"))


def secs(n):
    return np.arange(int(round(n * RATE))) / RATE


def note(n):
    """MIDI note -> Hz."""
    return 440.0 * 2.0 ** ((n - 69) / 12.0)


def norm(x, peak=1.0):
    m = np.max(np.abs(x))
    return x if m < 1e-12 else x / m * peak


def phase(freq, n=None):
    """Phase of an oscillator whose frequency is a number or a per-sample array."""
    f = np.full(n, float(freq)) if np.isscalar(freq) else np.asarray(freq, dtype=float)
    return 2 * np.pi * np.cumsum(f) / RATE


def sine(freq, n=None):
    return np.sin(phase(freq, n))


def saw(freq, n=None, harmonics=40):
    """Band-limited saw (additive: no aliasing)."""
    p = phase(freq, n)
    top = np.max(freq) if not np.isscalar(freq) else freq
    y = np.zeros(len(p))
    for k in range(1, harmonics + 1):
        if k * top > RATE * 0.45:
            break
        y += np.sin(k * p) / k
    return y * (2 / np.pi)


def square(freq, n=None, width=0.5, harmonics=40):
    """Band-limited pulse: the difference of two saws."""
    p = phase(freq, n)
    top = np.max(freq) if not np.isscalar(freq) else freq
    y = np.zeros(len(p))
    for k in range(1, harmonics + 1):
        if k * top > RATE * 0.45:
            break
        y += (np.sin(k * p) - np.sin(k * (p + 2 * np.pi * width))) / k
    return y * (1 / np.pi)


def noise(n, seed):
    return np.random.default_rng(seed).standard_normal(n)


def band(x, low=None, high=None, order=2):
    """Zero-phase band filter in the frequency domain."""
    n = len(x)
    spec = np.fft.rfft(x)
    f = np.fft.rfftfreq(n, 1.0 / RATE)
    h = np.ones_like(f)
    if low is not None:
        h *= 1.0 / np.sqrt(1.0 + (low / np.maximum(f, 1e-6)) ** (2 * order))
    if high is not None:
        h *= 1.0 / np.sqrt(1.0 + (f / high) ** (2 * order))
    return np.fft.irfft(spec * h, n)


def sweep_lowpass(x, f0, f1, steps=24, order=2):
    """A lowpass whose cutoff glides from f0 to f1: crossfaded filtered copies."""
    n = len(x)
    cuts = f0 * (f1 / f0) ** np.linspace(0, 1, steps)
    pos = np.linspace(0, steps - 1, n)
    out = np.zeros(n)
    for i, c in enumerate(cuts):
        w = np.clip(1.0 - np.abs(pos - i), 0, 1)
        if w.any():
            out += band(x, None, c, order) * w
    return out


def env(n, attack=0.002, decay=0.1, sustain=0.0, release=0.02, hold=None):
    """ADSR over n samples (times in seconds; hold = seconds at sustain, default: the rest)."""
    t = np.arange(n) / RATE
    a = np.clip(t / max(attack, 1e-5), 0, 1)
    d = sustain + (1 - sustain) * np.exp(-np.clip(t - attack, 0, None) / max(decay, 1e-5))
    y = a * d
    r0 = (n / RATE - release) if hold is None else attack + hold
    y *= np.clip(1 - (t - r0) / max(release, 1e-5), 0, 1)
    return y


def glide(f0, f1, n, curve=1.0):
    u = (np.arange(n) / max(n - 1, 1)) ** curve
    return f0 * (f1 / f0) ** u


def soft(x, drive=1.0):
    return np.tanh(x * drive)


def place(dst, src, at):
    """Mix src into dst starting at sample index at (clipped at the end)."""
    at = int(at)
    k = min(len(src), len(dst) - at)
    if k > 0:
        dst[at:at + k] += src[:k]


def delay(x, time, feedback=0.35, mix=0.3, taps=6):
    out = x.copy()
    d = int(time * RATE)
    for k in range(1, taps + 1):
        if k * d < len(x):
            out[k * d:] += x[:len(x) - k * d] * mix * feedback ** (k - 1)
    return out


# ---- drums
def kick(length=0.28, f0=150.0, f1=45.0, punch=0.02):
    n = int(length * RATE)
    y = np.sin(phase(f1 + (f0 - f1) * np.exp(-np.arange(n) / (punch * RATE)))) * env(n, 0.001, 0.12, 0, 0.03)
    click = band(noise(n, 1), 1500, 9000) * np.exp(-np.arange(n) / (0.003 * RATE)) * 0.25
    return soft(y * 1.6 + click)


def snare(length=0.22, tone=190.0, seed=2):
    n = int(length * RATE)
    body = sine(glide(tone * 1.5, tone, n, 0.3)) * np.exp(-np.arange(n) / (0.05 * RATE))
    rattle = band(noise(n, seed), 1200, 11000) * np.exp(-np.arange(n) / (0.07 * RATE))
    return soft(body * 0.7 + rattle * 0.9, 1.2)


def hat(length=0.06, seed=3, bright=7000.0):
    n = int(length * RATE)
    return band(noise(n, seed), bright, None, 3) * np.exp(-np.arange(n) / (length * 0.3 * RATE))


def clap(length=0.2, seed=4):
    n = int(length * RATE)
    t = np.arange(n) / RATE
    bursts = sum(np.exp(-np.clip(t - d, 0, None) / 0.008) * (t >= d) for d in (0.0, 0.011, 0.023))
    return band(noise(n, seed), 900, 6000) * (bursts * 0.5 + np.exp(-t / 0.06) * 0.6)


# ---- files
def write_wav(path, x, peak=None):
    """Mono (n,) or stereo (n, 2) float -> 16-bit PCM."""
    x = np.asarray(x, dtype=np.float64)
    if peak is not None:
        x = norm(x, peak)
    pcm = np.round(np.clip(x, -1.0, 1.0) * 32767.0).astype("<i2")
    with wave.open(path, "wb") as w:
        w.setnchannels(1 if x.ndim == 1 else x.shape[1])
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(pcm.tobytes())


def read_wav(path):
    with wave.open(path, "rb") as w:
        ch, width, frames = w.getnchannels(), w.getsampwidth(), w.getnframes()
        raw = w.readframes(frames)
    if width == 2:
        x = np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768.0
    elif width == 3:
        b = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3).astype(np.int32)
        v = b[:, 0] | (b[:, 1] << 8) | (b[:, 2] << 16)
        x = np.where(v & 0x800000, v - 0x1000000, v).astype(np.float64) / 8388608.0
    else:
        raise ValueError(f"unsupported sample width {width}")
    x = x.reshape(-1, ch)
    return x[:, 0] if ch == 1 else x


def ins(plugin, **params):
    return {"plugin": plugin, "params": params}


def master(name, dry, chain, work, stereo=False):
    """Run a dry signal through a SoundCraft insert chain and return the bounce
    (same length, float). The dry file is written at -6 dBFS peak."""
    dry_path = os.path.join(work, name + "_dry.wav")
    write_wav(dry_path, dry, 0.5)
    frames = len(dry)
    fmt = "stereo" if stereo else "mono"
    cmds = [("session.new", {"name": name, "sample_rate": RATE}),
            ("track.new", {"kind": "audio", "name": "Dry", "format": fmt}),
            ("file.import_audio", {"path": dry_path, "new_tracks": False, "track": "Dry"})]
    for slot, item in enumerate(chain):
        cmds.append(("mix.insert", {"track": "Dry", "slot": slot, "plugin": item["plugin"], "params": item["params"]}))
    bounce = os.path.join(work, name + "_bounce.wav")
    cmds.append(("file.bounce_mix", {"path": bounce, "format": "wav", "bit_depth": 24, "start": 0, "end": frames, "dither": False}))
    script = os.path.join(work, name + ".txt")
    with open(script, "w") as f:
        for cid, params in cmds:
            f.write(cid + " " + json.dumps(params, separators=(",", ":")) + "\n")
    r = subprocess.run(["flatpak", "run", f"--filesystem={work}", "--command=soundcraft-cli", "ai.storyteller.soundcraft", "script", script],
                       capture_output=True, text=True)
    if r.returncode != 0 or not os.path.exists(bounce):
        raise RuntimeError(f"SoundCraft failed for {name}\n{r.stdout[-1500:]}\n{r.stderr[-1500:]}")
    x = read_wav(bounce)
    if not stereo and x.ndim == 2:
        x = x.mean(axis=1)
    return x[:frames]


def finish(x, fade=0.012):
    """Trim leading silence, fade the end, remove DC: a clean one-shot."""
    x = x - np.mean(x)
    loud = np.flatnonzero(np.abs(x) > 2e-3)
    if len(loud):
        x = x[max(int(loud[0]) - 8, 0):]
    k = min(len(x), max(int(fade * RATE), int(0.12 * len(x))))
    x = x.copy()
    x[-k:] *= 0.5 + 0.5 * np.cos(np.linspace(0.0, np.pi, k))
    x[:16] *= np.linspace(0, 1, 16)
    return x


def to_ogg(wav_path, ogg_path, quality=5):
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", "-i", wav_path, "-c:a", "libvorbis", "-q:a", str(quality), ogg_path], check=True)
