"""
sound.py -- every effect and both tunes, synthesised here (no samples).

Writes resources/sfx/sdl/*.wav (16-bit mono 22050 Hz) and, for the classic
resources, resources/sfx/classic/{22k,11k}/*.wav (8-bit unsigned mono).
The tunes are original.
"""
import os
import wave

import numpy as np

from common import SFX

SR = 88200            # synthesis rate; decimated at the end
rng = np.random.RandomState(1985)

EFFECTS = ["place", "explode", "death", "pickup", "menu_move", "menu_ok",
           "round_start", "round_win", "draw", "hurry", "count"]


def t_of(sec):
    return np.arange(int(sec * SR)) / float(SR)


def phase_of(freq, n):
    f = np.broadcast_to(np.asarray(freq, np.float64), (n,))
    return np.cumsum(f) / SR


def pulse(freq, n, duty=0.5):
    return np.where(phase_of(freq, n) % 1.0 < duty, 1.0, -1.0) + (1.0 - 2.0 * duty)


def tri(freq, n):
    return 2.0 * np.abs(2.0 * (phase_of(freq, n) % 1.0) - 1.0) - 1.0


def sine(freq, n):
    return np.sin(2 * np.pi * phase_of(freq, n))


def noise(n, rate=None):
    """White noise, or stepped noise at `rate` Hz (which may sweep)."""
    if rate is None:
        return rng.uniform(-1, 1, n)
    steps = np.floor(phase_of(rate, n)).astype(np.int64)
    return rng.uniform(-1, 1, steps[-1] + 1)[steps]


def lowpass(x, cutoff, taps=255):
    m = np.arange(taps) - (taps - 1) / 2.0
    h = np.sinc(2.0 * cutoff / SR * m) * np.blackman(taps)
    h /= h.sum()
    n = len(x) + taps - 1
    size = 1 << int(np.ceil(np.log2(n)))
    y = np.fft.irfft(np.fft.rfft(x, size) * np.fft.rfft(h, size), size)[:n]
    return y[(taps - 1) // 2:(taps - 1) // 2 + len(x)]


def env(n, attack=0.002, decay=None, release=0.008):
    e = np.ones(n)
    a = max(1, int(attack * SR))
    e[:a] = np.linspace(0, 1, a)
    if decay:
        e *= np.exp(-np.arange(n) / (decay * SR))
    r = min(n, max(1, int(release * SR)))
    e[-r:] *= np.linspace(1, 0, r)
    return e


def note(name):
    """'A4' -> 440.0"""
    semis = {"C": -9, "D": -7, "E": -5, "F": -4, "G": -2, "A": 0, "B": 2}
    k = semis[name[0]] + (1 if "#" in name else 0) - (1 if "b" in name[1:] else 0)
    return 440.0 * 2 ** (k / 12.0 + int(name[-1]) - 4)


def add(buf, x, at, gain=1.0, wrap=False):
    i = int(at * SR)
    if wrap:
        idx = (np.arange(len(x)) + i) % len(buf)
        np.add.at(buf, idx, x * gain)
    else:
        n = max(0, min(len(x), len(buf) - i))
        buf[i:i + n] += x[:n] * gain


def blip(freq, dur, duty=0.5, decay=None):
    n = len(t_of(dur))
    return pulse(freq, n, duty) * env(n, decay=decay)


def arpeggio(buf, names, at, step, dur, duty=0.25, gain=0.6, decay=0.12):
    for i, nm in enumerate(names):
        add(buf, blip(note(nm), dur, duty, decay), at + i * step, gain)


# ---------------------------------------------------------------- effects

def fx_place():
    n = len(t_of(0.12))
    f = 320 * np.exp(-t_of(0.12) * 16) + 85
    x = tri(f, n) * env(n, decay=0.05)
    add(x, noise(int(0.015 * SR), 9000) * env(int(0.015 * SR), decay=0.005), 0.0, 0.5)
    add(x, blip(1250, 0.03, 0.5, 0.012), 0.045, 0.25)
    return x


def fx_explode():
    dur = 0.65
    t = t_of(dur)
    n = len(t)
    rate = 9000 * np.exp(-t * 5.0) + 500
    crack = noise(n, rate) * np.exp(-t / 0.20)
    boom = sine(150 * np.exp(-t * 7) + 38, n) * np.exp(-t / 0.22)
    rumble = lowpass(noise(n), 420) * 3.0 * np.exp(-t / 0.30)
    x = lowpass(crack, 5200) * 0.9 + boom * 1.1 + rumble * 0.6
    x[:int(0.004 * SR)] += noise(int(0.004 * SR)) * 0.9
    return np.tanh(x * 1.7) * env(n, 0.001, release=0.08)


def fx_death():
    dur = 0.60
    t = t_of(dur)
    n = len(t)
    f = 760 * np.exp(-t * 3.4) * (1.0 + 0.11 * np.sin(2 * np.pi * 17 * t))
    x = pulse(f, n, 0.25) * np.exp(-t / 0.33) * 0.8
    add(x, noise(int(0.08 * SR), 2400) * env(int(0.08 * SR), decay=0.03), 0.0, 0.7)
    add(x, tri(np.linspace(130, 50, int(0.14 * SR)), int(0.14 * SR)) * env(int(0.14 * SR), decay=0.06), 0.42, 1.0)
    return x * env(n, release=0.02)


def fx_pickup():
    x = np.zeros(len(t_of(0.30)))
    arpeggio(x, ["E5", "G#5", "B5", "E6"], 0.0, 0.045, 0.06, 0.25, 0.7, 0.2)
    arpeggio(x, ["B5", "E6"], 0.18, 0.045, 0.11, 0.125, 0.45, 0.06)
    return x


def fx_menu_move():
    return blip(note("A5"), 0.040, 0.25, 0.018)


def fx_menu_ok():
    x = np.zeros(len(t_of(0.14)))
    add(x, blip(note("D5"), 0.05, 0.25, 0.08), 0.0, 0.7)
    add(x, blip(note("A5"), 0.09, 0.25, 0.05), 0.045, 0.7)
    return x


def fx_round_start():
    x = np.zeros(len(t_of(0.62)))
    for at, nm, dur in ((0.0, "C5", 0.10), (0.14, "C5", 0.10), (0.28, "G5", 0.34)):
        n = len(t_of(dur))
        vib = 1.0 + 0.012 * np.sin(2 * np.pi * 7 * t_of(dur)) * np.clip(t_of(dur) * 6, 0, 1)
        add(x, pulse(note(nm) * vib, n, 0.25) * env(n, decay=0.35, release=0.04), at, 0.6)
        add(x, tri(note(nm) / 2, n) * env(n, decay=0.3, release=0.04), at, 0.5)
    return x


def fx_round_win():
    x = np.zeros(len(t_of(0.95)))
    seq = ((0.00, "G4"), (0.09, "C5"), (0.18, "E5"), (0.27, "G5"), (0.45, "E5"), (0.54, "G5"))
    for at, nm in seq:
        add(x, blip(note(nm), 0.11, 0.25, 0.14), at, 0.55)
    for nm, g in (("C6", 0.5), ("E5", 0.25), ("C4", 0.3)):
        n = len(t_of(0.32))
        add(x, pulse(note(nm), n, 0.25) * env(n, decay=0.18, release=0.05), 0.63, g)
    for at, nm in ((0.0, "C3"), (0.27, "G3"), (0.45, "A3")):
        n = len(t_of(0.16))
        add(x, tri(note(nm), n) * env(n, decay=0.2), at, 0.6)
    return x


def fx_draw():
    x = np.zeros(len(t_of(0.66)))
    for at, nm, dur in ((0.0, "F4", 0.17), (0.18, "E4", 0.17), (0.36, "D#4", 0.30)):
        n = len(t_of(dur))
        t = t_of(dur)
        f = note(nm) * (1.0 + 0.02 * np.sin(2 * np.pi * 6 * t) * np.clip((t - 0.06) * 8, 0, 1))
        add(x, pulse(f, n, 0.5) * env(n, 0.01, release=0.05), at, 0.4)
        add(x, tri(f / 2, n) * env(n, 0.01, release=0.05), at, 0.5)
    return lowpass(x, 3000)


def fx_hurry():
    x = np.zeros(len(t_of(0.50)))
    for i in range(3):
        add(x, blip(note("B5"), 0.065, 0.5, 0.2), i * 0.17, 0.6)
        add(x, blip(note("F5"), 0.065, 0.5, 0.2), i * 0.17 + 0.075, 0.6)
    return x


def fx_count():
    """The 3, 2, 1 before a round: one plain, round note, nothing like the
    round_start jingle."""
    n = len(t_of(0.12))
    f = note("A5")
    x = sine(np.full(n, f), n) * 0.8 + pulse(np.full(n, f), n, 0.5) * 0.2
    return x * env(n, 0.004, release=0.035)


# ---------------------------------------------------------------- tunes

def kick():
    n = len(t_of(0.16))
    t = t_of(0.16)
    return sine(130 * np.exp(-t * 28) + 46, n) * env(n, decay=0.07)


def snare():
    n = len(t_of(0.14))
    return (lowpass(noise(n), 7000) * 0.8 + tri(190, n) * 0.5) * env(n, decay=0.045)


def hat(open_=False):
    n = len(t_of(0.12 if open_ else 0.04))
    x = noise(n)
    x = x - lowpass(x, 6000)
    return x * env(n, decay=0.045 if open_ else 0.012)


class Song:
    def __init__(self, bpm, bars):
        self.step = 60.0 / bpm / 2.0           # an eighth note
        self.bars = bars
        self.buf = np.zeros(int(round(bars * 8 * self.step * SR)))

    def put(self, x, step, gain):
        add(self.buf, x, step * self.step, gain, wrap=True)

    def line(self, bar, text, kind, gain):
        """'E5 . G5 - ...': one token an eighth; '-' holds, '.' rests."""
        tok = text.split()
        assert len(tok) == 8, text
        i = 0
        while i < 8:
            if tok[i] in (".", "-"):
                i += 1
                continue
            j = i + 1
            while j < 8 and tok[j] == "-":
                j += 1
            dur = (j - i) * self.step * 0.92
            n = len(t_of(dur))
            t = t_of(dur)
            f = note(tok[i])
            if kind == "lead":
                vib = 1.0 + 0.008 * np.sin(2 * np.pi * 5.5 * t) * np.clip((t - 0.16) * 6, 0, 1)
                x = pulse(f * vib, n, 0.25) * env(n, 0.004, release=0.02) * (0.65 + 0.35 * np.exp(-t / 0.12))
            elif kind == "bass":
                x = (tri(f, n) * 0.85 + pulse(f, n, 0.5) * 0.15) * env(n, 0.004, release=0.015)
            else:
                x = pulse(f, n, 0.125) * env(n, 0.002, decay=0.09)
            self.put(x, bar * 8 + i, gain)
            i = j

    def echo(self, delay_steps, gain):
        self.buf += np.roll(self.buf, int(delay_steps * self.step * SR)) * gain


CHORDS = {
    "C": ("C", "E", "G"), "Am": ("A", "C", "E"), "F": ("F", "A", "C"), "G": ("G", "B", "D"),
    "Em": ("E", "G", "B"), "Dm": ("D", "F", "A"), "E": ("E", "G#", "B"),
}


def chord_tones(name, octave):
    r, third, fifth = CHORDS[name]
    order = "C C# D D# E F F# G G# A A# B".split()
    out, o, last = [], octave, order.index(r)
    for nm in (r, third, fifth):
        k = order.index(nm)
        if k < last:
            o += 1
        last = k
        out.append(nm + str(o))
    return out


def tune_title():
    """Jaunty, in C: 'Hello, Network'. 8 bars."""
    s = Song(132, 8)
    chords = ["C", "Am", "F", "G", "C", "Em", "F", "G"]
    lead = [
        "E5 . G5 E5 C6 - G5 .",
        "A5 . E5 . C5 D5 E5 .",
        "F5 . A5 F5 C6 - A5 .",
        "G5 - D5 . B4 D5 G5 .",
        "E5 . G5 E5 C6 - D6 .",
        "E6 - B5 . G5 . B5 .",
        "C6 - A5 F5 A5 - C6 .",
        "D6 - B5 . G5 A5 B5 .",
    ]
    for bar, ch in enumerate(chords):
        s.line(bar, lead[bar], "lead", 0.34)
        r, third, fifth = chord_tones(ch, 2)
        high = r[:-1] + str(int(r[-1]) + 1)
        s.line(bar, "%s . %s . %s . %s ." % (r, high, fifth, high), "bass", 0.55)
        a, b, c = chord_tones(ch, 4)
        s.line(bar, ". %s . %s . %s . %s" % (b, c, b, c), "arp", 0.17)
        s.line(bar, ". %s . %s . %s . %s" % (a, a, a, a), "arp", 0.12)
        for st in range(8):
            if st in (0, 4):
                s.put(kick(), bar * 8 + st, 0.60)
            if st in (2, 6):
                s.put(snare(), bar * 8 + st, 0.30)
            s.put(hat(st == 7), bar * 8 + st, 0.13 if st % 2 else 0.08)
    s.put(snare(), 63.5, 0.3)
    return s


def tune_game():
    """Driving, in A minor: 'Short Fuse'. 16 bars, two halves."""
    s = Song(150, 16)
    chords = ["Am", "Am", "F", "G", "Am", "Am", "Dm", "E",
              "F", "G", "Em", "Am", "F", "G", "E", "E"]
    lead = [
        "A4 . C5 . E5 D5 C5 .",
        "A4 . E5 . D5 C5 B4 C5",
        "A4 - F5 . E5 . C5 .",
        "D5 . B4 . G4 A4 B4 D5",
        "A4 . C5 . E5 D5 C5 .",
        "E5 . A5 . G5 E5 G5 .",
        "F5 - D5 . A5 - F5 .",
        "E5 - - . G#4 B4 D5 .",
        "C6 - A5 . F5 . A5 .",
        "B5 - G5 . D5 . G5 .",
        "G5 . E5 G5 B5 - G5 .",
        "A5 - - - E5 . C5 .",
        "F5 A5 C6 A5 F5 . A5 .",
        "G5 B5 D6 B5 G5 . B5 .",
        "E6 - B5 . G#5 . B5 .",
        "E5 . G#5 . B5 . D6 .",
    ]
    for bar, ch in enumerate(chords):
        s.line(bar, lead[bar], "lead", 0.30)
        r, third, fifth = chord_tones(ch, 2)
        high = r[:-1] + str(int(r[-1]) + 1)
        s.line(bar, "%s %s %s %s %s %s %s %s" % (r, r, high, r, r, r, fifth, high), "bass", 0.46)
        a, b, c = chord_tones(ch, 4)
        if bar >= 8:
            s.line(bar, "%s %s %s %s %s %s %s %s" % (a, b, c, b, a, b, c, b), "arp", 0.15)
        else:
            s.line(bar, ". %s . %s . %s . %s" % (c, b, c, b), "arp", 0.15)
        for st in range(8):
            if st in (0, 3, 4):
                s.put(kick(), bar * 8 + st, 0.55)
            if st in (2, 6):
                s.put(snare(), bar * 8 + st, 0.34)
            s.put(hat(st == 7 and bar % 2 == 1), bar * 8 + st, 0.14 if st % 2 else 0.09)
        if bar in (7, 15):
            for k in range(4):
                s.put(snare(), bar * 8 + 6 + k * 0.5, 0.16 + 0.05 * k)
    return s


# ---------------------------------------------------------------- output

def decimate(x, rate, loop=False):
    factor = SR // rate
    if loop:                      # filter around the seam
        pad = 4096
        y = lowpass(np.concatenate([x[-pad:], x, x[:pad]]), rate * 0.45, 511)[pad:pad + len(x)]
    else:
        y = lowpass(x, rate * 0.45, 511)
    return y[::factor]


def normalise(x, peak):
    x = x - x.mean()
    return x * (peak / max(1e-9, np.abs(x).max()))


def write_wav(path, x, rate, bits):
    with wave.open(path, "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(bits // 8)
        w.setframerate(rate)
        if bits == 16:
            data = np.clip(np.round(x * 32767), -32768, 32767).astype("<i2")
        else:
            data = np.clip(np.round(x * 127) + 128, 0, 255).astype(np.uint8)
        w.writeframes(data.tobytes())


def main():
    for d in ("sdl", "classic/22k", "classic/11k"):
        os.makedirs(os.path.join(SFX, d), exist_ok=True)
    peaks = {"menu_move": 0.45, "menu_ok": 0.6, "place": 0.8, "explode": 0.97, "draw": 0.62, "hurry": 0.62,
             "count": 0.6}
    for name in EFFECTS:
        x = globals()["fx_" + name]()
        # two milliseconds in and ten out, so no effect starts or ends in a click
        k, m = SR // 500, SR // 100
        x[:k] *= np.linspace(0, 1, k)
        x[-m:] *= np.linspace(1, 0, m)
        peak = peaks.get(name, 0.78)
        write_wav(os.path.join(SFX, "sdl", name + ".wav"), normalise(decimate(x, 22050), peak), 22050, 16)
        for rate, d in ((22050, "22k"), (11025, "11k")):
            y = decimate(x, rate)
            y[-24:] *= np.linspace(1, 0, 24)
            # the classic Macs' speakers want level: full scale for the loud ones
            write_wav(os.path.join(SFX, "classic", d, name + ".wav"),
                      normalise(y, min(0.99, peak * 1.2)), rate, 8)
    for name, song in (("mus_title", tune_title()), ("mus_game", tune_game())):
        song.echo(3, 0.10)
        y = normalise(np.tanh(normalise(song.buf, 1.0) * 1.35), 0.62)
        write_wav(os.path.join(SFX, "sdl", name + ".wav"), decimate(y, 22050, True), 22050, 16)
        if name == "mus_title":
            half = y[:len(y) // 2]      # four bars for the classic title loop
            write_wav(os.path.join(SFX, "classic", "11k", name + ".wav"),
                      normalise(decimate(half, 11025, True), 0.75), 11025, 8)


if __name__ == "__main__":
    main()
