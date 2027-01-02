#!/usr/bin/env python3
"""Synthesizes every sound of the game into assets/sounds/*.wav.

    python3 tools/gen_sounds.py           write the files
    python3 tools/gen_sounds.py --check   verify the files on disk

Standard library only. Each file has a random stream of its own (seeded from its
name), so changing one sound never changes another, and two runs write identical
bytes. Mono, 16-bit, 44.1 kHz. Every file is normalised to PEAK; how loud each
sound is next to the others is decided in src/sound/sound_events.blood.

One-shots start and end at 0 (a short fade). Loops join seamlessly: noise is
cross-faded with its own continuation, tones have whole cycles, and the loop is
then rotated to start where two neighbouring samples are closest.
"""
import math
import os
import random
import struct
import sys
import wave

RATE = 44100
PEAK = 29000            # about -0.97 dBFS; the limit is 29204 (-1 dBFS)
FADE = 0.008            # seconds, at both ends of a one-shot
TAU = 2 * math.pi
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "assets", "sounds")


def secs(s):
    return int(round(s * RATE))


# ---- building blocks -------------------------------------------------------

def noise(rng, n):
    return [rng.uniform(-1.0, 1.0) for _ in range(n)]


def lowpass(x, fc, passes=1):
    a = 1.0 - math.exp(-TAU * fc / RATE)
    for _ in range(passes):
        y, s = [], 0.0
        for v in x:
            s += a * (v - s)
            y.append(s)
        x = y
    return x


def highpass(x, fc):
    return [a - b for a, b in zip(x, lowpass(x, fc))]


def bandpass(x, fc, q):
    w = TAU * fc / RATE
    alpha = math.sin(w) / (2.0 * q)
    a0 = 1.0 + alpha
    b0 = alpha / a0
    a1 = -2.0 * math.cos(w) / a0
    a2 = (1.0 - alpha) / a0
    y, x1, x2, y1, y2 = [], 0.0, 0.0, 0.0, 0.0
    for v in x:
        o = b0 * (v - x2) - a1 * y1 - a2 * y2
        x2, x1 = x1, v
        y2, y1 = y1, o
        y.append(o)
    return y


def unit(x):
    r = math.sqrt(sum(v * v for v in x) / len(x)) or 1.0
    return [v / r for v in x]


def mix(n, *layers):
    """layers: (samples, gain) or (samples, gain, offset in samples)."""
    out = [0.0] * n
    for layer in layers:
        x, g = layer[0], layer[1]
        off = layer[2] if len(layer) > 2 else 0
        for i, v in enumerate(x):
            if 0 <= i + off < n:
                out[i + off] += v * g
    return out


def decay(n, tau):
    return [math.exp(-i / (tau * RATE)) for i in range(n)]


def burst(rng, n, onsets, tau):
    """A sum of exponential pulses, for chopping noise into grains: onsets is [(sample, amp)]."""
    env = [0.0] * n
    span = int(tau * RATE * 6)
    for t0, amp in onsets:
        for j in range(min(span, n - t0)):
            env[t0 + j] += amp * math.exp(-j / (tau * RATE))
    return env


def times(a, b):
    return [p * q for p, q in zip(a, b)]


def partials(n, parts):
    """Damped sines: parts is [(freq, amp, tau seconds)]."""
    out = [0.0] * n
    for f, amp, tau in parts:
        for i in range(n):
            t = i / RATE
            out[i] += amp * math.sin(TAU * f * t) * math.exp(-t / tau)
    return out


def sweep(n, f0, f1, tau, rise=0.0):
    """A sine whose frequency glides from f0 to f1, decaying with tau."""
    out, ph = [], 0.0
    for i in range(n):
        t = i / RATE
        f = f0 + (f1 - f0) * min(1.0, t / (n / RATE))
        ph += TAU * f / RATE
        a = math.exp(-t / tau) * (min(1.0, t / rise) if rise else 1.0)
        out.append(math.sin(ph) * a)
    return out


def lnoise(rng, n, process, cross=0.4, lead=0.15):
    """n samples of processed noise that wrap around without a seam: the first `cross` seconds
    are cross-faded with the noise that would have followed the last sample."""
    f = secs(cross)
    lead_n = secs(lead)
    x = process(noise(rng, lead_n + n + f))[lead_n:]
    out = x[:n]
    for i in range(f):
        w = i / f
        out[i] = x[n + i] * math.cos(w * math.pi / 2) + x[i] * math.sin(w * math.pi / 2)
    return out


def cycles(freq, length):
    """The frequency nearest to freq that fits a whole number of cycles in length seconds."""
    return max(1, round(freq * length)) / length


def periodic(n, length, parts):
    """Sines with whole cycles over `length` seconds: parts is [(freq, amp, phase)]."""
    out = [0.0] * n
    for f, amp, ph in parts:
        f = cycles(f, length)
        for i in range(n):
            out[i] += amp * math.sin(TAU * f * i / RATE + ph)
    return out


def lfo(n, length, per, depth, phase=0.0):
    """1 +- depth, `per` whole cycles over the loop."""
    return [1.0 + depth * math.sin(TAU * per * i / n + phase) for i in range(n)]


# ---- the sounds ------------------------------------------------------------
# Each builder takes its rng and returns float samples.

def cave_tone(rng):
    length = 14.0
    n = secs(length)
    rumble = unit(lnoise(rng, n, lambda x: lowpass(x, 150, 2), cross=2.0))
    breath = unit(lnoise(rng, n, lambda x: bandpass(x, 260, 1.2), cross=2.0))
    hum = periodic(n, length, [(55.0, 0.30, 0), (55.34, 0.30, 1.0), (110.2, 0.08, 2.0), (82.5, 0.06, 0.5)])
    swell = lfo(n, length, 1, 0.35)
    swell2 = lfo(n, length, 3, 0.2, 1.3)
    return mix(n, (times(times(rumble, swell), swell2), 1.0), (times(breath, lfo(n, length, 2, 0.6, 0.4)), 0.25), (hum, 1.0))


def drip(rng, k):
    n = secs(0.6)
    f = rng.uniform(1100, 1500) + 220 * k
    drop = sweep(secs(0.25), f, f * 1.9, 0.05, rise=0.002)
    echo = sweep(secs(0.3), f * 0.8, f * 1.5, 0.07, rise=0.004)
    tick = times(noise(rng, secs(0.01)), decay(secs(0.01), 0.002))
    return mix(n, (drop, 1.0), (echo, 0.22, secs(0.17)), (lowpass(tick, 3000), 0.3))


def settle(rng, k):
    n = secs(1.6)
    f = 70 + 25 * k
    grunt = [math.sin(TAU * f * (1 + 0.4 * math.sin(TAU * 3 * i / RATE)) * i / RATE) for i in range(n)]
    body = [math.sin(math.pi * i / n) ** 2 for i in range(n)]
    creak = times(bandpass(noise(rng, n), 180 + 60 * k, 4), body)
    onsets = sorted((rng.randrange(secs(0.1), n - secs(0.3)), rng.uniform(0.3, 1.0)) for _ in range(34))
    grit = times(highpass(noise(rng, n), 1800), burst(rng, n, onsets, 0.004))
    return mix(n, (unit(creak), 0.9), (times(grunt, body), 0.35), (unit(lowpass(grit, 6000)), 0.35))


def gust(rng):
    n = secs(3.2)
    sh = [math.sin(math.pi * i / n) ** 3 for i in range(n)]
    x = bandpass(noise(rng, n), 350, 0.9)
    x = [v * (1 + 0.4 * math.sin(TAU * 0.8 * i / RATE)) for i, v in enumerate(x)]
    return times(unit(x), sh)


STEP = {
    0: dict(grains=7, tau=0.011, thump=70, thump_amp=1.0, ring=None),
    1: dict(grains=10, tau=0.007, thump=90, thump_amp=0.6, ring=None),
    2: dict(grains=8, tau=0.005, thump=110, thump_amp=0.4, ring=2300),
}


def step(rng, tier):
    p = STEP[tier]
    n = secs(0.28)
    onsets = sorted((rng.randrange(0, secs(0.07)), rng.uniform(0.4, 1.0)) for _ in range(p["grains"]))
    grains = times(noise(rng, n), burst(rng, n, onsets, p["tau"]))
    if tier == 0:
        crunch = lowpass(grains, 1300, 2)
    elif tier == 1:
        crunch = bandpass(grains, 2600, 0.8)
    else:
        crunch = highpass(grains, 1500)
    thump = sweep(secs(0.1), p["thump"] * 1.3, p["thump"] * 0.7, 0.03)
    layers = [(unit(crunch), 0.8), (thump, p["thump_amp"])]
    if p["ring"]:
        layers.append((partials(n, [(p["ring"] * rng.uniform(0.97, 1.03), 1.0, 0.04)]), 0.25))
    return mix(n, *layers)


def climb(rng, k):
    n = secs(0.32)
    f = 1150 + 130 * k
    clang = partials(n, [(f, 1.0, 0.07), (f * 2.31, 0.5, 0.045), (f * 3.72, 0.3, 0.03), (f * 0.52, 0.5, 0.1)])
    tick = times(highpass(noise(rng, secs(0.012)), 2000), decay(secs(0.012), 0.002))
    return mix(n, (clang, 0.8), (tick, 1.2))


def beam(rng):
    """The drill's beam: a soft hum with a little air in it, breathing slowly. Most of it is above 150 Hz, or small
    speakers would swallow it."""
    length = 4.0
    n = secs(length)
    hum = periodic(n, length, [(98.0, 0.6, 0.0), (196.0, 1.0, 0.7), (196.5, 0.5, 1.0), (294.0, 0.5, 2.0), (392.0, 0.3, 0.4)])
    air = unit(lnoise(rng, n, lambda x: bandpass(x, 900, 0.8)))
    return mix(n, (times(unit(hum), lfo(n, length, 1, 0.12)), 1.0), (air, 0.12))


def break_(rng, k):
    """Rock coming apart by itself: grains that patter down over a soft thump, with no crack."""
    n = secs(0.9)
    thump = sweep(secs(0.25), 95 - 15 * k, 45, 0.07, rise=0.01)
    onsets = sorted((rng.randrange(secs(0.01), secs(0.6)), rng.uniform(0.2, 1.0)) for _ in range(40))
    crumble = lowpass(bandpass(times(noise(rng, n), burst(rng, n, onsets, 0.012)), 700 + 200 * k, 0.6), 2500)
    return mix(n, (thump, 0.5), (times(unit(crumble), decay(n, 0.25)), 0.7))


def refused(rng):
    n = secs(0.22)
    clunk = sweep(secs(0.15), 125, 70, 0.04)
    knock = times(lowpass(noise(rng, n), 500, 2), decay(n, 0.02))
    return mix(n, (clunk, 1.0), (unit(knock), 0.5))


def pickup_agate(rng):
    n = secs(0.32)
    clack = partials(n, [(820, 1.0, 0.03), (1750, 0.6, 0.025), (3100, 0.35, 0.02)])
    tick = times(highpass(noise(rng, secs(0.02)), 1500), decay(secs(0.02), 0.003))
    second = partials(secs(0.2), [(1020, 0.8, 0.02), (2300, 0.4, 0.015)])
    return mix(n, (clack, 0.9), (tick, 1.0), (second, 0.6, secs(0.07)))


def pickup_item(rng):
    n = secs(0.3)
    clunk = sweep(secs(0.12), 190, 120, 0.035)
    rustle = times(bandpass(noise(rng, n), 1700, 0.8), burst(rng, n, [(0, 1.0), (secs(0.06), 0.6), (secs(0.11), 0.4)], 0.02))
    return mix(n, (clunk, 0.8), (unit(rustle), 0.5))


def place_lamp(rng):
    n = secs(0.8)
    clunk = sweep(secs(0.14), 170, 100, 0.04)
    sh = [math.sin(math.pi * min(1.0, i / secs(0.45))) ** 2 if i < secs(0.45) else 0.0 for i in range(n)]
    whoosh = times(bandpass(noise(rng, n), 650, 0.7), sh)
    return mix(n, (clunk, 0.9), (unit(whoosh), 0.45, 0), (unit(times(bandpass(noise(rng, secs(0.03)), 2200, 1), decay(secs(0.03), 0.005))), 0.4))


def place_ladder(rng):
    n = secs(0.26)
    a = partials(n, [(2050, 1.0, 0.03), (3700, 0.6, 0.02), (5400, 0.3, 0.015), (900, 0.5, 0.05)])
    b = partials(secs(0.18), [(2400, 0.9, 0.025), (4300, 0.5, 0.015)])
    tick = times(highpass(noise(rng, secs(0.01)), 2500), decay(secs(0.01), 0.002))
    return mix(n, (a, 0.8), (b, 0.7, secs(0.09)), (tick, 1.0))


BEACON_PITCH = [523.25, 587.33, 659.25, 783.99, 880.0, 1046.5]


def place_beacon(rng, k):
    f = BEACON_PITCH[k]
    n = secs(1.2)
    parts = [(f, 1.0, 0.7), (f * 2.76, 0.35, 0.35), (f * 5.4, 0.12, 0.15), (f * 1.003, 0.5, 0.9)]
    chime = partials(n, parts)
    rise = [min(1.0, i / secs(0.012)) for i in range(n)]
    return times(chime, rise)


def machine_hum(rng):
    length = 1.0
    n = secs(length)
    hum = periodic(n, length, [(60.0, 1.0, 0.0), (120.0, 0.7, 0.4), (180.0, 0.35, 1.0), (240.0, 0.2, 2.0), (30.0, 0.3, 0.7)])
    buzz = unit(lnoise(rng, n, lambda x: bandpass(x, 420, 3), cross=0.2))
    return mix(n, (hum, 1.0), (buzz, 0.25))


def crt_whine(rng):
    length = 1.0
    n = secs(length)
    # Far below a real CRT's whine, which hurts to stand beside, and below the 2 to 5 kHz where ears are most sensitive.
    # 480 and 960 Hz are overtones of machine_hum's 60 Hz, so it reads as part of the machine.
    t = periodic(n, length, [(480.0, 1.0, 0.0), (482.0, 0.4, 1.0), (960.0, 0.25, 0.5)])
    return times(t, lfo(n, length, 2, 0.15))


def key_click(rng):
    n = secs(0.09)
    tick = times(highpass(noise(rng, n), 1200), decay(n, 0.004))
    body = partials(n, [(1800, 0.6, 0.012), (900, 0.4, 0.02)])
    return mix(n, (unit(tick), 0.8), (body, 0.7))


def sell(rng):
    n = secs(0.7)
    a = partials(n, [(2350, 1.0, 0.18), (3880, 0.55, 0.12), (6150, 0.3, 0.08)])
    b = partials(secs(0.55), [(3100, 0.9, 0.15), (5200, 0.45, 0.09)])
    tick = times(highpass(noise(rng, secs(0.01)), 3000), decay(secs(0.01), 0.002))
    return mix(n, (a, 0.8), (b, 0.7, secs(0.11)), (tick, 0.8))


def buy(rng):
    n = secs(0.7)
    rise = [min(1.0, i / secs(0.01)) for i in range(n)]
    low = partials(n, [(196.0, 1.0, 0.22), (392.0, 0.35, 0.15), (98.0, 0.5, 0.3)])
    up = partials(secs(0.5), [(246.9, 0.9, 0.2), (493.8, 0.25, 0.12)])
    thump = times(lowpass(noise(rng, secs(0.06)), 500, 2), decay(secs(0.06), 0.015))
    return times(mix(n, (low, 0.8), (up, 0.7, secs(0.09)), (unit(thump), 0.5)), rise)


def flame(rng):
    length = 1.5
    n = secs(length)
    body = unit(lnoise(rng, n, lambda x: lowpass(x, 700, 2), cross=0.3))
    flick = unit(lnoise(rng, n, lambda x: lowpass(x, 14, 2), cross=0.5))
    flick = [0.65 + 0.35 * v for v in flick]
    onsets = sorted((rng.randrange(0, n), rng.uniform(0.3, 1.0)) for _ in range(14))
    pops = times(highpass(noise(rng, n), 1500), burst(rng, n, onsets, 0.003))
    # a pop cut at the end would be a seam: let none of them cross it
    for i in range(n - secs(0.03), n):
        pops[i] = 0.0
    return mix(n, (times(body, flick), 1.0), (unit(lowpass(highpass(noise(rng, n), 3000), 9000)), 0.04), (pops, 0.25))


def breath(rng):
    length = 4.0
    n = secs(length)
    air = unit(lnoise(rng, n, lambda x: bandpass(x, 700, 0.7), cross=0.6))
    env = [0.0] * n
    for c, w in ((0.0, 1.0), (2.0, 0.8)):          # two breaths: a swell in and a longer sigh out
        for i in range(n):
            t = ((i / RATE - c) % length) / 2.0
            if t < 0.45:
                env[i] += w * math.sin(math.pi / 2 * t / 0.45) ** 2
            elif t < 1.0:
                env[i] += w * math.cos(math.pi / 2 * (t - 0.45) / 0.55) ** 2
    shaky = lfo(n, length, 9, 0.25)
    return times(times(air, env), shaky)


def lose(rng):
    n = secs(1.2)
    thud = sweep(n, 70, 32, 0.22, rise=0.004)
    wall = times(lowpass(noise(rng, n), 220, 3), decay(n, 0.12))
    return mix(n, (thud, 1.0), (unit(wall), 0.6))


# The specters' voice: breath through a throat, and nothing voiced. Whisper and hunt are the same throat.
THROAT = [(820, 7.0, 1.0), (1750, 9.0, 0.6), (2900, 8.0, 0.3)]   # formants: Hz, q, gain
OTHER_THROAT = [(620, 7.0, 1.0), (1250, 9.0, 0.6), (2500, 8.0, 0.25)]


def throat(rng, n, formants, bright):
    """Noise through the formants; `bright` raises the upper ones."""
    layers = [(unit(lnoise(rng, n, lambda x, f=f, q=q: bandpass(x, f, q), cross=0.6)), g * (1 + bright * k))
              for k, (f, q, g) in enumerate(formants)]
    return unit(mix(n, *layers))


def specter_voice(rng, length, bright, slow, surge, surges, rough):
    """Drifts between two shapes of the throat, once in `slow` s; surges `surges` times a second, rough at 23 Hz."""
    n = secs(length)
    a, b = throat(rng, n, THROAT, bright), throat(rng, n, OTHER_THROAT, bright)
    turn = lfo(n, length, round(length / slow), 1.0)                 # 0 .. 2
    body = [p * math.sqrt(w / 2) + q * math.sqrt(1 - w / 2) if w < 2 else p for p, q, w in zip(a, b, turn)]
    body = times(body, lfo(n, length, max(1, round(length * surges)), surge))
    body = times(body, lfo(n, length, round(length * 23), rough, 0.9))     # dry: a rasp, far above the pace of syllables
    hiss = unit(lnoise(rng, n, lambda x: highpass(x, 4500), cross=0.6))
    return mix(n, (body, 1.0), (hiss, 0.05 + 0.2 * bright))


def specter_whisper(rng):
    return specter_voice(rng, 8.0, 0.0, 8.0, 0.35, 0.25, 0.25)


def specter_hunt(rng):
    return specter_voice(rng, 4.0, 0.8, 2.0, 0.6, 1.75, 0.4)


def specter_hit(rng):
    n = secs(0.5)
    blow = sweep(n, 150, 55, 0.09, rise=0.003)
    slap = times(lowpass(noise(rng, n), 900, 2), decay(n, 0.035))
    ice = times(bandpass(noise(rng, n), 1400, 3), decay(n, 0.09))
    return mix(n, (blow, 1.0), (unit(slap), 0.35), (unit(ice), 0.15))


def specter_die(rng):
    n = secs(1.1)
    rip = secs(0.55)
    onsets = []                      # threads giving way, fewer and fewer
    t = 0
    while t < rip:
        onsets.append((t, rng.uniform(0.3, 1.0) * (1 - 0.6 * t / rip)))
        t += rng.randrange(secs(0.002), secs(0.006) + secs(0.02) * t // rip)
    grains = times(noise(rng, n), burst(rng, n, onsets, 0.0025))
    low, high = unit(bandpass(grains, 1500, 0.9)), unit(bandpass(grains, 4200, 1.0))
    cloth = [a * (1 - min(1.0, i / rip)) + b * min(1.0, i / rip) for i, (a, b) in enumerate(zip(low, high))]
    air = unit(bandpass(noise(rng, n), 800, 0.6))
    env = [math.sin(math.pi * min(1.0, i / n)) ** 2 * (1 - i / n) for i in range(n)]
    return mix(n, (cloth, 0.6), (times(air, env), 1.6))


def overheat(rng):
    n = secs(1.4)
    hiss = unit(highpass(lowpass(noise(rng, n), 5000, 2), 2000))
    env = [min(1.0, i / secs(0.02)) * math.exp(-i / (0.4 * RATE)) for i in range(n)]
    onsets = sorted((rng.randrange(secs(0.2), secs(1.0)), rng.uniform(0.2, 0.7)) for _ in range(9))
    spit = times(unit(bandpass(noise(rng, n), 3200, 2)), burst(rng, n, onsets, 0.003))
    return mix(n, (times(hiss, env), 0.8), (spit, 0.5))


def blade_swing(rng):
    n = secs(0.42)                   # from the press: the blade winds up first, and is fastest at 0.16 s
    low, high = unit(bandpass(noise(rng, n), 700, 1.6)), unit(bandpass(noise(rng, n), 2600, 1.8))
    out = []
    for i in range(n):
        t = i / RATE
        near = math.exp(-((t - 0.16) / (0.035 if t < 0.16 else 0.07)) ** 2)
        out.append((low[i] + 0.7 * high[i] * near) * near)
    return out


def blade_kill(rng):
    n = secs(0.95)
    thump = sweep(n, 120, 38, 0.13, rise=0.002)
    body = times(lowpass(noise(rng, n), 380, 2), decay(n, 0.05))
    bite = times(bandpass(noise(rng, n), 2200, 1.2), decay(n, 0.018))
    edge = [sum(g * math.exp(-i / (tau * RATE)) * math.sin(2 * math.pi * f * i / RATE)
                for f, g, tau in ((1870, 1.0, 0.16), (2963, 0.7, 0.2), (4417, 0.45, 0.13), (6230, 0.25, 0.08))) for i in range(n)]
    return mix(n, (thump, 1.0), (unit(body), 0.7), (unit(bite), 0.45), (unit(edge), 0.28))


def seal_close(rng):
    n = secs(1.5)                    # strands creak across for a second, then draw tight
    grow, onsets, t = secs(1.0), [], 0
    while t < grow:
        onsets.append((t, rng.uniform(0.3, 1.0) * (0.3 + 0.7 * t / grow)))
        t += rng.randrange(secs(0.004), secs(0.03) - secs(0.02) * t // grow)
    creak = unit(bandpass(times(noise(rng, n), burst(rng, n, onsets, 0.004)), 900, 1.2))
    air = unit(bandpass(noise(rng, n), 420, 0.8))
    swell = [math.sin(math.pi * min(1.0, i / (1.1 * RATE))) ** 2 for i in range(n)]
    tight = sweep(n - grow, 90, 52, 0.16, rise=0.01)
    return mix(n, (creak, 0.5), (times(air, swell), 0.6), (tight, 1.8, grow))


def seal_burst(rng):
    n = secs(1.3)
    onsets, t = [], 0
    while t < secs(0.8):
        onsets.append((t, rng.uniform(0.3, 1.0) * (1 - t / secs(0.9))))
        t += rng.randrange(secs(0.001), secs(0.004) + secs(0.03) * t // n)
    tear = unit(bandpass(times(noise(rng, n), burst(rng, n, onsets, 0.003)), 2100, 0.8))
    air = times(unit(bandpass(noise(rng, n), 600, 0.6)), decay(n, 0.3))
    return mix(n, (tear, 0.7), (air, 0.9), (sweep(n, 100, 40, 0.18, rise=0.004), 1.5))


# ---- registry --------------------------------------------------------------

LAST_CHORD = ((220.0, 1.0), (329.6, 0.7), (493.9, 0.5), (740.0, 0.22), (987.8, 0.12))


def last_presence(rng):
    length = 6.0                     # a still chord, each voice beating slowly with its twin
    n = secs(length)
    chord = [0.0] * n
    for k, (f, g) in enumerate(LAST_CHORD):
        pair = periodic(n, length, [(f, 0.5 * g, k), (f + 0.25 + 0.09 * k, 0.5 * g, 2.0 * k)])
        chord = [a + b for a, b in zip(chord, times(pair, lfo(n, length, 1 + k % 3, 0.3, 1.7 * k)))]
    air = unit(lnoise(rng, n, lambda x: bandpass(x, 1900, 0.8), cross=1.5))
    return mix(n, (unit(chord), 1.0), (times(air, lfo(n, length, 2, 0.5)), 0.1))


def last_freed(rng):
    n = secs(3.6)                    # the same chord climbs out of itself, voice after voice, and is air
    chord = [0.0] * n
    for k, (f, g) in enumerate(LAST_CHORD):
        start, phase = secs(0.28 * k), 0.0
        for i in range(start, n):
            t = (i - start) / RATE
            phase += TAU * f * (1 + 0.012 * t * t) / RATE
            chord[i] += g * (1 - math.exp(-t / 0.12)) * math.exp(-t / (1.3 - 0.1 * k)) * math.sin(phase)
    low, high = unit(bandpass(noise(rng, n), 900, 0.7)), unit(bandpass(noise(rng, n), 4200, 0.8))
    air = [(a * (1 - i / n) + b * i / n) * math.sin(math.pi * i / n) ** 2 for i, (a, b) in enumerate(zip(low, high))]
    return mix(n, (unit(chord), 1.0), (air, 0.35))


def sounds():
    """(name, loops, builder) for every file."""
    s = [("cave_tone", True, cave_tone)]
    s += [("drip_%d" % k, False, lambda r, k=k: drip(r, k)) for k in (1, 2, 3)]
    s += [("settle_%d" % k, False, lambda r, k=k: settle(r, k)) for k in (1, 2)]
    s += [("gust_1", False, gust)]
    for kind, tier in (("soft", 0), ("stone", 1), ("hard", 2)):
        s += [("step_%s_%d" % (kind, k), False, lambda r, t=tier: step(r, t)) for k in (1, 2, 3)]
    s += [("climb_%d" % k, False, lambda r, k=k: climb(r, k)) for k in (1, 2)]
    s += [("beam", True, beam)]
    s += [("break_%d" % k, False, lambda r, k=k: break_(r, k)) for k in (1, 2)]
    s += [("refused", False, refused), ("pickup_agate", False, pickup_agate), ("pickup_item", False, pickup_item),
          ("place_lamp", False, place_lamp), ("place_ladder", False, place_ladder)]
    s += [("place_beacon_%d" % k, False, lambda r, k=k: place_beacon(r, k)) for k in range(6)]
    s += [("machine_hum", True, machine_hum), ("crt_whine", True, crt_whine), ("key_click", False, key_click),
          ("sell", False, sell), ("buy", False, buy), ("flame", True, flame), ("breath", True, breath),
          ("lose", False, lose)]
    s += [("specter_whisper", True, specter_whisper), ("specter_hunt", True, specter_hunt),
          ("specter_hit", False, specter_hit), ("specter_die", False, specter_die), ("overheat", False, overheat),
          ("blade_swing", False, blade_swing), ("blade_kill", False, blade_kill), ("seal_close", False, seal_close), ("seal_burst", False, seal_burst),
          ("last_presence", True, last_presence), ("last_freed", False, last_freed)]
    return s


def finish(x, loops):
    n = len(x)
    if not loops:
        f = secs(FADE)
        for i in range(f):
            w = i / f
            x[i] *= w
            x[n - 1 - i] *= w
    peak = max(abs(v) for v in x) or 1.0
    y = [int(round(v * PEAK / peak)) for v in x]
    if loops:
        # a loop is circular: start it where neighbouring samples are closest
        r = min(range(1, n), key=lambda i: (abs(y[i] - y[i - 1]), i))
        y = y[r:] + y[:r]
    return y


def write(name, loops, build):
    y = finish(build(random.Random(name)), loops)
    with wave.open(os.path.join(OUT, name + ".wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes(struct.pack("<%dh" % len(y), *y))


def check():
    bad = []
    want = {name: loops for name, loops, _ in sounds()}
    have = {f[:-4] for f in os.listdir(OUT) if f.endswith(".wav")}
    for name in sorted(set(want) ^ have):
        bad.append("%s: %s" % (name, "missing" if name in want else "not in the generator"))
    total = 0
    for name, loops in sorted(want.items()):
        path = os.path.join(OUT, name + ".wav")
        if not os.path.exists(path):
            continue
        total += os.path.getsize(path)
        with wave.open(path, "rb") as w:
            if (w.getnchannels(), w.getsampwidth(), w.getframerate()) != (1, 2, RATE):
                bad.append("%s: not mono 16-bit 44100" % name)
                continue
            y = struct.unpack("<%dh" % w.getnframes(), w.readframes(w.getnframes()))
        if max(abs(v) for v in y) > 29204:
            bad.append("%s: peak %d is above -1 dBFS" % (name, max(abs(v) for v in y)))
        if loops and abs(y[-1] - y[0]) > 512:
            bad.append("%s: loop seam %d" % (name, abs(y[-1] - y[0])))
        if not loops and (abs(y[0]) > 64 or abs(y[-1]) > 64):
            bad.append("%s: does not start and end at silence" % name)
    if total >= 7 * 1024 * 1024:
        bad.append("total size %d bytes is 7 MB or more" % total)
    for b in bad:
        print(b)
    if bad:
        return 1
    print("all sounds ok (%d files, %.2f MB)" % (len(want), total / 1048576))
    return 0


def main():
    if "--check" in sys.argv:
        sys.exit(check())
    os.makedirs(OUT, exist_ok=True)
    for name, loops, build in sounds():
        write(name, loops, build)
    print("wrote %d sounds" % len(sounds()))


if __name__ == "__main__":
    main()
