# SPDX-License-Identifier: MPL-2.0
"""The sounds, the drum kits and the songs RACK comes with -> songs.h. Knobs by their name in dev.h, values 0..127 or the name
of a choice. Each sound's own gain comes from tools/levels.json (measured in the simulator by tools/level.py)."""
import json, re
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
src = (ROOT / "dev.h").read_text().replace("TUNE}}", '{"Tune", K_SEMI, 40, 88, 64, 0}}}')
NAMES = {m[1]: re.findall(r'"([^"]*)"', m[2]) for m in re.finditer(r"static const char \*const (\w+)\[\w+\] = \{(.*?)\};", src, re.S)}
ONE = re.compile(r'\{0\}|\{"([^"]+)", (\w+), (\d+), (\d+), (\d+), (\w+)\}')
def knobs(body): return {x[1]: (i, x[2], int(x[3]), int(x[4]), NAMES.get(x[6])) for i, x in enumerate(ONE.finditer(body)) if x[1]}
def many(name):
    b = src[src.index(f"static const dev_ty {name}["):]; b = b[b.index("\n"):b.index("\n};")]
    return [(m[1], knobs(m[2].partition("{\n")[2])) for m in re.finditer(r"\[(\w+)\] = \{(.*?)(?=\n    \[|\Z)", b, re.S)]
def one(name): b = src[src.index(f"static const dev_ty {name} "):]; return knobs(b[:b.index("};")].partition("{\n")[2])
INS, FXS = many("DI"), many("DF")
KIT, FILT, ENV, MIX, ARP = one("DD"), one("D_FILT"), one("D_ENV"), one("D_MIX"), one("D_ARP")
IDX = {n: i for i, (n, _) in enumerate(INS)}; FDX = {n: i for i, (n, _) in enumerate(FXS)}
SH = {n: i for i, n in enumerate(NAMES["LS_N"])}
LEV = json.loads((ROOT / "tools/levels.json").read_text()) if (ROOT / "tools/levels.json").exists() else {}
def put(table, base, k, v, who):
    assert k in table, (who, k, list(table)); i, kind, lo, hi, names = table[k]
    if isinstance(v, str): v = names.index(v)
    assert lo <= v <= hi, (who, k, v, lo, hi)
    return [base + i, v]
TYPES = ["DRUM", "BASS", "KEYS", "LEAD", "PAD", "STR"]; MASK = []; ty = []      # which types of track a sound is offered to
def rate(r): return 96 + NAMES["SY_N"].index(r) if isinstance(r, str) else r
SND, KITS = [], []
def sound(name, ins, snd={}, f=("Low 24", 100, 10, 64, 60), e=(2, 70, 90, 45), mode="Poly", fx=None, echo=0, verb=0, pump=None, glide=0, lfo=(), kit=None, also=None):
    assert len(name) <= 10, name
    t = KIT if kit is not None else INS[IDX["I_" + ins]][1]; o = []
    for k, v in snd.items(): o += put(t, 0, k, v, name)
    if kit is None:
        for (k, d), v in zip((("Cutoff", 100), ("Reso", 20), ("Env", 64), ("Env time", 60)), f[1:]): o += put(FILT, 8, k, v, name)
        for k, v in zip(("Attack", "Decay", "Sustain", "Release"), e): o += put(ENV, 12, k, v, name)
        if glide: o += put(MIX, 24, "Glide", glide, name)
    ft = FXS[FDX["F_" + fx[0]]][1] if fx else {}
    if fx:
        for k, v in fx[1].items(): o += put(ft, 16, k, v, name)
    o += put(MIX, 24, "Echo", echo, name) + put(MIX, 24, "Reverb", verb, name)
    L = []
    for k, r, d, s in lfo:
        w = put(ft, 16, k[3:], 64, name)[0] if k.startswith("fx.") else next(b + q[k][0] for q, b in ((t, 0), (FILT, 8), (MIX, 24)) if k in q)
        L += [w, rate(r), d, SH[s]]
    tr = LEV.get(name, 90)
    if kit is None: MASK.append(sum(1 << TYPES.index(x) for x in (also or ty)))
    (KITS if kit is not None else SND).append((name, [kit if kit is not None else IDX["I_" + ins], NAMES["FT_N"].index(f[0]), NAMES["MO_N"].index(mode), FDX["F_" + fx[0]] if fx else 0, tr, len(o) // 2, *o, len(L) // 4, *L]))

# ---- basses
ty = ["BASS"]
sound("Round Sub", "ANALOG", {"Shape": 30, "Second": 20, "Sub": 90}, ("Low 24", 58, 20, 84, 50), (2, 74, 90, 34), "Mono", ("SAT", {"Drive": 44, "Shape": "Warm"}), glide=24)
sound("Acid", "ANALOG", {"Shape": 0, "Second": 0}, ("Low 24", 48, 106, 100, 48), (0, 62, 60, 22), "Legato", ("SAT", {"Drive": 62, "Shape": "Tube"}), echo=34, glide=44, lfo=[("Cutoff", "4 bars", 66, "Triangle")])
sound("Reese", "ANALOG", {"Second": 116, "Detune": 84, "Sub": 70}, ("Low 24", 62, 30, 70, 60), (6, 80, 116, 36), "Mono", ("PHASER", {"Rate": 24, "Amount": 70, "Feedback": 44, "Dry/Wet": 56}), glide=34, lfo=[("Cutoff", "1/2", 50, "Sine")])
sound("Rubber FM", "FM", {"Algo": "Pair", "Ratio": 2, "Amount": 66, "Ratio 2": 1, "Amount 2": 40, "Decay": 52}, ("Low 12", 90, 10, 80, 44), (0, 66, 60, 26), "Mono", ("SAT", {"Drive": 40}), glide=20)
sound("Wobble", "WAVE", {"Table": "Peak", "Position": 60, "Width": 40, "Sub": 90}, ("Low 24", 56, 60, 64, 60), (2, 80, 120, 28), "Mono", ("SAT", {"Drive": 66, "Shape": "Hard", "Dry/Wet": 90}), glide=24, lfo=[("Cutoff", "1/8T", 90, "Sine"), ("Position", "1/2", 70, "Triangle")])
sound("Plucked", "STRING", {"Played by": "Pluck", "Ring": 74, "Bright": 58, "Position": 40, "Body": 70}, ("Low 12", 96, 10, 64, 60), (0, 90, 100, 30), "Mono", ("COMP", {"Thresh": 70, "Makeup": 34}), glide=16)
# ---- keys and chords
ty = ["KEYS"]
sound("Deep Keys", "FM", {"Algo": "Keys", "Ratio": 2, "Amount": 50, "Ratio 2": 10, "Amount 2": 24, "Decay": 60}, ("Low 12", 86, 10, 74, 56), (2, 84, 40, 52), fx=("CHORUS", {"Rate": 34, "Amount": 60, "Dry/Wet": 60}), echo=40, verb=56, lfo=[("Pan", "1/2", 60, "Sine")])
sound("Stab", "ANALOG", {"Shape": 20, "Second": 100, "Detune": 60, "Pitch 2": 64}, ("Low 24", 66, 34, 98, 50), (0, 64, 30, 44), fx=("CHORUS", {"Rate": 30, "Amount": 66, "Dry/Wet": 60}), echo=60, verb=56)
sound("Super Saw", "WAVE", {"Table": "Analog", "Position": 10, "Width": 74, "Sub": 20}, ("Low 12", 96, 14, 72, 60), (10, 84, 100, 54), fx=("EQ", {"Low gain": 32, "High gain": 70}), echo=30, verb=56)
sound("Dust Keys", "FM", {"Algo": "Pair", "Ratio": 2, "Amount": 40, "Ratio 2": 7, "Amount 2": 18, "Decay": 50, "Feedback": 20}, ("Low 12", 74, 6, 76, 50), (2, 82, 30, 54), fx=("CRUSH", {"Bits": 9, "Rate": 50, "Dry/Wet": 60}), echo=24, verb=52, lfo=[("Tune", 60, 9, "Sine")])
sound("Organ", "FM", {"Algo": "Organ", "Ratio": 4, "Amount": 70, "Ratio 2": 7, "Amount 2": 50}, ("Low 12", 98, 6, 64, 60), (3, 60, 118, 30), fx=("CHORUS", {"Rate": 84, "Amount": 46, "Dry/Wet": 66}), verb=44)
sound("Glass Bell", "FM", {"Algo": "Bell", "Ratio": 6, "Amount": 48, "Ratio 2": 9, "Amount 2": 40, "Decay": 76}, ("Low 12", 118, 4, 64, 60), (0, 92, 0, 74), fx=("CHORUS", {"Rate": 24, "Amount": 40, "Dry/Wet": 40}), echo=56, verb=74)
sound("Kalimba", "STRING", {"Played by": "Mallet", "Ring": 62, "Bright": 74, "Position": 60, "Body": 30, "Tune": 64}, ("Low 12", 110, 6, 64, 60), (0, 90, 90, 60), echo=56, verb=60)
sound("Harp", "STRING", {"Played by": "Pluck", "Ring": 90, "Bright": 84, "Position": 54, "Body": 50}, ("Low 12", 112, 6, 64, 60), (0, 100, 110, 70), fx=("CHORUS", {"Rate": 20, "Amount": 44, "Dry/Wet": 40}), echo=44, verb=70)
# ---- pads
ty = ["PAD"]
sound("Wide Pad", "WAVE", {"Table": "Drift", "Position": 30, "Width": 66, "Sub": 24}, ("Low 12", 80, 16, 70, 80), (72, 92, 112, 84), fx=("PHASER", {"Rate": 16, "Amount": 70, "Feedback": 30, "Dry/Wet": 50}), echo=30, verb=88, lfo=[("Position", "4 bars", 100, "Triangle"), ("Cutoff", 30, 44, "Sine")])
sound("Choir", "WAVE", {"Table": "Vowel", "Position": 40, "Width": 54}, ("Low 12", 98, 8, 64, 60), (60, 92, 116, 80), fx=("CHORUS", {"Rate": 30, "Amount": 70, "Dry/Wet": 70}), verb=90, lfo=[("Position", "2 bars", 96, "Sine")])
sound("Bowed", "STRING", {"Played by": "Bow", "Ring": 90, "Bright": 64, "Position": 30, "Body": 80}, ("Low 12", 104, 8, 64, 60), (66, 90, 118, 78), fx=("CHORUS", {"Rate": 26, "Amount": 60, "Dry/Wet": 60}), echo=24, verb=90, lfo=[("Bright", "1 bar", 60, "Sine")], also=["PAD", "STR"])
sound("Gate Pad", "WAVE", {"Table": "Comb", "Position": 50, "Width": 60}, ("Low 24", 86, 20, 64, 60), (20, 90, 118, 60), fx=("PAN", {"Amount": 116, "Rate": "1/8", "Phase": 30, "Shape": "Gate"}), echo=50, verb=70, lfo=[("Position", "2 bars", 90, "Saw")])
# ---- leads
ty = ["LEAD"]
sound("Vowel Lead", "WAVE", {"Table": "Vowel", "Position": 50, "Width": 26, "Sub": 20}, ("Low 12", 100, 20, 64, 60), (5, 80, 108, 44), "Legato", ("SAT", {"Drive": 40}), echo=60, verb=50, glide=44, lfo=[("Position", "1/4.", 84, "Triangle"), ("Tune", 74, 8, "Sine")])
sound("Pulse Lead", "WAVE", {"Table": "Pulse", "Position": 40, "Width": 22}, ("Low 12", 94, 16, 78, 60), (3, 76, 90, 40), "Legato", ("CHORUS", {"Rate": 40, "Amount": 40, "Dry/Wet": 40}), echo=60, verb=46, glide=36, lfo=[("Position", "1/2", 80, "Sine"), ("Tune", 75, 9, "Sine")])
sound("Chip", "WAVE", {"Table": "Steps", "Position": 20}, ("Low 12", 110, 6, 64, 60), (0, 58, 50, 24), fx=("CRUSH", {"Bits": 6, "Rate": 46, "Dry/Wet": 80}), echo=56, verb=24, lfo=[("Position", "1/8", 70, "Square")])
sound("Pluck", "WAVE", {"Table": "Comb", "Position": 40, "Width": 36}, ("Low 24", 66, 36, 98, 44), (0, 68, 10, 48), fx=("PAN", {"Amount": 60, "Rate": "1/4."}), echo=64, verb=52, lfo=[("Cutoff", "2 bars", 60, "Sine")])
sound("Sync Bite", "WAVE", {"Table": "Sync", "Position": 40, "Warp": 30, "Warp by": "Sync", "Width": 20}, ("Low 24", 92, 24, 80, 56), (2, 78, 80, 36), "Mono", ("SAT", {"Drive": 50, "Shape": "Tube"}), echo=54, verb=36, glide=30, lfo=[("Warp", "1/4", 90, "Saw")])
sound("Tuned Air", "STRING", {"Played by": "Air", "Ring": 84, "Bright": 70, "Position": 40, "Body": 30}, ("Low 12", 108, 6, 64, 60), (40, 84, 112, 60), fx=("RESO", {"Decay": 70, "Dry/Wet": 30, "Chord": "Fifths"}), echo=50, verb=84)
# ---- to start from
ty = TYPES[1:]
sound("Init Wave", "WAVE", {}, ("Low 24", 100, 10, 64, 60), (2, 70, 110, 40))
sound("Init Saw", "ANALOG", {"Shape": 0, "Second": 0}, ("Low 24", 100, 10, 64, 60), (2, 70, 110, 40))
sound("Init FM", "FM", {}, ("Low 12", 112, 6, 64, 60), (2, 80, 70, 44))
sound("Init Pluck", "STRING", {}, ("Low 12", 112, 6, 64, 60), (0, 90, 110, 50))
# ---- strings (a new sound always goes at the end: a project knows its sounds by their number)
ty = ["STR"]
sound("Section", "ENS", {"Played by": "Section", "Bow": 44, "Bright": 74, "Vibrato": 60, "Width": 100, "Body": 76, "Octave": 24}, ("Low 12", 112, 6, 64, 60), (38, 90, 116, 60), verb=70)
sound("Violins", "ENS", {"Played by": "Section", "Bow": 56, "Bright": 92, "Vibrato": 78, "Width": 90, "Body": 60, "Octave": 56, "Tune": 76}, ("Low 12", 120, 6, 64, 60), (32, 90, 120, 54), fx=("EQ", {"Low freq": 50, "Low gain": 40, "High gain": 74}), verb=76)
sound("Solo Cello", "ENS", {"Played by": "Solo", "Bow": 74, "Bright": 66, "Vibrato": 80, "Body": 110, "Octave": 14, "Tune": 52}, ("Low 12", 112, 8, 64, 60), (30, 90, 118, 46), "Legato", verb=66, glide=30)
sound("Solo Viol", "ENS", {"Played by": "Solo", "Bow": 66, "Bright": 88, "Vibrato": 92, "Body": 90, "Octave": 20}, ("Low 12", 118, 8, 64, 60), (28, 90, 120, 44), "Legato", echo=30, verb=70, glide=28, also=["STR", "LEAD"])
sound("Machine", "ENS", {"Played by": "Machine", "Bow": 0, "Bright": 80, "Vibrato": 70, "Width": 120, "Body": 30, "Octave": 90}, ("Low 12", 114, 4, 64, 60), (34, 90, 122, 64), fx=("PHASER", {"Rate": 14, "Amount": 60, "Feedback": 30, "Dry/Wet": 40}), verb=60, also=["STR", "PAD"])
sound("Slow Dark", "ENS", {"Played by": "Section", "Bow": 20, "Bright": 44, "Vibrato": 50, "Width": 127, "Body": 90, "Octave": 10}, ("Low 24", 88, 10, 64, 60), (78, 96, 120, 84), echo=24, verb=94, lfo=[("Bright", "2 bars", 50, "Sine")], also=["STR", "PAD"])
sound("Tremolo", "ENS", {"Played by": "Section", "Bow": 90, "Bright": 84, "Vibrato": 30, "Width": 100, "Body": 70, "Octave": 30}, ("Low 12", 116, 6, 64, 60), (20, 90, 118, 50), fx=("PAN", {"Amount": 76, "Rate": "1/16", "Phase": 0, "Shape": "Triangle"}), verb=72)
sound("Staccato", "ENS", {"Played by": "Section", "Bow": 100, "Bright": 82, "Vibrato": 0, "Width": 90, "Body": 90, "Octave": 30}, ("Low 12", 104, 10, 84, 44), (8, 58, 0, 34), verb=64)
sound("Pizzicato", "STRING", {"Played by": "Pluck", "Ring": 40, "Bright": 58, "Position": 60, "Body": 110}, ("Low 12", 104, 6, 64, 60), (0, 66, 0, 44), verb=66)
sound("Init Str", "ENS", {}, ("Low 12", 112, 6, 64, 60), (30, 90, 118, 50), also=TYPES[1:])
# ---- drums
sound("Studio", 0, {"Punch": 20}, kit=0, fx=("COMP", {"Thresh": 76, "Makeup": 36, "Attack": 62}), verb=20)
sound("Eight", 0, {"Punch": 30}, kit=1, fx=("SAT", {"Drive": 24, "Dry/Wet": 70}), verb=16)
sound("Glass", 0, {}, kit=2, fx=("FILTER", {"Freq": 120, "Reso": 20}), verb=34)
sound("Dust", 0, {"Tone": 58, "Punch": 40}, kit=3, fx=("CRUSH", {"Bits": 10, "Rate": 36, "Dry/Wet": 70}), verb=22)
sound("Glitch", 0, {"Punch": 30}, kit=1, fx=("REPEAT", {"Grid": "1/16", "Every": "2 bars", "Chance": 90, "Length": 30}), verb=20)
sound("Tight", 0, {"Decay": 74, "Tone": 72, "Punch": 40}, kit=0, fx=("SAT", {"Drive": 30, "Shape": "Tube"}))
sound("Low Tape", 0, {"Tune": 46, "Tone": 48, "Punch": 30}, kit=3, fx=("FILTER", {"Freq": 104, "Reso": 30}), verb=26, lfo=[("Tune", 40, 26, "Sine")])
sound("Metal", 0, {"Tune": 72, "Punch": 20}, kit=2, fx=("RESO", {"Decay": 60, "Dry/Wet": 24, "Follow": "C", "Chord": "Minor"}), verb=30)

# ------------------------------------------------------------------ the songs
NN = dict(C=0, D=2, E=4, F=5, G=7, A=9, B=11)
def note(s): m = re.fullmatch(r"([A-G])([#b]?)(-?\d)", s); return 12 * (int(m[3]) + 1) + NN[m[1]] + {"": 0, "#": 1, "b": -1}[m[2]]
class Clip:
    def __init__(s, bars, ev): s.bars, s.ev = bars, sorted(ev); assert len(ev) <= 96, len(ev); assert all(0 <= e[0] < 16 * bars for e in ev), ev
NO, NO4 = Clip(1, []), Clip(4, [])
SONGS = []
def song(name, bpm, key, scale, tracks, swing=0, g=("1/8.", 60, 74, 12, 64, 50, 34, 40), gain=92):
    assert len(name) <= 13
    k = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"].index(key)
    o = [bpm, swing, gain, k, NAMES["SC_N"].index(scale), rate(g[0]) - 96, *g[1:]]
    for t, (snd, opt, clips) in enumerate(tracks):
        o += [[n for n, _ in (SND if t else KITS)].index(snd), NAMES["CH_N"].index(opt.get("chord", "One note")), int("arp" in opt)]
        kv = []
        for a, v in zip(("Rate", "Style", "Gate", "Octaves"), opt.get("arp", ())): kv += put(ARP, 32, a, v, name)
        for a, v in opt.items():
            if a in MIX: kv += put(MIX, 24, a, v, name)
        o += [len(kv) // 2, *kv]
        clips = list(clips) + [NO] * (4 - len(clips))
        for c in clips: o += [c.bars, len(c.ev)] + [x for e in c.ev for x in e]
    SONGS.append((name, o))

song("New", 120, "C", "Free", [("Studio", {}, [NO] * 4), ("Round Sub", {}, [NO4] * 4), ("Deep Keys", {}, [NO4] * 4), ("Pluck", {}, [NO4] * 4)])

def pack(kind, items):
    d, at = [], []
    for n, o in items: at.append((n, len(d))); d += o
    assert all(isinstance(x, int) and 0 <= x < 256 for x in d), kind
    return d, at
sd, _ = pack("sounds", SND + KITS); at = 0; pos = []
for n, o in SND + KITS: pos.append((n, at)); at += len(o)
gd, gat = pack("songs", SONGS)
row = lambda L: ", ".join('{"%s", %d}' % x for x in L)
out = f"""/* SPDX-License-Identifier: MPL-2.0 */
/* made by tools/make_songs.py: the sounds, the kits, the project it starts with. The bytes: see snd_put and song_get in app.c */
#define NSND {len(SND)}
#define NKITP {len(KITS)}
#define NSONG {len(SONGS)}
typedef struct {{ const char *name; uint16_t at; }} item_t;
static const item_t SND[NSND] = {{{row(pos[:len(SND)])}}};
static const uint8_t SND_T[NSND] = {{{', '.join(map(str, MASK))}}};      /* the types of track each is offered to, a bit each */
static const item_t KITP[NKITP] = {{{row(pos[len(SND):])}}};
static const item_t SONG[NSONG] = {{{row(gat)}}};
static const uint8_t SND_D[{len(sd)}] = {{{",".join(map(str, sd))}}};
static const uint8_t SONG_D[{len(gd)}] = {{{",".join(map(str, gd))}}};
"""
(ROOT / "songs.h").write_text(out); print(len(SND), "sounds", len(KITS), "kits", len(SONGS), "songs", len(sd) + len(gd), "bytes")
