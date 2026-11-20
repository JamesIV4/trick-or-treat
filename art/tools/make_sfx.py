"""Renders the game's sound effects with the FM synth (fm_synth.py) into game/assets/sfx/*.wav.

Style target: early-90s AdLib platformer collectibles (Commander Keen 4/5 era): two-operator FM
instruments, pitch stepped at 140 Hz, staccato "ladder" pickups that ring like bells, glassy
sparkles, boingy sweeps. All instruments and note patterns here are original.
Run: python art/tools/make_sfx.py
"""
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import fm_synth as F  # noqa: E402

OUT = Path(__file__).resolve().parents[2] / "game" / "assets" / "sfx"
PER = int(round(F.RATE * F.TICK))

# ---------------------------------------------------------------- instruments (original)
PING = F.Inst(0x02, 0x41, 0xC4, 0x06, 0xD6, 0xF5, 0xE9, 0xF9)  # bright ringing bell
GLASS = F.Inst(0x45, 0xC2, 0x04, 0x02, 0xF8, 0xF7, 0xE8, 0xC9)  # glassy sparkle
ORGAN = F.Inst(0x22, 0x21, 0x14, 0x02, 0x96, 0xA6, 0x6F, 0x4F, feedback=3)  # warm sweep
BOING = F.Inst(0x01, 0x12, 0x26, 0x00, 0xE2, 0xF2, 0x84, 0xA6)  # springy body
HOP = F.Inst(0x03, 0x11, 0x1C, 0x00, 0xF5, 0xF3, 0x27, 0xF8)  # jump
THUMP = F.Inst(0x01, 0x01, 0x0C, 0x00, 0xFF, 0xF4, 0x0F, 0xF5, m_wave=1)
STEP = F.Inst(0x02, 0x12, 0x4A, 0x04, 0x92, 0x64, 0x54, 0x7C)
BELL = F.Inst(0x07, 0x02, 0x0E, 0x02, 0xF4, 0xF2, 0x55, 0x54)  # inharmonic door chime
CRUNCH = F.Inst(0x0F, 0x01, 0x00, 0x00, 0xFF, 0xF6, 0x0A, 0x08, m_wave=2, feedback=6)
CHIME = F.Inst(0x02, 0x01, 0x28, 0x00, 0xC6, 0xC4, 0x36, 0x24)  # soft music-box chime: low FM index, long fade
# Doorbell chime bar: a bright metallic strike (x4 modulator dying away fast) over a nearly pure tone
# that rings on.
CHIME_BAR = F.Inst(0x04, 0x01, 0x1C, 0x00, 0xE6, 0xE2, 0x36, 0x14)


def seq(inst, items, legato=True, tail=0.35):
    """items: list of (midi or 0 for a rest, ticks). Consecutive notes keep the key down (pitch
    steps like the 140 Hz sound-effect players); a rest is a key-off."""
    freq, gate = [], []
    last = 60.0
    for midi, ticks in items:
        f = F.note_freq(midi) if midi else F.note_freq(last)
        if midi:
            last = midi
        freq += [f] * (ticks * PER)
        gate += [1 if midi else 0] * (ticks * PER)
    freq += [F.note_freq(last)] * int(tail * F.RATE)
    gate += [0] * int(tail * F.RATE)
    return F.render_voice(inst, np.array(freq), np.array(gate, dtype=np.int8))


def glide(m0, m1, ticks):
    return [(m0 + (m1 - m0) * i / max(ticks - 1, 1), 1) for i in range(ticks)]


def mix(*parts, gap=0.0):
    out = np.zeros(0)
    for p in parts:
        out = np.concatenate([out, p, np.zeros(int(gap * F.RATE))])
    return out


def layer(*parts):
    """Plays parts at the same time (mix() plays them one after another)."""
    n = max(len(p) for p in parts)
    out = np.zeros(n)
    for p in parts:
        out[: len(p)] += p
    return out


def crackle(ticks, lo, hi, seed):
    rng = np.random.default_rng(seed)
    items = []
    for _ in range(ticks):
        items.append((int(rng.integers(lo, hi)), 1) if rng.random() < 0.6 else (0, 1))
    return items


def whoosh(seconds=0.24, f0=500.0, f1=1700.0, seed=5, attack=0.25, q=1.6):
    """A soft airy swoosh: white noise through a resonant band-pass that sweeps up, swelling in
    and fading out (a wing beat)."""
    rng = np.random.default_rng(seed)
    n = int(seconds * F.RATE)
    noise = rng.standard_normal(n)
    out = np.zeros(n)
    lo = bp = 0.0
    for i in range(n):
        t = i / n
        f = f0 * (f1 / f0) ** t
        g = 2.0 * np.sin(np.pi * f / F.RATE)
        hp = noise[i] - lo - bp / q
        bp += g * hp
        lo += g * bp
        out[i] = bp
    t = np.linspace(0.0, 1.0, n)
    env = np.minimum(t / attack, 1.0) ** 1.5 * (1.0 - t) ** 1.8
    return out * env


def rumble(seconds=2.6):
    rng = np.random.default_rng(7)
    n = int(seconds * F.RATE)
    w = np.cumsum(rng.standard_normal(n))
    w -= np.convolve(w, np.ones(400) / 400, mode="same")
    t = np.linspace(0, 1, n)
    env = np.sin(np.pi * t) ** 1.5 * (0.7 + 0.3 * np.sin(t * 40))
    return w * env


# ================================================================ Defend Town Hall
# Brass for the wave calls and fanfares: 1:1 FM with feedback, so the brightness follows the
# loudness (a horn's "blat"); slow-ish attack and a little vibrato on both operators.
HORN = F.Inst(0x61, 0x61, 0x16, 0x00, 0x64, 0x74, 0x26, 0x16, feedback=4)
# A soft swelling pad (the sunrise): slow attack, gentle index.
PAD = F.Inst(0x61, 0x61, 0x1E, 0x00, 0x43, 0x43, 0x24, 0x15, feedback=2)


def secs(t):
    return int(round(t * F.RATE))


def norm(x):
    return x / max(np.max(np.abs(x)), 1e-9)


def at(t, x):
    """x delayed by t seconds (for layer())."""
    return np.concatenate([np.zeros(secs(t)), x])


def shift(items, d):
    """A seq() note list transposed by d semitones."""
    return [(m + d if m else 0, n) for m, n in items]


def env_perc(n, attack=0.003, decay=0.08):
    t = np.arange(n) / F.RATE
    return np.minimum(t / max(attack, 1e-4), 1.0) * np.exp(-t / decay)


def svf_bp(x, f, q=1.0):
    """State-variable band-pass; f may be a per-sample array (a sweep)."""
    f = np.broadcast_to(np.asarray(f, dtype=np.float64), x.shape)
    g = 2.0 * np.sin(np.pi * np.minimum(f, F.RATE / 7.0) / F.RATE)
    out = np.empty_like(x)
    lo = bp = 0.0
    for i in range(len(x)):
        hp = x[i] - lo - bp / q
        bp += g[i] * hp
        lo += g[i] * bp
        out[i] = bp
    return out


def noise_hit(seconds, f0, q=1.0, decay=0.05, attack=0.002, f1=None, seed=1):
    """A percussive burst of band-passed noise (clicks, knocks, thuds, splats), peak 1."""
    n = secs(seconds)
    x = np.random.default_rng(seed).standard_normal(n)
    f = f0 if f1 is None else f0 * (f1 / f0) ** (np.arange(n) / n)
    return norm(svf_bp(x, f, q) * env_perc(n, attack, decay))


def chop(x, seg=0.004, duty=0.55, seed=1):
    """Gates x on and off in short random segments: crackle, sputter, crunch."""
    rng = np.random.default_rng(seed)
    k = secs(seg)
    g = np.repeat((rng.random(len(x) // k + 1) < duty).astype(float), k)[: len(x)]
    return x * np.convolve(g, np.ones(24) / 24, mode="same")


def wobble(n, rate, seed, depth=1.0):
    """Smooth random motion, -depth..depth, changing about `rate` times a second."""
    rng = np.random.default_rng(seed)
    pts = rng.uniform(-1, 1, int(n / F.RATE * rate) + 2)
    return np.interp(np.arange(n), np.linspace(0, n, len(pts)), pts) * depth


def osc(freq):
    return np.sin(2 * np.pi * np.cumsum(freq) / F.RATE)


def held(inst, freq, hold):
    """An FM voice following a per-sample frequency contour, key held for `hold` seconds."""
    gate = np.zeros(len(freq), dtype=np.int8)
    gate[: secs(hold)] = 1
    return F.render_voice(inst, np.asarray(freq, dtype=np.float64), gate)


def fold_loop(x, seconds):
    """Wraps everything past the loop length back onto the start, so a ringing tail carries on
    into the next pass instead of being cut: the loop is seamless by construction."""
    n = secs(seconds)
    out = np.zeros(n)
    for k in range(0, len(x), n):
        part = x[k:k + n]
        out[: len(part)] += part
    return out


def loop_noise(seconds, lo, hi, seed):
    """Band-limited noise that loops seamlessly: shaped in the frequency domain, so it is periodic."""
    n = secs(seconds)
    spec = np.fft.rfft(np.random.default_rng(seed).standard_normal(n))
    fr = np.fft.rfftfreq(n, 1.0 / F.RATE)
    spec *= np.exp(-0.5 * ((np.log(np.maximum(fr, 1.0)) - np.log(np.sqrt(lo * hi))) / (0.5 * np.log(hi / lo))) ** 2)
    return norm(np.fft.irfft(spec, n))


def vocal(f0, formants, amp, breath=0.04, seed=3):
    """A small formant voice: a band-limited buzz at pitch f0 (per sample) through band-passes at
    (freq, q, gain) formants (freq may be an array, for a consonant opening into a vowel)."""
    n = len(f0)
    ph = 2 * np.pi * np.cumsum(f0) / F.RATE
    src = np.zeros(n)
    for k in range(1, int(6000 / np.min(f0)) + 1):
        src += np.where(k * f0 < 6000, np.sin(k * ph) / k, 0.0)
    src += breath * np.random.default_rng(seed).standard_normal(n)
    out = np.zeros(n)
    for f, q, g in formants:
        out += g * norm(svf_bp(src, f, q))
    return out * amp


def contour(n, points):
    """A per-sample curve through (seconds, value) points."""
    ts, vs = zip(*points)
    return np.interp(np.arange(n) / F.RATE, ts, vs)


# ---------------------------------------------------------------- defenses
def def_sell():
    # Coins tumbling out: bright pings with an inharmonic metal edge, quickening and falling.
    parts = [whoosh(0.2, 2000.0, 800.0, seed=103, attack=0.2, q=1.0) * 0.2]
    for k, (t, m) in enumerate(zip((0.0, 0.06, 0.11, 0.15, 0.19, 0.225, 0.26), (98, 95, 96, 93, 94, 91, 89))):
        clink = layer(seq(PING, [(m, 1)], tail=0.12), seq(BELL, [(m - 12, 1)], tail=0.1) * 0.3)
        parts.append(at(t, clink * (1.0 - 0.08 * k)))
    return layer(*parts)


def trap_click():
    # Click-clack: the catch lifting, then setting.
    return layer(noise_hit(0.02, 4200.0, q=4.0, decay=0.004, seed=111),
                 at(0.045, noise_hit(0.03, 3000.0, q=3.0, decay=0.007, seed=113)),
                 at(0.045, seq(GLASS, [(100, 1)], tail=0.05) * 0.2))


def trap_slam():
    # A heavy whack, the steel bar ringing, and the spring's "thwang" wobbling out.
    n = secs(0.45)
    t = np.arange(n) / F.RATE
    thwang = held(BOING, 260.0 * (1 + 0.12 * np.sin(2 * np.pi * 24 * t) * np.exp(-t / 0.12)), 0.05)
    return layer(seq(THUMP, glide(42, 22, 10), tail=0.15),
                 noise_hit(0.12, 1800.0, q=0.9, decay=0.03, seed=115) * 0.8,
                 thwang * 0.55,
                 seq(BELL, [(70, 3)], tail=0.25) * 0.3)


def trap_reset():
    # A ratchet winding the spring back, then the catch clacking home.
    parts = []
    for k, t in enumerate((0.0, 0.055, 0.105, 0.15, 0.19, 0.225)):
        parts.append(at(t, noise_hit(0.025, 2500.0 + 160 * k, q=3.0, decay=0.006, seed=120 + k) * (0.6 + 0.05 * k)))
    parts.append(at(0.3, noise_hit(0.05, 1500.0, q=2.0, decay=0.012, seed=127)))
    parts.append(at(0.3, seq(THUMP, glide(52, 46, 2), tail=0.06) * 0.4))
    return layer(*parts)


def goop_splat():
    # A wet splat with a few bubbles popping after it.
    return layer(noise_hit(0.25, 700.0, q=0.7, decay=0.06, f1=250.0, seed=131),
                 seq(THUMP, glide(44, 34, 4), tail=0.08) * 0.5,
                 at(0.03, seq(BOING, glide(64, 52, 3), tail=0.05)) * 0.4,
                 at(0.08, seq(BOING, glide(70, 58, 3), tail=0.05)) * 0.3,
                 at(0.14, seq(BOING, glide(67, 55, 3), tail=0.05)) * 0.22)


def spark_zap():
    # A crackling arc: a snap, gritty crackle and a short electric buzz.
    n = secs(0.24)
    t = np.arange(n) / F.RATE
    buzz = vocal(120.0 * (1 + 0.03 * wobble(n, 40, 141)), [(900.0, 1.2, 1.0)], np.exp(-t / 0.08), breath=0.0)
    return layer(noise_hit(0.02, 5000.0, q=1.5, decay=0.004, seed=143) * 0.6,
                 seq(CRUNCH, crackle(18, 80, 100, 31), tail=0.06) * 0.5,
                 chop(noise_hit(0.22, 3200.0, q=0.8, decay=0.08, seed=145), seed=147) * 0.5,
                 buzz * 0.5)


def mortar_burst():
    # A gumball shell bursting: a boom, then gumballs pinging about.
    parts = [seq(THUMP, glide(38, 20, 14), tail=0.2),
             seq(CRUNCH, [(m, 1) for m in (60, 54, 50, 46, 42, 38, 35)], tail=0.2) * 0.55,
             at(0.07, seq(GLASS, [(91, 2), (0, 1), (96, 3)], tail=0.15) * 0.3)]
    for k, (t, m) in enumerate(((0.08, 76), (0.14, 81), (0.2, 72), (0.27, 79), (0.34, 74))):
        parts.append(at(t, seq(BOING, glide(m - 5, m, 3), tail=0.05) * (0.3 - 0.04 * k)))
    return layer(*parts)


def moonbeam_hum():
    # A seamless 2 s loop: an A major shimmer whose partials all fit whole cycles in the loop, with
    # slow beating pairs, a 4 Hz tremolo, and airy loop-safe noise sparkle on top.
    T = 2.0
    n = secs(T)
    t = np.arange(n) / F.RATE
    y = np.zeros(n)
    for f, a in ((440.0, 0.35), (880.0, 0.5), (881.0, 0.3), (1108.5, 0.3), (1318.5, 0.35), (1319.5, 0.2), (1760.0, 0.12)):
        y += a * np.sin(2 * np.pi * f * t)
    y *= 1.0 + 0.22 * np.sin(2 * np.pi * 4.0 * t)
    y = norm(y) + 0.18 * loop_noise(T, 3000.0, 8000.0, 151) * (0.6 + 0.4 * np.sin(2 * np.pi * 1.5 * t))
    return y


def taffy_squelch():
    # Sticky, stretchy and wet: a bubbling band of noise sweeping down over a sagging tone.
    n = secs(0.34)
    t = np.arange(n) / F.RATE
    wet = noise_hit(0.34, 1300.0, q=3.0, decay=0.12, attack=0.02, f1=380.0, seed=161) * (0.6 + 0.4 * np.sin(2 * np.pi * 26 * t))
    tone = held(BOING, 200.0 * (1 - 0.3 * t / t[-1]) * (1 + 0.05 * np.sin(2 * np.pi * 22 * t)), 0.18)
    return layer(wet, tone * 0.5)


def boing_pad():
    # The Boing Pad: "boy-oy-oing", a quick rise then a springy wobble dying away.
    n = secs(0.6)
    t = np.arange(n) / F.RATE
    midi = 45 + 17 * np.minimum(t / 0.1, 1.0) + 0.6 * np.sin(2 * np.pi * 12 * t) * np.exp(-t / 0.25) * np.minimum(t / 0.1, 1.0)
    return layer(held(BOING, F.note_freq(midi), 0.35), seq(HOP, glide(50, 62, 5), tail=0.05) * 0.4)


def mine_boom():
    # A pumpkin mine: a cork-like pop, then a round boom and pumpkin bits splatting.
    return layer(seq(BOING, glide(62, 86, 4), tail=0.04) * 0.7,
                 at(0.05, seq(THUMP, glide(36, 15, 22), tail=0.25)),
                 at(0.05, seq(CRUNCH, [(m, 1) for m in (52, 46, 49, 40, 44, 35, 38, 30, 33, 28)], tail=0.3) * 0.6),
                 at(0.05, noise_hit(0.6, 160.0, q=0.6, decay=0.18, seed=171) * 0.8),
                 at(0.12, noise_hit(0.2, 600.0, q=1.0, decay=0.05, f1=300.0, seed=173) * 0.3))


def boo_shout():
    # A cartoony "BOO!": lips pop (formants opening from closed), the pitch jumps up, holds with a
    # wobble and sags at the end; /u/ formants for the vowel, doubled for a goofy fullness.
    n = secs(0.55)
    t = np.arange(n) / F.RATE
    pitch = contour(n, [(0, 210), (0.06, 300), (0.3, 285), (0.55, 190)]) * (1 + 0.025 * np.sin(2 * np.pi * 5.5 * t))
    f1 = contour(n, [(0, 180), (0.05, 340), (0.55, 320)])
    f2 = contour(n, [(0, 500), (0.06, 820), (0.55, 760)])
    amp = np.minimum(np.maximum(t - 0.012, 0) / 0.012, 1.0) * contour(n, [(0, 1.0), (0.08, 1.0), (0.18, 0.8), (0.38, 0.75), (0.55, 0.0)])
    form = [(f1, 5.0, 1.0), (f2, 6.0, 0.55), (2300.0, 8.0, 0.18), (3200.0, 9.0, 0.08)]
    voice = vocal(pitch, form, amp, breath=0.05, seed=181)
    double = vocal(pitch * 1.012, form, amp, breath=0.05, seed=183)
    return layer(noise_hit(0.03, 300.0, q=1.0, decay=0.01, seed=185) * 0.35, at(0.01, voice), at(0.022, double * 0.6))


def barricade_chew():
    # Three crunchy bites into hay and wood.
    parts = []
    for k, t in enumerate((0.0, 0.11, 0.23)):
        bite = layer(chop(noise_hit(0.07, 1900.0 - 150 * k, q=0.9, decay=0.025, seed=191 + k), 0.003, 0.6, seed=195 + k),
                     seq(CRUNCH, [(48 + 2 * k, 1), (44, 1)], tail=0.04) * 0.4)
        parts.append(at(t, bite * (1.0 - 0.12 * k)))
    return layer(*parts)


def barricade_break():
    # A crack, the pile collapsing with a thump, straw flying and a few planks clattering.
    parts = [noise_hit(0.08, 2200.0, q=0.8, decay=0.02, seed=201),
             seq(CRUNCH, [(m, 1) for m in (64, 58, 61, 52, 55, 47, 50, 42, 45, 38)], tail=0.3) * 0.7,
             at(0.08, seq(THUMP, glide(42, 26, 10), tail=0.2)) * 0.8,
             at(0.05, whoosh(0.45, 1800.0, 600.0, seed=203, attack=0.1, q=0.8)) * 0.35]
    for k, (t, f) in enumerate(((0.16, 900.0), (0.23, 1300.0), (0.31, 700.0), (0.4, 1100.0))):
        parts.append(at(t, noise_hit(0.04, f, q=4.0, decay=0.015, seed=205 + k) * (0.35 - 0.05 * k)))
    return layer(*parts)


def turret_jam():
    # Gummed up: the firing sputters and slows, falls in pitch, and ends in a sticky blorp.
    parts = []
    for k, (t, m) in enumerate(((0.0, 62), (0.07, 58), (0.16, 53), (0.28, 47))):
        parts.append(at(t, seq(HOP, glide(m, m + 6, 3), tail=0.03) * (0.8 - 0.12 * k)))
    parts.append(at(0.38, noise_hit(0.2, 500.0, q=2.0, decay=0.06, f1=250.0, seed=211) * 0.5))
    parts.append(at(0.38, seq(BOING, glide(48, 40, 6), tail=0.08) * 0.5))
    return layer(*parts)


# ---------------------------------------------------------------- the hall
def hall_bell():
    # The big stun bell: a deep strike with a detuned pair beating slowly, a bright upper bell and
    # the clapper's knock.
    return layer(seq(BELL, [(43, 30)], tail=2.2),
                 seq(BELL, [(43.07, 30)], tail=2.2) * 0.8,
                 seq(CHIME_BAR, [(55, 20)], tail=1.8) * 0.45,
                 seq(THUMP, glide(36, 28, 6), tail=0.2) * 0.6,
                 noise_hit(0.05, 2500.0, q=1.2, decay=0.01, seed=221) * 0.3)


def hall_alarm():
    # A slow alarm bell, a seamless 2.4 s loop: two strikes, the second softer; each ring folds
    # round into the next pass.
    strike = layer(seq(BELL, [(69, 8)], tail=1.8), seq(CHIME_BAR, [(81, 6)], tail=1.2) * 0.35)
    return fold_loop(layer(strike, at(1.2, strike * 0.8)), 2.4)


def creak(seconds, rate0, rate1, res, seed):
    """Wood creak: a stick-slip pulse train (its rate wandering) exciting a few wood resonances."""
    n = secs(seconds)
    t = np.arange(n) / F.RATE
    rate = rate0 * (rate1 / rate0) ** (t / seconds) * (1 + 0.3 * wobble(n, 12, seed))
    ph = np.cumsum(rate) / F.RATE
    imp = np.diff(np.floor(ph), prepend=0.0) * np.random.default_rng(seed).uniform(0.6, 1.0, n)
    kt = np.arange(secs(0.03)) / F.RATE
    kernel = sum(w * np.exp(-kt / 0.006) * np.sin(2 * np.pi * f * kt) for f, w in zip(res, (1.0, 0.6, 0.3)))
    swell = np.sin(np.pi * np.minimum(t / seconds, 1.0)) ** 0.7
    return norm(np.convolve(imp, kernel)[:n] * swell)


def hall_door():
    # The double doors: two creaks (the second door a little after, lower), then one bumps the wall.
    return layer(creak(0.9, 35.0, 70.0, (420.0, 950.0, 1900.0), 231),
                 at(0.18, creak(0.8, 50.0, 28.0, (360.0, 780.0, 1700.0), 233) * 0.8),
                 at(0.95, seq(THUMP, glide(44, 36, 4), tail=0.12) * 0.5),
                 at(0.95, noise_hit(0.05, 600.0, q=2.0, decay=0.015, seed=235) * 0.4))


# ---------------------------------------------------------------- waves
WAVE_HORN = glide(45, 50, 8) + [(50, 60)] + glide(50, 57, 10) + [(57, 70)] + glide(57, 56.4, 20)


def wave_start():
    # A spooky horn call: a low scoop up to a held note, a fifth higher, sagging at the end; a
    # slightly sharp second horn and an octave below make it eerie, over a breath of wind.
    return layer(seq(HORN, WAVE_HORN, tail=0.5),
                 seq(HORN, shift(WAVE_HORN, 0.12), tail=0.5) * 0.55,
                 seq(HORN, shift(WAVE_HORN, -12), tail=0.5) * 0.5,
                 whoosh(1.6, 300.0, 700.0, seed=241, attack=0.4, q=0.7) * 0.2)


def night_won():
    # Sunrise: a pad swells, the horn climbs and holds high, sparkles and a bell crown it.
    tune = [(67, 10), (0, 2), (72, 10), (0, 2), (76, 10), (0, 2), (79, 30), (0, 4), (76, 8), (0, 1), (79, 8), (0, 1), (84, 130)]
    sparkle = [(96, 2), (0, 1), (100, 2), (0, 1), (103, 2), (0, 1), (100, 2), (0, 1), (103, 2), (0, 1), (108, 8)]
    return layer(seq(PAD, [(60, 330)], tail=0.9) * 0.4, seq(PAD, [(64, 330)], tail=0.9) * 0.3, seq(PAD, [(67, 330)], tail=0.9) * 0.3,
                 at(0.55, seq(HORN, tune, tail=0.8)),
                 at(0.55, seq(HORN, shift(tune, -12), tail=0.8) * 0.35),
                 at(1.95, seq(GLASS, sparkle, tail=0.6) * 0.45),
                 at(1.95, seq(CHIME_BAR, [(84, 40)], tail=1.2) * 0.4))


def night_lost():
    # A sad trombone, kept cute: "wah wah wah waaah" (a plunger-style filter sweep on every note),
    # the last note wobbling and sagging, then a tiny "bwomp".
    notes = [(0.0, 0.3, 62), (0.34, 0.3, 61), (0.68, 0.3, 60), (1.02, 1.0, 59)]
    n = secs(2.4)
    freq = np.full(n, F.note_freq(62))
    gate = np.zeros(n, dtype=np.int8)
    retrig = np.zeros(n, dtype=np.int8)
    wah = np.full(n, 500.0)
    for t0, d, m in notes:
        a, b = secs(t0), secs(t0 + d)
        tt = np.arange(b - a) / F.RATE
        mm = m - 0.4 * np.exp(-tt / 0.03)  # a little slide up into each note
        if d > 0.5:
            mm = mm - 0.5 * (tt / d) ** 2 + 0.35 * np.sin(2 * np.pi * 5.5 * tt) * np.minimum(tt / 0.4, 1.0)
        freq[a:b] = F.note_freq(mm)
        freq[b:] = freq[b - 1]
        gate[a:b] = 1
        retrig[a] = 1
        wah[a:b] = 450.0 + 1000.0 * np.sin(np.pi * np.minimum(tt / min(d, 0.3), 1.0)) ** 1.5
    dry = F.render_voice(HORN, freq, gate, retrig)
    horn = 0.5 * dry + norm(svf_bp(dry, wah, 1.6))
    return layer(horn, at(2.1, seq(BOING, glide(50, 38, 6), tail=0.12) * 0.35))


def boss_arrive():
    # A deep rumble under a heavy hit and a tritone horn stinger (with a low bell).
    stab = [(45, 70)]
    return layer(norm(rumble(1.8)) * 0.5,
                 seq(THUMP, glide(30, 14, 20), tail=0.4),
                 at(0.12, seq(HORN, stab, tail=1.3) * 0.6),
                 at(0.12, seq(HORN, shift(stab, 6), tail=1.3) * 0.5),
                 at(0.12, seq(HORN, shift(stab, 12), tail=1.3) * 0.35),
                 at(0.12, seq(BELL, [(38, 20)], tail=1.6) * 0.5))


def flag_start():
    # The start flag: a cloth snap, fluttering, and a rising whoosh.
    n = secs(0.4)
    t = np.arange(n) / F.RATE
    flutter = noise_hit(0.4, 900.0, q=0.8, decay=0.18, attack=0.01, seed=251) * np.clip(0.5 + 0.8 * np.sin(2 * np.pi * (16 * t + 0.5 * wobble(n, 8, 253))), 0, 1)
    return layer(noise_hit(0.06, 600.0, q=1.2, decay=0.02, seed=255) * 0.7, flutter * 0.6,
                 at(0.1, whoosh(0.4, 400.0, 2200.0, seed=257, attack=0.35, q=1.2) * 0.8))


# ---------------------------------------------------------------- helpers
def helper_yelp():
    # A startled "eep!": a child's voice jumping up an octave in a blink, on /i/ formants.
    n = secs(0.22)
    t = np.arange(n) / F.RATE
    pitch = contour(n, [(0, 520), (0.035, 950), (0.22, 780)])
    amp = np.minimum(t / 0.006, 1.0) * contour(n, [(0, 1.0), (0.07, 1.0), (0.22, 0.0)])
    return vocal(pitch, [(400.0, 5.0, 1.0), (2700.0, 8.0, 0.6), (3400.0, 10.0, 0.3)], amp, breath=0.06, seed=261)


def whistle():
    # A two-note "come here" whistle: a short note, then a higher one sliding in, with a breathy edge.
    n = secs(0.66)
    t = np.arange(n) / F.RATE
    midi = contour(n, [(0, 84), (0.03, 88), (0.19, 88), (0.22, 88), (0.27, 93), (0.55, 93), (0.66, 92.6)])
    midi = midi + 0.15 * np.sin(2 * np.pi * 6 * t) * (t > 0.3)
    f = F.note_freq(midi)
    amp = np.clip(np.minimum(t / 0.015, (0.19 - t) / 0.03), 0, 1) + np.clip(np.minimum((t - 0.22) / 0.02, (0.64 - t) / 0.06), 0, 1)
    tone = osc(f) * amp
    breath = norm(svf_bp(np.random.default_rng(271).standard_normal(n), f, 6.0)) * amp
    return tone + 0.12 * breath


def helper_bank():
    # Candy poured into the hall's box: a dense patter of little ticks thinning out, a rustle, a
    # soft box thump and a couple of happy plinks.
    rng = np.random.default_rng(281)
    parts = [seq(THUMP, glide(48, 40, 3), tail=0.06) * 0.4, whoosh(0.6, 2500.0, 1500.0, seed=283, attack=0.2, q=0.7) * 0.15]
    for k in range(26):
        t = 0.55 * (k / 26) ** 1.6 + rng.uniform(0, 0.015)
        parts.append(at(t, noise_hit(0.03, rng.uniform(1500, 3200), q=6.0, decay=0.008, seed=290 + k) * rng.uniform(0.5, 1.0) * (1 - 0.5 * k / 26)))
    parts.append(at(0.5, seq(PING, [(84, 2), (0, 1), (91, 4)], tail=0.25) * 0.45))
    return layer(*parts)


# ---------------------------------------------------------------- heavy footfalls
def stomp_big():
    return layer(seq(THUMP, glide(36, 24, 7), tail=0.12), noise_hit(0.18, 220.0, q=0.8, decay=0.05, seed=321) * 0.7,
                 noise_hit(0.12, 420.0, q=0.9, decay=0.03, seed=325) * 0.55, noise_hit(0.08, 1400.0, q=1.0, decay=0.015, seed=323) * 0.25)


def stomp_huge():
    return layer(seq(THUMP, glide(32, 18, 11), tail=0.18), noise_hit(0.3, 160.0, q=0.7, decay=0.08, seed=331) * 0.8, noise_hit(0.16, 340.0, q=0.9, decay=0.04, seed=337) * 0.6,
                 at(0.02, chop(noise_hit(0.25, 2200.0, q=1.2, decay=0.06, seed=333), 0.006, 0.5, seed=335) * 0.15),
                 seq(CRUNCH, [(40, 1), (36, 1), (33, 1)], tail=0.1) * 0.25)


def boss_step():
    # Very deep, but with a 300 Hz body thud and a debris rattle so it still reads on small speakers.
    return layer(seq(THUMP, glide(30, 13, 20), tail=0.35), noise_hit(0.7, 110.0, q=0.6, decay=0.2, seed=341) * 0.9,
                 noise_hit(0.4, 300.0, q=0.8, decay=0.07, seed=343) * 0.8,
                 at(0.03, chop(noise_hit(0.5, 2400.0, q=1.5, decay=0.15, seed=345), 0.007, 0.45, seed=347) * 0.2),
                 seq(CRUNCH, [(36, 1), (33, 1), (30, 1), (28, 1)], tail=0.15) * 0.3)


SOUNDS = {
    # Pickups: staccato bell ladders.
    "candy": lambda: seq(PING, [(74, 3), (0, 1), (78, 3), (0, 2), (81, 5)]),
    "chocolate": lambda: seq(PING, [(74, 3), (0, 1), (78, 3), (0, 1), (81, 3), (0, 2), (86, 7)]),
    "lollipop": lambda: seq(GLASS, [(84, 1), (85, 1), (86, 1), (0, 1), (88, 1), (89, 1), (90, 2), (0, 1), (92, 2), (93, 3), (95, 6)]),
    "golden": lambda: mix(seq(ORGAN, glide(60, 84, 44), tail=0.05),
                          seq(GLASS, [(96, 2), (0, 2), (91, 2), (0, 2), (96, 2), (0, 2), (100, 8)])),
    # A candy run: two quick soft chime notes, a fifth up (short: it plays often).
    "combo": lambda: seq(CHIME, [(79, 2), (0, 1), (84, 4)], tail=0.18),
    "treats": lambda: seq(GLASS, [(96, 2), (0, 1), (93, 2), (0, 1), (91, 2), (0, 1), (88, 2), (0, 1), (86, 2), (0, 1), (91, 2), (95, 2), (98, 6)]),
    # Movement.
    "jump": lambda: seq(HOP, glide(46, 40, 6) + glide(40, 64, 14), tail=0.15),
    # Double jump: a wing flap. A quick, full downstroke of air (a sharp swell, sweeping down, so it
    # reads as a beat rather than a breeze) and a smaller second beat just after.
    "flap": lambda: layer(whoosh(0.16, 1400.0, 380.0, seed=5, attack=0.12, q=1.1),
                           np.concatenate([np.zeros(int(0.1 * F.RATE)), whoosh(0.13, 1200.0, 420.0, seed=9, attack=0.15, q=1.1) * 0.55])),
    "bounce": lambda: seq(BOING, glide(62, 36, 11) + glide(36, 70, 13), tail=0.2),
    "land": lambda: seq(THUMP, glide(40, 24, 9), tail=0.1),
    "pound": lambda: mix(seq(CRUNCH, [(m, 1) for m in (52, 40, 47, 35, 44, 31, 38, 28, 33, 26)], tail=0.25)),
    "step_a": lambda: seq(STEP, [(55, 3)], tail=0.08),
    "step_b": lambda: seq(STEP, [(48, 4)], tail=0.08),
    # House events.
    # Ding-dong: a high chime bar, then one a major third lower while the first still rings.
    "doorbell": lambda: layer(seq(CHIME_BAR, [(76, 70)], tail=0.9),
                             seq(CHIME_BAR, [(0, 62), (72, 110)], tail=1.2)),
    "cleared": lambda: seq(ORGAN, [(72, 7), (0, 1), (76, 7), (0, 1), (79, 7), (0, 3), (76, 5), (0, 1), (79, 4), (84, 16)], tail=0.6),
    "night_bell": lambda: mix(*[seq(BELL, [(50, 50)], tail=0.4) for _ in range(3)]),
    "thunder": rumble,
    # Combat.
    "fire": lambda: layer(seq(HOP, glide(50, 78, 7), tail=0.08), seq(CRUNCH, [(m, 1) for m in (72, 68, 64, 61, 58, 55)], tail=0.1) * 0.5),
    "blast": lambda: layer(seq(THUMP, glide(38, 18, 16), tail=0.2), seq(CRUNCH, [(m, 1) for m in (56, 50, 46, 42, 38, 35, 32, 30, 28)], tail=0.3) * 0.7),
    "hit": lambda: seq(BOING, glide(72, 58, 4), tail=0.08),
    "hit_kill": lambda: layer(seq(BOING, glide(55, 82, 5), tail=0.05), seq(GLASS, [(0, 3), (91, 2), (96, 4)], tail=0.2)),
    "fizzle": lambda: seq(CRUNCH, [(62, 1), (57, 1), (53, 2)], tail=0.08),
    "hurt": lambda: layer(seq(ORGAN, glide(76, 50, 10), tail=0.1), seq(THUMP, [(36, 3)], tail=0.1) * 0.6),
    "spill": lambda: seq(GLASS, [(96, 1), (0, 1), (93, 1), (0, 1), (91, 1), (0, 1), (88, 1), (0, 1), (86, 1), (0, 1), (84, 1), (0, 1), (81, 2)], tail=0.2),
    "telegraph": lambda: seq(PING, [(86, 1), (0, 1), (86, 1)], tail=0.1),
    "monster_pop": lambda: layer(seq(BOING, glide(55, 80, 6), tail=0.05), seq(GLASS, [(0, 4), (91, 3)], tail=0.2)),
    "nest_break": lambda: layer(seq(CRUNCH, [(m, 1) for m in (60, 55, 58, 50, 53, 45, 48, 40, 43, 36, 38, 32)], tail=0.3),
                                seq(ORGAN, [(0, 6), (67, 3), (71, 3), (74, 8)], tail=0.4) * 0.8),
    "vine_burn": lambda: layer(seq(CRUNCH, crackle(22, 62, 84, 3), tail=0.15) * 0.8, seq(ORGAN, glide(55, 43, 18), tail=0.2) * 0.5),
    "throw": lambda: seq(HOP, glide(60, 74, 5), tail=0.06),
    "puff": lambda: layer(seq(GLASS, [(60, 2), (55, 3)], tail=0.15), seq(CRUNCH, [(70, 1), (66, 1), (62, 1)], tail=0.1) * 0.4),
    "spawn": lambda: seq(ORGAN, glide(40, 52, 6) + glide(52, 46, 4), tail=0.15),
    # Progress and menus.
    "freed": lambda: layer(seq(ORGAN, [(72, 5), (0, 1), (76, 5), (0, 1), (79, 5), (0, 1), (84, 8), (0, 2), (79, 4), (0, 1), (84, 16)], tail=0.6),
                           seq(GLASS, [(0, 30), (96, 2), (0, 2), (100, 2), (0, 2), (103, 6)], tail=0.4) * 0.7),
    "menu": lambda: seq(PING, [(79, 2), (86, 3)], tail=0.15),
    "denied": lambda: seq(THUMP, [(40, 4), (0, 1), (36, 6)], tail=0.1),
    "purchase": lambda: layer(seq(PING, [(86, 2), (0, 1), (91, 2), (0, 1), (98, 6)], tail=0.3), seq(GLASS, [(0, 6), (103, 6)], tail=0.3) * 0.6),
    "teleport": lambda: layer(seq(GLASS, glide(72, 108, 22), tail=0.2), seq(ORGAN, glide(48, 60, 22), tail=0.3) * 0.6),
    # The Pumpkin Cruiser.
    "car_summon": lambda: layer(seq(GLASS, glide(84, 100, 10), tail=0.1), seq(HOP, [(0, 10), (76, 3), (0, 2), (76, 3)], tail=0.15)),
    "car_on": lambda: layer(seq(HOP, [(64, 2), (71, 3)], tail=0.05), seq(ORGAN, glide(36, 50, 12), tail=0.2) * 0.7),
    "car_off": lambda: seq(ORGAN, glide(50, 32, 12), tail=0.15),
    "car_bump": lambda: seq(BOING, glide(52, 40, 4), tail=0.1),
    # ---- Defend Town Hall: placing and managing defenses.
    # A poof and a thunk: the defense landing.
    "def_place": lambda: layer(seq(THUMP, glide(46, 30, 8), tail=0.12), whoosh(0.28, 1100.0, 350.0, seed=101, attack=0.06, q=0.8) * 0.55, seq(GLASS, [(0, 4), (93, 2)], tail=0.15) * 0.2),
    # A rising chime-bar arpeggio with a sparkle sweeping up behind it.
    "def_upgrade": lambda: layer(seq(CHIME_BAR, [(72, 3), (0, 1), (76, 3), (0, 1), (79, 3), (0, 1), (84, 10)], tail=0.5), seq(GLASS, glide(84, 103, 16), tail=0.2) * 0.3, at(0.1, whoosh(0.3, 600.0, 2400.0, seed=105, attack=0.6, q=1.2)) * 0.2),
    # Coins tumbling out.
    "def_sell": lambda: def_sell(),
    # A soft bonk: the ghost can't go there.
    "def_invalid": lambda: layer(seq(BOING, glide(52, 45, 5), tail=0.1), seq(THUMP, [(36, 3)], tail=0.08) * 0.5),
    # ---- Turrets and traps.
    # A small fireball pop (quiet and short: it repeats fast).
    "blaster_shot": lambda: layer(seq(HOP, glide(57, 76, 4), tail=0.05), seq(CRUNCH, [(74, 1), (68, 1), (63, 1)], tail=0.05) * 0.35),
    "trap_click": lambda: trap_click(),
    "trap_slam": lambda: trap_slam(),
    "trap_reset": lambda: trap_reset(),
    # A bloop arcing up with a little air.
    "goop_lob": lambda: layer(seq(BOING, glide(46, 68, 9), tail=0.08), whoosh(0.3, 350.0, 1100.0, seed=123, attack=0.3, q=1.0) * 0.35),
    "goop_splat": lambda: goop_splat(),
    "spark_zap": lambda: spark_zap(),
    # A tube "thoomp": the gumball leaving the mortar.
    "mortar_thump": lambda: layer(seq(THUMP, glide(40, 28, 8), tail=0.12), at(0.01, seq(BOING, glide(50, 62, 5), tail=0.06)) * 0.5, whoosh(0.3, 300.0, 1000.0, seed=139, attack=0.15, q=1.0) * 0.4),
    "mortar_burst": lambda: mortar_burst(),
    "moonbeam_hum": lambda: moonbeam_hum(),
    "taffy_squelch": lambda: taffy_squelch(),
    "boing": lambda: boing_pad(),
    "mine_boom": lambda: mine_boom(),
    # ---- Devices.
    "boo_shout": lambda: boo_shout(),
    # A soft music-box chime, a fifth up, with a faint sparkle.
    "lantern_aura": lambda: layer(seq(CHIME, [(81, 3), (0, 1), (88, 10)], tail=0.5), seq(GLASS, [(0, 6), (100, 3)], tail=0.2) * 0.25),
    "barricade_chew": lambda: barricade_chew(),
    "barricade_break": lambda: barricade_break(),
    "turret_jam": lambda: turret_jam(),
    # A sticky pop, a spring-back glide and a ready "ding".
    "turret_unjam": lambda: layer(noise_hit(0.04, 1500.0, q=1.5, decay=0.01, seed=215) * 0.6, at(0.02, seq(ORGAN, glide(52, 67, 8), tail=0.08)) * 0.6, at(0.1, seq(PING, [(84, 2), (0, 1), (91, 5)], tail=0.25)) * 0.8),
    # ---- The Town Hall.
    # A wooden knock with the clang of the door's iron bands.
    "hall_hit": lambda: layer(seq(THUMP, glide(50, 40, 4), tail=0.1), noise_hit(0.06, 750.0, q=2.0, decay=0.02, seed=225) * 0.7, seq(BELL, [(62, 3)], tail=0.35) * 0.45),
    "hall_alarm": lambda: hall_alarm(),
    "hall_bell": lambda: hall_bell(),
    "hall_door": lambda: hall_door(),
    # ---- Waves.
    "wave_start": lambda: wave_start(),
    # A short horn fanfare with sparkles on the last note.
    "wave_clear": lambda: layer(seq(HORN, [(67, 6), (0, 1), (67, 3), (0, 1), (72, 8), (0, 1), (76, 6), (0, 1), (79, 40)], tail=0.5), seq(HORN, [(55, 6), (0, 1), (55, 3), (0, 1), (60, 8), (0, 1), (64, 6), (0, 1), (67, 40)], tail=0.5) * 0.35, seq(GLASS, [(0, 30), (96, 2), (0, 1), (100, 2), (0, 1), (103, 6)], tail=0.3) * 0.45),
    "night_won": lambda: night_won(),
    "night_lost": lambda: night_lost(),
    "boss_arrive": lambda: boss_arrive(),
    "flag_start": lambda: flag_start(),
    # ---- Helpers.
    # A cheerful bell jingle over a soft chime bass.
    "helper_hire": lambda: layer(seq(PING, [(76, 2), (0, 1), (79, 2), (0, 1), (84, 2), (0, 1), (83, 2), (0, 1), (86, 3), (0, 2), (91, 8)], tail=0.35), seq(CHIME, [(64, 6), (0, 2), (67, 6), (0, 2), (72, 14)], tail=0.3) * 0.5),
    "helper_yelp": lambda: helper_yelp(),
    "whistle": lambda: whistle(),
    "helper_bank": lambda: helper_bank(),
    # ---- Heavy monsters' footfalls.
    "stomp_big": lambda: stomp_big(),
    "stomp_huge": lambda: stomp_huge(),
    "boss_step": lambda: boss_step(),
}
# Seamless loops (written with wrap-round smoothing; audio.gd plays them with set_loop()).
LOOPS = {"moonbeam_hum", "hall_alarm"}
# Peak level per sound (write_wav normalises to this). Everything else is 0.55. Sustained or dense
# sounds sit lower so they match the short ones in loudness.
GAIN = {"thunder": 0.4, "whistle": 0.42}
# The Defend Town Hall sounds end on a 20 ms fade, so none stops with a click.
FADE_OUT = set(list(SOUNDS)[list(SOUNDS).index("def_place"):]) - LOOPS


def main():
    """python make_sfx.py [name ...] [--out DIR]: renders every sound, or just the ones named."""
    import argparse

    ap = argparse.ArgumentParser()
    ap.add_argument("names", nargs="*")
    ap.add_argument("--out", type=Path, default=OUT)
    args = ap.parse_args()
    unknown = [n for n in args.names if n not in SOUNDS]
    if unknown:
        sys.exit(f"unknown sounds: {unknown}")
    args.out.mkdir(parents=True, exist_ok=True)
    for name, make in SOUNDS.items():
        if args.names and name not in args.names:
            continue
        y = make()
        if name in FADE_OUT:
            k = min(secs(0.02), len(y))
            y = y.copy()
            y[-k:] *= 0.5 + 0.5 * np.cos(np.linspace(0.0, np.pi, k))
        F.write_wav(args.out / f"{name}.wav", y, gain=GAIN.get(name, 0.55), loop=name in LOOPS)
        print(f"{name:10s} {len(y) / F.RATE:5.2f}s")


if __name__ == "__main__":
    main()
