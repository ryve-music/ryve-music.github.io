# SPDX-License-Identifier: MPL-2.0
"""LUMEN's four drum kits, synthesized here at 4 x 44.1 kHz, kept as 4-bit ADPCM -> data/drums.h (and a WAV to hear them:
make_drums.py OUT.wav). Eight sounds a kit: kick, snare, clap, hat, open hat, tom, rim, shaker / bell"""
import numpy as np, sys, wave
from scipy import signal as sg
from pathlib import Path
SR, OS = 44100, 4
FS = SR * OS
rng = np.random.default_rng(5)
def tm(d): return np.arange(int(d * FS)) / FS
def noise(t): return rng.standard_normal(len(t))
def bp(x, lo, hi, o=2): return sg.sosfilt(sg.butter(o, [lo, hi], "band", fs=FS, output="sos"), x)
def hp(x, f, o=2): return sg.sosfilt(sg.butter(o, f, "high", fs=FS, output="sos"), x)
def lp(x, f, o=2): return sg.sosfilt(sg.butter(o, f, "low", fs=FS, output="sos"), x)
def sat(x, g): return np.tanh(x * g) / np.tanh(g)
def ex(t, d): return np.exp(-t / d)
def sweep(t, f0, f1, d, d2=None, f2=None):
    f = f1 + (f0 - f1) * ex(t, d)
    if f2: f += (f2 - f0) * ex(t, d2)
    return np.sin(2 * np.pi * np.cumsum(f) / FS)
def metal(t, base, r=(1, 1.342, 1.2312, 1.6532, 1.9523, 2.1523)): return sum(sg.square(2 * np.pi * base * k * t + i) for i, k in enumerate(r)) / 6
def bell(t, f, r, a, d): return sum(aa * np.sin(2 * np.pi * f * k * t) * ex(t, dd) for k, aa, dd in zip(r, a, d))
def modes(t, f, r, a, d): return bell(t, f, r, a, d)
def click(t, d=.0012, f=3500): return lp(noise(t), f) * ex(t, d)
def burst(t, times, d): return sum(np.where(t >= s, ex(np.maximum(t - s, 0), d), 0) for s in times)
def fin(x, d, peak=.92, fade=.02):
    x = x[:int(d * FS)]; x = sg.resample_poly(np.concatenate([x, np.zeros(800)]), 1, OS)[:int(d * SR)]
    x = sg.sosfilt(sg.butter(1, 22, "high", fs=SR, output="sos"), x)
    n = int(fade * SR); x[-n:] *= np.cos(np.linspace(0, np.pi / 2, n)) ** 2
    return x / np.abs(x).max() * peak
def kit_studio():
    t = tm(.6); a = 1 - ex(t, .0006)
    kick = sat(sweep(t, 165, 49, .028, .004, 900) * ex(t, .17) * a * 1.0 + .16 * click(t, .0015, 6000), 1.7)
    t2 = tm(.4)
    body = sweep(t2, 260, 186, .012) * ex(t2, .055) + .55 * sweep(t2, 420, 331, .01) * ex(t2, .035)
    sn = sat(.9 * body + .62 * bp(noise(t2), 1800, 9500) * ex(t2, .075) + .5 * hp(noise(t2), 5200) * ex(t2, .032), 1.5)
    t3 = tm(.42); cl = bp(noise(t3), 850, 3300) * (burst(t3, [0, .0105, .0215], .0042) + .8 * np.where(t3 > .031, ex(np.maximum(t3 - .031, 0), .075), 0)) + .25 * hp(noise(t3), 5000) * burst(t3, [0, .0105, .0215, .031], .012)
    t4 = tm(.12); hh = hp(metal(t4, 412) * .8 + .55 * noise(t4), 7600, 4) * ex(t4, .02) * (1 - ex(t4, .0003))
    t5 = tm(.5); oh = hp(metal(t5, 412) * .9 + .5 * noise(t5), 6900, 4) * (.7 * ex(t5, .13) + .3 * ex(t5, .03))
    t6 = tm(.42); tom = sat(sweep(t6, 210, 118, .03) * ex(t6, .12) + .06 * click(t6), 1.4)
    t7 = tm(.11); rim = modes(t7, 1720, (1, 1.47, .48), (1, .6, .5), (.011, .008, .02)) + .3 * click(t7, .0008, 9000)
    t8 = tm(.16); sh = hp(bp(noise(t8), 4200, 11500), 4200) * (np.minimum(1, t8 / .018) ** 1.5) * ex(np.maximum(t8 - .018, 0), .034)
    return [fin(kick, .52), fin(sn, .3), fin(cl, .32), fin(hh, .1, .6), fin(oh, .42, .6), fin(tom, .36, .85), fin(rim, .09, .75), fin(sh, .15, .5)]
def kit_eight():
    t = tm(1.1)
    kick = sat(sweep(t, 118, 46.5, .035, .005, 420) * (.25 * ex(t, .08) + .75 * ex(t, .36)) + .05 * click(t, .002, 4000), 1.35)
    t2 = tm(.35); sn = .75 * np.sin(2 * np.pi * 178 * t2) * ex(t2, .05) + .5 * np.sin(2 * np.pi * 335 * t2) * ex(t2, .032) + .6 * hp(noise(t2), 2400) * ex(t2, .062)
    t3 = tm(.4); cl = bp(noise(t3), 780, 2100) * (burst(t3, [0, .011, .022], .0038) + .65 * np.where(t3 > .033, ex(np.maximum(t3 - .033, 0), .09), 0))
    m = lambda t: bp(metal(t, 263), 6500, 11500) + .5 * bp(metal(t, 317), 9000, 15000)
    t4 = tm(.1); hh = m(t4) * ex(t4, .016)
    t5 = tm(.55); oh = m(t5) * ex(t5, .15)
    t6 = tm(.6); tom = sweep(t6, 178, 92, .05) * ex(t6, .16) + .03 * lp(noise(t6), 1200) * ex(t6, .05)
    t7 = tm(.1); rim = np.tanh(3 * (np.sin(2 * np.pi * 1667 * t7) + np.sin(2 * np.pi * 455 * t7))) * ex(t7, .009)
    t8 = tm(.4); cb = bp(sg.square(2 * np.pi * 540 * t8) + sg.square(2 * np.pi * 800 * t8), 600, 3200) * (.6 * ex(t8, .012) + .4 * ex(t8, .11))
    return [fin(kick, 1.0, fade=.12), fin(sn, .26), fin(cl, .36), fin(hh, .085, .55), fin(oh, .46, .55), fin(tom, .48, .85), fin(rim, .06, .7), fin(cb, .33, .55)]
def kit_glass():
    t = tm(.5); kick = sat(sweep(t, 120, 52, .022) * ex(t, .13) * (1 - ex(t, .0015)) + .05 * lp(noise(t), 900) * ex(t, .01), 1.1)
    t2 = tm(.35); sn = .55 * bp(noise(t2), 1300, 6500) * ex(t2, .045) + .5 * modes(t2, 1180, (1, 2.32, 4.25), (.7, .35, .16), (.045, .03, .016)) + .55 * sweep(t2, 230, 180, .01) * ex(t2, .04)
    t3 = tm(.25); snap = bp(noise(t3), 1500, 3900) * (.5 * ex(t3, .003) + np.where(t3 > .012, ex(np.maximum(t3 - .012, 0), .022), 0)) + .3 * modes(t3, 2210, (1, 1.51), (.6, .4), (.018, .012))
    t4 = tm(.12); hh = hp(noise(t4), 9000, 4) * ex(t4, .013) + .14 * modes(t4, 6200, (1, 1.37, 1.83), (1, .8, .6), (.022, .017, .014))
    t5 = tm(.55); oh = hp(noise(t5), 8200, 4) * ex(t5, .085) * .7 + .2 * modes(t5, 5300, (1, 1.31, 1.74, 2.17), (1, .8, .6, .5), (.16, .13, .1, .08))
    t6 = tm(.6); bot = sat(modes(t6, 392, (1, 2.76, 5.4), (1, .28, .1), (.13, .06, .025)) + .1 * click(t6, .003, 5000), 1.1)
    t7 = tm(.2); tap = modes(t7, 2640, (1, 1.83, 2.71), (1, .5, .3), (.03, .018, .01)) + .15 * click(t7, .001, 12000)
    t8 = tm(.7); ch = modes(t8, 1568, (1, 2.756, 5.404, 1.004), (1, .45, .16, .7), (.24, .12, .05, .2)) * (1 - ex(t8, .0008))
    return [fin(kick, .4, .9), fin(sn, .24, .85), fin(snap, .16, .85), fin(hh, .09, .5), fin(oh, .36, .5), fin(bot, .42, .75), fin(tap, .13, .6), fin(ch, .62, .5, .1)]
def kit_dust():
    lo = lambda x, f=7800: lp(x, f, 3)
    t = tm(.42); kick = lo(sat(sweep(t, 190, 57, .02, .006, 480) * ex(t, .11) + .22 * click(t, .004, 2600), 3.2), 5200)
    t2 = tm(.35); sn = lo(sat(.8 * sweep(t2, 300, 205, .01) * ex(t2, .06) + .7 * bp(noise(t2), 900, 6500) * ex(t2, .085), 2.8))
    t3 = tm(.35); cl = lo(sat(bp(noise(t3), 700, 4200) * (burst(t3, [0, .009, .02, .027], .006) + .6 * np.where(t3 > .034, ex(np.maximum(t3 - .034, 0), .06), 0)), 1.6))
    t4 = tm(.12); hh = lo(sat(bp(metal(t4, 380) + .8 * noise(t4), 4800, 10500) * ex(t4, .021), 2), 9500)
    t5 = tm(.42); oh = lo(sat(bp(metal(t5, 380) + .8 * noise(t5), 4300, 10000) * ex(t5, .1), 2), 9500)
    t6 = tm(.35); tom = lo(sat(sweep(t6, 260, 152, .02) * ex(t6, .085) + .1 * bp(noise(t6), 300, 1500) * ex(t6, .03), 2.4), 5000)
    t7 = tm(.12); rim = lo(sat(modes(t7, 880, (1, 1.9, 2.85), (1, .7, .4), (.016, .01, .007)) + .4 * click(t7, .001, 7000), 2))
    t8 = tm(.2); tb = lo(hp(noise(t8), 5200) * (.5 * ex(t8, .006) + np.where(t8 > .024, ex(np.maximum(t8 - .024, 0), .036), 0)) + .25 * modes(t8, 5100, (1, 1.22, 1.5), (1, 1, .7), (.05, .045, .04)), 10500)
    return [fin(kick, .34), fin(sn, .27, .9), fin(cl, .24, .85), fin(hh, .1, .55), fin(oh, .32, .55), fin(tom, .27, .85), fin(rim, .08, .75), fin(tb, .17, .5)]
IX = [-1, -1, -1, -1, 2, 4, 6, 8]
ST = [7]
SS = [7,8,9,10,11,12,13,14,16,17,19,21,23,25,28,31,34,37,41,45,50,55,60,66,73,80,88,97,107,118,130,143,157,173,190,209,230,253,279,307,337,371,408,449,494,544,598,658,724,796,876,963,1060,1166,1282,1411,1552,1707,1878,2066,2272,2499,2749,3024,3327,3660,4026,4428,4871,5358,5894,6484,7132,7845,8630,9493,10442,11487,12635,13899,15289,16818,18500,20350,22385,24623,27086,29794,32767]
def adpcm(x):
    x = np.round(x * 32000).astype(int); p, i, o, y = 0, 0, [], []
    i0 = int(np.searchsorted(SS, max(7, abs(x[:24]).max() // 3)));  i0 = min(i0, 88); i = i0
    for v in x:
        s = SS[i]; d = v - p; c = 8 if d < 0 else 0; d = abs(d); dd = s >> 3
        for b, k in ((4, s), (2, s >> 1), (1, s >> 2)):
            if d >= k: c |= b; d -= k; dd += k
        p = max(-32768, min(32767, p - dd if c & 8 else p + dd)); i = max(0, min(88, i + IX[c & 7])); o.append(c); y.append(p)
    if len(o) & 1: o.append(0)
    return i0, bytes(a | b << 4 for a, b in zip(o[::2], o[1::2])), np.array(y) / 32000
K = [("Studio", kit_studio()), ("Eight", kit_eight()), ("Glass", kit_glass()), ("Dust", kit_dust())]
blob, tab, hear, worst = b"", [], [], []
for n, k in K:
    for j, x in enumerate(k):
        i0, b, y = adpcm(x); tab.append((len(blob), len(x) & ~1, i0)); blob += b
        worst.append((round(float(10 * np.log10((x ** 2).sum() / ((x - y[:len(x)]) ** 2).sum())), 1), n, j))
        hear += [y, np.zeros(6000)]
print("bytes", len(blob), "signal over coding noise, dB, the least:", sorted(worst)[:6])
o = ["/* made by tools/make_drums.py: IMA ADPCM, 44.1 kHz, low nibble first */", "#define NKIT 4", "#define NLANE 8",
     "static const char *const KIT_N[NKIT] = {" + ", ".join(f'"{n}"' for n, _ in K) + "};",
     "static const struct { uint32_t at, n; uint8_t i0; } DRUM[NKIT * NLANE] = {" + ", ".join(f"{{{a}, {n}, {i}}}" for a, n, i in tab) + "};",
     f"static const uint8_t DRUM_D[{len(blob)}] = {{" + ",".join(map(str, blob)) + "};"]
Path(__file__).resolve().parents[1].joinpath("data/drums.h").write_text("\n".join(o) + "\n")
if len(sys.argv) > 1:
    w = wave.open(sys.argv[1], "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR); w.writeframes((np.concatenate(hear) * 32000).astype("<i2").tobytes()); w.close()
