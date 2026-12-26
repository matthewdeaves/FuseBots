"""
sound.py -- lay the game's sounds and music out for the three tiers.

  python3 tools/art/sound.py            take them in from tools/art/out/music, if
                                        tools/art/music/make.sh has been run, and
                                        make the whistle

All of it is ours: tools/art/music makes the sounds and the tunes from text, and
the whistle is made here.

resources/sfx/sdl/*.wav is 16-bit mono at 22050 Hz, resources/sfx/classic/
{22k,11k}/*.wav 8-bit unsigned mono at the Mac's own two rates.
"""
import os
import re
import shutil
import wave

import numpy as np

from common import ROOT, SFX

MUSIC = os.path.join(ROOT, "tools/art/out/music")
NOTES = os.path.join(ROOT, "resources/music")
# our folder: the tools' name for it, Hz, bits
TIERS = {"sdl": ("modern", 22050, 16), "classic/22k": ("mac22", 22255, 8), "classic/11k": ("macse", 11127, 8)}
# The game's sounds that are music. A modern computer has the whole tune. A
# classic Mac has a sample: of a second and a third in colour, at 11 kHz for its
# memory, and on a Mac SE a figure of a third of a second, 3 KB each. Its cards
# of a second are there too, for 11 KB each: wincard and drawcard.
TUNES = {
    "go": ("fusebots-go-modern", "mac22/go", "macse/go"),
    "hurry": ("fusebots-hurry-modern", "mac22/hurry", "macse/hurry"),
    "win": ("fusebots-win-modern", "mac11/wincard", "macse/chain"),
    "draw": ("fusebots-draw-modern", "mac11/drawcard", "macse/stumble"),
}
# The loops: folder, file, tune, recording, ticks a step, bars. mus_title and
# mus_game begin at the beginning; 36 bars are all of the title, 40 the first of three
# takes of play.
LOOPS = [
    ("sdl", "mus_title", "title", "modern", 7, 36),
    ("sdl", "mus_game", "play", "modern", 6, 40),
    ("sdl", "mus_sudden", "sudden", "modern", 5, 32),
]
ONCE = {"mus_match": "match"}   # sdl: played once, with what rings after it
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


def heard(tune, recording):
    return os.path.join(MUSIC, "heard/fusebots-%s-%s.wav" % (tune, recording))


def notes():
    """What GameKit plays on a classic Mac, for its gk_music() in CMake."""
    shutil.rmtree(NOTES, ignore_errors=True)
    for kind in ("macse", "mac11", "mac22", "modern"):
        shutil.copytree(os.path.join(MUSIC, "tunes", kind), os.path.join(NOTES, kind),
                        ignore=shutil.ignore_patterns("*.wav"))


def take_in():
    notes()
    for tier, (made, _, _) in TIERS.items():
        out = os.path.join(SFX, tier)
        shutil.rmtree(out, ignore_errors=True)
        os.makedirs(out)
        for name, takes, few in sounds():
            if name in TUNES:
                file = TUNES[name][["modern", "mac22", "macse"].index(made)]
                shutil.copyfile(os.path.join(MUSIC, "heard" if made == "modern" else "tunes", file + ".wav"),
                                os.path.join(out, name + "-1.wav"))
            elif name != "whistle":
                for n in range(1, (few if made == "macse" else takes) + 1):
                    file = "%s-%d.wav" % (name, n)
                    shutil.copyfile(os.path.join(MUSIC, "sounds", made, file), os.path.join(out, file))
    for tier, name, tune, recording, ticks, bars in LOOPS:
        x, rate = loop(heard(tune, recording), ticks, bars)
        write(os.path.join(SFX, tier, name + ".wav"), x, rate, TIERS[tier][2])
    for name, tune in ONCE.items():
        shutil.copyfile(heard(tune, "modern"), os.path.join(SFX, "sdl", name + ".wav"))


def whistle(rate):
    """A soft slide down, as of something that has just gone past."""
    n = int(0.22 * rate)
    x = np.sin(2 * np.pi * np.cumsum(np.linspace(2100.0, 1100.0, n)) / rate)
    rise, fall = int(0.02 * rate), int(0.09 * rate)
    x[:rise] *= np.linspace(0, 1, rise)
    x[-fall:] *= np.linspace(1, 0, fall)
    return x


def main():
    if os.path.isdir(os.path.join(MUSIC, "heard")):
        take_in()
    for tier, (made, rate, bits) in TIERS.items():
        write(os.path.join(SFX, tier, "whistle-1.wav"),
              whistle(rate) * (0.19 if made == "modern" else 0.23), rate, bits)


if __name__ == "__main__":
    main()
