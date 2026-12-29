/* SPDX-License-Identifier: MPL-2.0
 * Built on fm1-base (Copyright (C) 2026 Charles Vestal), MPL-2.0. */
/* RACK. Four tracks, each drums, bass, chords, lead, pads or strings. Each: a sound, a filter, an envelope, ten effects, a sidechain, a mix, an arpeggiator. Four clips a track.
 * SELECT the track, everywhere   EDIT the tracks side by side, or the rack of the one shown   ALGO what stands between the arrows (home: the next row of clips)
 * PRESET along the pages: home, what K1..K4 are; the rack, its parts; SEQ, the clip; GLO, its four pages
 * K1..K4 the knobs shown   LFO makes the last knob turned move by itself (held + a knob: how much)
 * HOME the four tracks (held + a white key: starts that clip)   SEL mutes the track, then solo, then all (held + 1-4: that one)
 * FX the ten effects: again, the one shown on, off (held + a white key: that one)   ENV ARP straight to a part   PLAY   REC (held: clears the clip, again: puts it back)
 * SEQ the clip (ALGO its bars, EDIT held: a copy): on the drums the white keys are the steps; on the others a key puts its note where K1 stands
 * GLO tempo, key, echo, reverb   SAVE eight projects (held + a white key: keeps this one there) */
#include "fastmath.h"
#include "dsp/eng.h"
#include "dev.h"
#include "songs.h"

/* --------------------------------------------------------------------- state --- */
#define NUSER 8
#define SONG_MAGIC 0x334B4352u           /* RCK3 */
#define SONG_OLD 0x324B4352u             /* RCK2: 96 notes a clip, each at its place */
#define SET_MAGIC 0x3253524Bu
enum { V_HOME, V_EL, V_SEQ, V_GLO, V_SONGS };
enum { OP_NONE, OP_SND, OP_SONG };
static struct {
    int view, trk, el, lay, gpg;         /* the track, its part, which four knobs; the shared page */
    int lfo, tgt;                        /* the LFO's page is up; the knob it is for, 0..7 of the part */
    int op, op_t, op_arg, busy;          /* a change of sound waits for that track's silence */
    int slot, asked;                     /* the project's place, -1 none yet; the place asked for once, while this one is not kept */
    uint32_t keys, btn, enc_ms[NE], btn_at;
    uint8_t knote[NKEYS], ktrk[NKEYS], used[NUSER];
    struct { uint8_t bpm, key, scale, clips; } info[NUSER];
    int sel_used, save_used, home_used, lfo_used, fx_used, seq_used, rec_done, edit_done;
    uint32_t rec_at, edit_at;
    char msg[28];
    uint32_t msg_until;
    int dirty;
    int hmix;                            /* home: what the four knobs are */
    int bar, step, fresh, edited;        /* the steps: the bar seen, the one held (-1), new, changed */
    int at;                              /* the step the knobs are for: the last one touched (-1); the synthesizers' next note goes there */
    int lane, note, len, vel;            /* what the next step gets */
    int aud, aud_t;                      /* a note let hear */
    uint32_t aud_off;
} st;
static int logo_on;                      /* the boot screen is still up */
static struct { uint32_t magic; uint8_t theme, noclick, last, out; } set;       /* last: the project it wakes up with, + 1; out: OUT_ */
enum { OUT_BOTH, OUT_SPK, OUT_USB };
static volatile int spk_on = 1, usb_on = 1;            /* where the sound goes now */
PLAT_POOL static song_t next;
#define OBJ_W 960                        /* words of a stored object */
#define SONG_W ((int)((sizeof(song_t) + 3u) / 4u))
typedef struct {                         /* a project of beta 2: one effect a track */
    uint32_t magic;
    char name[14];
    uint8_t bpm, swing, gain, key, scale, rsv;
    struct { uint8_t y[8], p[36]; int8_t oct; uint8_t snd, rsv[2]; } t[NT];
    uint8_t g[8];
    lfo_t lf[NLFO];
    uint8_t clip[NT], bars[NT][NCL], nev[NT][NCL];
} old_t;
typedef struct { uint32_t stamp; union { song_t s; old_t o; ev_t e[OBJ_W - 1]; } u; } part_t;       /* the song, then all its notes in a row: through three objects */
PLAT_POOL static part_t part;
static uint32_t frame_ms = 33u;
static volatile uint8_t cc_in[NT];

static void say(const char *a)
{
    uint32_t i;
    for (i = 0; i < 27u && a[i]; i++)
        st.msg[i] = a[i];
    st.msg[i] = 0;
    st.msg_until = plat_ms() + 1100u;
}
void app_say(const char *a, const char *b)
{
    char t[28];
    uint32_t n = 0;
    while (a && *a && n < 26u) t[n++] = *a++;
    if (b && *b && n < 26u) t[n++] = ' ';
    while (b && *b && n < 27u) t[n++] = *b++;
    t[n] = 0;
    say(t);
}
static void say_n(const char *a, int n)
{
    char t[4];
    t[0] = (char)('0' + n / 10);
    t[1] = (char)('0' + n % 10);
    t[2] = 0;
    app_say(a, n < 10 ? t + 1 : t);
}
static void copy(void *d, const void *s, uint32_t n)
{
    uint8_t *a = d;
    const uint8_t *b = s;
    while (n--)
        *a++ = *b++;
}
static void wipe(void *d, uint32_t n)
{
    uint8_t *a = d;
    while (n--)
        *a++ = 0;
}

/* ------------------------------------------------------------ what each track is --- */
static int type_in(const song_t *s, int t) { int k = s->t[t & 3].tern >> 4; return k && k <= NTY ? k - 1 : t & 3; }
static int dr_in(const song_t *s, int t) { return type_in(s, t) == T_DRUM; }
static int dr(int t) { return t < NT && dr_in(&sg, t); }
static int drm(void) { return dr(st.trk); }                            /* the track shown is drums */
static const char *tname(int t)          /* its type; the second of a type says so */
{
    static char b[NT][12];
    int i, n = 1;
    uint32_t k = 0;
    const char *s = TY_N[type_in(&sg, t)];
    for (i = 0; i < t; i++)
        n += type_in(&sg, i) == type_in(&sg, t);
    while (s[k]) b[t][k] = s[k], k++;
    if (n > 1) {
        b[t][k++] = ' ';
        b[t][k++] = (char)('0' + n);
    }
    b[t][k] = 0;
    return b[t];
}
static int silent(int t)                 /* muted, or another one is alone */
{
    int i, solo = 0;
    for (i = 0; i < NT; i++)
        solo |= sg.t[i].y[Y_MUTE] == 2;
    return sg.t[t].y[Y_MUTE] == 1 || (solo && sg.t[t].y[Y_MUTE] != 2);
}
/* ------------------------------------------------------------ the parts, their knobs, their LFOs --- */
static const dev_ty *dev_in(const song_t *s, int t, int el)
{
    switch (el) {
    case E_SND: return !dr_in(s, t) ? &DI[s->t[t].y[Y_INS] % NIT] : &DD;
    case E_FILT: return &D_FILT;
    case E_ENV: return &D_ENV;
    case E_FX: return &DF[clamp(s->t[t].y[Y_FX], 1, NFX - 1)];
    case E_SIDE: return &D_SIDE;
    case E_MIX: return !dr_in(s, t) ? &D_MIX : &D_MIX0;
    case E_ARP: return &D_ARP;
    case E_ECHO: return &D_ECHO;
    default: return &D_VERB;
    }
}
static int el_of(int t, int p)           /* the part a knob is of */
{
    if (t == TG)
        return p < 4 ? E_ECHO : E_VERB;
    return p >= P_X || (p >= P_EQQ && p < P_ECHO) ? E_FX : p < P_CUT ? E_SND : p < P_A ? E_FILT : p < P_SIDE ? E_ENV : p < P_ECHO ? E_SIDE : p < P_ARATE ? E_MIX : E_ARP;
}
static const pd_t *pd_in(const song_t *s, int t, int p)
{
    int e = el_of(t, p);
    return e == E_FX && p < P_ECHO ? &EQX[p - P_EQQ] : e == E_FX ? &DF[(p - P_X) / 8 + 1].p[(p - P_X) & 7] : &dev_in(s, t, e)->p[(p - E_BASE[e]) & 7];
}
static int base_of(int t, int el) { return el == E_FX ? P_XF(clamp(sg.t[t & 3].y[Y_FX], 1, NFX - 1)) : E_BASE[el]; }       /* the first knob of the part shown */
static int kp(int t, int el, int i)      /* the i-th knob of that part as it is shown, four a page: which one it is; -1 none */
{
    int p;
    if (el == E_SND && t < TG) {                       /* its first page: the type, the sound, the octave; the level */
        if (i < 4)
            return i == 3 ? P_LEV : -1;
        p = P_SND + i - 4;
    } else if (el == E_FX && sg.t[t].y[Y_FX] == F_EQ)
        p = i < 12 ? EQP[i] : -1;
    else
        p = i < 8 ? base_of(t, el) + i : -1;
    if (p < 0 || p >= (t == TG ? 8 : NP) || (el != E_FX && el_of(t, p) != el))
        return -1;
    return pd_in(&sg, t, p)->name ? p : -1;
}
static uint8_t *val_of(song_t *s, int t, int p) { return t == TG ? &s->g[p & 7] : &s->t[t].p[p]; }
static int kind_of(const song_t *s, int t, int p)      /* an LFO on a sound's knob is that sound's: it sleeps while another is there */
{
    int e = el_of(t, p);
    return t == TG ? 0 : e == E_SND && !dr_in(s, t) ? s->t[t].y[Y_INS] : 0;
}
static lfo_t *lfo_of(int t, int p)
{
    int i;
    for (i = 0; i < NLFO; i++)
        if (sg.lf[i].dep && sg.lf[i].trk == t && sg.lf[i].par == p && sg.lf[i].rsv == kind_of(&sg, t, p))
            return &sg.lf[i];
    return 0;
}
static lfo_t *lfo_new(int t, int p)
{
    int i, k;
    for (k = 0; k < 2; k++)                            /* a free one, else one that sleeps */
        for (i = 0; i < NLFO; i++) {
            lfo_t *l = &sg.lf[i];
            if (k ? l->rsv != kind_of(&sg, l->trk, l->par) : !l->dep) {
                l->trk = (uint8_t)t;
                l->par = (uint8_t)p;
                l->rate = LSYNC + 5;
                l->shp = LS_SINE;
                l->rsv = (uint8_t)kind_of(&sg, t, p);
                return l;
            }
        }
    say("All 16 LFOs are used");
    return 0;
}
static int cur_t(void) { return st.view == V_GLO ? TG : st.trk; }
static int cur_el(void) { return st.view == V_GLO ? (st.gpg == 2 ? E_ECHO : st.gpg == 3 ? E_VERB : -1) : st.view == V_EL ? st.el : -1; }
static int tgt0(int el) { return el == E_SND ? 4 : 0; }                 /* the knob LFO takes when none was turned */
static int nlay(int t, int el)
{
    int i;
    for (i = 11; i >= 4; i--)
        if (kp(t, el, i) >= 0 || (el == E_MIX && i == 5 && !dr(t)))
            break;
    return i / 4 + 1;
}
static int tab_[NT];                     /* the wavetable each has */
static uint32_t tab_at;
static float *lent(void)                 /* 2048 floats to make a wavetable in: the canvas, between two bands, once the screen has it all */
{
    lcd_sync();
    return (float *)(((uintptr_t)cv_px + 3u) & ~(uintptr_t)3u);
}
static void apply(void)                  /* the song's knobs, to the engine */
{
    int t, p, i;
    for (t = 0; t < NT; t++) {
        for (p = 0; p < NP; p++)
            if (eng_v[t][p] != (float)sg.t[t].p[p]) {
                eng_v[t][p] = (float)sg.t[t].p[p];
            }
        for (p = 0; p < NY; p++)
            if (p != Y_INS)
                eng_ty[t][p] = p == Y_MUTE ? (uint8_t)silent(t) : sg.t[t].y[p];
    }
    for (p = 0; p < 8; p++)
        eng_v[TG][p] = (float)sg.g[p];
    for (i = 0; i < NLFO; i++) {
        const lfo_t *l = &sg.lf[i];
        const pd_t *q;
        if (!l->dep || l->trk > TG || l->par >= (l->trk == TG ? 8 : NP) || l->rsv != kind_of(&sg, l->trk, l->par)) {
            eng_lf[i].dep = 0;
            continue;
        }
        q = pd_in(&sg, l->trk, l->par);
        eng_lf[i].lo = q->lo; eng_lf[i].hi = q->hi;
        eng_lf[i].trk = l->trk; eng_lf[i].par = l->par;
        eng_lf[i].rate = l->rate; eng_lf[i].shp = l->shp;
        eng_lf[i].dep = q->name ? l->dep : 0;
    }
    eng_sel = st.trk;
    for (t = 0; t < NT; t++) {                         /* another wavetable, by hand or by its LFO: made here, now and then */
        lfo_t *l = lfo_of(t, P_SND);
        float a = l ? (float)l->dep / 127.0f : 0.0f;
        int n = clamp((int)((float)sg.t[t].p[P_SND] + (l ? o_lfo[l - sg.lf] * a * a * (float)(NREC - 1) * 0.75f : 0.0f) + 0.5f), 0, NREC - 1);
        if (dr(t) || sg.t[t].y[Y_INS] != I_WAVE || (st.busy && (st.op == OP_SONG || st.op_t == t)))
            continue;
        if (tab_[t] != n && (!l || plat_ms() - tab_at > 140u)) {
            tab_at = plat_ms();
            tab_[t] = n;
            eng_table(t, n, lent());
        }
    }
}

/* ------------------------------------------------------------ sounds and songs --- */
static void dev_defaults(song_t *s, int t, int el)
{
    const dev_ty *d = dev_in(s, t, el);
    int i, f;
    if (el == E_FX) {                                  /* all ten of them */
        for (f = 1; f < NFX; f++)
            for (i = 0; i < 8; i++)
                s->t[t].p[P_XF(f) + i] = DF[f].p[i].def;
        for (i = 0; i < 4; i++)
            s->t[t].p[P_EQQ + i] = EQX[i].def;
        return;
    }
    for (i = 0; i < 8; i++)
        if (E_BASE[el] + i < NP && el_of(t, E_BASE[el] + i) == el)
            *val_of(s, t, E_BASE[el] + i) = d->p[i].def;
}
static uint32_t fx_on(const trk_t *r) { return r->y[Y_ON] | (uint32_t)r->y[Y_ON2] << 8; }
static void fx_set(trk_t *r, uint32_t m) { r->y[Y_ON] = (uint8_t)m; r->y[Y_ON2] = (uint8_t)(m >> 8 & 3u); }
static int now_p(int p, int f) { return p >= P_SIDE && p < P_ECHO ? P_XF(f ? f : F_FILTER) + p - P_SIDE : p; }       /* a sound's list, a project of beta 2: the effect's knobs are 16.. */
static void snd_put(song_t *s, int t, int n)           /* a sound of the list, on a track */
{
    const uint8_t *q;
    int k, i, e, f;
    trk_t *r = &s->t[t];
    k = !dr_in(s, t);
    n = k ? n % NSND : n % NKITP;
    q = SND_D + (k ? SND[n].at : KITP[n].at);
    r->snd = (uint8_t)n;
    r->y[Y_INS] = *q++; r->y[Y_FT] = *q++; r->y[Y_MODE] = *q++; f = *q++; r->y[Y_TRIM] = *q++;
    r->y[Y_FX] = (uint8_t)(f ? f : F_FILTER);
    fx_set(r, 0);
    if (f)
        fx_set(r, 1u << (f - 1));
    for (e = E_SND; e <= E_FX; e++)
        dev_defaults(s, t, e);
    r->p[P_ECHO] = r->p[P_VERB] = r->p[P_GLIDE] = 0;
    for (k = *q++; k; k--, q += 2)
        r->p[now_p(q[0], f)] = q[1];
    for (i = 0; i < NLFO; i++)
        if (s->lf[i].trk == t)
            s->lf[i].dep = 0;
    for (k = *q++, i = 0; k; k--, q += 4) {
        while (i < NLFO && s->lf[i].dep) i++;
        if (i == NLFO)
            break;
        s->lf[i].trk = (uint8_t)t; s->lf[i].par = (uint8_t)now_p(q[0], f); s->lf[i].rate = q[1]; s->lf[i].dep = q[2]; s->lf[i].shp = q[3];
        s->lf[i].rsv = (uint8_t)kind_of(s, t, s->lf[i].par);
    }
}
#define T_ANY ((1 << NTY) - 2)           /* the ones to start from: any type has them */
static int snd_at(int ty, int k)         /* the k-th sound a track of that type is offered: its own, those it shares, those to start from; -1 there are no more */
{
    int i, o;
    if (ty == T_DRUM)
        return k >= 0 && k < NKITP ? k : -1;
    for (o = 0; o < 3; o++)
        for (i = 0; i < NSND; i++)
            if ((SND_T[i] >> ty & 1) && (SND_T[i] == 1 << ty ? 0 : SND_T[i] == T_ANY ? 2 : 1) == o && !k--)
                return i;
    return -1;
}
static int snd_pos(int ty, int n, int *all)            /* .. where that one is among them */
{
    int k, at = 0, s;
    for (k = 0; (s = snd_at(ty, k)) >= 0; k++)
        if (s == n)
            at = k;
    *all = k;
    return at;
}
static int snd_next(int ty, int n, int d)
{
    int all, k = snd_pos(ty, n, &all);
    return snd_at(ty, (k + d + all) % all);
}
static const char *snd_name(int t) { return !dr(t) ? SND[sg.t[t].snd % NSND].name : KITP[sg.t[t].snd % NKITP].name; }
static void song_get(int n)              /* one of those it comes with, into next */
{
    const uint8_t *q = SONG_D + SONG[n].at;
    int t, c, i, k;
    wipe(&next, sizeof next);
    next.magic = SONG_MAGIC;
    for (i = 0; i < 13 && SONG[n].name[i]; i++)
        next.name[i] = SONG[n].name[i];
    next.bpm = *q++; next.swing = *q++; next.gain = *q++; next.key = *q++; next.scale = *q++;
    for (i = 0; i < 8; i++)
        next.g[i] = *q++;
    for (t = 0; t < NT; t++) {
        next.t[t].oct = (int8_t)(t == 1 ? -2 : t == 2 ? -0 : 0);
        dev_defaults(&next, t, E_SIDE);
        next.t[t].src = t ? 1 : 3;
        dev_defaults(&next, t, E_MIX);
        dev_defaults(&next, t, E_ARP);
        snd_put(&next, t, *q++);
        next.t[t].y[Y_CHORD] = *q++;
        next.t[t].y[Y_ARP] = *q++;
        for (k = *q++; k; k--, q += 2)
            next.t[t].p[q[0]] = q[1];
        for (c = 0; c < NCL; c++) {
            next.bars[t][c] = *q++;
            next.nev[t][c] = *q++;
            q += 4 * next.nev[t][c];                   /* (it comes with none) */
            next.nev[t][c] = 0;
        }
    }
}
static void song_check(song_t *s)        /* nothing out of range may reach the engine */
{
    int t, p, i;
    s->name[13] = 0;
    s->bpm = (uint8_t)clamp(s->bpm, 40, 220);
    s->swing &= 127u; s->gain &= 127u;
    s->key %= 12u; s->scale %= NSCALE;
    for (t = 0; t < NT; t++) {
        uint8_t *y = s->t[t].y, *q = s->t[t].p;
        if (s->t[t].tern >> 4 == 0 || s->t[t].tern >> 4 > NTY) {       /* from before the types: its place says, or its sound */
            int ty = t, m = SND_T[s->t[t].snd % NSND];
            if (t && !(m >> t & 1))
                for (ty = T_BASS; !(m >> ty & 1); ty++) ;
            s->t[t].tern = (uint8_t)((s->t[t].tern & 15u) | (uint32_t)(ty + 1) << 4);
        }
        s->t[t].snd %= dr_in(s, t) ? NKITP : NSND;
        if (!q[P_EQT]) {                               /* .. and before the shapes: three gains and two places to part them */
            uint8_t *x = q + P_XF(F_EQ);
            for (i = 0; i < 3; i++) {
                float v = (float)x[i], db = v < 64.0f ? (v - 64.0f) * (v < 24.0f ? 0.09f + (24.0f - v) * 0.004f : 0.09f) * 6.02f : (v - 64.0f) * 0.143f;
                x[i] = (uint8_t)clamp((int)(64.5f + db * 4.2f), 0, 127);
                q[P_EQT + i] = EQX[1 + i].def;
            }
            x[3] = (uint8_t)((x[4] + x[5]) / 2);
            x[6] = q[P_EQQ] = 25;
            x[7] = 14;
        }
        y[Y_INS] %= !dr_in(s, t) ? NIT : NKITS; y[Y_FT] %= NFT; y[Y_MODE] %= 3; y[Y_FX] = (uint8_t)clamp(y[Y_FX], 1, NFX - 1); y[Y_ON2] &= 3u; y[Y_CHORD] %= NCHORD;
        y[Y_ARP] &= 1u; y[Y_MUTE] %= 3u; y[Y_TRIM] &= 127u;
        s->t[t].oct = (int8_t)clamp(s->t[t].oct, -3, 3);
        if (!s->t[t].src) {                            /* from before the sidechain: Pump, Pan, Level, Glide were 26.. */
            uint8_t pu = q[26], lv = q[28], gl = q[29];
            dev_defaults(s, t, E_SIDE);
            q[P_SIDE] = pu; q[P_LEV] = lv; q[P_GLIDE] = gl;
            s->t[t].src = 1;
            for (i = 0; i < NLFO; i++)
                if (s->lf[i].trk == t)
                    s->lf[i].par = s->lf[i].par == 26 ? P_SIDE : s->lf[i].par == 28 ? P_LEV : s->lf[i].par == 29 ? P_GLIDE : s->lf[i].par;
        }
        if (s->t[t].src > NT + 1 || s->t[t].src == t + 2)
            s->t[t].src = 1;
        for (p = 0; p < NP; p++) {
            const pd_t *q = pd_in(s, t, p);
            s->t[t].p[p] = (uint8_t)clamp(s->t[t].p[p], q->lo, q->hi);
        }
        s->clip[t] &= 3u;
        for (i = 0; i < NCL; i++) {
            s->bars[t][i] = (uint8_t)(s->bars[t][i] == 17 || s->bars[t][i] == 18 ? s->bars[t][i] : s->bars[t][i] >= 3 ? 4 : s->bars[t][i] == 2 ? 2 : 1);
            if (s->nev[t][i] > NEV) s->nev[t][i] = NEV;
        }
    }
    for (i = 0; i < 7; i++) {
        const pd_t *q = pd_in(s, TG, i);
        s->g[i] = (uint8_t)clamp(s->g[i], q->lo, q->hi);
    }
    s->g[7] &= 127u;
    for (i = 0; i < NLFO; i++) {
        lfo_t *l = &s->lf[i];
        l->dep &= 127u;
        l->rate = (uint8_t)clamp(l->rate, 0, LSYNC + NSYNC - 1);
        l->shp %= NLS;
        if (l->trk > TG || l->par >= (l->trk == TG ? 7 : NP))
            l->trk = l->par = l->dep = 0;
    }
    for (t = 0, p = 0; t < NT; t++) {                  /* one Beat Repeat in all */
        uint32_t m = fx_on(&s->t[t]), b = 1u << (F_REPEAT - 1);
        if (p)
            fx_set(&s->t[t], m & ~b);
        p |= (m & b) != 0;
    }
}
static void want(int op, int t, int arg)               /* fade, change, play */
{
    uint32_t m = op == OP_SONG ? 15u : 1u << t;
    st.op = op;
    st.op_t = t;
    st.op_arg = arg;
    if (!st.busy || op == OP_SONG) {
        st.busy = 1;
        eng_hold(m);
    }
}
static int part_read(int u, int k) { return plat_store_load((uint32_t)(OBJ_SONG + u * 3 + k), &part, sizeof part); }
static int song_part(int u) { int n = part_read(u, 0); return (n >= (int)(4u + sizeof(song_t)) && part.u.s.magic == SONG_MAGIC) || (n >= (int)(4u + sizeof(old_t)) && part.u.s.magic == SONG_OLD); }
static int note_at(int n, int *k)        /* the n-th note of a project: which object, which word of it */
{
    int first = OBJ_W - 1 - SONG_W;
    if (n < first) { *k = 0; return SONG_W + n; }
    n -= first;
    *k = 1 + n / (OBJ_W - 1);
    return n % (OBJ_W - 1);
}
static void notes_get(int u)             /* .. all of them, into the clips: the tracks are held */
{
    int t, c, i, n = 0, k = 0, have, old;
    uint32_t stamp;
    have = song_part(u) ? 0 : -1;
    stamp = part.stamp;
    old = part.u.s.magic == SONG_OLD;
    for (t = 0; t < NT; t++)
        for (c = 0; c < NCL; c++)
            for (i = 0; i < sg.nev[t][c]; i++, n++) {
                int w;
                if (old) {                             /* beta 2: a track's four clips of 96, two tracks an object */
                    k = 1 + t / 2;
                    w = ((t & 1) * NCL + c) * 96 + i;
                } else
                    w = note_at(n, &k);
                if (k != have) {
                    if (have < 0 || k > 2 || part_read(u, k) < 8 || part.stamp != stamp) {
                        sg.nev[t][c] = (uint8_t)i;     /* the rest is lost: what was read is kept */
                        for (i = c + 1; i < NCL; i++) sg.nev[t][i] = 0;
                        for (t++; t < NT; t++) wipe(sg.nev[t], NCL);
                        return;
                    }
                    have = k;
                }
                sev[t][c][i] = part.u.e[w];
                if (old && !t)
                    sev[t][c][i].len = 8u;
            }
}
static void song_from(song_t *s)         /* the one just read */
{
    const old_t *o = &part.u.o;
    int t, i;
    if (o->magic != SONG_OLD) {
        copy(s, &part.u.s, sizeof *s);
        return;
    }
    song_get(0);                                       /* what beta 2 did not have */
    s->bpm = o->bpm; s->swing = o->swing; s->gain = o->gain; s->key = o->key; s->scale = o->scale;
    copy(s->name, o->name, 14);
    copy(s->g, o->g, 8);
    copy(s->lf, o->lf, sizeof s->lf);
    copy(s->clip, o->clip, sizeof s->clip);
    copy(s->bars, o->bars, sizeof s->bars);
    copy(s->nev, o->nev, sizeof s->nev);
    for (t = 0; t < NT; t++) {
        int f = o->t[t].y[Y_FX] % NFX;
        copy(s->t[t].y, o->t[t].y, 8);
        s->t[t].y[Y_FX] = (uint8_t)(f ? f : F_FILTER);
        fx_set(&s->t[t], f ? 1u << (f - 1) : 0u);
        dev_defaults(s, t, E_FX);
        for (i = 0; i < 36; i++)
            s->t[t].p[now_p(i, f)] = o->t[t].p[i];
        s->t[t].oct = o->t[t].oct;
        s->t[t].p[P_EQT] = 0;
        s->t[t].tern = 0;
        s->t[t].src = 0;                               /* its knobs are where they were */
        s->t[t].snd = o->t[t].snd;
    }
    for (i = 0; i < NLFO; i++)
        if (s->lf[i].trk < NT && s->lf[i].par >= P_SIDE && s->lf[i].par < P_ECHO) {
            s->lf[i].par = (uint8_t)now_p(s->lf[i].par, s->lf[i].rsv % NFX);
            s->lf[i].rsv = 0;
        }
}
static int song_go(int u)                /* the project kept there; -1 or an empty place: a new one */
{
    if (st.busy && st.op != OP_SONG)
        return 0;
    if (u >= 0 && song_part(u))
        song_from(&next);
    else
        song_get(0);
    song_check(&next);
    st.slot = u;
    st.asked = -1;
    want(OP_SONG, 0, 0);
    return 1;
}
static void set_keep(void) { plat_store_save(OBJ_SET, &set, sizeof set); }
static void info_of(int u, const song_t *s)
{
    int t, c;
    st.info[u].bpm = s->bpm; st.info[u].key = (uint8_t)(s->key % 12u); st.info[u].scale = (uint8_t)(s->scale % NSCALE); st.info[u].clips = 0;
    for (t = 0; t < NT; t++)
        for (c = 0; c < NCL; c++)
            st.info[u].clips += s->nev[t][c] > 0;
}
static int song_keep(int u)
{
    static uint32_t salt;
    uint32_t stamp = plat_ms() * 2654435761u + ++salt;
    int k, ok = 1, t, c, i, n, total = 0;
    for (t = 0; t < NT; t++)
        for (c = 0; c < NCL; c++)
            total += sg.nev[t][c];
    if (total > 3 * (OBJ_W - 1) - SONG_W) {
        say("Too many notes to keep");
        return 0;
    }
    for (k = 2; k >= 0; k--) {                         /* the song last: it says which notes are its own */
        int used = k == 0;
        wipe(&part, sizeof part);
        part.stamp = stamp;
        for (t = 0, n = 0; t < NT; t++)
            for (c = 0; c < NCL; c++)
                for (i = 0; i < sg.nev[t][c]; i++, n++) {
                    int kk, w = note_at(n, &kk);
                    if (kk == k) {
                        part.u.e[w] = sev[t][c][i];
                        used = 1;
                    }
                }
        if (!k) {
            copy(&part.u.s, &sg, sizeof sg);
            part.u.s.magic = SONG_MAGIC;
        }
        if (used)
            ok &= plat_store_save((uint32_t)(OBJ_SONG + u * 3 + k), &part, sizeof part) == 0;
    }
    if (!ok) {
        say("Not saved");
        return 0;
    }
    st.used[u] = 1;
    info_of(u, &sg);
    st.slot = u;
    st.asked = -1;
    st.dirty = 0;
    if (set.last != u + 1) {
        set.last = (uint8_t)(u + 1);
        set_keep();
    }
    say_n("Kept in", u + 1);
    return 1;
}
static void names_read(void)
{
    int u;
    for (u = 0; u < NUSER; u++)
        if ((st.used[u] = (uint8_t)song_part(u)) != 0) {
            song_from(&next);
            info_of(u, &next);
        }
}
static void rebuild(int t)
{
    eng_rebuild(t);
    tab_[t] = sg.t[t].p[P_SND];
    if (!dr(t) && sg.t[t].y[Y_INS] == I_WAVE)
        eng_table(t, tab_[t], lent());
}
static void op_do(void)                  /* the engine has let go of the track, or of all */
{
    int t = st.op_t, i;
    if (st.op == OP_SONG) {
        copy(&sg, &next, sizeof sg);
        notes_get(st.slot);
        st.dirty = 0;
        st.step = st.at = -1;
        st.bar = 0;
        eng_clk = 0;
        eng_clkf = 0.0f;
        for (t = 0; t < NT; t++) {
            o_q[t] = -1;
            eng_dr[t] = (uint8_t)dr(t);
            eng_ty[t][Y_INS] = sg.t[t].y[Y_INS];
        }
        apply();
        for (t = 0; t < NT; t++)
            rebuild(t);
        fx_clear_sends();
        if (eng_quality)
            eng_quality--;                             /* what the last one needed, less a step */
        return;
    }
    st.dirty = 1;
    if (st.op_arg >> 8 != type_in(&sg, t)) {           /* another type: its clips stay, a roll is one hit to the others */
        int c, was = dr(t);
        sg.t[t].tern = (uint8_t)((sg.t[t].tern & 15u) | (uint32_t)((st.op_arg >> 8) + 1) << 4);
        sg.t[t].oct = (int8_t)(st.op_arg >> 8 == T_BASS ? -2 : 0);
        if (was != dr(t))
            for (c = 0; c < NCL; c++)
                for (i = 0; i < sg.nev[t][c]; i++)
                    if (sev[t][c][i].len >= 256u)
                        sev[t][c][i].len = was ? 8u : 255u;
        eng_dr[t] = (uint8_t)dr(t);
        for (i = 0; i < (int)NKEYS; i++)
            if (st.ktrk[i] == t)
                st.knote[i] = 0;
        if (t == st.trk) {
            st.step = st.at = -1;
            st.bar = 0;
        }
    }
    snd_put(&sg, t, st.op_arg & 255);
    for (i = 0; i < NT; i++)                           /* one Beat Repeat in all: the one there was stays */
        if (i != t && fx_on(&sg.t[i]) >> (F_REPEAT - 1) & 1u)
            fx_set(&sg.t[t], fx_on(&sg.t[t]) & ~(1u << (F_REPEAT - 1)));
    eng_ty[t][Y_INS] = sg.t[t].y[Y_INS];
    apply();
    rebuild(t);
}
static void step_busy(void)
{
    uint32_t k;
    if (!st.busy || !eng_held(st.op == OP_SONG ? 15u : 1u << st.op_t))
        return;
    op_do();
    for (k = 0; k < NKEYS; k++)                        /* the keys still down play the new sound */
        if (st.knote[k] && st.op != OP_SONG && st.ktrk[k] == st.op_t)
            eng_note(st.op_t, st.knote[k], 96);
        else if (st.op == OP_SONG)
            st.knote[k] = 0;
    st.busy = 0;
    st.op = OP_NONE;
    eng_hold(0);
}

/* ------------------------------------------------------------------- the audio --- */
static uint32_t in_on[NT][4], in_sus[NT][4];           /* the computer's notes: down, and let go under its pedal */
static uint8_t in_ped[NT];                             /* the channel that holds the pedal on it, + 1 */
static void in_off(int t, uint32_t n)
{
    uint32_t b = 1u << (n & 31u);
    if (!(in_on[t][n >> 5] & b))
        return;
    in_on[t][n >> 5] &= ~b;
    if (in_ped[t])
        in_sus[t][n >> 5] |= b;
    else
        eng_note(t, (int)n, 0);
}
static void in_lift(int t, uint32_t m[4])
{
    uint32_t n;
    for (n = 0; n < 128u; n++)
        if (m[n >> 5] >> (n & 31u) & 1u)
            eng_note(t, (int)n, 0);
    m[0] = m[1] = m[2] = m[3] = 0;
}
static int in_echo(int t, uint32_t n)                  /* a key of ours, sent back by the computer: it sounds already */
{
    int k;
    for (k = 0; k < NKEYS; k++)
        if (st.knote[k] == n && st.ktrk[k] == t)
            return 1;
    return 0;
}
static void midi_msg(uint32_t pkt)
{
    uint32_t s = pkt >> 8 & 0xF0u, ch = pkt >> 8 & 15u, d1 = pkt >> 16 & 127u, d2 = pkt >> 24 & 127u, b = 1u << (d1 & 31u);
    int any = ch != 9u && (ch < 1u || ch > 3u), i;     /* channel 10 the first drums, 2-4 those tracks, any other the one shown */
    int t = ch == 9u ? (eng_dr[0] ? 0 : eng_dr[1] ? 1 : eng_dr[2] ? 2 : eng_dr[3] ? 3 : 0) : any ? eng_sel & 3 : (int)ch;
    if (s == 0x90u && d2) {
        if (in_echo(t, d1))
            return;
        if ((in_on[t][d1 >> 5] | in_sus[t][d1 >> 5]) & b)   /* struck again under the pedal */
            eng_note(t, (int)d1, 0);
        in_on[t][d1 >> 5] |= b;
        in_sus[t][d1 >> 5] &= ~b;
        eng_note(t, (int)d1, (int)d2);
    } else if (s == 0x80u || s == 0x90u) {
        if (any && !(in_on[t][d1 >> 5] & b))           /* another track was shown when it began */
            for (i = 0; i < NT; i++)
                if (in_on[i][d1 >> 5] & b)
                    t = i;
        in_off(t, d1);
    } else if (s == 0xE0u) {
        for (i = 0; any && i < NT; i++)
            eng_bend[i] = 0.0f;
        eng_bend[t] = (float)((int)(d2 << 7 | d1) - 8192) / 4096.0f;
    } else if (s == 0xB0u && d1 >= 16u && d1 < 16u + NT)
        cc_in[d1 - 16u] = (uint8_t)(d2 + 1u);
    else if (s == 0xB0u && d1 == 64u) {
        if (d2 >= 64u)
            in_ped[t] = (uint8_t)(ch + 1u);
        else
            for (i = 0; i < NT; i++)
                if (in_ped[i] == ch + 1u) {
                    in_ped[i] = 0;
                    in_lift(i, in_sus[i]);
                }
    } else if (s == 0xB0u && (d1 == 120u || d1 == 123u))   /* the computer stopped: nothing of its own hangs */
        for (i = 0; i < NT; i++)
            if (any || i == t) {
                in_ped[i] = 0;
                eng_bend[i] = 0.0f;
                in_lift(i, in_on[i]);
                in_lift(i, in_sus[i]);
            }
}
PLAT_POOL static int32_t cap[2u * APP_BLOCK];
static float spk_g = 1.0f, usb_g = 1.0f;
static void fade(int32_t *x, uint32_t n, float *g, float to)   /* on or off over one block, no click */
{
    float d = (to - *g) / (float)n;
    uint32_t i;
    if (*g == 1.0f && to == 1.0f)
        return;
    for (i = 0; i < n; i++) {
        *g += d;
        x[2u * i] = (int32_t)((float)x[2u * i] * *g);
        x[2u * i + 1u] = (int32_t)((float)x[2u * i + 1u] * *g);
    }
    *g = to;
}
const int32_t *app_usb_capture(const int32_t *lr, uint32_t n)
{                                                      /* the computer's copy first, then ours is turned down in place: what
                                                        * the computer plays is added after, and is always heard */
    const int32_t *r = lr;
    if (!usb_on && usb_g == 0.0f)
        r = 0;
    else if (n <= APP_BLOCK && (!usb_on || usb_g != 1.0f || !spk_on || spk_g != 1.0f)) {
        memcpy(cap, lr, n * 8u);
        fade(cap, n, &usb_g, usb_on ? 1.0f : 0.0f);
        r = cap;
    }
    fade((int32_t *)(uintptr_t)lr, n, &spk_g, spk_on ? 1.0f : 0.0f);
    return r;
}
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port))
        midi_msg(pkt);
    eng_render(lr, n, (float)master_q12 / 4096.0f * 8000000.0f);
    if (!plat_usb_audio_rec())                         /* else app_usb_capture does it, once it has its copy */
        fade(lr, n, &spk_g, spk_on ? 1.0f : 0.0f);
}
int app_sysex(const uint8_t *p, uint32_t n) { (void)p; (void)n; return 0; }
static void route(void)                                /* only to the computer: while there is one, or it would be mute */
{
    int on = set.out != OUT_USB || !plat_usb_alive();
    if (on != spk_on && set.out == OUT_USB && st.view != V_GLO)
        say(on ? "Speaker on" : "Sound on USB only");
    spk_on = on;
    usb_on = set.out != OUT_SPK;
}
void app_overload(void)
{
    if (eng_quality < 4) eng_quality++;
    else say("Too much: turn an effect off");
}
static volatile int panic_;
void app_panic(void) { eng_panic(); panic_ = 1; }
void app_init(void)
{
    eng_init();
    plat_cpu2_set(1);
#ifdef PLAT_HOST
    {                                                  /* as the FM-1 does: the sound runs before anything is loaded */
        static int32_t b[2 * APP_BLOCK];
        int i;
        for (i = 0; i < 90; i++)
            app_render(b, APP_BLOCK, 2048u);
    }
#endif
}

/* --------------------------------------------------------------------- input --- */
static int32_t enc(int k)
{
    int32_t e = plat_enc(k);
    uint32_t now = plat_ms();
    if (!e)
        return 0;
    if (now - st.enc_ms[k] < 45u && k >= EN_K1)
        e *= 4;
    st.enc_ms[k] = now;
    return e;
}
static int stepped(const pd_t *q) { return q->kind == K_ENUM || q->kind == K_INT || q->kind == K_SEMI || q->kind == K_OCT || q->kind == K_RATIO; }
static void go(int view)
{
    st.view = view;
    st.lay = 0;
    st.lfo = 0;
    st.step = -1;
}
static void go_el(int el)
{
    el = drm() && (el == E_FILT || el == E_ENV) ? E_SND : el;
    if (st.view != V_EL || st.el != el)
        st.tgt = tgt0(el);
    go(V_EL);
    st.el = el;
}
static void go_trk(int t)
{
    if (st.view == V_GLO || st.view == V_SONGS)
        go(V_HOME);
    st.trk = t & 3;
    eng_sel = st.trk;
    st.step = st.at = -1;
    st.bar = 0;
    st.lfo = 0;
    if (drm() && st.view == V_EL && (st.el == E_FILT || st.el == E_ENV))
        st.el = E_SND;
    if (st.view == V_EL && st.lay >= nlay(st.trk, st.el))
        st.lay = 0;
    st.tgt = tgt0(st.el);
}
static void bump(uint8_t *v, const pd_t *q, int32_t e)
{
    int n;
    if (!q->name)
        return;
    n = clamp(*v + (stepped(q) ? (e > 0 ? 1 : -1) : (int)e * 2), q->lo, q->hi);
    if (n != *v) {
        *v = (uint8_t)n;
        st.dirty = 1;
    }
}
static void lfo_turn(int t, int p, int k, int32_t e)   /* 1 speed, 2 how much, 3 shape */
{
    lfo_t *l = lfo_of(t, p);
    int s = e > 0 ? 1 : -1;
    if (!pd_in(&sg, t, p)->name)
        return;
    if (!l) {
        if (k != 2 || e < 0) {
            if (k != 2)
                say("Turn Depth up first");
            return;
        }
        if (!(l = lfo_new(t, p)))
            return;
    }
    if (k == 1) l->rate = (uint8_t)clamp(l->rate + (l->rate >= LSYNC || l->rate + s >= LSYNC ? s : (int)e * 2 > LSYNC - l->rate ? LSYNC - l->rate : (int)e * 2), 0, LSYNC + NSYNC - 1);
    if (k == 2) l->dep = (uint8_t)clamp(l->dep + (int)e * 2, 0, 127);
    if (k == 3) l->shp = (uint8_t)clamp(l->shp + s, 0, NLS - 1);
    st.dirty = 1;
}

/* the steps of the clip shown */
static uint32_t cl_ev(int i, ev_t *e) { *e = sev[st.trk][sg.clip[st.trk] & 3][i]; return e->at; }
static int cl_n(void) { return sg.nev[st.trk][sg.clip[st.trk] & 3]; }
static int tern(void) { return sg.t[st.trk].tern >> (sg.clip[st.trk] & 3) & 1; }      /* the clip shown counts in threes */
static void tern_set(int on)
{
    uint8_t b = (uint8_t)(1u << (sg.clip[st.trk] & 3)), *p = &sg.t[st.trk].tern;
    if (on != tern())
        st.dirty = 1;
    *p = (uint8_t)(on ? *p | b : *p & ~b);
}
static int grid(void) { return tern() ? 32 : 24; }                     /* a drum's step, in ticks */
static int spb(void) { return 384 / grid(); }                          /* .. how many in a bar */
static int nbars(void) { return (int)((clip_len(st.trk) + 383u) / 384u); }
/* the drums are placed by steps, the others by ticks */
static int on_step(const ev_t *e, int s) { return !drm() ? (int)e->at == s : (int)((e->at + 6u) / (uint32_t)grid()) == s && (((int)e->note - 36) & 15) == st.lane; }
static int step_n(int s)
{
    int i, n = 0;
    ev_t e;
    for (i = 0; i < cl_n(); i++) {
        cl_ev(i, &e);
        n += on_step(&e, s);
    }
    return n;
}
static void step_del(int s)
{
    int c = sg.clip[st.trk] & 3, i;
    ev_t *v = sev[st.trk][c];
    for (i = 0; i < sg.nev[st.trk][c];)
        if (on_step(&v[i], s)) {
            v[i] = v[sg.nev[st.trk][c] - 1];
            sg.nev[st.trk][c]--;
        } else
            i++;
    st.dirty = 1;
}
static int nsteps(void) { return (int)clip_len(st.trk) / (!drm() ? 1 : grid()); }
static int cursor(void)
{
    int a = st.at < 0 ? st.bar * 384 : st.at;
    return a < nsteps() ? a : 0;
}
static uint32_t ev_len(void) { return (uint32_t)clamp((st.len - 2) / 3, 1, 511); }    /* just short of the next one */
static void step_add(int s, int note)
{
    int c = sg.clip[st.trk] & 3, n = sg.nev[st.trk][c];
    ev_t e;
    if (n >= NEV) {
        say("This clip is full");
        return;
    }
    e.at = (uint32_t)(!drm() ? s : s * grid());
    e.len = (uint32_t)(!drm() ? ev_len() : 8u);
    e.note = (uint32_t)note;
    e.vel = (uint32_t)clamp(st.vel / 4, 1, 31);
    sev[st.trk][c][n] = e;
    sg.nev[st.trk][c] = (uint8_t)(n + 1);
    st.dirty = 1;
}
static int note_put(int note)            /* the key played, where K1 stands: 1; there already: as long as K2 says, or taken away if it is */
{
    int c = sg.clip[st.trk] & 3, i, s = cursor();
    ev_t *v = sev[st.trk][c];
    st.at = s;
    st.bar = s / 384;
    for (i = 0; i < sg.nev[st.trk][c]; i++)
        if (on_step(&v[i], s) && (int)v[i].note == note) {
            if (v[i].len != ev_len()) {
                v[i].len = ev_len();
                st.dirty = 1;
                return 1;
            }
            v[i] = v[sg.nev[st.trk][c] - 1];
            sg.nev[st.trk][c]--;
            st.dirty = 1;
            return 0;
        }
    step_add(s, note);
    return 1;
}
#define NLEN 11
static const uint16_t LEN[NLEN] = {16, 24, 32, 48, 64, 96, 128, 192, 384, 768, 1536};        /* a note's length in ticks; Start moves by as much */
static const char *const LEN_N[NLEN] = {"1/16T", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2T", "1/2", "1 bar", "2 bars", "4 bars"};
static int len_i(void)
{
    int i;
    for (i = 0; i < NLEN - 1 && LEN[i] < st.len; i++) ;
    return i;
}
static void len_fit(void)                /* as the clip shown counts */
{
    int th = st.len % 24 != 0;
    if (!drm() && st.len < 384 && th != tern())
        st.len = th ? st.len * 3 / 2 : st.len * 2 / 3;
}
static const uint8_t BARS[5] = {17, 18, 1, 2, 4}, ROLL[6] = {1, 2, 3, 4, 6, 8};
static int bars_i(void)
{
    int i, b = sg.bars[st.trk][sg.clip[st.trk] & 3];
    for (i = 0; i < 4 && BARS[i] != b; i++) ;
    return i;
}
static void bars_set(int i)              /* longer, and nothing there yet: what it plays goes on */
{
    int t = st.trk, c = sg.clip[t] & 3, k, n = sg.nev[t][c], m = n;
    uint32_t a = bar_ticks(sg.bars[t][c]), b = bar_ticks(BARS[i]), at;
    for (k = 0; k < n; k++)
        if (sev[t][c][k].at >= a)
            break;
    if (b > a && k == n)
        for (at = a; at < b; at += a)
            for (k = 0; k < n && m < NEV; k++, m++) {
                sev[t][c][m] = sev[t][c][k];
                sev[t][c][m].at = sev[t][c][k].at + at;
            }
    sg.nev[t][c] = (uint8_t)m;
    sg.bars[t][c] = BARS[i];
    st.bar = clamp(st.bar, 0, nbars() - 1);
    if (st.at >= nsteps())
        st.at = -1;
    st.dirty = 1;
}
static int roll_of(int s)                /* the hits of the drum on that step; 0 there is none */
{
    int i;
    ev_t e;
    for (i = 0; s >= 0 && i < cl_n(); i++) {
        cl_ev(i, &e);
        if (on_step(&e, s))
            return e.len >= 256u ? (int)(e.len & 15u) : 1;
    }
    return 0;
}
static void bar_go(int d)
{
    st.bar = clamp(st.bar + d, 0, nbars() - 1);
    st.at = !drm() ? st.bar * 384 : -1;
}
static void hear(int note)               /* when nothing plays: what the step will sound like */
{
    if (o_run)
        return;
    if (st.aud)
        eng_note(st.aud_t, st.aud, 0);
    st.aud = note;
    st.aud_t = st.trk;
    st.aud_off = plat_ms() + 180u;
    eng_note(st.trk, note, st.vel);
}
static void seq_turn(int k, int32_t e)
{
    int s = e > 0 ? 1 : -1, c = sg.clip[st.trk] & 3, i, r;
    ev_t *v = sev[st.trk][c];
    st.seq_used |= (int)(st.btn >> B_SEQ & 1u);
    if (k == 3) {
        i = clamp(bars_i() + s, 0, 4);
        if (i != bars_i())
            bars_set(i);
        return;
    }
    if (k == 0 && drm()) {
        if (st.step < 0) {
            st.lane = (st.lane + s + 16) & 15;
            st.at = -1;
        }
        hear(36 + st.lane);
        return;
    }
    if (k == 0) {                                      /* where the next note goes: by its length, from wherever it is; SEQ held: by the smallest */
        int fine = tern() ? 16 : 24, by = st.btn >> B_SEQ & 1u ? fine : st.len, a = cursor(), to = a + s * by, u = by < 4 * fine ? by : 4 * fine;
        if (a % fine)                                  /* it stood on the other grid: to the next place of this one */
            to = (a / u + (s > 0)) * u;
        st.at = to < 0 ? 0 : to < nsteps() ? to : a;
        st.bar = st.at / 384;
        return;
    }
    if (k == 1 && drm()) {
        r = roll_of(st.at);
        if (!r || st.btn >> B_SEQ & 1u) {              /* no step in hand: how a beat is divided, in four or in three */
            if (st.step < 0) {
                tern_set(s > 0);
                st.at = -1;
            }
            return;
        }
        for (i = 0; i < 5 && ROLL[i] != r; i++) ;
        r = ROLL[clamp(i + s, 0, 5)];
        for (i = 0; i < sg.nev[st.trk][c]; i++)
            if (on_step(&v[i], st.at))
                v[i].len = r > 1 ? 256u + (tern() && v[i].at % 32u == 0u ? 16u : 0u) + (uint32_t)r : 8u;
        st.edited = 1;
        st.dirty = 1;
        return;
    }
    if (k == 1) {
        st.len = LEN[clamp(len_i() + s, 0, NLEN - 1)];
        if (st.len < 384)
            tern_set(st.len % 24 != 0);
    }
    if (k == 2) st.vel = clamp(st.vel + (int)e * 4, 4, 127);
    if (st.at < 0)
        return;
    for (i = 0; i < sg.nev[st.trk][c]; i++)
        if (on_step(&v[i], st.at)) {
            uint32_t q;
            for (q = 0; k == 1 && q < NKEYS; q++)      /* only a note whose key is still down: K2 is the grid, too */
                if (st.knote[q] == v[i].note && st.ktrk[q] == st.trk)
                    v[i].len = ev_len();
            if (k == 2) v[i].vel = (uint32_t)clamp(st.vel / 4, 1, 31);
            st.dirty = 1;
        }
    st.edited = 1;
}
static void clip_copy(void)              /* the clip shown, into the next empty one: a start for a variation */
{
    int t = st.trk, c = sg.clip[t] & 3, d, i;
    if (o_rec)
        return;
    for (i = 1; i < NCL; i++) {
        d = (c + i) & 3;
        if (!sg.nev[t][d])
            break;
    }
    if (i == NCL || !sg.nev[t][c]) {
        say(sg.nev[t][c] ? "No empty clip left" : "Nothing to copy");
        return;
    }
    copy(sev[t][d], sev[t][c], sizeof sev[t][c]);
    sg.bars[t][d] = sg.bars[t][c];
    sg.t[t].tern = (uint8_t)((sg.t[t].tern & ~(1u << d)) | (uint32_t)tern() << d);
    sg.nev[t][d] = sg.nev[t][c];
    eng_launch(t, d);
    st.dirty = 1;
    say_n("Copied to clip", d + 1);
}
static void oct_go(int d)
{
    char b[4];
    int8_t *o = &sg.t[st.trk].oct;
    if (drm())
        return;
    *o = (int8_t)clamp(*o + d, -3, 3);
    st.dirty = 1;
    b[0] = *o < 0 ? '-' : '+';
    b[1] = (char)('0' + (*o < 0 ? -*o : *o));
    b[2] = 0;
    if (st.view != V_EL || st.el != E_SND || st.lay)
        app_say("Octave", b);
}
static void snd_go(int dt, int d)        /* the track shown: another type, or the next sound of the one it has */
{
    int t = st.trk, v = st.busy ? st.op_arg : sg.t[t].snd | type_in(&sg, t) << 8, ty = v >> 8, n;
    if (st.busy && !(st.op == OP_SND && st.op_t == t))
        return;
    n = clamp(ty + dt, 0, NTY - 1);
    if (dt && n == ty)
        return;
    v = dt ? snd_at(n, 0) : snd_next(ty, v & 255, d);
    want(OP_SND, t, v | n << 8);
    st.lay = st.lay > 1 ? 1 : st.lay;
    st.tgt = tgt0(E_SND);
}
static void turn(int k, int32_t e)
{
    int s = e > 0 ? 1 : -1, el = cur_el(), t = cur_t();
    if (st.view == V_HOME) {                           /* the four tracks at once */
        static const uint8_t P[4] = {P_LEV, P_ECHO, P_VERB, P_SIDE};
        if (st.btn >> B_LFO & 1u) {                    /* held: how much it moves by itself */
            st.lfo_used = 1;
            lfo_turn(k, P[st.hmix], 2, e);
            return;
        }
        bump(&sg.t[k].p[P[st.hmix]], pd_in(&sg, k, P[st.hmix]), e);
        return;
    }
    if (st.view == V_SEQ) {
        seq_turn(k, e);
        return;
    }
    if (el >= 0) {
        int i = st.lay * 4 + k, p = kp(t, el, i);
        if (st.btn >> B_LFO & 1u) {                    /* held: how much this knob moves */
            st.lfo_used = 1;
            if (!st.lfo && p >= 0) {
                st.tgt = i;
                lfo_turn(t, p, 2, e);
                return;
            }
        }
        if (st.lfo) {
            if (k) {
                lfo_turn(t, kp(t, el, st.tgt), k, e);
                return;
            }
            for (i = st.tgt + s; i >= 0 && i < 12 && kp(t, el, i) < 0; i += s) ;
            if (i >= 0 && i < 12)
                st.tgt = i;
            return;
        }
        if (el == E_SND && t < TG && i < 3) {          /* what the track is; its sound; its octave */
            if (k == 2)
                oct_go(s);
            else
                snd_go(k ? 0 : s, k ? s : 0);
            return;
        }
        if (el == E_MIX && !dr(t) && i == 5) {              /* how many notes at once */
            uint8_t *m = &sg.t[t].y[Y_MODE];
            int n = clamp(*m + s, 0, 2);
            if (n != *m) {
                *m = (uint8_t)n;
                eng_flush(t);
                st.dirty = 1;
            }
            return;
        }
        if (p < 0)
            return;
        st.tgt = i;
        bump(val_of(&sg, t, p), pd_in(&sg, t, p), e);
        return;
    }
    if (st.view != V_GLO)
        return;
    st.dirty = 1;
    if (st.gpg == 0) {
        if (k == 0) sg.bpm = (uint8_t)clamp(sg.bpm + (int)e, 40, 220);
        if (k == 1) sg.swing = (uint8_t)clamp(sg.swing + (int)e * 2, 0, 127);
        if (k == 2) sg.gain = (uint8_t)clamp(sg.gain + (int)e, 0, 127);
        if (k == 3) sg.g[G_GLUE] = (uint8_t)clamp(sg.g[G_GLUE] + (int)e * 2, 0, 127);
    } else if (st.gpg == 4) {
        static const uint8_t O[3] = {OUT_SPK, OUT_BOTH, OUT_USB};
        if (k == 0) {
            set.out = O[clamp((set.out == OUT_SPK ? 0 : set.out == OUT_BOTH ? 1 : 2) + s, 0, 2)];
            set_keep();
        }
    } else {
        if (k == 0) sg.key = (uint8_t)((sg.key + s + 12) % 12);
        if (k == 1) sg.scale = (uint8_t)clamp(sg.scale + s, 0, NSCALE - 1);
        if (k == 2) { set.noclick = s < 0; eng_click = !set.noclick; }
        if (k == 3) set.theme = (uint8_t)clamp(set.theme + s, 0, 2);
        if (k > 1) set_keep();
    }
}
static void fx_flip(int t, int f)
{
    uint32_t b = 1u << (f - 1), m = fx_on(&sg.t[t]) ^ b;
    int i;
    if ((m & b) && f == F_REPEAT)                      /* there is one for all the tracks: it comes here */
        for (i = 0; i < NT; i++)
            fx_set(&sg.t[i], fx_on(&sg.t[i]) & ~b);
    fx_set(&sg.t[t], m);
    sg.t[t].y[Y_FX] = (uint8_t)f;
    st.dirty = 1;
    app_say(DF[f].name, m & b ? "on" : "off");
}
static void algo(int d)
{
    int t = st.trk, i;
    uint8_t *y = sg.t[t].y;
    if (st.lfo) {
        lfo_turn(cur_t(), kp(cur_t(), cur_el(), st.tgt), 3, d);
        return;
    }
    if (st.view == V_HOME) {                           /* the next row of clips, all four tracks */
        int r = o_q[t] >= 0 ? o_q[t] : sg.clip[t];
        r = (r + d + NCL) % NCL;
        for (i = 0; i < NT; i++)
            eng_launch(i, r);
        say_n("Row", r + 1);
        return;
    }
    if (st.view == V_SEQ) {
        bar_go(d);
        return;
    }
    if (st.view != V_EL)
        return;
    switch (st.el) {
    case E_SND:                                        /* the sounds, one after the other; the drums' kits */
        snd_go(0, d);
        return;
    case E_FX:                                         /* along them; FX turns the one shown on, off */
        for (i = 0; i < NFX - 2 && FXO[i] != y[Y_FX]; i++) ;
        y[Y_FX] = FXO[clamp(i + d, 0, NFX - 2)];
        st.lay = st.tgt = 0;
        return;
    case E_FILT: y[Y_FT] = (uint8_t)((y[Y_FT] + d + NFT) % NFT); app_say("Filter", FT_N[y[Y_FT]]); break;
    case E_SIDE:                                       /* what pushes it down: any but itself */
        do sg.t[t].src = (uint8_t)((sg.t[t].src - 1 + d + NT + 1) % (NT + 1) + 1); while (sg.t[t].src == t + 2);
        break;
    case E_ARP:
        if (dr(t))
            return;
        y[Y_CHORD] = (uint8_t)((y[Y_CHORD] + d + NCHORD) % NCHORD);
        eng_flush(t);
        app_say("Each key:", CH_N[y[Y_CHORD]]);
        break;
    default: return;
    }
    st.dirty = 1;
}
static int white(uint32_t k)
{
    static const uint8_t W[16] = PLAT_WHITE_KEYS;
    int i;
    for (i = 0; i < 16; i++)
        if (W[i] == k)
            return i;
    return -1;
}
static int black(uint32_t k)             /* the black keys, left to right */
{
    uint32_t i;
    int n = 0;
    for (i = 0; i < k; i++)
        n += white(i) < 0;
    return white(k) < 0 ? n : -1;
}
static void key_off(uint32_t k)
{
    if (st.knote[k]) {
        eng_note(st.ktrk[k], st.knote[k], 0);
        plat_midi_send(0x08u | (0x80u | (dr(st.ktrk[k]) ? 9u : st.ktrk[k])) << 8 | (uint32_t)st.knote[k] << 16, TO_USB);
        st.knote[k] = 0;
    }
}
static void mute(int t)                  /* muted, then alone, then as the others again */
{
    uint8_t *m = &sg.t[t].y[Y_MUTE];
    int i;
    *m = (uint8_t)((*m + 1) % 3);
    for (i = 0; *m == 2 && i < NT; i++)
        if (i != t && sg.t[i].y[Y_MUTE] == 2)
            sg.t[i].y[Y_MUTE] = 0;
    st.dirty = 1;
    if (st.view != V_HOME)
        app_say(tname(t), *m == 1 ? "muted" : *m ? "solo" : "back");
}
static int key_cmd(uint32_t k, uint32_t btn)           /* a key pressed for the panel, not for the sound: 1 */
{
    int w = white(k);
    if (btn >> B_SAVE & 1u) {
        st.save_used = 1;
        if (w >= 0 && w < NUSER && !st.busy)
            song_keep(w);
        return 1;
    }
    if (btn >> B_SEL & 1u) {
        st.sel_used = 1;
        if (w >= 0 && w < NT)
            mute(w);
        return 1;
    }
    if (btn >> B_FX & 1u) {                            /* one key an effect, in their order */
        st.fx_used = 1;
        if (w >= 0 && w < NFX - 1) {
            fx_flip(st.trk, FXO[w]);
            st.lay = st.tgt = 0;
        }
        return 1;
    }
    if (btn >> B_HOME & 1u) {                          /* four keys a track, as the columns */
        st.home_used = 1;
        if (w >= 0) {
            eng_launch(w >> 2, w & 3);
            go_trk(w >> 2);
        }
        return 1;
    }
    if (st.view == V_SONGS) {
        if (w >= 0 && w < NUSER) {
            if (st.dirty && st.asked != w) {           /* it would be lost: ask once */
                st.asked = w;
                say("Not kept! Press again");
            } else if (!st.busy && song_go(w)) {
                if (st.used[w] && set.last != w + 1) {
                    set.last = (uint8_t)(w + 1);
                    set_keep();
                }
                go(V_HOME);
            }
        }
        return 1;
    }
    if (st.view == V_SEQ && drm() && !o_rec) {       /* recording: the keys are the pads, as elsewhere */
        if (w >= 0) {
            int s = st.bar * spb() + w, i;
            ev_t e;
            if (st.step >= 0 || w >= spb() || s >= nsteps())
                return 1;
            st.step = st.at = s;
            st.edited = 0;
            st.fresh = !step_n(s);
            if (st.fresh) {
                step_add(s, 36 + st.lane);
                hear(36 + st.lane);
            } else
                for (i = 0; i < cl_n(); i++) {         /* the knobs show it */
                    cl_ev(i, &e);
                    if (on_step(&e, s)) {
                        st.vel = (int)e.vel * 4 + 3;
                        break;
                    }
                }
        } else {                                       /* the black keys: which drum */
            st.lane = black(k) & 15;
            st.at = -1;
            eng_note(st.trk, 36 + st.lane, 100);
        }
        return 1;
    }
    return 0;
}

static void page_go(int d)               /* PRESET: along what this view has */
{
    if (st.view == V_HOME)
        st.hmix = clamp(st.hmix + d, 0, 3);
    else if (st.view == V_SEQ) {
        eng_launch(st.trk, clamp((o_q[st.trk] >= 0 ? o_q[st.trk] : sg.clip[st.trk]) + d, 0, NCL - 1));
        st.step = st.at = -1;
        st.bar = 0;
    } else if (st.view == V_GLO) {
        st.gpg = clamp(st.gpg + d, 0, 4);
        st.lfo = st.tgt = st.lay = 0;
    } else if (st.view == V_EL) {
        int n = st.el + d, l = st.lay + d;
        if (!st.lfo && l >= 0 && l < nlay(st.trk, st.el)) {
            st.lay = l;
            return;
        }
        if (drm() && (n == E_FILT || n == E_ENV))
            n = d > 0 ? E_FX : E_SND;
        if (n < 0 || n > E_ARP)
            return;
        go_el(n);
        if (d < 0)
            st.lay = nlay(st.trk, n) - 1;
    }
}
static void input(void)
{
    uint32_t btn = plat_buttons(), keys, k, dn = btn & ~st.btn, up = st.btn & ~btn, leds, now = plat_ms(), lit;
    int32_t e;
    int i;
    if (panic_) {
        panic_ = 0;
        for (k = 0; k < NKEYS; k++)
            st.knote[k] = 0;
    }
    if (dn)
        st.btn_at = now;
    len_fit();
    for (i = 0; i < NT; i++)
        if (cc_in[i]) {
            sg.t[i].p[P_LEV] = (uint8_t)(cc_in[i] - 1u);
            cc_in[i] = 0;
        }
    if (st.aud && (int32_t)(now - st.aud_off) >= 0) {
        eng_note(st.aud_t, st.aud, 0);
        st.aud = 0;
    }
    touch_poll();
    keys = touch_keys();
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(st.keys & bit)) {
            uint32_t v = touch_vel(k);
            int n;
            if (key_cmd(k, btn))
                continue;
            key_off(k);
            n = clamp(53 + (int32_t)k + 12 * sg.t[st.trk].oct, 12, 115);
            if (drm()) {
                n = white(k);
                if (n < 0)
                    continue;
                st.lane = n;
                n += 36;
            } else {
                st.note = n;
                if (st.view == V_SEQ && !o_rec) {      /* the note goes where K1 stands */
                    if (!note_put(n))
                        continue;
                    v = (uint32_t)st.vel;
                }
            }
            st.knote[k] = (uint8_t)n;
            st.ktrk[k] = (uint8_t)st.trk;
            v = v ? v : 100u;
            eng_note(st.trk, n, (int)v);
            plat_midi_send(0x09u | (0x90u | (drm() ? 9u : (uint32_t)st.trk)) << 8 | (uint32_t)n << 16 | v << 24, TO_USB);
        } else if (!(keys & bit) && (st.keys & bit)) {
            key_off(k);
            if (st.view == V_SEQ && drm() && st.step >= 0 && white(k) == st.step - st.bar * spb()) {
                if (!st.fresh && !st.edited)
                    step_del(st.step), st.at = -1;     /* tapped again: off */
                st.step = -1;
            }
        }
    }
    st.keys = keys;
    st.btn = btn;
    if (dn >> B_PLAY & 1u)
        eng_play(!o_run);
    if (dn >> B_REC & 1u) {
        st.rec_at = now;
        st.rec_done = 0;
    }
    if ((btn >> B_REC & 1u) && !st.rec_done && now - st.rec_at > 900u) {
        st.rec_done = 1;
        say(cl_n() ? "Clip cleared" : "Clip back");
        eng_clip_clear(st.trk);
        st.dirty = 1;
    }
    if (up >> B_REC & 1u && !st.rec_done) {
        eng_rec(!o_rec);
        if (!o_rec && st.view != V_HOME)
            app_say(o_run ? "Recording" : "Play to start:", (const char *[5]){"1/4 bar", "1/2 bar", "1 bar", "2 bars", "4 bars"}[bars_i()]);
        st.dirty = 1;
    }
    if (dn >> B_SAVE & 1u) st.save_used = 0;
    if (up >> B_SAVE & 1u && !st.save_used) go(st.view == V_SONGS ? V_HOME : V_SONGS);
    if (dn >> B_SEL & 1u) st.sel_used = 0;
    if (up >> B_SEL & 1u && !st.sel_used && now - st.btn_at < 500u) mute(st.trk);
    if (dn >> B_HOME & 1u) st.home_used = 0;
    if (up >> B_HOME & 1u && !st.home_used) go(V_HOME);
    if (dn >> B_LFO & 1u) st.lfo_used = 0;
    if (up >> B_LFO & 1u && !st.lfo_used) {
        if (st.view == V_HOME) {                       /* the level of the track shown */
            go_el(st.hmix == 3 ? E_SIDE : E_MIX);
            st.tgt = st.hmix == 3 ? 0 : st.hmix ? st.hmix - 1 : P_LEV - P_ECHO;
        } else if (st.view == V_SEQ)
            go_el(st.el);
        if (cur_el() < 0)
            say("Go to a sound first");
        else {
            st.lfo = !st.lfo;
            if (kp(cur_t(), cur_el(), st.tgt) < 0)
                st.tgt = tgt0(cur_el());
            st.lay = st.tgt >> 2;
        }
    }
    if (dn >> B_ENV & 1u) {
        go_el(E_ENV);
        if (drm()) st.lay = 2;                       /* the drums: their levels */
    }
    if (dn >> B_FX & 1u) {                             /* to them; there already: the one shown on, off */
        st.fx_used = !(st.view == V_EL && st.el == E_FX && !st.lfo);
        go_el(E_FX);
    }
    if (up >> B_FX & 1u && !st.fx_used && now - st.btn_at < 500u) fx_flip(st.trk, sg.t[st.trk].y[Y_FX]);
    if (dn >> B_ARP & 1u) {
        uint8_t *a = &sg.t[st.trk].y[Y_ARP];
        if (!*a || (st.view == V_EL && st.el == E_ARP)) {
            *a = !*a;
            eng_flush(st.trk);
            st.dirty = 1;
            app_say(tname(st.trk), *a ? "arp on" : "arp off");
        }
        go_el(E_ARP);
    }
    if (dn >> B_SEQ & 1u) {
        st.seq_used = st.view != V_SEQ;
        go(V_SEQ);
    }
    if (up >> B_SEQ & 1u && !st.seq_used && now - st.btn_at < 500u) go(V_HOME);
    if (dn >> B_GLO & 1u) {
        if (st.view == V_GLO) go(V_HOME);
        else { go(V_GLO); st.gpg = 0; }
    }
    if (dn >> B_EDIT & 1u) {
        st.edit_done = st.view != V_SEQ;
        st.edit_at = now;
        if (st.view == V_HOME) go_el(st.el);           /* the tracks side by side; the rack of one */
        else if (st.view != V_SEQ) go(V_HOME);
    }
    if ((btn >> B_EDIT & 1u) && !st.edit_done && now - st.edit_at > 900u) {
        st.edit_done = 1;
        if (st.view == V_SEQ) clip_copy();
    }
    if (up >> B_EDIT & 1u && !st.edit_done && st.view == V_SEQ) go_el(st.el);
    if (dn & (1u << B_OCTDN | 1u << B_OCTUP)) {
        oct_go(dn >> B_OCTUP & 1u ? 1 : -1);
    }
    if ((e = enc(EN_SELECT)) != 0)
        go_trk(clamp(st.trk + (e > 0 ? 1 : -1), 0, NT - 1));
    if ((e = enc(EN_PRESET)) != 0)
        page_go(e > 0 ? 1 : -1);
    if ((e = enc(EN_ALGO)) != 0)
        algo(e > 0 ? 1 : -1);
    for (k = 0; k < 4u; k++)
        if ((e = enc(EN_K1 + (int)k)) != 0)
            turn((int)k, e);
    leds = (o_rec && (o_rec == 1 || (now >> 8 & 1u)) ? 1u << B_REC : 0u) | (st.view == V_SONGS ? 1u << B_SAVE : 0u) | (o_run ? 1u << B_PLAY : 0u) | (st.view == V_SEQ ? 1u << B_SEQ : 0u) |
           (st.view == V_GLO ? 1u << B_GLO : 0u) | (st.view == V_HOME ? 1u << B_HOME : 0u) | (st.lfo ? 1u << B_LFO : 0u) | (sg.t[st.trk].y[Y_ARP] ? 1u << B_ARP : 0u) |
           (st.view == V_EL && st.el == E_FX ? (fx_on(&sg.t[st.trk]) >> (sg.t[st.trk].y[Y_FX] - 1) & 1u) << B_FX : fx_on(&sg.t[st.trk]) ? 1u << B_FX : 0u) |
           (sg.t[st.trk].y[Y_MUTE] ? 1u << B_SEL : 0u) | (st.view == V_EL ? 1u << B_EDIT : 0u);
    lit = keys;
    {
        static const uint8_t W[16] = PLAT_WHITE_KEYS;
        uint32_t m = 0;
        int cmd = 1, blink = (int)(now >> 7 & 1u);
        if (btn >> B_SAVE & 1u || st.view == V_SONGS)
            for (i = 0; i < NUSER; i++) m |= (uint32_t)st.used[i] << i;
        else if (btn >> B_SEL & 1u) {
            for (i = 0; i < NT; i++) m |= (uint32_t)!silent(i) << i;
        } else if (btn >> B_FX & 1u) {
            for (i = 0; i < NFX - 1; i++) m |= (fx_on(&sg.t[st.trk]) >> (FXO[i] - 1) & 1u) << i;
        } else if (btn >> B_HOME & 1u) {
            for (i = 0; i < NT; i++) m |= (o_q[i] < 0 || blink ? 1u << (i * 4 + sg.clip[i]) : 0u) | (o_q[i] >= 0 && !blink ? 1u << (i * 4 + o_q[i]) : 0u);
        } else if (st.view == V_SEQ && drm() && !o_rec) {
            int at = (int)(o_clk % clip_len(st.trk)) / grid();
            for (i = 0; i < spb(); i++) m |= (uint32_t)(step_n(st.bar * spb() + i) > 0) << i;
            if (o_run && at / spb() == st.bar) m ^= 1u << at % spb();
        } else
            cmd = 0;
        if (cmd)
            for (lit = 0, i = 0; i < 16; i++)
                if (m >> i & 1u)
                    lit |= 1u << W[i];
        if (st.view == V_SEQ && !drm() && !o_rec && !cmd)              /* the notes that start there */
            for (i = 0; i < cl_n(); i++) {
                ev_t ev;
                int n;
                cl_ev(i, &ev);
                n = (int)ev.note - 53 - 12 * sg.t[st.trk].oct;
                if (on_step(&ev, cursor()) && n >= 0 && n < (int)NKEYS)
                    lit |= 1u << n;
            }
    }
    if (o_full) {
        o_full = 0;
        say("This clip is full");
    }
    plat_glow(1);
    plat_leds(leds | btn, lit);
    {                                                  /* too much to do: a lighter unison, then fewer voices; all of them again once it is calm */
        static uint32_t at, calm, back, hold = 6000;
        uint32_t c = plat_cpu_pct();
        if (c > 86u && now - at > 150u) {
            at = now;
            if (eng_quality < 4 && back && now - back < 30000u)        /* it came back too soon */
                hold = hold < 200000u ? hold * 2u : hold;
            back = 0;
            app_overload();
        }
        if (c > 60u || !eng_quality)
            calm = now;
        else if (now - calm > hold) {
            eng_quality--;
            calm = back = now;
        }
    }
}
void app_input_only(void) { input(); }

#include "ui.c"

void app_ui_init(void)
{
    static int once;
    ui_init();
    if (!once) {
        once = logo_on = 1;
        st.slot = st.step = st.at = st.asked = -1;
        st.trk = 2;                                    /* the keys play something nice at once */
        st.note = 60;
        st.len = 48;
        st.vel = 100;
        set.magic = 0;
        if (plat_store_load(OBJ_SET, &set, sizeof set) != (int)sizeof set || set.magic != SET_MAGIC) {
            set.magic = SET_MAGIC;
            set.theme = set.noclick = set.last = set.out = 0;
        }
        set.theme = (uint8_t)clamp(set.theme, 0, 2);
        set.out = set.out > OUT_USB ? OUT_BOTH : set.out;
        eng_click = !set.noclick;
        names_read();
        song_go(set.last >= 1 && set.last <= NUSER && st.used[set.last - 1] ? set.last - 1 : -1);
    }
    touch_on(1);
    plat_usb_audio_full(1);
    if (logo_on)
        app_splash();                                  /* again: the platform may have asked something in between */
    else
        lcd_fill(0, 0, 240, 240, 0);
}
void app_redraw(void) { frame_ms = 75u; }
void app_frame(void)
{
    static uint32_t at;
    uint32_t now = plat_ms(), b;
    route();
    input();
    step_busy();
    if (logo_on && now < LOGO_MS && !st.btn && !st.keys && !st.view)              /* everything plays already */
        return;
    logo_on = 0;
    if (now - at < frame_ms)
        return;
    if (!st.busy || st.op != OP_SONG)
        apply();
    at = now;
    ui_before(now);
    for (b = 0; b < 4u; b++) {
        cv_begin(240, 60, th->desk);
        cv_oy = -(int32_t)(60u * b);
        band = (int32_t)(60u * b);
        ui_scene(now);
        cv_blit(0, 60u * b);
        input();                                       /* the keys do not wait for the whole picture */
        step_busy();
    }
}
#ifdef PLAT_HOST
/* view trk el lay lfo tgt gpg busy run rec slot at len dirty bar step note lane nlfo quality; clip<T> q<T> nev<T> bars<T> ins<T> fx<T> snd<T> mute<T> lev<T>; p<T>.<P> */
int eng_gates(int t);
int app_expect(const char *what, int *got)
{
    static const struct { const char *n; int *v; } V[] = {{"view", &st.view}, {"trk", &st.trk}, {"el", &st.el}, {"lay", &st.lay}, {"lfo", &st.lfo}, {"tgt", &st.tgt}, {"gpg", &st.gpg}, {"hmix", &st.hmix}, {"busy", &st.busy},
        {"slot", &st.slot}, {"at", &st.at}, {"len", &st.len}, {"dirty", &st.dirty}, {"bar", &st.bar}, {"step", &st.step}, {"note", &st.note}, {"lane", &st.lane}};
    uint32_t i, n = 0;
    int t;
    char a[16] = "";
    for (i = 0; i < sizeof V / sizeof V[0]; i++)
        if (!strcmp(what, V[i].n)) {
            *got = *V[i].v;
            return 1;
        }
    if (!strcmp(what, "run")) { *got = o_run; return 1; }
    if (!strcmp(what, "rec")) { *got = o_rec; return 1; }
    if (!strcmp(what, "quality")) { *got = eng_quality; return 1; }
    if (!strcmp(what, "out")) { *got = (int)(o_out * 1000.0f); return 1; }
    if (!strcmp(what, "spk")) { *got = (int)(spk_g * 100.0f); return 1; }
    if (!strcmp(what, "bend")) { *got = (int)(eng_bend[2] * 100.0f); return 1; }
    if (!strcmp(what, "nlfo")) { for (*got = 0, i = 0; i < NLFO; i++) *got += eng_lf[i].dep > 0; return 1; }
    while (what[n] && !(what[n] >= '0' && what[n] <= '9') && n < 15u) a[n] = what[n], n++;
    t = atoi(what + n) & 3;
    if (!strcmp(a, "clip")) *got = sg.clip[t];
    else if (!strcmp(a, "q")) *got = o_q[t];
    else if (!strcmp(a, "nev")) *got = sg.nev[t][sg.clip[t]];
    else if (!strcmp(a, "bars")) *got = sg.bars[t][sg.clip[t]];
    else if (!strcmp(a, "ins")) *got = eng_ty[t][Y_INS];
    else if (!strcmp(a, "fx")) *got = (int)fx_on(&sg.t[t]);
    else if (!strcmp(a, "snd")) *got = sg.t[t].snd;
    else if (!strcmp(a, "mute")) *got = sg.t[t].y[Y_MUTE];
    else if (!strcmp(a, "duck")) { for (*got = 0, i = 0; i < NSIDE; i++) if (o_side[i][1] > *got) *got = o_side[i][1]; }
    else if (!strcmp(a, "gate")) *got = eng_gates(t);
    else if (!strcmp(a, "src")) *got = sg.t[t].src;
    else if (!strcmp(a, "tern")) *got = sg.t[t].tern & 15;
    else if (!strcmp(a, "type")) *got = type_in(&sg, t);
    else if (!strcmp(a, "silent")) *got = eng_ty[t][Y_MUTE];
    else if (!strcmp(a, "oct")) *got = sg.t[t].oct;
    else if (!strcmp(a, "roll")) *got = roll_of(atoi(what + n));
    else if (!strcmp(a, "mode")) *got = sg.t[t].y[Y_MODE];
    else if (!strcmp(a, "p") && strchr(what, '.')) *got = sg.t[t].p[atoi(strchr(what, '.') + 1) % NP];
    else return 0;
    return 1;
}
#endif
