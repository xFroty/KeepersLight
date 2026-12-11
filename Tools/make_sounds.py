"""Synthesizes every sound effect of Keeper's Light from code, with numpy only.

Usage: python Tools/make_sounds.py <output folder>

Writes 44.1 kHz 16-bit WAV files. Each sound has its own seed, so reruns give
identical files. Loops (amb_* and *_loop) are periodic by construction: noise
and filters treat the loop as a circle, and events that run past the end wrap
round to the start.
"""
import sys
import wave
import zlib
from pathlib import Path

import numpy as np

SR = 44100


def samples(seconds):
    return int(round(seconds * SR))


def clock(n):
    return np.arange(n) / SR


def norm(x):
    return x / np.max(np.abs(x))


# --- filters and noise -------------------------------------------------------

def spectral(x, response, circular):
    """Multiplies the spectrum of x by response(frequencies)."""
    n = len(x) if circular else len(x) + SR // 2
    return np.fft.irfft(np.fft.rfft(x, n) * response(np.fft.rfftfreq(n, 1 / SR)), n)[:len(x)]


def filt(x, lo=None, hi=None, order=2, circular=False):
    """Causal Butterworth high-pass at lo and/or low-pass at hi."""
    def response(f):
        h = np.ones(len(f), complex)
        for pole in np.exp(1j * np.pi * (2 * np.arange(order) + order + 1) / (2 * order)):
            if lo:
                h *= (1j * f / lo) / (1j * f / lo - pole)
            if hi:
                h /= 1j * f / hi - pole
        return h
    return spectral(x, response, circular)


def resonate(x, freq, q, circular=False):
    """Two-pole resonance with unit gain at freq."""
    def response(f):
        s = 1j * f / freq
        return (s / q) / (s * s + s / q + 1)
    return spectral(x, response, circular)


def formants(x, *bands, circular=False):
    """Parallel resonances given as (freq, q, gain), normalised."""
    return norm(sum(gain * resonate(x, freq, q, circular) for freq, q, gain in bands))


def noise(r, n, lo=None, hi=None, order=2, tilt=0.0):
    """Band-limited noise, periodic over n. A tilt of 0.5 is pink, 1 is brown."""
    x = r.standard_normal(n)
    if tilt:
        x = spectral(x, lambda f: np.maximum(f, 20) ** -tilt, True)
    return norm(filt(x, lo, hi, order, circular=True))


def swept(r, freq, width):
    """A narrow band of noise whose centre follows the array freq."""
    n = len(freq)
    turns = np.cumsum(freq) / SR
    phase = 2 * np.pi * turns * np.round(turns[-1]) / turns[-1]  # whole cycles, for loops
    return norm(noise(r, n, hi=width) * np.cos(phase) + noise(r, n, hi=width) * np.sin(phase))


def wander(r, n, rate):
    """Smooth random control from 0 to 1 moving at about rate Hz, periodic over n."""
    x = spectral(r.standard_normal(n), lambda f: np.exp(-(f / rate) ** 2) * (f > 0), True)
    return (x - x.min()) / np.ptp(x)


# --- envelopes, events and space ---------------------------------------------

def perc(n, attack, decay):
    t = clock(n)
    return np.minimum(t / attack, 1) * np.exp(-t / decay)


def curve(n, *points):
    """Piecewise-linear envelope through (seconds, value) points."""
    times, values = zip(*points)
    return np.interp(clock(n), times, values)


def osc(freq):
    return np.sin(2 * np.pi * np.cumsum(freq) / SR)


def harmonics(freq, count, falloff):
    phase = 2 * np.pi * np.cumsum(freq) / SR
    return sum(np.sin(k * phase) / k ** falloff for k in range(1, count + 1))


def burst(r, decay, lo=None, hi=None, attack=0.001):
    n = samples(attack + 6 * decay)
    return noise(r, n, lo, hi) * perc(n, attack, decay)


def bubble(freq, decay, rise=0.15):
    n = samples(6 * decay)
    return osc(freq * (1 + rise * clock(n) / decay)) * perc(n, 0.002, decay)


def knock(r, modes, decay):
    """A struck object: inharmonic modes that die away, the higher ones sooner."""
    t = clock(samples(6 * decay))
    return norm(sum(
        r.uniform(0.4, 1) * np.sin(2 * np.pi * f * r.uniform(0.97, 1.03) * t)
        * np.exp(-t / (decay * (modes[0] / f) ** 0.5)) for f in modes))


def thump(freq, decay):
    n = samples(7 * decay)
    return osc(freq * (1 + 0.6 * np.exp(-clock(n) / 0.02))) * perc(n, 0.012, decay)


def crackle(r):
    return burst(r, r.uniform(0.0006, 0.004), r.uniform(700, 3000), r.uniform(5000, 11000), 0.0002)


def place(out, sound, at, gain=1.0, wrap=False):
    start = samples(at)
    if wrap:
        np.add.at(out, (start + np.arange(len(sound))) % len(out), gain * sound)
    else:
        part = sound[:max(len(out) - start, 0)]
        out[start:start + len(part)] += gain * part


def reverb(r, x, seconds, wet, tone=4000, circular=False):
    n = samples(seconds)
    tail = noise(r, n, 100, tone, order=1) * np.exp(-6.9 * clock(n) / seconds)
    tail /= np.sqrt(np.sum(tail ** 2))
    size = len(x) if circular else len(x) + n
    return x + wet * np.fft.irfft(np.fft.rfft(x, size) * np.fft.rfft(tail, size), size)[:len(x)]


def croak(r, pitch, jitter=0.25):
    """Irregular throat pulses (vocal fry) following the array pitch."""
    out = np.zeros(len(pitch))
    at = 0.0
    while at < len(pitch) / SR:
        place(out, burst(r, 0.0025, 80, 4000, 0.0003), at, r.uniform(0.4, 1))
        at += r.lognormal(0, jitter) / pitch[min(samples(at), len(pitch) - 1)]
    return out


def throat_clicks(r, out, at, count, gap, gain):
    for _ in range(count):
        modes = (r.uniform(700, 1100), r.uniform(1800, 2600), r.uniform(3200, 4200))
        place(out, knock(r, modes, 0.004), at, gain * r.uniform(0.5, 1))
        at += gap * r.uniform(0.6, 1.5)


# --- loops -------------------------------------------------------------------

def amb_wind(r):
    n = samples(20)
    gust = wander(r, n, 0.2)
    channels = []
    for lag in (0, samples(0.35)):
        g = np.roll(gust, lag)
        flutter = 0.7 + 0.6 * wander(r, n, 2.5)
        low = noise(r, n, 30, 220, tilt=0.5) * (0.35 + 0.65 * g)
        body = noise(r, n, 180, 900, tilt=0.5) * (0.15 + 0.85 * g ** 2) * flutter
        hiss = noise(r, n, 2000, 7000, tilt=0.5) * g ** 3 * flutter
        whistle = swept(r, 420 + 380 * np.roll(g, samples(0.2)), 14) * np.clip(g - 0.4, 0, None) ** 2
        channels.append(0.7 * low + body + 0.2 * hiss + 0.7 * whistle)
    return np.array(channels)


def wave_on_rocks(r, size):
    """One swell: it builds, slams into the rocks, foams and drains away."""
    n = samples(8)
    swell = noise(r, n, 35, 260, tilt=0.5) * curve(n, (0, 0), (1.8, 0.5), (2.0, 0.8), (4.5, 0.15), (7, 0))
    crash = noise(r, n, 150, 2500, tilt=0.4) * curve(n, (1.7, 0), (1.95, 1), (2.5, 0.5), (4.2, 0.12), (6, 0))
    spray = noise(r, n, 2000, 9000) * curve(n, (1.85, 0), (2.1, 1), (3.0, 0.3), (4.5, 0.08), (6, 0))
    foam = noise(r, n, 3000, 10000) * wander(r, n, 25) ** 3 * curve(n, (2.2, 0), (3.2, 1), (7.5, 0))
    out = swell + crash + 0.45 * spray + 0.5 * foam
    place(out, burst(r, 0.25, 30, 110, 0.02), 1.9, 0.9)
    for _ in range(110):  # water draining back between the stones
        place(out, bubble(r.uniform(300, 1400), r.uniform(0.008, 0.03)),
              r.uniform(2.8, 7.0), r.uniform(0.02, 0.09))
    return size * out


def amb_sea(r):
    n = samples(24)
    out = np.array([
        noise(r, n, 40, 400, tilt=0.7) * (0.2 + 0.2 * wander(r, n, 0.3))
        + noise(r, n, 500, 3000, tilt=0.5) * 0.1 * wander(r, n, 0.6)
        for _ in range(2)])
    for at, size, pan in ((0.4, 1.0, 0.3), (6.1, 0.55, 0.8), (10.7, 0.8, 0.55),
                          (16.6, 0.95, 0.2), (20.3, 0.5, 0.7)):
        for channel, gain in zip(out, (np.cos(pan * np.pi / 2), np.sin(pan * np.pi / 2))):
            place(channel, wave_on_rocks(r, size), at, gain, wrap=True)
    return out


def amb_rain(r):
    n = samples(10)

    def drops(rate, lo, hi):
        count = rate * 10
        hits = np.zeros(n)
        np.add.at(hits, r.integers(0, n, count), r.uniform(0, 1, count) ** 3 * r.choice((-1, 1), count))
        return norm(filt(hits, lo, hi, circular=True))

    channels = []
    for _ in range(2):
        sheet = 0.5 * noise(r, n, 600, 7000, order=1, tilt=0.3) + 0.3 * noise(r, n, 100, 500, tilt=0.5)
        out = sheet * (0.85 + 0.3 * wander(r, n, 0.5)) + 0.7 * drops(900, 2000, 8000) + 0.5 * drops(120, 700, 2500)
        for _ in range(160):  # fat drops landing in puddles
            place(out, bubble(r.uniform(900, 3500), r.uniform(0.003, 0.01)),
                  r.uniform(0, 10), r.uniform(0.03, 0.22), wrap=True)
        channels.append(out)
    return np.array(channels)


def amb_night(r):
    n = samples(32)
    t = clock(n)
    channels = []
    for side in (0, 1):
        drone = np.zeros(n)
        for freq, level in ((41.0, 1.0), (43.25, 0.8), (61.5, 0.45), (82.5, 0.35), (87.0, 0.25), (123.5, 0.15)):
            freq = round((freq + side / 16) * 32) / 32  # whole cycles in the loop
            drone += level * np.sin(2 * np.pi * freq * t + r.uniform(0, 2 * np.pi)) * (0.3 + 0.7 * wander(r, n, 0.12))
        hollow = formants(noise(r, n), (190, 14, 1), (285, 18, 0.5), circular=True) * wander(r, n, 0.1) ** 2
        thin = swept(r, np.full(n, 622.0 + 3 * side), 3) * wander(r, n, 0.08) ** 4
        out = norm(drone) + 0.4 * hollow + 0.04 * thin
        channels.append(reverb(r, out, 3.0, 0.3, tone=900, circular=True))
    return np.array(channels)


def gen_loop(r):
    n = samples(4)
    t = clock(n)
    firing, ticks = np.zeros(n), np.zeros(n)
    for k in range(100):  # four-stroke single at 3000 rpm: 25 bangs a second, hunting a little
        at = k / 25 + 0.0015 * np.sin(2 * np.pi * k / 50) + r.normal(0, 0.0004)
        place(firing, burst(r, 0.007, 60, 2500), at, r.uniform(0.75, 1), wrap=True)
        place(ticks, burst(r, 0.0015, 2500, 7000), at + 0.021, r.uniform(0.4, 1), wrap=True)
    exhaust = formants(firing, (95, 5, 1), (210, 6, 0.8), (480, 5, 0.5), (1150, 3, 0.35), circular=True)
    rattle = formants(ticks, (1850, 9, 0.6), (3300, 8, 1), circular=True)
    cooling_fan = noise(r, n, 500, 5000, tilt=0.5) * (0.7 + 0.3 * np.sin(2 * np.pi * 25 * t))
    hum = np.sin(2 * np.pi * 100 * t) + 0.4 * np.sin(2 * np.pi * 400 * t)
    return np.tanh(1.6 * (exhaust + 0.25 * norm(firing) + 0.18 * rattle + 0.12 * cooling_fan + 0.04 * hum))


def fire_loop(r):
    n = samples(8)
    roar = noise(r, n, 70, 600, tilt=0.5) * (0.5 + 0.5 * wander(r, n, 5))
    sizzle = noise(r, n, 3000, 9000) * wander(r, n, 0.8) ** 3
    out = 0.25 * roar + 0.07 * sizzle
    for _ in range(55):  # crackles come in little flurries
        at = r.uniform(0, 8)
        for _ in range(r.integers(1, 9)):
            place(out, crackle(r), at + r.exponential(0.05), r.uniform(0.2, 1) ** 2, wrap=True)
    for _ in range(10):  # knots popping
        place(out, burst(r, 0.012, 250, 3500, 0.0003), r.uniform(0, 8), r.uniform(0.5, 0.9), wrap=True)
    out += 0.7 * sum(resonate(out, f, 18, circular=True) for f in (165, 372, 618))  # the barrel
    for at in r.uniform(0, 8, 4):  # steel ticking as it heats
        place(out, knock(r, (1370, 2210, 3490), 0.05), at, 0.1, wrap=True)
    return np.tanh(2 * norm(out))  # tames the loudest snaps so the rest stays audible


def heartbeat_loop(r):
    out = np.zeros(samples(2))
    for beat in (0.06, 1.06):
        for at, freq, decay, gain in ((beat, 50, 0.07, 1.0), (beat + 0.29, 64, 0.048, 0.7)):
            place(out, thump(freq, decay), at, gain * r.uniform(0.93, 1), wrap=True)
            place(out, burst(r, 0.025, 40, 160, 0.01), at, 0.3 * gain, wrap=True)
    return filt(np.tanh(1.8 * out), hi=300, circular=True)  # saturation helps small speakers


# --- weather and player one-shots --------------------------------------------

def thunder(r, seconds, brightness, crack, onset):
    n = samples(seconds)
    arrivals = np.zeros(n)  # sound from different parts of the bolt rolls in over time
    for i, at in enumerate((onset, *r.uniform(onset, 0.6 * seconds, 13))):
        swell = perc(n - samples(at), r.uniform(0.04, 0.2) / brightness ** 2, r.uniform(0.2, 0.8))
        level = 1.0 if i == 0 else r.uniform(0.2, 1) * np.exp(-(at - onset) / (0.35 * seconds))
        place(arrivals, swell, at, level)
    rumble = noise(r, n, 25, 160 * brightness, tilt=0.8)
    tearing = noise(r, n, 120, 700 * brightness, tilt=0.5) * wander(r, n, 14) ** 2
    out = (rumble + 0.35 * brightness * tearing) * norm(arrivals)
    if crack:
        for _ in range(35):
            snap = burst(r, r.uniform(0.003, 0.025), r.uniform(300, 2000), 10000)
            place(out, snap, onset - 0.1 + 0.4 * r.beta(2, 3), crack * r.uniform(0.2, 0.9))
        place(out, burst(r, 0.2, 40, 3500, 0.003), onset, 1.5 * crack)
    out = reverb(r, np.tanh(1.6 * norm(out)), 2.5, 0.6, tone=500 * brightness)
    return out * curve(n, (0, 1), (0.55 * seconds, 1), (seconds, 0))


def step(r, gravel, wet, toe):
    out = np.zeros(samples(0.42))
    for at, force in ((0.004, 1.0), (toe, 0.55)):  # heel, then toe
        place(out, burst(r, 0.022, 45, r.uniform(180, 320), 0.004), at, 0.9 * force)
        for _ in range(int(40 * gravel)):
            grit = burst(r, r.uniform(0.0008, 0.004), r.uniform(900, 3000), r.uniform(4000, 9000))
            place(out, grit, at + r.exponential(0.026), force * r.uniform(0.04, 0.4))
        place(out, burst(r, 0.028, 300, r.uniform(1200, 2600), 0.02), at + 0.008, 0.55 * wet * force)
        for _ in range(int(9 * wet)):
            place(out, bubble(r.uniform(350, 1100), r.uniform(0.003, 0.01)),
                  at + r.uniform(0.02, 0.1), 0.14 * wet * force)
    return out


def take(r):
    n = samples(0.5)
    rustle = noise(r, n, 700, 5000) * wander(r, n, 25) ** 2 * curve(n, (0, 0), (0.05, 1), (0.22, 0.5), (0.42, 0))
    out = 0.5 * rustle
    place(out, knock(r, (310, 590, 1040, 1720), 0.025), 0.09, 0.7)
    place(out, burst(r, 0.02, 80, 600, 0.003), 0.11, 0.7)
    place(out, knock(r, (780, 1500, 2600), 0.015), 0.21, 0.3)
    return out


def click(r):
    out = np.zeros(samples(0.16))
    for at, gain, pitch in ((0.002, 0.6, 1.0), (0.036, 1.0, 0.82)):  # press, then latch
        place(out, burst(r, 0.0007, 1500, 9000, 0.0001), at, gain)
        place(out, knock(r, (2150 * pitch, 3600 * pitch, 5900 * pitch), 0.004), at, 0.6 * gain)
        place(out, knock(r, (520 * pitch, 1180 * pitch), 0.008), at, 0.35 * gain)
    return out


def repair(r):
    out = np.zeros(samples(1.6))
    block, wrench = (240, 515, 868, 1390), (1180, 2630, 4270, 6100)

    def strike(at, gain):
        place(out, burst(r, 0.005, 300, 6000, 0.0003), at, gain)
        place(out, knock(r, block, 0.06), at, 0.8 * gain)
        place(out, knock(r, wrench, 0.09), at, 0.45 * gain)

    strike(0.03, 0.8)
    for k in range(9):  # ratchet
        at = 0.3 + 0.045 * k + r.normal(0, 0.004)
        place(out, knock(r, (1900, 3300, 5200), 0.006), at, r.uniform(0.3, 0.5))
        place(out, burst(r, 0.002, 2000, 8000), at, 0.25)
    m = samples(0.3)
    scrape = noise(r, m, 1800, 6000) * wander(r, m, 40) * curve(m, (0, 0), (0.08, 1), (0.3, 0))
    place(out, scrape, 0.74, 0.35)
    strike(1.08, 0.9)
    strike(1.31, 0.65)
    return reverb(r, out, 0.35, 0.15)


def pour(r):
    n = samples(1.6)
    flow = curve(n, (0, 0), (0.18, 1), (1.25, 0.9), (1.58, 0))
    stream = noise(r, n, 500, 3500, tilt=0.5) * (0.4 + 0.6 * wander(r, n, 18))
    filling = swept(r, curve(n, (0, 260), (1.6, 640)), 50)  # air space in the tank shrinking
    out = (0.35 * stream + 0.3 * filling) * flow
    at = 0.14
    while at < 1.3:  # glugs as air gulps back into the can
        place(out, bubble(r.uniform(140, 260), r.uniform(0.022, 0.035), 0.3), at, r.uniform(0.35, 0.6))
        place(out, burst(r, 0.022, 150, 900, 0.01), at, 0.25)
        at += r.uniform(0.15, 0.23)
    for _ in range(280):
        place(out, bubble(r.uniform(500, 2200), r.uniform(0.002, 0.01)),
              r.uniform(0.06, 1.42), r.uniform(0.02, 0.18))
    return out


def ignite(r):
    n = samples(1.3)
    whoosh = noise(r, n, 60, 500, tilt=0.5) * curve(n, (0, 0), (0.06, 0.35), (0.28, 1), (0.6, 0.45), (1.3, 0.2))
    flare = noise(r, n, 500, 3500, tilt=0.5) * curve(n, (0, 0), (0.12, 0.2), (0.3, 1), (0.6, 0.2), (1.3, 0.05))
    out = (whoosh + 0.6 * flare) * (0.7 + 0.3 * wander(r, n, 14))
    place(out, burst(r, 0.1, 30, 160, 0.06), 0.18, 0.8)
    for _ in range(70):
        place(out, crackle(r), r.uniform(0.2, 1.25), 0.6 * r.uniform(0.2, 1) ** 2)
    return out


def foghorn(r):
    n = samples(4.4)
    # the pitch sags at the end: the grunt of an air horn running out of pressure
    pitch = curve(n, (0, 76), (0.35, 87), (2.5, 87), (3.0, 64), (4.4, 62))
    reed = harmonics(pitch, 20, 0.8) + 0.35 * harmonics(pitch * 1.004, 20, 0.8)
    horn = norm(0.25 * norm(reed) + formants(reed, (175, 4, 1), (520, 5, 0.6)))
    breath = noise(r, n, 200, 900)
    dry = (horn + 0.05 * breath) * curve(n, (0, 0), (0.35, 1), (2.6, 0.9), (3.1, 0))
    dry = filt(dry, hi=800)  # distance eats the highs
    echo = np.zeros(n)
    place(echo, dry, 0.45, 0.22)
    place(echo, dry, 0.95, 0.1)
    return reverb(r, dry + filt(echo, hi=450), 2.2, 0.6, tone=700)


def dawn(r):
    n = samples(4.5)
    t = clock(n)
    pad = np.zeros(n)
    # D major with an added ninth, opening from the bottom up
    for k, freq in enumerate((73.4, 146.8, 220.0, 293.7, 370.0, 440.0, 659.3)):
        voice = sum(np.sin(2 * np.pi * freq * detune * h * t + r.uniform(0, 2 * np.pi)) / h ** 2.2
                    for detune in (0.997, 1.0, 1.003) for h in (1, 2, 3, 4))
        env = curve(n, (0.13 * k, 0), (1.4 + 0.16 * k, 1), (2.7, 0.8), (4.4, 0))
        pad += voice * env ** 1.5 / (1 + 0.35 * k)
    air = noise(r, n, 1500, 5000, tilt=0.5) * curve(n, (0, 0), (2.0, 1), (4.2, 0))
    return reverb(r, norm(filt(pad, hi=1800)) + 0.04 * air, 2.0, 0.5, tone=3000)


def hurt(r):
    out = np.zeros(samples(0.8))
    place(out, thump(68, 0.065), 0.004, 1.0)
    place(out, burst(r, 0.03, 60, 700, 0.002), 0.004, 0.9)
    place(out, burst(r, 0.012, 600, 3000), 0.01, 0.35)  # cloth
    m = samples(0.5)
    gasp = formants(noise(r, m, 200, 6000, tilt=0.3), (650, 5, 1), (1150, 7, 0.7), (2700, 8, 0.45))
    place(out, gasp * curve(m, (0, 0), (0.08, 1), (0.2, 0.55), (0.5, 0)), 0.15, 0.55)
    grunt = formants(croak(r, curve(m, (0, 135), (0.25, 95)), 0.03), (580, 6, 1), (1000, 7, 0.5))
    place(out, grunt * curve(m, (0, 0), (0.025, 1), (0.1, 0.5), (0.24, 0)), 0.05, 0.5)
    return out


# --- fighting back -----------------------------------------------------------

def flare_shot(r):
    out = np.zeros(samples(1.4))
    place(out, burst(r, 0.02, 120, 5000, 0.0005), 0.004, 1.0)  # the charge
    place(out, thump(95, 0.05), 0.004, 0.9)
    place(out, knock(r, (900, 1750, 3100), 0.03), 0.01, 0.25)  # the hammer
    m = samples(1.1)
    rush = noise(r, m, 900, 7000, tilt=0.3) * curve(m, (0, 0), (0.05, 1), (0.4, 0.45), (1.1, 0))
    place(out, rush * (0.6 + 0.4 * wander(r, m, 40)), 0.03, 0.55)
    return reverb(r, np.tanh(1.5 * out), 0.8, 0.25)


def flare_loop(r):
    n = samples(6)
    hiss = noise(r, n, 2000, 9000) * (0.55 + 0.45 * wander(r, n, 18))
    body = noise(r, n, 200, 1200, tilt=0.5) * (0.5 + 0.5 * wander(r, n, 6))
    out = 0.5 * hiss + 0.3 * body
    for _ in range(160):
        place(out, crackle(r), r.uniform(0, 6), r.uniform(0.1, 0.6) ** 2, wrap=True)
    return np.tanh(1.5 * norm(out))


def burn_loop(r):  # skin cooking in the beam
    n = samples(3)
    steam = noise(r, n, 2500, 11000) * (0.4 + 0.6 * wander(r, n, 12) ** 2)
    sear = formants(noise(r, n, 400, 6000), (1200, 4, 1), (3100, 5, 0.7), circular=True) * wander(r, n, 7)
    out = 0.6 * steam + 0.45 * sear
    for _ in range(120):
        place(out, crackle(r), r.uniform(0, 3), r.uniform(0.2, 0.9), wrap=True)
    return np.tanh(1.4 * norm(out))


def explosion(r):
    n = samples(3.5)
    out = noise(r, n, 30, 900, tilt=0.6) * curve(n, (0, 0), (0.02, 1), (0.25, 0.7), (0.9, 0.25), (3.0, 0))
    place(out, burst(r, 0.03, 60, 8000, 0.0005), 0.0, 1.2)
    place(out, thump(48, 0.22), 0.0, 1.4)
    for _ in range(140):  # splinters and stones coming down
        chip = knock(r, (r.uniform(300, 900), r.uniform(1200, 2600)), 0.008)
        place(out, chip, 0.15 + r.beta(2, 5) * 2.2, r.uniform(0.03, 0.2))
    return reverb(r, np.tanh(2.2 * norm(out)), 1.8, 0.35, tone=1500)


def wave_call(r):
    out = np.zeros(samples(3.0))
    for at, gain in ((0.0, 0.8), (0.42, 0.9), (0.84, 1.1)):  # three blows on a hollow hull
        place(out, thump(52, 0.16), at, gain)
        place(out, knock(r, (88, 143, 231, 355), 0.35), at, 0.5 * gain)
    n = len(out)
    pitch = curve(n, (0, 55), (1.2, 62), (3.0, 49))
    groan = formants(harmonics(pitch, 16, 0.9) + 0.4 * noise(r, n, 80, 600), (160, 5, 1), (390, 6, 0.6))
    out += 0.55 * groan * curve(n, (0.5, 0), (1.3, 1), (2.9, 0))
    return reverb(r, np.tanh(1.6 * norm(out)), 1.6, 0.4, tone=900)


def craft(r):
    out = np.zeros(samples(1.1))
    for at, gain in ((0.02, 0.8), (0.24, 0.6), (0.62, 0.9)):
        place(out, knock(r, (640, 1330, 2480, 4100), 0.03), at, gain)
        place(out, burst(r, 0.004, 800, 7000), at, 0.4 * gain)
    for k in range(6):  # a twist of waxed paper
        place(out, burst(r, 0.02, 2500, 8000, 0.005), 0.34 + 0.04 * k, 0.2)
    return reverb(r, out, 0.3, 0.12)


def upgrade(r):
    out = np.zeros(samples(2.4))
    t = clock(samples(1.8))
    for at, freq in ((0.0, 587.3), (0.14, 740.0), (0.28, 880.0)):
        bell = sum(np.sin(2 * np.pi * freq * h * t) * np.exp(-t * h / 0.55) / h for h in (1, 2.01, 3.02))
        place(out, bell * np.minimum(t / 0.004, 1), at, 0.6)
    return reverb(r, out, 1.4, 0.35, tone=5000)


def dry_fire(r):
    out = np.zeros(samples(0.2))
    place(out, burst(r, 0.001, 1500, 8000, 0.0001), 0.004, 0.5)
    place(out, knock(r, (1400, 2800), 0.01), 0.004, 0.6)
    return out


# --- the creature ------------------------------------------------------------

def creature_idle(r, seconds, breaths, click_runs):
    out = np.zeros(samples(seconds))
    for start, length, pitch, level in breaths:
        m = samples(length)
        env = curve(m, (0, 0), (0.3 * length, 1), (0.65 * length, 0.7), (length, 0))
        gurgle = 0.12 + 0.88 * wander(r, m, 22) ** 2  # water rattling in the throat
        air = formants(noise(r, m, 150, 5000, tilt=0.5), (420, 6, 1), (1150, 8, 0.6), (2600, 9, 0.4))
        voice = formants(croak(r, curve(m, (0, pitch), (length, 0.7 * pitch))),
                         (300, 4, 1), (850, 6, 0.7), (2100, 8, 0.3))
        place(out, (0.6 * air + 0.9 * voice) * gurgle * env, start, level)
        for _ in range(int(45 * length)):
            place(out, bubble(r.uniform(220, 900), r.uniform(0.004, 0.018), 0.25),
                  start + r.uniform(0.1, 0.9) * length, level * r.uniform(0.02, 0.18))
    for at, count, gap in click_runs:
        throat_clicks(r, out, at, count, gap, 0.45)
    return reverb(r, np.tanh(2 * norm(out)), 0.6, 0.12, tone=3000)


def creature_attack(r):
    n = samples(1.0)
    pitch = curve(n, (0, 420), (0.12, 1050), (0.5, 900), (1.0, 470)) * (0.88 + 0.24 * wander(r, n, 70))
    voice = norm(harmonics(pitch, 8, 1) + harmonics(pitch * 1.37, 6, 1))  # two pitches that clash
    # a 45-75 Hz flutter is what makes a scream sound harsh
    voice *= 1 - 0.7 * (0.5 + 0.5 * osc(curve(n, (0, 75), (1, 45)))) ** 2
    raw = voice + 0.9 * noise(r, n, 900, 7000)
    shriek = formants(raw, (1300, 3, 1), (2800, 4, 0.9), (4300, 5, 0.6)) + 0.3 * norm(raw)
    gargle = formants(croak(r, np.full(n, 90.0)), (500, 4, 1), (1400, 5, 0.5))
    env = curve(n, (0, 0), (0.03, 1), (0.55, 0.85), (0.92, 0))
    return reverb(r, np.tanh(2.2 * (norm(shriek) + 0.35 * gargle)) * env, 0.5, 0.15)


def creature_flee(r):
    n = samples(1.5)
    hiss = formants(noise(r, n, 1500, 10000), (3400, 2, 1), (6500, 3, 0.7))
    hiss *= curve(n, (0, 0), (0.04, 1), (0.5, 0.65), (1.35, 0)) * (0.6 + 0.4 * wander(r, n, 30))
    tremble = 1 + 0.05 * np.sin(2 * np.pi * 11 * clock(n)) + 0.2 * (wander(r, n, 35) - 0.5)
    pitch = curve(n, (0.1, 700), (0.35, 980), (1.4, 320)) * tremble
    raw = harmonics(pitch, 7, 1.3) * (0.4 + 0.6 * wander(r, n, 45)) + 1.2 * noise(r, n, 500, 4000)
    whine = formants(raw, (900, 3, 1), (2300, 5, 0.6)) * curve(n, (0.08, 0), (0.3, 1), (0.85, 0.6), (1.42, 0))
    gargle = formants(croak(r, curve(n, (0, 110), (1.4, 60))), (450, 4, 1), (1300, 5, 0.5))
    out = 0.6 * hiss + 0.7 * whine + 0.4 * gargle * curve(n, (0.15, 0), (0.5, 1), (1.4, 0))
    for _ in range(60):  # skin spitting under the light
        place(out, crackle(r), r.uniform(0.02, 0.9), r.uniform(0.03, 0.2))
    throat_clicks(r, out, 1.12, 5, 0.05, 0.25)
    return reverb(r, out, 0.5, 0.15)


def creature_die(r):
    n = samples(1.8)
    pitch = curve(n, (0, 880), (0.2, 640), (0.9, 230), (1.8, 70)) * (1 + 0.18 * (wander(r, n, 28) - 0.5))
    raw = harmonics(pitch, 9, 1.1) + 0.8 * noise(r, n, 500, 5000)
    wail = formants(raw, (700, 3, 1), (1900, 4, 0.7), (3300, 6, 0.4)) * curve(n, (0, 0), (0.02, 1), (0.7, 0.6), (1.5, 0))
    gurgle = formants(croak(r, curve(n, (0, 80), (1.8, 30))), (320, 4, 1), (900, 5, 0.6))
    hiss = noise(r, n, 2000, 10000) * curve(n, (0.2, 0), (0.6, 1), (1.8, 0))
    out = 0.8 * wail + 0.5 * gurgle * curve(n, (0.3, 0), (0.9, 1), (1.8, 0)) + 0.4 * hiss
    for _ in range(90):
        place(out, crackle(r), r.uniform(0.1, 1.5), r.uniform(0.1, 0.6))
    place(out, burst(r, 0.12, 40, 300, 0.01), 1.05, 0.8)  # what is left hits the ground
    return reverb(r, np.tanh(1.8 * norm(out)), 0.9, 0.2)


def screech(r):  # the warning before one dashes through the light
    n = samples(0.9)
    pitch = curve(n, (0, 520), (0.35, 1350), (0.9, 1100)) * (0.9 + 0.2 * wander(r, n, 55))
    raw = harmonics(pitch, 7, 0.9) + 0.7 * noise(r, n, 1500, 8000)
    cry = formants(raw, (1600, 3, 1), (3200, 4, 0.8)) * curve(n, (0, 0), (0.08, 1), (0.6, 0.8), (0.88, 0))
    return reverb(r, np.tanh(2 * norm(cry)), 0.6, 0.18)


def roar(r):
    n = samples(2.2)
    pitch = curve(n, (0, 60), (0.3, 105), (1.4, 80), (2.2, 45)) * (0.9 + 0.2 * wander(r, n, 25))
    throat = croak(r, pitch, 0.12) + 0.5 * norm(harmonics(pitch, 12, 1))
    voice = formants(throat, (240, 3, 1), (620, 4, 0.9), (1500, 5, 0.4))
    breath = formants(noise(r, n, 100, 3000, tilt=0.4), (500, 3, 1), (1300, 4, 0.5))
    env = curve(n, (0, 0), (0.12, 1), (1.4, 0.85), (2.15, 0))
    return reverb(r, np.tanh(2.6 * norm(voice + 0.6 * breath)) * env, 1.2, 0.3, tone=2000)


def stomp(r):
    out = np.zeros(samples(0.7))
    place(out, thump(42, 0.09), 0.004, 1.0)
    place(out, burst(r, 0.05, 40, 500, 0.004), 0.004, 0.8)
    for _ in range(30):
        place(out, burst(r, 0.002, 900, 6000), 0.02 + r.exponential(0.05), r.uniform(0.03, 0.2))
    return out


# --- the one that does not burn ----------------------------------------------

def stalker_loop(r):  # heard behind you: waterlogged joints creaking, and water running off it
    n = samples(4)
    out = np.zeros(n)
    for at, length, start, end, level in ((0.15, 0.9, 14, 34, 1.0), (1.55, 0.6, 38, 18, 0.7), (2.5, 1.1, 11, 29, 0.9)):
        m = samples(length)
        creak = formants(croak(r, curve(m, (0, start), (length, end)), 0.12), (620, 14, 1), (1480, 18, 0.8), (2900, 20, 0.35))
        swell = curve(m, (0, 0), (0.25 * length, 1), (0.8 * length, 0.7), (length, 0))
        place(out, creak * swell, at, level, wrap=True)
    hollow = formants(noise(r, n, 90, 900, tilt=0.5), (170, 5, 1), (430, 7, 0.5), circular=True)
    out += 0.45 * hollow * (0.25 + 0.75 * wander(r, n, 1.5) ** 2)
    out += 0.05 * noise(r, n, 2500, 8000) * wander(r, n, 5) ** 2
    for _ in range(46):  # drips
        place(out, bubble(r.uniform(500, 1900), r.uniform(0.004, 0.012)), r.uniform(0, 4), r.uniform(0.08, 0.4), wrap=True)
    return np.tanh(1.5 * norm(out))


def stalker_step(r):  # something heavy and sodden set down, then dragged on
    out = np.zeros(samples(0.7))
    place(out, thump(52, 0.08), 0.005, 0.9)
    place(out, burst(r, 0.05, 150, 2200, 0.006), 0.012, 0.7)
    for _ in range(26):
        place(out, bubble(r.uniform(250, 1200), r.uniform(0.004, 0.015)), 0.02 + r.exponential(0.07), r.uniform(0.05, 0.3))
    m = samples(0.42)
    drag = noise(r, m, 500, 3500, tilt=0.4) * wander(r, m, 28) * curve(m, (0, 0), (0.12, 1), (0.42, 0))
    place(out, drag, 0.2, 0.45)
    return out


SOUNDS = {  # name: (maker, peak in dBFS)
    "amb_wind": (amb_wind, -10),
    "amb_sea": (amb_sea, -9),
    "amb_rain": (amb_rain, -11),
    "amb_night": (amb_night, -12),
    "gen_loop": (gen_loop, -9),
    "fire_loop": (fire_loop, -9),
    "heartbeat_loop": (heartbeat_loop, -9),
    "thunder_1": (lambda r: thunder(r, 6.0, 2.5, 1.0, 0.12), -3),  # overhead
    "thunder_2": (lambda r: thunder(r, 7.0, 1.4, 0.25, 0.2), -3),
    "thunder_3": (lambda r: thunder(r, 8.0, 0.7, 0.0, 0.3), -3),  # far out at sea
    "step_1": (lambda r: step(r, 1.0, 0.5, 0.12), -3),
    "step_2": (lambda r: step(r, 0.45, 1.0, 0.15), -3),
    "step_3": (lambda r: step(r, 0.8, 0.8, 0.10), -3),
    "step_4": (lambda r: step(r, 1.25, 0.3, 0.17), -3),
    "step_5": (lambda r: step(r, 0.65, 0.9, 0.135), -3),
    "take": (take, -3),
    "click": (click, -3),
    "repair": (repair, -3),
    "pour": (pour, -3),
    "ignite": (ignite, -3),
    "foghorn": (foghorn, -3),
    "dawn": (dawn, -3),
    "creature_idle_1": (lambda r: creature_idle(r, 2.4, [(0.0, 1.7, 48, 1.0)], [(1.6, 7, 0.07)]), -3),
    "creature_idle_2": (lambda r: creature_idle(r, 1.6, [(0.4, 1.05, 75, 0.9)], [(0.03, 11, 0.032)]), -3),
    "creature_idle_3": (lambda r: creature_idle(
        r, 2.9, [(0.0, 1.1, 36, 0.7), (1.25, 1.5, 56, 1.0)], [(1.05, 4, 0.05), (2.6, 3, 0.08)]), -3),
    "creature_attack": (creature_attack, -3),
    "creature_flee": (creature_flee, -3),
    "hurt": (hurt, -3),
    "flare_shot": (flare_shot, -3),
    "flare_loop": (flare_loop, -10),
    "burn_loop": (burn_loop, -9),
    "explosion": (explosion, -1),
    "wave_call": (wave_call, -3),
    "craft": (craft, -3),
    "upgrade": (upgrade, -6),
    "dry_fire": (dry_fire, -6),
    "creature_die": (creature_die, -3),
    "screech": (screech, -3),
    "roar": (roar, -2),
    "stomp": (stomp, -3),
    "stalker_loop": (stalker_loop, -6),
    "stalker_step": (stalker_step, -3),
}


def write(path, sound, peak_db, loop):
    channels = np.array([filt(c, lo=20, circular=loop) for c in np.atleast_2d(sound)])
    if not loop:
        fade = int(min(0.15 * channels.shape[1], 0.8 * SR))
        channels[:, -fade:] *= np.linspace(1, 0, fade)
    channels *= 10 ** (peak_db / 20) / np.max(np.abs(channels))
    with wave.open(str(path), "wb") as file:
        file.setnchannels(len(channels))
        file.setsampwidth(2)
        file.setframerate(SR)
        file.writeframes(np.round(channels.T * 32767).astype("<i2").tobytes())


def main():
    if len(sys.argv) != 2:
        sys.exit(__doc__)
    folder = Path(sys.argv[1])
    folder.mkdir(parents=True, exist_ok=True)
    for name, (make, peak_db) in SOUNDS.items():
        r = np.random.default_rng(zlib.crc32(name.encode()))
        loop = name.startswith("amb_") or name.endswith("_loop")
        write(folder / f"{name}.wav", make(r), peak_db, loop)
        print(name)


if __name__ == "__main__":
    main()
