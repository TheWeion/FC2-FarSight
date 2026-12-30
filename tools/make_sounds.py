#!/usr/bin/env python3
"""Makes every sound of the mod from nothing, as assets/sounds/*.wav, and src/sound_data.rc that embeds them.

    tools/make_sounds.py [folder for spectrograms]     needs numpy; the pictures need matplotlib

Struck things are modal: a force (knocks a millisecond long, or the grains of parts sliding) convolved with the
ringing of an object, a set of damped resonances that stays the same from sound to sound as the object does.
What runs is built in the frequency domain with a whole number of cycles in the loop, so that it has no seam.
"""
import re
import sys
import wave
import zlib
from pathlib import Path

import numpy as np

RATE = 44100
ROOT = Path(__file__).resolve().parent.parent
OUT = ROOT / "assets" / "sounds"
BUFFERS = 0.05  # seconds the player's buffers hold a sound back
BLEND = 0.25  # seconds the hum takes to take over from the power supply's rise: kBlend in sound.cpp


def db(value):
    return 10 ** (value / 20)


def seeded(name):
    return np.random.default_rng(zlib.crc32(name.encode()))


def empty(seconds):
    return np.zeros(round(seconds * RATE))


def convolve(a, b):
    size = 1 << (len(a) + len(b) - 1).bit_length()
    return np.fft.irfft(np.fft.rfft(a, size) * np.fft.rfft(b, size), size)[: len(a)]


def band(x, low, high, order=2):
    """Keeps low..high Hz, and lets nothing be heard before it happens, as a filter without phase shift would."""
    size = 1 << (len(x) * 2).bit_length()
    jf = 1j * np.fft.rfftfreq(size, 1 / RATE)
    keep = (jf / (jf + low) * high / (jf + high)) ** order
    return np.fft.irfft(np.fft.rfft(x, size) * keep, size)[: len(x)]


class Body:
    """An object that rings: `count` resonances from low to high Hz, the low ones for `ring` seconds (to -60 dB)."""

    def __init__(self, name, low, high, count, ring, damping=0.8, tilt=-0.3):
        r = seeded(name)
        # Spread as a small plate's are, never in a series that would sound as a note.
        at = (np.arange(count) + r.uniform(0.1, 0.9, count)) / count
        self.f = low * (high / low) ** at
        self.ring = ring * (low / self.f) ** damping * r.uniform(0.6, 1.4, count)
        self.level = (self.f / low) ** tilt * r.uniform(0.4, 1.0, count)

    def response(self, r):
        """Where it is struck decides how much of each resonance is heard."""
        t = np.arange(int(self.ring.max() * RATE)) / RATE
        level = self.level * r.uniform(0.25, 1.0, len(self.f)) * r.choice([-1, 1], len(self.f))
        wave_ = np.exp(-6.91 * t / self.ring[:, None]) * np.sin(2 * np.pi * self.f[:, None] * t)
        return level @ wave_ / np.sqrt(len(self.f))


# The parts. Steel and brass ring; plastic is short and dull; rubber hardly rings at all.
BODIES = {
    "gen1": [(Body("pnv metal", 620, 16000, 44, 0.17, 0.75, -0.45), 1.0), (Body("pnv shell", 130, 1500, 13, 0.11), 1.6)],
    "gen2": [(Body("pvs5 bracket", 900, 16000, 38, 0.09, 0.8, -0.55), 0.45), (Body("pvs5 shell", 230, 2400, 16, 0.07), 1.3)],
    "gen3": [(Body("mount", 1700, 16000, 30, 0.04, 0.7, -0.5), 0.45), (Body("polymer", 380, 3600, 18, 0.035), 1.2)],
    "metal": [(Body("arm", 1250, 16000, 34, 0.065, 0.7, -0.35), 1.0), (Body("arm root", 330, 1700, 10, 0.035), 0.9)],
    "light": [(Body("x200 clip", 2100, 16000, 22, 0.025, 0.7, -0.5), 0.5), (Body("x200 shell", 620, 4200, 14, 0.022), 1.1)],
    "stiff": [(Body("renegade arm", 980, 16000, 36, 0.08, 0.7, -0.4), 1.0), (Body("renegade shell", 260, 1500, 12, 0.04), 1.1)],
    "fused": [(Body("psq20 mount", 1500, 16000, 32, 0.05, 0.7, -0.4), 0.8), (Body("psq20 shell", 340, 2600, 16, 0.035), 1.1)],
    "switch": [(Body("toggle", 1900, 16000, 26, 0.022, 0.6, -0.4), 1.0), (Body("toggle body", 420, 1800, 8, 0.02), 0.7)],
    "solenoid": [(Body("vane", 2300, 16000, 24, 0.03, 0.7, -0.4), 0.8), (Body("core", 600, 2100, 9, 0.02), 1.0)],
    "rubber": [(Body("pad", 150, 700, 7, 0.028), 1.5), (Body("dome", 1700, 6200, 9, 0.009), 0.45)],
    "button": [(Body("key", 260, 1100, 7, 0.022), 0.9), (Body("snap", 1500, 8000, 14, 0.014, 0.6, -0.2), 1.0)],
    "strap": [(Body("cloth", 90, 420, 8, 0.03), 1.0)],
    "earth": [(Body("earth", 48, 210, 8, 0.14, 0.9), 2.6)],
    "rail": [(Body("rail", 950, 16000, 42, 0.13, 0.7, -0.4), 1.0), (Body("receiver", 260, 1500, 12, 0.07), 0.9)],
}


def heard_through(force, body, r, direct):
    """The force heard through the body, and `direct` of it straight from where the surfaces touch."""
    ringing = sum(share * convolve(force, part.response(r)) for part, share in BODIES[body])
    return ringing / np.abs(ringing).max() + direct * band(force, 1200, 9000, 1) / np.abs(force).max()


def strike(out, body, at, level, r, contact=0.0004, bounces=2, spread=0.006, grit=0.25):
    """A knock peaking at `level`, `at` seconds in: the parts meet, and chatter a few times within `spread` seconds."""
    start = round(at * RATE)
    size = min(len(out) - start, round(0.35 * RATE))
    force = np.zeros(size)
    for i in range(bounces + 1):
        hit = round(r.uniform(0.5, 1.0) * spread * i * RATE)
        loud = 0.5**i * r.uniform(0.8, 1.2)
        width = max(3, round(contact * r.uniform(0.8, 1.3) * RATE))
        force[hit : hit + width] += loud * np.hanning(width + 2)[1:-1] * 9 / width
        # The surfaces' roughness, crushed in the first three milliseconds.
        rough = round(0.003 * RATE)
        force[hit : hit + rough] += loud * grit * 0.6 * r.normal(size=rough) * np.exp(-np.arange(rough) / rough * 4)
    knock = heard_through(force, body, r, grit)
    out[start : start + size] += level * knock / np.abs(knock).max()


def slide(out, body, start, end, level, r, grains=300, low=200, high=9000):
    """Parts moving over each other, at `level` RMS: grains, thickest where they move fastest, heard through the body."""
    count = round((end - start) * RATE)
    # Never quite evenly: a hand moves it, and a hinge sticks and slips.
    speed = np.sin(np.pi * np.linspace(0, 1, count) ** r.uniform(0.7, 1.1)) ** 1.5
    uneven = band(r.normal(size=count), 2, 22, 1)
    speed *= np.clip(0.6 + 0.6 * uneven / uneven.std(), 0.05, 2)
    force = (r.random(count) < grains / RATE * speed) * r.gamma(2, 0.5, count) * r.choice([-1, 1], count)
    force = np.concatenate([force + 0.05 * r.normal(size=count) * speed, np.zeros(round(0.08 * RATE))])
    heard = band(heard_through(force, body, r, 0.3), low, high)
    heard *= level / np.sqrt(np.mean(heard[:count] ** 2))
    at = round(start * RATE)
    heard = heard[: len(out) - at]
    out[at : at + len(heard)] += heard


def creak(out, body, start, end, low, high, level, r):
    """Something stuck that slips again and again, `low` to `high` times a second: a dry hinge, a strap taking weight."""
    count = round((end - start) * RATE)
    along = np.linspace(0, 1, count)
    uneven = band(r.normal(size=count), 5, 60, 1)
    turns = np.cumsum((low + (high - low) * along) * (1 + 0.12 * uneven / uneven.std())) / RATE
    force = np.diff(np.floor(turns), prepend=0) * r.uniform(0.4, 1.0, count) * np.sin(np.pi * along)
    heard = band(heard_through(force, body, r, 0.2), 300, 7000)
    at = round(start * RATE)
    out[at : at + count] += level * heard / np.abs(heard).max()


def room(x, r, wet=0.10, seconds=0.09):
    """A helmet, shoulders and the ground: a few reflections, then a short dull tail."""
    size = round(seconds * RATE)
    echo = r.normal(size=size) * np.exp(-6.91 * np.arange(size) / size) * 0.05
    echo[: round(0.004 * RATE)] = 0
    for delay, level in ((0.0021, 0.5), (0.0047, -0.35), (0.0083, 0.3), (0.0121, 0.2)):
        echo[round(delay * r.uniform(0.9, 1.1) * RATE)] += level
    return x + wet * band(convolve(x, echo), 120, 5500, 1)


def finish(x, peak, fade=0.03):
    """Its first spike rounded off as by the ear, silence at both ends, and the loudest sample at `peak` dBFS."""
    x = band(np.tanh(2.2 * x / np.abs(x).max()), 25, 20000, 1)
    tail = round(fade * RATE)
    x[-tail:] *= np.cos(np.linspace(0, np.pi / 2, tail)) ** 2
    x[:16] *= np.linspace(0, 1, 16)
    return x * db(peak) / np.abs(x).max()


# ---- what each device does ---------------------------------------------------------------------------------

# How each housing swings: what it is made of, how loud, how loose, how long the parts touch, how much they chatter, and what
# sets it before the eyes. In the devices' own order; how long it all takes is in src/handling.h, line for line.
HOUSINGS = {
    "pnv57": dict(body="gen1", peak=-12, loose=0.55, grains=260, contact=0.00055, bounces=5, spread=0.013, seat="ring"),
    "pvs5": dict(body="gen2", peak=-14, loose=0.38, grains=200, contact=0.0005, bounces=4, spread=0.010, seat="mask"),
    "pvs7": dict(body="gen3", peak=-17, loose=0.12, grains=120, contact=0.0004, bounces=1, spread=0.004, seat=None),
    "pvs15": dict(body="metal", peak=-17, loose=0.04, grains=90, contact=0.0003, bounces=1, spread=0.003, seat="tube"),
    "x200": dict(body="light", peak=-19, loose=0.10, grains=70, contact=0.0003, bounces=1, spread=0.003, seat=None),
    "renegade": dict(body="stiff", peak=-16, loose=0.03, grains=170, contact=0.0004, bounces=1, spread=0.003, seat="slide"),
    "psq20": dict(body="fused", peak=-17, loose=0.05, grains=90, contact=0.0003, bounces=1, spread=0.003, seat="ring"),
}
TIMES = [
    dict(zip(("latch", "flip", "seat_seconds", "stow", "weight", "halt"), map(float, line)))
    for line in re.findall(r"^    \{" + r"(\d\.\d+)f,\s" * 6, (ROOT / "src" / "handling.h").read_text(), re.M)
]
assert len(TIMES) == len(HOUSINGS)
for house, times in zip(HOUSINGS.values(), TIMES):
    house.update(times)


def seat(out, h, at, r):
    """What is done to them once they are down, from `at`."""
    kind, end = h["body"], at + h["seat_seconds"]
    if h["seat"] == "ring":  # to focus: ribbed, and stiff with grease
        slide(out, "rubber", at + 0.04, end - 0.04, 0.02, r, 260, 200, 3000)
        for tick in np.linspace(at + 0.07, end - 0.09, 7):
            strike(out, kind, tick + r.uniform(-0.006, 0.006), r.uniform(0.05, 0.09), r, 0.0004, 0)
    elif h["seat"] == "mask":  # the cushion against the face
        strike(out, "rubber", at + 0.10, 0.45, r, 0.005, 0, grit=0.1)
        slide(out, "strap", at + 0.06, end - 0.05, 0.035, r, 900, 90, 1600)
    elif h["seat"] == "tube":  # along its bar, a click each step
        slide(out, kind, at + 0.05, end - 0.12, 0.02, r, 240, 700, 9000)
        for tick, level in ((at + 0.12, 0.14), (at + 0.18, 0.16), (end - 0.12, 0.30)):
            strike(out, kind, tick, level, r, 0.0003, 0)
    elif h["seat"] == "slide":  # back to the eye
        slide(out, kind, at + 0.04, end - 0.14, 0.03, r, 420, 400, 6000)
        strike(out, "rubber", end - 0.13, 0.35, r, 0.003, 0)


def flip(name, down, take):
    h = HOUSINGS[name]
    kind = h["body"]
    r = seeded(f"flip {name} {down} {take}")
    contact, loose, latch = h["contact"], h["loose"], h["latch"]
    stop = latch + h["flip"] - BUFFERS
    after = h["seat_seconds"] + BUFFERS if down else 0
    out = empty(stop + max(after, 0.18 if loose > 0.2 else 0.08) + 0.03)
    if latch:
        strike(out, "switch", 0.45 * latch, 0.35, r, 0.0003, 1, 0.003)
    # The detent lets go; upward it is the thumb that breaks it free, harder.
    strike(out, kind, latch + 0.004, 0.35 if down else 0.6, r, contact * 0.7, 1, 0.004)
    slide(out, "strap", 0.01, stop - 0.08, 0.022, r, 900, 90, 1400)
    slide(out, kind, latch + 0.03, stop - 0.03, 0.007 + 0.045 * loose, r, h["grains"], 500, 8000)
    for at in np.sort(r.uniform(latch + 0.10, stop - 0.06, round(9 * loose))):
        strike(out, kind, at, r.uniform(0.10, 0.30) * loose, r, contact * 1.3, 1, 0.008)
    if name == "pnv57":
        at = r.uniform(0.12, 0.30)
        creak(out, kind, at, at + 0.16, 520, 760, 0.16, r)
    if name == "pvs5":
        creak(out, "strap", 0.06, stop - 0.10, 70, 130, 0.14, r)
    if h["halt"]:
        # A stiff joint creeps, stands, and is pushed on.
        creak(out, kind, 0.05, 0.45 * stop, 240, 340, 0.10, r)
        strike(out, kind, 0.5 * stop, 0.35, r, contact, 0)
        creak(out, kind, 0.58 * stop, stop - 0.04, 260, 380, 0.10, r)
    # The stop: the detent ball drops in just before the arm lands on its pad.
    strike(out, kind, stop - 0.013, 0.45, r, contact * 0.6, 0)
    strike(out, kind, stop, 1.0 if down else 0.75, r, contact, h["bounces"], h["spread"])
    strike(out, "rubber", stop + 0.002, 0.8 if down else 0.4, r, 0.002, 0)
    for i in range(round(6 * loose)):
        strike(out, kind, stop + 0.035 + 0.03 * i * r.uniform(0.8, 1.2), 0.22 * 0.6**i, r, contact * 1.4, 1, 0.007)
    if down:
        seat(out, h, stop + BUFFERS, r)
    return finish(room(out, r), h["peak"] - (0 if down else 2))


def stow(name, off, _take):
    """Off the head and into the canvas bag on the hip, or out of it and on."""
    h = HOUSINGS[name]
    kind, long = h["body"], h["stow"]
    r = seeded(f"stow {name} {off}")
    out = empty(long + 0.32)
    head, bag = (0.02, long - 0.10) if off else (long - BUFFERS, 0.0)
    # The straps come free of the head, or draw tight about it.
    slide(out, "strap", max(head - 0.16, 0.0), head + 0.18, 0.05, r, 1300, 100, 2600)
    strike(out, "rubber", head, 0.45, r, 0.004, 0, grit=0.1)
    strike(out, kind, head + (0.05 if off else 0.02), 0.30, r, h["contact"], 1, 0.006)
    # Canvas, all the way round it, and what it is heavy enough to do at the bottom.
    slide(out, "strap", bag, bag + 0.26, 0.07, r, 2200, 160, 4200)
    strike(out, "earth", bag + (0.14 if off else 0.02), 0.25 + 0.5 * h["loose"], r, 0.006, 0, grit=0.05)
    for at in np.sort(r.uniform(0.15, long - 0.05, 1 + round(7 * h["loose"]))):
        strike(out, kind, at, r.uniform(0.06, 0.16), r, h["contact"] * 1.3, 1, 0.008)
    return finish(room(out, r), h["peak"] - 3)


# The high-voltage supply: its whistle's Hz once settled, the overtones' levels, how far it wavers, the seconds it
# takes up and down, and its RMS in dBFS. docs/devices.md has where the pitches come from.
SUPPLIES = {
    "gen1": dict(hz=3500, tones=(0.30, 1.0, 0.15, 0.25), waver=0.010, up=1.75, down=1.0, whine=-41),
    "gen2": dict(hz=9400, tones=(1.0,), waver=0.004, up=0.80, down=0.55, whine=-46),
    "gen3": dict(hz=11500, tones=(1.0,), waver=0.003, up=0.45, down=0.22, whine=-50),
    "dual": dict(hz=13000, tones=(1.0,), waver=0.002, up=0.45, down=0.22, whine=-53),
}


def whine(pitch, tones, waver, r):
    """A whistle following `pitch` Hz, unsteady and with noise about it, as a coil's is and a beep is not."""
    size = len(pitch)
    drift = band(r.normal(size=size), 3, 60, 1)
    pitch = pitch * (1 + waver * drift / (drift.std() + 1e-9))
    turns = np.cumsum(pitch) / RATE
    out = np.zeros(size)
    for i, level in enumerate(tones):
        shimmer = band(r.normal(size=size), 2, 90, 1)
        shimmer = np.clip(1 + 0.3 * shimmer / (shimmer.std() + 1e-9), 0, 2)
        heard = np.clip((17000 - pitch * (i + 1)) / 4000, 0, 1)
        out += level * heard * shimmer * np.sin(2 * np.pi * (i + 1) * turns + r.uniform(0, 6.28))
    return out / np.sqrt(np.mean(out**2))


def power(kind, on, _take):
    s = SUPPLIES[kind]
    r = seeded(f"power {kind} {on}")
    seconds = s["up"] if on else s["down"]
    out = empty(seconds)
    t = np.arange(len(out)) / RATE
    if on:
        # Quick at first and slower as the capacitors fill.
        pitch = s["hz"] * (1 - 0.88 * np.exp(-np.maximum(t - 0.04, 0) / seconds * 5.5))
        loud = np.clip((t - 0.04) / (0.3 * seconds), 0, 1) ** 1.5 * np.clip((seconds - t) / BLEND, 0, 1)
    else:
        pitch = s["hz"] * np.exp(-np.maximum(t - 0.03, 0) / seconds * 2.6)
        loud = np.exp(-t / seconds * 4.5) * np.clip((seconds - t) / 0.08, 0, 1) * np.clip(t / 0.01, 0, 1)
    sung = whine(pitch, s["tones"], s["waver"], r) * loud
    sung *= db(s["whine"])
    click = empty(seconds)
    body = "gen1" if kind == "gen1" else "switch"
    strike(click, "switch", 0.004, 0.7, r, 0.0003, 1, 0.003)
    strike(click, body, 0.019 if on else 0.013, 1.0, r, 0.0004, 1, 0.003)
    strike(click, "rubber", 0.020, 0.5, r, 0.0015, 0)
    click = finish(room(click, r), {"gen1": -17, "gen2": -19}.get(kind, -22) - (0 if on else 2))
    return click + sung


def button(_kind, on, _take):
    """The thermal sights' switch: a rubber key, held down a little longer than the others."""
    r = seeded(f"button {on}")
    out = empty(0.20)
    strike(out, "button", 0.004, 1.0, r, 0.0012, 1, 0.005, 0.4)
    strike(out, "button", 0.13, 0.5, r, 0.0010, 0, grit=0.4)
    return finish(room(out, r, 0.06), -20)


def shutter(kind, _on, take):
    """One throw of the vane over the core; sound.cpp plays a second to open it again."""
    r = seeded(f"shutter {kind} {take}")
    out = empty(0.08)
    coarse = kind == "coarse"
    strike(out, "solenoid", 0.002, 0.45, r, 0.0003, 0)
    strike(out, "solenoid", 0.011 if coarse else 0.007, 1.0, r, 0.0003, 2 if coarse else 1, 0.003)
    return finish(room(out, r, 0.07), -22 if coarse else -26)


def click(_kind, _on, take):
    r = seeded(f"click {take}")
    out = empty(0.13)
    strike(out, "button", 0.004, 1.0, r, 0.0011, 1, 0.004, 0.5)
    strike(out, "button", 0.066 + r.uniform(-0.008, 0.008), 0.45, r, 0.0009, 0, grit=0.5)
    return finish(room(out, r, 0.06), -21)


def move(_kind, _on, take):
    r = seeded(f"move {take}")
    out = empty(0.05)
    strike(out, "button", 0.002, 1.0, r, 0.0007, 0, grit=0.3)
    return finish(out, -27, 0.02)


def drop(kind, _on, _take):
    r = seeded(f"drop {kind}")
    heavy = kind == "gen1"
    out = empty(0.50 if heavy else 0.46)
    for at, level in ((0.004, 1.0), (0.165 if heavy else 0.135, 0.33), (0.255 if heavy else 0.21, 0.12)):
        strike(out, "earth", at, 1.5 * level, r, 0.007 if heavy else 0.005, 0, grit=0.1)
        strike(out, kind, at + 0.002, 0.5 * level, r, 0.0009, 3 if heavy else 1, 0.012)
        # Dirt thrown and crushed: grains, thinning out.
        size = round(0.11 * RATE)
        grains = (r.random(size) < 0.05) * r.exponential(1, size) * r.choice([-1, 1], size) + 0.12 * r.normal(size=size)
        grains = band(grains * np.exp(-np.arange(size) / size * 5), 350, 4200, 1)
        start = round(at * RATE)
        out[start : start + size] += 0.30 * level * grains
    slide(out, "strap", 0.03, 0.42, 0.03, r, 1200, 120, 2600)
    return finish(room(out, r, 0.05), -12 if heavy else -14)


def fit(_kind, _on, _take):
    r = seeded("fit")
    out = empty(0.66)
    strike(out, "rail", 0.004, 0.28, r, 0.0005, 2, 0.007)
    slide(out, "rail", 0.02, 0.27, 0.07, r, 900, 900, 11000)
    strike(out, "rail", 0.275, 0.65, r, 0.0005, 2, 0.006)
    # The lever is swung over, and snaps shut.
    slide(out, "gen3", 0.36, 0.50, 0.03, r, 300, 700, 9000)
    strike(out, "rail", 0.505, 1.0, r, 0.00035, 2, 0.004)
    strike(out, "gen3", 0.507, 0.9, r, 0.0005, 0)
    return finish(room(out, r), -13)


# ---- what each device sounds like while it runs ------------------------------------------------------------

# seconds of loop, RMS in dBFS, the whistles as (Hz, level, waver), and the breath of air or hiss as
# (low Hz, high Hz, level). The first whistle is where the power supply's rise ends.
HUMS = {
    "gen1": (0.9, -41, [(3500 * (i + 1), a, 0.9) for i, a in enumerate(SUPPLIES["gen1"]["tones"])]
             + [(100, 0.45, 0.1), (200, 0.35, 0.1), (300, 0.22, 0.1), (500, 0.10, 0.1)], [(900, 6000, 0.55)]),
    "gen2": (0.8, -46, [(9400, 1.0, 0.7)], [(1500, 8000, 0.6)]),
    "gen3": (0.8, -50, [(11500, 1.0, 0.6)], [(2000, 9000, 0.7)]),
    # Two tubes, two supplies, never quite alike.
    "dual": (0.8, -53, [(13000, 0.8, 0.6), (13260, 0.6, 0.6)], [(2000, 9000, 0.8)]),
    # These cores have no cooler or fan: only the breath of the electronics by the ear.
    "thermal": (0.8, -54, [(7200, 0.12, 0.4)], [(400, 5000, 1.0)]),
}


def looped(size, low, high, r):
    """Noise that ends where it began."""
    f = np.fft.rfftfreq(size, 1 / RATE) + 1e-9
    shape = 1 / np.sqrt(1 + (low / f) ** 4) / np.sqrt(1 + (f / high) ** 4)
    x = np.fft.irfft(shape * (r.normal(size=len(f)) + 1j * r.normal(size=len(f))), size)
    return x / x.std()


def hum(kind, _on, _take):
    seconds, level, whistles, air = HUMS[kind]
    r = seeded(f"hum {kind}")
    size = round(seconds * RATE)
    turn = np.arange(size) / size
    out = np.zeros(size)
    for hz, loud, waver in whistles:
        shimmer = np.clip(1 + 0.22 * looped(size, 0.5, 14, r), 0.2, 1.8)
        phase = waver * looped(size, 0.5, 25, r)
        out += loud * shimmer * np.sin(2 * np.pi * round(hz * seconds) * turn + phase + r.uniform(0, 6.28))
    for low, high, loud in air:
        out += loud * looped(size, low, high, r)
    out -= out.mean()
    return out * db(level) / np.sqrt(np.mean(out**2))


# ---- the files ---------------------------------------------------------------------------------------------


def sounds():
    for name in HOUSINGS:
        for take in (1, 2):
            yield f"flipdown_{name}_{take}", flip(name, True, take)
            yield f"flipup_{name}_{take}", flip(name, False, take)
        yield f"takeoff_{name}_1", stow(name, True, 1)
        yield f"puton_{name}_1", stow(name, False, 1)
    for kind in SUPPLIES:
        yield f"poweron_{kind}_1", power(kind, True, 1)
        yield f"poweroff_{kind}_1", power(kind, False, 1)
    yield "poweron_thermal_1", button(None, True, 1)
    yield "poweroff_thermal_1", button(None, False, 1)
    for kind in ("coarse", "fine"):
        for take in (1, 2):
            yield f"shutter_{kind}_{take}", shutter(kind, None, take)
    for name, make, takes in (("click", click, 3), ("move", move, 3), ("fit", fit, 1)):
        for take in range(1, takes + 1):
            yield f"{name}_{take}", make(None, None, take)
    for kind in ("gen1", "gen3"):
        yield f"drop_{kind}_1", drop(kind, None, 1)
    for kind in HUMS:
        yield f"hum_{kind}_1", hum(kind, None, 1)


def dbfs(value):
    return 20 * np.log10(max(value, 1e-9) / 32768)


def check(name, x):
    """Measures the samples as written, and refuses what would click, clip or be too loud."""
    f = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2
    hz = np.fft.rfftfreq(len(x), 1 / RATE)
    centre = (f * hz).sum() / f.sum()
    peak, rms = np.abs(x).max(), np.sqrt(np.mean(x**2.0))
    steps = np.abs(np.diff(x))
    seam = ""
    if name.startswith("hum"):
        jump = abs(x[0] - x[-1])
        bend = np.abs(np.diff(x, 2)).max()
        seam_bend = max(abs(x[0] - 2 * x[-1] + x[-2]), abs(x[1] - 2 * x[0] + x[-1]))
        seam = f"  seam {jump:4.0f} of {steps.max():4.0f}, bend {seam_bend:4.0f} of {bend:4.0f}"
        assert jump <= steps.max() and seam_bend <= bend, f"{name}: the loop has a seam"
        assert abs(x.mean()) < 1, f"{name}: DC"
        assert -55 < dbfs(rms) < -39, f"{name}: {dbfs(rms):.1f} dBFS RMS"
    else:
        assert abs(x[0]) <= 2 and abs(x[-1]) <= 2, f"{name}: does not start and end in silence"
        assert dbfs(peak) < -11, f"{name}: peaks at {dbfs(peak):.1f} dBFS"
    print(f"{name:20} {len(x) / RATE:5.2f} s  peak {dbfs(peak):6.1f}  rms {dbfs(rms):6.1f}  centre {centre:6.0f} Hz{seam}")


def picture(folder, made):
    import matplotlib

    matplotlib.use("Agg")
    import matplotlib.pyplot as plt

    np.seterr(divide="ignore")  # silence has no decibels

    groups = {}
    for name, x in made.items():
        groups.setdefault(name.split("_")[0], []).append((name, x))
    for group, members in groups.items():
        figure, axes = plt.subplots(2, len(members), figsize=(4.2 * len(members), 6.5), squeeze=False)
        for (top, bottom), (name, x) in zip(axes.T, members):
            loop = np.tile(x, 2) if group == "hum" else x
            top.plot(np.arange(len(loop)) / RATE, loop / 32768, linewidth=0.4)
            top.set_title(name)
            bottom.specgram(loop / 32768 + 1e-9, NFFT=512, noverlap=448, Fs=RATE, vmin=-150, vmax=-55, cmap="magma")
        figure.tight_layout()
        figure.savefig(Path(folder) / f"{group}.png", dpi=70)
        plt.close(figure)


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    made = {}
    for name, x in sounds():
        made[name] = np.round(x * 32767).astype(np.int16)
        check(name, made[name].astype(float))
        with wave.open(str(OUT / f"{name}.wav"), "wb") as file:
            file.setparams((1, 2, RATE, 0, "NONE", ""))
            file.writeframes(made[name].astype("<i2").tobytes())
    lines = ["// Generated by tools/make_sounds.py: the WAV files, as sound.cpp finds them by name."]
    lines += [f'{name.upper()} RCDATA "../assets/sounds/{name}.wav"' for name in sorted(made)]
    (ROOT / "src" / "sound_data.rc").write_text("\n".join(lines) + "\n")
    for old in OUT.glob("*.wav"):
        if old.stem not in made:
            old.unlink()
    print(f"{len(made)} sounds, {sum(x.nbytes for x in made.values()) / 1e6:.2f} MB")
    if len(sys.argv) > 1:
        picture(sys.argv[1], made)


main()
