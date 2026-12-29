# SPDX-License-Identifier: MPL-2.0
"""Every sound and kit alone in the simulator, a phrase each, its loudness measured -> tools/levels.json (then make_songs.py
again). python level.py OUTDIR"""
import json, re, subprocess, sys, wave
import numpy as np
from pathlib import Path
from scipy import signal as sg
ROOT = Path(__file__).resolve().parents[1]; OUT = Path(sys.argv[1]).resolve(); LF = ROOT / "tools/levels.json"
src = (ROOT / "songs.h").read_text()
def names(n): return re.findall(r'"([^"]+)"', re.search(n + r"\[\w+\] = \{(.*?)\};", src)[1])
SND, KIT = names("SND"), names("KITP"); lev = json.loads(LF.read_text()) if LF.exists() else {}
def start(d, s):
    d = OUT / d; d.mkdir(parents=True, exist_ok=True); (d / "s.txt").write_text(s)
    return d, subprocess.Popen([ROOT / "build/host/rack_host", d / "s.txt", d], stdout=subprocess.PIPE, text=True)
def loud(f):
    w = wave.open(str(f)); b = w.getsampwidth(); x = np.frombuffer(w.readframes(w.getnframes()), {2: "<i2", 4: "<i4"}[b]).reshape(-1, w.getnchannels()) / 2 ** (8 * b - 1)
    k = sg.sosfilt(sg.butter(2, 60, "high", fs=44100, output="sos"), x, axis=0); hs = k - .37 * sg.sosfilt(sg.butter(1, 1600, "low", fs=44100, output="sos"), k, axis=0)
    e = (hs ** 2).sum(1); q = e[:len(e) // 17640 * 17640].reshape(-1, 17640).mean(1); L = 10 * np.log10(q + 1e-12); g = L[L > L.max() - 12]
    return 10 * np.log10((10 ** (g / 10)).mean()), 20 * np.log10(np.abs(x).max() + 1e-9), int((np.abs(np.diff(x[:, 0])) > .5).sum())
def end(p): o = p.communicate()[0].splitlines(); return [x for x in o if "FAIL" in x], (re.findall(r"render ([\d.]+)%", o[-1]) or ["?"])[0]
MASK = list(map(int, re.search(r"SND_T\[NSND\] = \{(.*?)\}", src)[1].split(",")))
def order(ty): return [i for o in range(3) for i, m in enumerate(MASK) if m >> ty & 1 and (0 if m == 1 << ty else 2 if m == 62 else 1) == o]
jobs = []                                                # the type by K1 on track 3 (it starts as chords, 2), the sound by ALGO; the drums on track 1
for t, L in ((1, SND), (0, KIT)):
    for i, n in enumerate(L):
        ty = next(x for x in (2, 1, 3, 4, 5) if MASK[i] >> x & 1) if t else 0; at = order(ty).index(i) if t else i
        bass = ty == 1; keys = [] if not t else ["0", "0"] if bass else ["0 7 11", "5 9 12"]
        s = "wait 900\nmaster 4096\n" + ("" if t else "turn SELECT -2 60\n") + "tap EDIT\n" + (f"turn K1 {ty - 2} 400\nwait 300\n" if t and ty != 2 else "") + (f"turn ALGO {at} 60\n" if at else "")
        s += f"wait 900\nexpect snd{2 if t else 0} {i}\nwav a.wav\n"
        for c in keys * 2: s += "".join(f"key {k} down\n" for k in c.split()) + "wait 800\n" + "".join(f"key {k} up\n" for k in c.split()) + "wait 300\n"
        if not t: s += "".join(f"tapkey w{w}\nwait 170\n" for w in (0, 3, 1, 3, 0, 0, 1, 4) * 3)
        jobs.append((n, -23.0 if bass else -21.0 if t else -22.5, start(f"s{t}_{i}", s + "wait 300\nwavstop\n")))
for n, goal, (d, p) in jobs:
    f, c = end(p); l, pk, j = loud(d / "a.wav"); g = lev.get(n, 60); lev[n] = int(np.clip(round(g + (goal - l) / .4), 10, 127))
    print(f"{n:11} {l:6.1f} peak {pk:5.1f} jumps {j:3} gain {g} -> {lev[n]} cpu {c} {f}")
LF.write_text(json.dumps(lev, indent=0))
