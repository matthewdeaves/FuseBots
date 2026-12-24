"""
sound.py -- turn the downloaded CC0 sources in tools/art/sources/ (credits in
resources/sfx/CREDITS.md) into the game's sounds. Only the countdown note and
the kick and the whistle are synthesised here.

Writes resources/sfx/sdl/*.wav (16-bit mono 22050 Hz) and, for the classic
resources, resources/sfx/classic/{22k,11k}/*.wav (8-bit unsigned mono).
"""
import os
import subprocess
import wave

import numpy as np

from common import SFX

SR = 88200            # working rate; decimated at the end
SOURCES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "sources")

# name: source file, seconds kept, loudness (RMS, dB), peak limit, and for
# another take of a sound the speed it is played back at
EFFECTS = {
    "place":       ("drop_003.ogg",                  0.08, -14, 0.75),
    "explode":     ("soundpack03_explosion04.wav",   0.70, -11, 0.95),
    "death":       ("creature_cute_10.ogg",          0.42, -13, 0.80),
    "pickup":      ("retro_power_up_01.ogg",         0.44, -13, 0.70),
    "menu_move":   ("select_002.ogg",                0.04, -18, 0.45),
    "menu_ok":     ("confirmation_002.ogg",          0.47, -16, 0.60),
    "round_start": ("jingles_NES03.ogg",             0.53, -13, 0.75),
    "round_win":   ("jingles_NES12.ogg",             0.76, -13, 0.75),
    "draw":        ("jingles_NES04.ogg",             0.53, -14, 0.70),
    "hurry":       ("essential_sfx_alarm_loop2.wav", 0.65, -14, 0.65),
    "count":       (None,                            0.12, -13, 0.60),
    "shield":      ("bfh1_glass_breaking_01.ogg",    0.32, -13, 0.80),
    "kick":        ("kick",                          0.13, -13, 0.75),
    "whistle":     ("whistle",                       0.22, -19, 0.50),
    "place2":      ("drop_003.ogg",                  0.08, -14, 0.75, 0.89),
    "place3":      ("drop_003.ogg",                  0.08, -14, 0.75, 1.12),
    "explode2":    ("soundpack03_explosion04.wav",   0.70, -11, 0.95, 0.86),
}
TITLE = "junkala_title_screen.flac"     # its first half loops on the classic Macs
GAME = "summer_park_8bit_attempt.ogg"


def t_of(sec):
    return np.arange(int(sec * SR)) / float(SR)


def phase_of(freq, n):
    f = np.broadcast_to(np.asarray(freq, np.float64), (n,))
    return np.cumsum(f) / SR


def pulse(freq, n, duty=0.5):
    return np.where(phase_of(freq, n) % 1.0 < duty, 1.0, -1.0) + (1.0 - 2.0 * duty)


def sine(freq, n):
    return np.sin(2 * np.pi * phase_of(freq, n))


def env(n, attack=0.002, release=0.008):
    e = np.ones(n)
    a = max(1, int(attack * SR))
    e[:a] = np.linspace(0, 1, a)
    r = min(n, max(1, int(release * SR)))
    e[-r:] *= np.linspace(1, 0, r)
    return e


def lowpass(x, cutoff, taps=255):
    m = np.arange(taps) - (taps - 1) / 2.0
    h = np.sinc(2.0 * cutoff / SR * m) * np.blackman(taps)
    h /= h.sum()
    n = len(x) + taps - 1
    size = 1 << int(np.ceil(np.log2(n)))
    y = np.fft.irfft(np.fft.rfft(x, size) * np.fft.rfft(h, size), size)[:n]
    return y[(taps - 1) // 2:(taps - 1) // 2 + len(x)]


def highpass(x, cutoff, loop=False):
    """Zero-phase, 12 dB an octave. A loop is filtered as the circle it is."""
    size = len(x) if loop else 1 << int(np.ceil(np.log2(len(x) + SR // 4)))
    f = np.fft.rfftfreq(size, 1.0 / SR) / cutoff
    return np.fft.irfft(np.fft.rfft(x, size) * (f * f / (1.0 + f * f)), size)[:len(x)]


def load(name):
    """A source file as mono floats at SR."""
    raw = subprocess.check_output(["ffmpeg", "-v", "error", "-i", os.path.join(SOURCES, name),
                                   "-ac", "1", "-ar", str(SR), "-f", "f32le", "-"])
    return np.frombuffer(raw, np.float32).astype(np.float64)


def cut(x, seconds):
    """Drop the leading and trailing silence, keep at most `seconds`, and fade
    whatever was cut off."""
    on = np.nonzero(np.abs(x) > 0.02 * np.abs(x).max())[0]
    x = x[on[0]:on[-1] + 1]
    n = int(seconds * SR)
    chopped = len(x) > n
    x = x[:n].copy()
    k = SR // 1000
    x[:k] *= np.linspace(0, 1, k)
    m = min(len(x), int(len(x) * 0.3) if chopped else SR // 200)
    x[-m:] *= np.linspace(1, 0, m)
    return x


def level(x, rms_db, peak):
    """Bring x to a loudness, but never past the peak limit."""
    x = x - x.mean()
    loud = x[np.abs(x) > 0.02 * np.abs(x).max()]
    gain = 10 ** (rms_db / 20.0) / np.sqrt(np.mean(loud ** 2))
    return x * min(gain, peak / np.abs(x).max())


def seal(y, rate):
    """Spread any step between a loop's end and its start over 4 ms."""
    n = rate // 250
    y = y.copy()
    y[-n:] += (y[0] - y[-1]) * np.linspace(0, 1, n)
    return y


def fx_count():
    """The 3, 2, 1 before a round: one plain, round note, nothing like the
    round_start jingle."""
    n = len(t_of(0.12))
    f = 880.0                              # A5
    x = sine(np.full(n, f), n) * 0.8 + pulse(np.full(n, f), n, 0.5) * 0.2
    return x * env(n, 0.004, release=0.035)


def fx_kick():
    """A boot and the bomb sliding off: a short thud, then a rising note."""
    n = len(t_of(0.04))
    thud = sine(np.linspace(330.0, 170.0, n), n) * env(n, 0.001, 0.015)
    n = len(t_of(0.09))
    f = np.linspace(420.0, 960.0, n)
    slide = (sine(f, n) * 0.75 + pulse(f, n, 0.5) * 0.25) * env(n, 0.006, 0.04) * 0.6
    return np.concatenate([thud, slide])


def fx_whistle():
    """A soft slide down, as of something that has just gone past."""
    n = len(t_of(0.22))
    f = np.linspace(2100.0, 1100.0, n)
    return sine(f, n) * env(n, attack=0.02, release=0.09)


def speed(x, k):
    """x played k times as fast: higher and shorter, or lower and longer."""
    return x if k == 1.0 else np.interp(np.arange(0, len(x) - 1, k), np.arange(len(x)), x)


# the sounds synthesised here; all others are recordings
MADE = {None: fx_count, "kick": fx_kick, "whistle": fx_whistle}


def decimate(x, rate, loop=False):
    factor = SR // rate
    if loop:                      # filter around the seam
        pad = 4096
        y = lowpass(np.concatenate([x[-pad:], x, x[:pad]]), rate * 0.45, 511)[pad:pad + len(x)]
    else:
        y = lowpass(x, rate * 0.45, 511)
    return y[::factor]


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
    for name, (source, seconds, loud, peak, *rate) in EFFECTS.items():
        x = MADE[source]() if source in MADE else load(source)
        x = cut(speed(x, rate[0] if rate else 1.0), seconds)
        write_wav(os.path.join(SFX, "sdl", name + ".wav"),
                  decimate(level(x, loud, peak), 22050), 22050, 16)
        # the classic Macs' speakers have no bass to give and want level
        x = highpass(x, 150.0)
        for rate, d in ((22050, "22k"), (11025, "11k")):
            y = level(decimate(x, rate), loud + 1.5, min(0.99, peak * 1.2))
            y[-24:] *= np.linspace(1, 0, 24)
            write_wav(os.path.join(SFX, "classic", d, name + ".wav"), y, rate, 8)
    title = load(TITLE)
    for name, x in (("mus_title", title), ("mus_game", load(GAME))):
        y = seal(level(decimate(x, 22050, True), -16, 0.70), 22050)
        write_wav(os.path.join(SFX, "sdl", name + ".wav"), y, 22050, 16)
    half = highpass(title[:len(title) // 2], 180.0, True)     # four bars
    y = seal(level(decimate(half, 11025, True), -13, 0.95), 11025)
    write_wav(os.path.join(SFX, "classic", "11k", "mus_title.wav"), y, 11025, 8)


if __name__ == "__main__":
    main()
