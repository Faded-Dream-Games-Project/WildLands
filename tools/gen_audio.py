#!/usr/bin/env python3
"""Placeholder sound effects and music loops for WildLands (stdlib only).

Writes 16-bit mono WAV files at 22050 Hz into assets/audio/. Every sound is
synthesised from sine tones and seeded noise with envelopes; nothing here is
meant to be final. Run through `make regen-assets`.
"""
import math
import random
import struct
import wave
from pathlib import Path

RATE = 22050
OUT = Path(__file__).resolve().parents[1] / "assets" / "audio"


def silence(seconds):
    return [0.0] * int(RATE * seconds)


def tone(seconds, hz, gain=1.0, decay=6.0, attack=0.005, harmonics=(1.0, 0.25)):
    n = int(RATE * seconds)
    out = []
    for i in range(n):
        t = i / RATE
        env = min(1.0, t / attack) * math.exp(-decay * t)
        v = sum(h * math.sin(2 * math.pi * hz * (k + 1) * t) for k, h in enumerate(harmonics))
        out.append(gain * env * v)
    return out


def sweep(seconds, hz_from, hz_to, gain=1.0, decay=3.0, harmonics=(1.0, 0.3)):
    n = int(RATE * seconds)
    out, phase = [], 0.0
    for i in range(n):
        t = i / RATE
        hz = hz_from + (hz_to - hz_from) * t / seconds
        phase += 2 * math.pi * hz / RATE
        env = min(1.0, t / 0.005) * math.exp(-decay * t)
        out.append(gain * env * sum(h * math.sin((k + 1) * phase) for k, h in enumerate(harmonics)))
    return out


def noise(seconds, gain=1.0, decay=10.0, smooth=1, seed=1, attack=0.002):
    rng = random.Random(seed)
    n = int(RATE * seconds)
    out, last = [], 0.0
    for i in range(n):
        t = i / RATE
        env = min(1.0, t / attack) * math.exp(-decay * t)
        last = (last * smooth + rng.uniform(-1, 1)) / (smooth + 1)
        out.append(gain * env * last * (smooth + 1) * 0.5)
    return out


def mix(*parts):
    n = max(len(p) for p in parts)
    return [sum(p[i] if i < len(p) else 0.0 for p in parts) for i in range(n)]


def concat(*parts, gap=0.0):
    out = []
    for i, p in enumerate(parts):
        if i:
            out += silence(gap)
        out += p
    return out


def gain(samples, factor):
    return [s * factor for s in samples]


def write(name, samples):
    OUT.mkdir(parents=True, exist_ok=True)
    with wave.open(str(OUT / f"{name}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        frames = bytearray()
        for s in samples:
            frames += struct.pack("<h", max(-32767, min(32767, int(s * 32767))))
        w.writeframes(bytes(frames))


def loop(samples):
    """Fade the ends so a loop has no click."""
    n = int(RATE * 0.05)
    return gain(samples[:n], 1) and [s * min(1, i / n, (len(samples) - i) / n) for i, s in enumerate(samples)]


# --- sound effects ---------------------------------------------------------
SOUNDS = {
    "step": gain(noise(0.09, 1, 40, smooth=2, seed=3), 0.5),
    "break": mix(gain(noise(0.2, 1, 18, smooth=1, seed=4), 0.8), tone(0.18, 160, 0.5, 20)),
    "place": mix(tone(0.13, 110, 0.9, 24, harmonics=(1.0, 0.5, 0.2)), gain(noise(0.03, 0.6, 60, seed=5), 0.5)),
    "hit": mix(tone(0.11, 180, 0.9, 26, harmonics=(1.0, 0.4)), gain(noise(0.08, 0.7, 30, seed=6), 0.5)),
    "crit": mix(tone(0.11, 180, 0.9, 26), tone(0.25, 1320, 0.5, 14), gain(noise(0.08, 0.7, 30, seed=7), 0.5)),
    "defeat": sweep(0.38, 420, 110, 0.9, 5),
    "pickup": concat(tone(0.08, 660, 0.7, 20), tone(0.12, 990, 0.7, 16), gap=0.03),
    "eat": concat(*[gain(noise(0.05, 1, 50, smooth=3, seed=8 + i), 0.7) for i in range(3)], gap=0.08),
    "hurt": mix(tone(0.22, 140, 0.9, 12, harmonics=(1.0, 0.5, 0.3)), gain(noise(0.15, 0.6, 25, smooth=4, seed=12), 0.5)),
    "click": tone(0.045, 1200, 0.8, 60),
    "open": mix(tone(0.35, 330, 0.5, 8), tone(0.35, 415, 0.4, 8), tone(0.35, 495, 0.4, 8)),
    "error": concat(tone(0.12, 200, 0.8, 10, harmonics=(1.0, 0.6, 0.4, 0.2)), tone(0.16, 160, 0.8, 10, harmonics=(1.0, 0.6, 0.4, 0.2)), gap=0.05),
    "bow": gain(noise(0.26, 1, 9, smooth=1, seed=13, attack=0.05), 0.7),
    "enchant": concat(tone(0.2, 880, 0.6, 8), tone(0.2, 1100, 0.6, 8), tone(0.2, 1320, 0.6, 8), tone(0.4, 1760, 0.6, 6), gap=0.02),
    "advance": concat(tone(0.25, 523, 0.8, 6), tone(0.25, 659, 0.8, 6), tone(0.6, 784, 0.8, 4, harmonics=(1.0, 0.3)), gap=0.02),
    "raid": mix(tone(0.9, 220, 0.7, 2.5, attack=0.08), tone(0.9, 330, 0.5, 2.5, attack=0.08), tone(0.9, 165, 0.5, 2.5, attack=0.08)),
    "roar": mix(tone(0.9, 70, 1.0, 2.0, attack=0.04, harmonics=(1.0, 0.6, 0.4, 0.3)), gain(noise(0.9, 0.9, 2.5, smooth=5, seed=14, attack=0.04), 0.8)),
    "splash": gain(noise(0.4, 1, 7, smooth=0, seed=15, attack=0.01), 0.8),
    "door": mix(sweep(0.26, 210, 150, 0.5, 4, harmonics=(1.0, 0.5, 0.3)), gain(noise(0.26, 0.5, 6, smooth=6, seed=16, attack=0.03), 0.6)),
}


# --- per-material variants of the block sounds ------------------------------
# Footsteps, breaking and placing pick a variant per material class (see
# block_material); each is a distinct flavour of its base sound.
VARIANTS = {}
for material, base_hz, smooth, seed in (
    ("stone", 190, 1, 40),
    ("wood", 120, 3, 50),
    ("grass", 300, 6, 60),
    ("sand", 90, 0, 70),
    ("glass", 700, 1, 80),
):
    VARIANTS[f"step_{material}"] = mix(
        gain(noise(0.09, 1, 30, smooth=smooth, seed=seed), 0.45), tone(0.07, base_hz, 0.25, 30)
    )
    VARIANTS[f"break_{material}"] = mix(
        gain(noise(0.2, 1, 16, smooth=smooth // 2, seed=seed + 1), 0.7), tone(0.16, base_hz * 0.8, 0.5, 18)
    )
    VARIANTS[f"place_{material}"] = mix(
        tone(0.12, base_hz * 0.7, 0.8, 22, harmonics=(1.0, 0.5, 0.2)),
        gain(noise(0.04, 0.5, 50, smooth=smooth, seed=seed + 2), 0.5),
    )
# Glass shatters: bright noise plus a ring, instead of the plain crunch.
VARIANTS["break_glass"] = mix(
    gain(noise(0.3, 1, 26, smooth=0, seed=83), 0.8),
    tone(0.28, 1900, 0.5, 12, harmonics=(1.0, 0.7, 0.5, 0.3)),
)


# --- music loops -----------------------------------------------------------
def chord_pad(seconds, hz, voices=(1.0, 1.25, 1.5), decay=0.0):
    n = int(RATE * seconds)
    out = [0.0] * n
    for k, v in enumerate(voices):
        for i in range(n):
            t = i / RATE
            out[i] += 0.25 * math.sin(2 * math.pi * hz * v * t + 0.3 * math.sin(2 * math.pi * 0.5 * t))
    return out


def sequence(notes, step, wave_fn):
    out = []
    for hz in notes:
        out += wave_fn(step, hz)
    return out


def pluck(seconds, hz):
    return mix(tone(seconds, hz, 0.8, 3.0, attack=0.01, harmonics=(1.0, 0.3)), tone(seconds, hz * 2, 0.2, 4.0))


def music_day():
    notes = [261.6, 329.6, 392.0, 523.3, 392.0, 329.6, 293.7, 349.2, 440.0, 587.3, 440.0, 349.2]
    return mix(gain(sequence(notes * 4, 0.5, pluck), 0.6), gain(chord_pad(24, 130.8), 0.5))


def music_night():
    notes = [220.0, 261.6, 329.6, 261.6, 207.7, 246.9, 311.1, 246.9]
    return mix(gain(sequence(notes * 3, 0.8, pluck), 0.5), gain(chord_pad(19.2, 110.0, voices=(1.0, 1.2, 1.5)), 0.6))


def music_boss():
    pulse = tone(0.25, 82.4, 1.0, 10, attack=0.004, harmonics=(1.0, 0.5, 0.3))
    riff = []
    for hz in [82.4, 82.4, 123.5, 82.4, 110.0, 82.4, 123.5, 155.6]:
        riff += mix(pulse, gain(tone(0.25, hz, 0.6, 8), 0.7))
    return mix(gain(riff * 3, 0.8), gain(chord_pad(6, 61.7, voices=(1.0, 1.5)), 0.35))


def main():
    for name, samples in {**SOUNDS, **VARIANTS}.items():
        write(name, samples)
    for name, samples in (("music_day", music_day()), ("music_night", music_night()), ("music_boss", music_boss())):
        write(name, loop(samples))
    print("%d sounds (%d material variants) and 3 music loops written to assets/audio"
          % (len(SOUNDS) + len(VARIANTS), len(VARIANTS)))


if __name__ == "__main__":
    main()
