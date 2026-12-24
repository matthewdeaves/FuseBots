"""
sound.py -- lay the game's sounds and music out for the three tiers.

  python3 tools/art/sound.py MUSIC      take them in from a build of the music
  python3 tools/art/sound.py            only make the whistle again

All of it is ours: the sounds are made by our program foley, the tunes by our
program compose, and the whistle here. MUSIC is the folder of those programs
after `./make.sh fusebots` and `sounds/make.sh fusebots`; the game's tree keeps
only what they wrote.

resources/sfx/sdl/*.wav is 16-bit mono at 22050 Hz, resources/sfx/classic/
{22k,11k}/*.wav 8-bit unsigned mono at the Mac's own two rates.
"""
import os
import re
import shutil
import sys
import wave

import numpy as np

from common import ROOT, SFX

# our folder: foley's folder, the ending of compose's files, Hz, bits
TIERS = {
    "sdl": ("out/sounds/fusebots/modern", "modern", 22050, 16),
    "classic/22k": ("results/fusebots/sounds/mac22", "colourmac", 22255, 8),
    "classic/11k": ("results/fusebots/sounds/macse", "macse", 11127, 8),
}
# The game's sounds that are figures of the music. Until the game has a player
# for tunes, two short figures stand in for the tunes of a round won and drawn.
FIGURES = {"go": "go", "hurry": "hurry", "win": "chain", "draw": "stumble"}
# And the loops are whole sections cut from recorded tunes:
# folder, file, tune, recording, ticks a step, bars
LOOPS = [
    ("sdl", "mus_title", "title", "modern", 7, 8),
    ("sdl", "mus_game", "play", "modern", 6, 24),
    ("classic/11k", "mus_title", "title", "mac11", 7, 4),
]
TICKS_A_SECOND = 60.1474        # the Mac's, by which the music counts
STEPS_A_BAR = 16


def sounds():
    """(name, takes, takes on a one voice Mac) for each line of sounds.def."""
    with open(os.path.join(ROOT, "include", "sounds.def")) as f:
        return [(n, int(t), int(few)) for n, t, few in
                re.findall(r'^SOUND\(\w+, *"(\w+)", *(\d+), *(\d+), *\d+\)', f.read(), re.M)]


def read(path):
    """The samples as floats, and the rate."""
    with wave.open(path, "rb") as w:
        assert w.getnchannels() == 1, path
        raw, rate = w.readframes(w.getnframes()), w.getframerate()
        if w.getsampwidth() == 2:
            return np.frombuffer(raw, "<i2") / 32768.0, rate
        return (np.frombuffer(raw, np.uint8) - 128.0) / 128.0, rate


def write(path, x, rate, bits):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(bits // 8)
        w.setframerate(rate)
        if bits == 16:
            data = np.clip(np.round(x * 32768), -32768, 32767).astype("<i2")
        else:
            data = np.clip(np.round(x * 128) + 128, 0, 255).astype(np.uint8)
        w.writeframes(data.tobytes())


def loop(path, ticks, bars):
    """The first bars, with 4 ms faded at either side of the seam."""
    x, rate = read(path)
    x = x[:int(round(bars * STEPS_A_BAR * ticks * rate / TICKS_A_SECOND))].copy()
    n = rate // 250
    x[:n] *= np.linspace(0, 1, n)
    x[-n:] *= np.linspace(1, 0, n)
    return x, rate


def take_in(music):
    for tier, (made, ending, _, _) in TIERS.items():
        out = os.path.join(SFX, tier)
        shutil.rmtree(out, ignore_errors=True)
        os.makedirs(out)
        for name, takes, few in sounds():
            if name in FIGURES:
                x, rate = read(os.path.join(music, "out/preview/fusebots-%s-%s.wav" % (FIGURES[name], ending)))
                if ending != "modern":  # soft there, to sound over a tune: as loud as the sounds
                    x = x * 0.8 / np.abs(x).max()
                write(os.path.join(out, name + "-1.wav"), x, rate, TIERS[tier][3])
            elif name != "whistle":
                for n in range(1, (few if ending == "macse" else takes) + 1):
                    file = "%s-%d.wav" % (name, n)
                    shutil.copyfile(os.path.join(music, made, file), os.path.join(out, file))
    for tier, name, tune, recording, ticks, bars in LOOPS:
        x, rate = loop(os.path.join(music, "out/preview/fusebots-%s-%s.wav" % (tune, recording)), ticks, bars)
        write(os.path.join(SFX, tier, name + ".wav"), x, rate, TIERS[tier][3])


def whistle(rate):
    """A soft slide down, as of something that has just gone past."""
    n = int(0.22 * rate)
    x = np.sin(2 * np.pi * np.cumsum(np.linspace(2100.0, 1100.0, n)) / rate)
    rise, fall = int(0.02 * rate), int(0.09 * rate)
    x[:rise] *= np.linspace(0, 1, rise)
    x[-fall:] *= np.linspace(1, 0, fall)
    return x


def main():
    if len(sys.argv) > 1:
        take_in(sys.argv[1])
    for tier, (_, ending, rate, bits) in TIERS.items():
        write(os.path.join(SFX, tier, "whistle-1.wav"),
              whistle(rate) * (0.19 if ending == "modern" else 0.23), rate, bits)


if __name__ == "__main__":
    main()
