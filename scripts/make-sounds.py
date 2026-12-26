#!/usr/bin/env python3
"""Synthesizes the capture sounds in data/sounds. Needs numpy, scipy and ffmpeg.

Both follow the attack drawn by src/overlay/strike.blood: mana gathers, a beam
leaves at FIRE and lands LAND later. Keep the times equal to the ones there.
Everything is generated here; no recording or anime audio is used.
"""
import pathlib
import subprocess

import numpy as np
from scipy import signal

RATE = 48000
FIRE, LAND, SALVO_GAP, SALVO = 0.110, 0.045, 0.050, 5
OUT = pathlib.Path(__file__).resolve().parent.parent / "data/sounds"
rng = np.random.default_rng(11)


def clock(seconds):
    return np.arange(int(seconds * RATE)) / RATE


def sweep(t, start, end, bend):
    """A sine that glides from one pitch to another, fast at first."""
    pitch = end + (start - end) * np.exp(-t / bend)
    return np.sin(2 * np.pi * np.cumsum(pitch) / RATE)


def band(x, low, high):
    return signal.sosfilt(signal.butter(2, [low, high], "band", fs=RATE, output="sos"), x)


def charge(seconds):
    """Mana being drawn along the line: a shimmer that rises into the shot."""
    t = clock(seconds)
    p = t / seconds
    pitch = 700 * (4.6 ** p)
    phase = 2 * np.pi * np.cumsum(pitch) / RATE
    tone = sum(np.sin(phase * k + i) / (i + 1.6) for i, k in enumerate((1.0, 1.503, 2.007, 3.01)))
    air = band(rng.standard_normal(t.size), 5000, 11000) * 0.5
    return (tone * 0.30 + air) * p ** 2.2 * np.minimum(1, (seconds - t) / 0.004)


def shot():
    """The needle leaving: a click, a falling tone and a short tear of air."""
    t = clock(0.30)
    zap = sweep(t, 5200, 330, 0.028) * np.exp(-t / 0.050)
    zap += 0.45 * sweep(t, 7800, 660, 0.022) * np.exp(-t / 0.034)
    tear = band(rng.standard_normal(t.size), 1800, 9000) * np.exp(-t / 0.026)
    return (np.tanh(1.5 * zap) * 0.62 + tear * 0.75) * np.minimum(1, t / 0.0008)


def impact(weight=1.0):
    """Heat arriving: a low thump under glassy partials that ring out."""
    t = clock(1.0)
    thump = sweep(t, 170, 46, 0.045) * np.exp(-t / 0.095) * np.minimum(1, t / 0.002)
    burst = signal.sosfilt(signal.butter(2, 2600, "low", fs=RATE, output="sos"), rng.standard_normal(t.size)) * np.exp(-t / 0.045)
    glass = np.zeros_like(t)
    for i, (hz, life) in enumerate(((1568, 0.30), (2349, 0.26), (3136, 0.21), (3951, 0.17), (5274, 0.13), (7040, 0.09))):
        glass += np.sin(2 * np.pi * hz * t + i * 1.3) * np.exp(-t / life) / (1 + 0.55 * i)
    glass *= np.minimum(1, t / 0.004)
    return (weight * (thump * 0.85 + burst * 0.38) + glass * 0.13) * np.minimum(1, (t[-1] - t) / 0.15)


def put(track, x, at, pan):
    """Adds x at a time in seconds; pan goes from -1, left, to 1, right."""
    i = int(at * RATE)
    n = min(x.size, track.shape[0] - i)
    angle = (pan + 1) * np.pi / 4
    track[i:i + n, 0] += x[:n] * np.cos(angle)
    track[i:i + n, 1] += x[:n] * np.sin(angle)


def finish(track, name, peak):
    """A small bright room, then a peak in dBFS and a clean end.

    Quiet on purpose: this plays over whatever the user is listening to.
    """
    t = clock(0.55)
    wet = np.zeros_like(track)
    for side in (0, 1):
        room = band(rng.standard_normal(t.size), 900, 9000) * np.exp(-t / 0.13)
        wet[:, side] = signal.fftconvolve(track[:, side], room / np.sqrt(np.sum(room ** 2)))[: track.shape[0]]
    mix = np.tanh((track + 0.16 * wet) * 1.1)
    fade = int(0.12 * RATE)
    mix[-fade:] *= np.linspace(1, 0, fade)[:, None] ** 2
    mix *= 10 ** (peak / 20) / np.max(np.abs(mix))
    raw = (mix * 32767).astype("<i2").tobytes()
    subprocess.run(
        ["ffmpeg", "-loglevel", "error", "-y", "-f", "s16le", "-ar", str(RATE), "-ac", "2", "-i", "-",
         "-map_metadata", "-1", "-fflags", "+bitexact", "-flags:a", "+bitexact", "-c:a", "libvorbis", "-q:a", "4", str(OUT / name)],
        input=raw, check=True)


def snipe():
    track = np.zeros((int(1.15 * RATE), 2))
    put(track, charge(FIRE), 0, 0.25)
    put(track, shot(), FIRE, 0.15)
    put(track, impact(), FIRE + LAND, 0)
    finish(track, "snipe.ogg", -11)


def salvo():
    track = np.zeros((int(1.45 * RATE), 2))
    put(track, charge(FIRE), 0, 0)
    for i in range(SALVO):
        at, pan = FIRE + i * SALVO_GAP, -0.7 + 1.4 * i / (SALVO - 1)
        put(track, shot() * (0.62 + 0.06 * i), at, pan)
        put(track, impact(0.45 if i < SALVO - 1 else 1.0) * (0.55 if i < SALVO - 1 else 1.0), at + LAND, pan * 0.6)
    finish(track, "salvo.ogg", -14)


if __name__ == "__main__":
    OUT.mkdir(parents=True, exist_ok=True)
    snipe()
    salvo()
