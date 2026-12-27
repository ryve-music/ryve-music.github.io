/* SPDX-License-Identifier: MPL-2.0
 * Built on fm1-base (Copyright (C) 2026 Charles Vestal), MPL-2.0. */
/* SYNTHLAB 4: the subtractive signal path.  OSC -> FILTER -> AMP, modulated by two envelopes and an LFO.
 * With AMP off there is no amplifier at all: the oscillator starts at the first key and never stops (PLAY stops it).
 * REC the eight steps / next   ALGO any step   ARP film mode (no text)   GLO dark / light   HOME the chain, then the basic sound
 * SELECT along the header (in the lessons: next / previous)   K1..K4 values, and turn a greyed module on   SEL bypass   PLAY hold or stop   PRESET sounds */
#include "fastmath.h"

#define SR 44100.0f
#define SUB 16u                          /* the modulations are computed every SUB samples */

/* ------------------------------------------------------------------ the patch --- */
enum { P_WAVE, P_OCT, P_FINE, P_PW,
       P_CUT, P_RES, P_FTYPE, P_KTRK,
       P_FA, P_FD, P_FS, P_FAMT,
       P_AA, P_AD, P_AS, P_AR,
       P_LRATE, P_LSHAPE, P_LDEST, P_LDEPTH, NP };
enum { PG_OSC, PG_FILT, PG_FENV, PG_AMP, PG_LFO, NPG };
enum { K_LIN, K_EXP, K_ENUM };
enum { U_NONE, U_INT, U_CENT, U_PCT, U_HZ, U_TIME, U_OCT };
enum { W_SINE, W_TRI, W_SAW, W_SQR, W_NOISE, NW };
enum { F_LP, F_HP, F_BP };
enum { L_SINE, L_TRI, L_SQR, L_RAND };
enum { D_PITCH, D_FILT, D_VOL };

static const char *const WAVE_N[] = {"SINE", "TRIANGLE", "SAW", "SQUARE", "NOISE"};
static const char *const FTYPE_N[] = {"LOWPASS", "HIGHPASS", "BANDPASS"};
static const char *const LSHAPE_N[] = {"SINE", "TRIANGLE", "SQUARE", "RANDOM"};
static const char *const LDEST_N[] = {"PITCH", "FILTER", "VOLUME"};

typedef struct {
    const char *name;
    uint8_t kind, unit;
    float lo, hi, step;                  /* K_LIN: added per detent; K_EXP: multiplied per detent */
    const char *const *names;
} pdef_t;

#define T4 1.18920712f                   /* 2^(1/4): a quarter octave of time per detent */
static const pdef_t PD[NP] = {
    {"SHAPE", K_ENUM, U_NONE, 0, NW - 1, 1, WAVE_N},
    {"OCTAVE", K_LIN, U_INT, -2, 2, 1, 0},
    {"DETUNE", K_LIN, U_CENT, -50, 50, 1, 0},
    {"WIDTH", K_LIN, U_PCT, 5, 95, 1, 0},
    {"CUTOFF", K_EXP, U_HZ, 30, 16000, 1.05946309f, 0},
    {"RESO", K_LIN, U_PCT, 0, 100, 2, 0},
    {"TYPE", K_ENUM, U_NONE, 0, 2, 1, FTYPE_N},
    {"KEY TRK", K_LIN, U_PCT, 0, 100, 25, 0},
    {"ATTACK", K_EXP, U_TIME, 0.001f, 5, T4, 0},
    {"DECAY", K_EXP, U_TIME, 0.001f, 5, T4, 0},
    {"SUSTAIN", K_LIN, U_PCT, 0, 100, 2, 0},
    {"AMOUNT", K_LIN, U_OCT, -4, 4, 0.5f, 0},
    {"ATTACK", K_EXP, U_TIME, 0.001f, 5, T4, 0},
    {"DECAY", K_EXP, U_TIME, 0.001f, 5, T4, 0},
    {"SUSTAIN", K_LIN, U_PCT, 0, 100, 2, 0},
    {"RELEASE", K_EXP, U_TIME, 0.001f, 10, T4, 0},
    {"RATE", K_EXP, U_HZ, 0.05f, 20, 1.12246205f, 0},
    {"SHAPE", K_ENUM, U_NONE, 0, 3, 1, LSHAPE_N},
    {"TARGET", K_ENUM, U_NONE, 0, 2, 1, LDEST_N},
    {"DEPTH", K_LIN, U_PCT, 0, 100, 2, 0},
};

static const char *const PAGE_N[NPG] = {"OSC", "FILTER", "F ENV", "AMP", "LFO"};
static const char *const PAGE_HINT[NPG] = {
    "the source: its shape makes the timbre",
    "removes harmonics",
    "moves the filter on every note",
    "how a note is born, lives and dies",
    "a slow movement that repeats",
};

typedef struct {
    const char *name;
    float v[NP];
    uint8_t on[NPG];
} patch_t;

/*                                wave oct fine pw   cut   res ft kt   fA     fD    fS fAmt  aA     aD    aS  aR     lR   lS lD lDp */
static const patch_t PRESET[] = {
    {"BASIC", {W_SAW, 0, 0, 50, 16000, 0, F_LP, 0, 0.001f, 0.3f, 0, 0, 0.003f, 0.3f, 100, 0.01f, 1, 0, 0, 0}, {1, 0, 0, 1, 0}},
    {"BASS", {W_SAW, -1, 0, 50, 260, 30, F_LP, 25, 0.001f, 0.25f, 0, 2.5f, 0.001f, 0.4f, 60, 0.08f, 1, 0, 0, 0}, {1, 1, 1, 1, 0}},
    {"PAD", {W_SAW, 0, 7, 50, 700, 14, F_LP, 0, 1.5f, 2.0f, 50, 1.5f, 0.8f, 1.0f, 80, 1.5f, 0.3f, L_SINE, D_FILT, 20}, {1, 1, 1, 1, 1}},
    {"LEAD", {W_SQR, 0, 0, 50, 2400, 40, F_LP, 50, 0.005f, 0.3f, 40, 1, 0.005f, 0.2f, 80, 0.15f, 5.5f, L_SINE, D_PITCH, 12}, {1, 1, 1, 1, 1}},
    {"PLUCK", {W_SAW, 0, 0, 50, 350, 50, F_LP, 50, 0.001f, 0.15f, 0, 4, 0.001f, 0.3f, 0, 0.3f, 1, 0, 0, 0}, {1, 1, 1, 1, 0}},
    {"WOBBLE", {W_SAW, -1, 0, 50, 380, 60, F_LP, 0, 0.001f, 0.3f, 0, 0, 0.003f, 0.3f, 100, 0.05f, 3, L_SINE, D_FILT, 60}, {1, 1, 0, 1, 1}},
    {"WIND", {W_NOISE, 0, 0, 50, 1200, 80, F_BP, 0, 0.001f, 0.3f, 0, 0, 0.3f, 0.5f, 100, 0.8f, 0.2f, L_SINE, D_FILT, 40}, {1, 1, 0, 1, 1}},
    {"ORGAN", {W_TRI, 0, 0, 50, 16000, 0, F_LP, 0, 0.001f, 0.3f, 0, 0, 0.003f, 0.3f, 100, 0.03f, 6, L_SINE, D_VOL, 50}, {1, 0, 0, 1, 1}},
};
#define NPRESET (int32_t)(sizeof PRESET / sizeof PRESET[0])

static volatile float pv[NP];            /* the settings, written by the UI, read by the audio */
static volatile uint8_t pon[NPG];

/* ------------------------------------------------------------- the voice --- */
static volatile int32_t v_note = 57;     /* the note (MIDI), its gate, and a counter that retriggers */
static volatile int v_gate;
static volatile uint32_t v_trig;
static volatile int v_run;               /* AMP off: the oscillator is heard */
static volatile int amp_env = 1;         /* 0: the amp is a plain switch, the gate */
static volatile int lfo_idle;            /* the LFO runs but moves nothing yet */
static volatile float hand = 1.0f;       /* AMP off: the volume, turned by hand */
/* the trace of a note: a column every 12 ms, from the moment the key goes down */
#define TRN 200
static volatile uint8_t tr_vol[TRN], tr_cut[TRN], tr_lfo[TRN], tr_gate[TRN];
static volatile int32_t tr_i = TRN;
static volatile int tr_loop;             /* start again at the end (by hand, LFO) */

/* what the audio shows the screen */
static volatile float o_fc = 1000.0f, o_fenv, o_aenv, o_lfo, o_lfoph, o_f0 = 220.0f;

/* the oscilloscope: armed by the screen, filled from the oscillator's next cycle start */
#define CAP_MAX 2048u
static float cap[CAP_MAX], cap_a[CAP_MAX], cap_b[CAP_MAX];   /* the output; after OSC; after FILTER */
static volatile uint32_t cap_len = 400u, cap_state;   /* 0 idle, 1 armed, 2 filling, 3 ready */
static uint32_t cap_i;

static float ph, f_ic1, f_ic2, fenv, aenv, lfo_ph, lfo_v, rnd_v, gain_now, amp_gate;
static int fenv_stage, aenv_stage;       /* 0 attack, 1 decay/sustain, 2 release */
static uint32_t seen_trig, noise = 22222u;
static float fa1, fa2, fa3, fk;          /* the filter's coefficients */
static float f_now = 220.0f;

static float coef(float t) { return 1.0f - fm_expf(-1.0f / (fm_maxf(t, 0.0005f) * SR)); }

static float polyblep(float t, float dt)
{
    if (t < dt) {
        t /= dt;
        return t + t - t * t - 1.0f;
    }
    if (t > 1.0f - dt) {
        t = (t - 1.0f) / dt;
        return t * t + t + t + 1.0f;
    }
    return 0.0f;
}

static float lfo_shape(int s, float p)    /* p in [0,1) */
{
    switch (s) {
    case L_TRI: return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
    case L_SQR: return p < 0.5f ? 1.0f : -1.0f;
    case L_RAND: return rnd_v;
    default: return fm_sin_turns(p);
    }
}

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i, j;
    float gain = (float)master_q12 / 4096.0f * 8000000.0f;
    int wave = (int)pv[P_WAVE], ftype = (int)pv[P_FTYPE], lshape = (int)pv[P_LSHAPE], ldest = (int)pv[P_LDEST];
    int filt_on = pon[PG_FILT], fenv_on = pon[PG_FENV], amp_on = pon[PG_AMP], lfo_on = pon[PG_LFO];
    float pw = pv[P_PW] * 0.01f, depth = lfo_on && !lfo_idle ? pv[P_LDEPTH] * 0.01f : 0.0f;
    float c_fa = coef(pv[P_FA] / 1.466f), c_fd = coef(pv[P_FD] / 4.6f), c_fs = pv[P_FS] * 0.01f;
    float c_aa = coef(pv[P_AA] / 1.466f), c_ad = coef(pv[P_AD] / 4.6f), c_as = pv[P_AS] * 0.01f;
    float c_ar = coef(pv[P_AR] / 4.6f), c_gate = coef(0.002f);
    int gate = v_gate;
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {
    }
    if (v_trig != seen_trig) {           /* a new note: the envelopes start again from where they are */
        seen_trig = v_trig;
        if (!tr_loop || tr_i >= TRN)
            tr_i = 0;
        fenv_stage = 0;
        aenv_stage = 0;
    }
    if (!gate) {
        fenv_stage = 2;
        aenv_stage = 2;
    }
    for (i = 0; i < n; i += SUB) {
        /* --- the modulations, every SUB samples --- */
        float l, pitch, oct, fc, g;
        lfo_ph += pv[P_LRATE] * (float)SUB / SR;
        if (lfo_ph >= 1.0f) {
            lfo_ph -= 1.0f;
            noise = noise * 1664525u + 1013904223u;
            rnd_v = (float)(int32_t)noise * (1.0f / 2147483648.0f);
        }
        l = lfo_shape(lshape, lfo_ph);
        lfo_v = l;
        pitch = (float)v_note + 12.0f * pv[P_OCT] + pv[P_FINE] * 0.01f;
        if (ldest == D_PITCH)
            pitch += 2.0f * depth * l;                       /* 100 %: +- 2 semitones */
        f_now = 440.0f * fm_exp2f((pitch - 69.0f) / 12.0f);
        oct = pv[P_KTRK] * 0.01f * ((float)v_note + 12.0f * pv[P_OCT] - 60.0f) / 12.0f;
        if (fenv_on)
            oct += pv[P_FAMT] * fenv;
        if (ldest == D_FILT)
            oct += 3.0f * depth * l;                         /* 100 %: +- 3 octaves */
        fc = fm_clampf(pv[P_CUT] * fm_exp2f(oct), 20.0f, 0.45f * SR);
        o_fc = fc;
        g = fm_tanf(3.14159265f * fc / SR);
        fk = 2.0f - 1.96f * pv[P_RES] * 0.01f;
        fa1 = 1.0f / (1.0f + g * (g + fk));
        fa2 = g * fa1;
        fa3 = g * fa2;
        for (j = i; j < i + SUB && j < n; j++) {
            float dt = f_now / SR, x, y, v1, v2, v3, a;
            /* --- OSC --- */
            ph += dt;
            if (ph >= 1.0f) {
                ph -= 1.0f;
                if (cap_state == 1u) {
                    cap_state = 2u;
                    cap_i = 0;
                }
            }
            switch (wave) {
            case W_SINE: x = fm_sin_turns(ph); break;
            case W_TRI: x = ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph; break;
            case W_SQR: {
                float t2 = ph + 1.0f - pw;
                if (t2 >= 1.0f)
                    t2 -= 1.0f;
                x = (ph < pw ? 1.0f : -1.0f) + polyblep(ph, dt) - polyblep(t2, dt);
                break;
            }
            case W_NOISE:
                noise = noise * 1664525u + 1013904223u;
                x = (float)(int32_t)noise * (1.0f / 2147483648.0f);
                break;
            default: x = 2.0f * ph - 1.0f - polyblep(ph, dt); break;
            }
            x *= 0.5f;
            /* --- FILTRE (TPT state-variable) --- */
            if (filt_on) {
                v3 = x - f_ic2;
                v1 = fa1 * f_ic1 + fa2 * v3;
                v2 = f_ic2 + fa2 * f_ic1 + fa3 * v3;
                f_ic1 = fm_flush(2.0f * v1 - f_ic1);
                f_ic2 = fm_flush(2.0f * v2 - f_ic2);
                y = ftype == F_HP ? x - fk * v1 - v2 : ftype == F_BP ? fk * v1 : v2;
            } else
                y = x;
            if (cap_state == 2u && cap_i < CAP_MAX) {
                cap_a[cap_i] = x;
                cap_b[cap_i] = y;
            }
            /* --- the envelopes --- */
            if (fenv_stage == 0) {
                fenv += (1.3f - fenv) * c_fa;
                if (fenv >= 1.0f) {
                    fenv = 1.0f;
                    fenv_stage = 1;
                }
            } else if (fenv_stage == 1)
                fenv += (c_fs - fenv) * c_fd;
            else
                fenv += (0.0f - fenv) * c_ar;
            if (amp_on && !amp_env) {
                amp_gate += ((gate ? 1.0f : 0.0f) - amp_gate) * c_gate;
                aenv = amp_gate;
                a = amp_gate;
            } else if (amp_on) {
                if (aenv_stage == 0) {
                    aenv += (1.3f - aenv) * c_aa;
                    if (aenv >= 1.0f) {
                        aenv = 1.0f;
                        aenv_stage = 1;
                    }
                } else if (aenv_stage == 1)
                    aenv += (c_as - aenv) * c_ad;
                else
                    aenv += (0.0f - aenv) * c_ar;
                a = aenv;
            } else {                                         /* no amp: always there, at the hand's volume */
                amp_gate += ((v_run ? hand : 0.0f) - amp_gate) * c_gate;
                aenv = amp_gate;
                a = amp_gate;
            }
            if (ldest == D_VOL)
                a *= 1.0f - depth * (0.5f - 0.5f * lfo_v);
            /* --- AMPLI and out --- */
            y = fm_tanhf(y * a * 1.4f) * 0.7f;
            if (cap_state == 2u) {
                cap[cap_i++] = y;
                if (cap_i >= cap_len)
                    cap_state = 3u;
            }
            gain_now += (gain - gain_now) * 0.004f;
            lr[2 * j] = (int32_t)(y * gain_now);
            lr[2 * j + 1] = lr[2 * j];
        }
    }
    {
        static uint32_t acc;
        acc += n;
        if (acc >= 529u) {
            acc -= 529u;
            if (tr_i >= TRN && tr_loop && (gate || (!amp_on && v_run)))
                tr_i = 0;
            if (tr_i < TRN) {
                float vv = aenv * (ldest == D_VOL ? 1.0f - depth * (0.5f - 0.5f * lfo_v) : 1.0f);
                tr_vol[tr_i] = (uint8_t)(255.0f * fm_clampf(vv, 0.0f, 1.0f));
                tr_cut[tr_i] = (uint8_t)(255.0f * fm_clampf(fm_log2f(o_fc / 40.0f) / 8.64f, 0.0f, 1.0f));
                tr_lfo[tr_i] = (uint8_t)(127.5f + 127.0f * lfo_v * fm_minf(depth * 2.0f, 1.0f));
                tr_gate[tr_i] = (uint8_t)(gate != 0);
                tr_i++;
            }
        }
    }
    o_fenv = fenv;
    o_aenv = aenv;
    o_lfo = lfo_v;
    o_lfoph = lfo_ph;
    o_f0 = f_now;
}

void app_panic(void)
{
    v_gate = 0;
    v_run = 0;
    aenv = 0.0f;
    amp_gate = 0.0f;
    f_ic1 = f_ic2 = 0.0f;
}

void app_init(void) {}

/* ------------------------------------------------------------------- text --- */
static void text_cat(char *d, const char *s)
{
    while (*d)
        d++;
    while (*s)
        *d++ = *s++;
    *d = 0;
}

static void uint_text(uint32_t u, char *b)
{
    char t[12];
    int n = 0;
    do
        t[n++] = (char)('0' + u % 10u);
    while ((u /= 10u) && n < 11);
    while (n)
        *b++ = t[--n];
    *b = 0;
}

static void fixed_text(float v, int dec, char *b)          /* v >= 0 */
{
    static const uint32_t P[] = {1u, 10u, 100u};
    uint32_t p = P[dec], u = (uint32_t)(v * (float)p + 0.5f), i;
    uint_text(u / p, b);
    if (dec) {
        while (*b)
            b++;
        *b++ = '.';
        for (i = (uint32_t)dec; i > 0u; i--) {
            b[i - 1u] = (char)('0' + u % 10u);
            u /= 10u;
        }
        b[dec] = 0;
    }
}

static void signed_text(float v, int dec, char *b)
{
    b[0] = v < -0.0001f ? '-' : v > 0.0001f ? '+' : ' ';
    fixed_text(fm_fabsf(v), dec, b + (b[0] != ' '));
}

static void hz_text(float f, char *b)
{
    b[0] = 0;
    if (f >= 1000.0f) {
        fixed_text(f / 1000.0f, f < 9950.0f ? 1 : 0, b);
        text_cat(b, " kHz");
    } else {
        fixed_text(f, f < 10.0f ? 2 : 0, b);
        text_cat(b, " Hz");
    }
}

static void value_text(int32_t p, char *b)
{
    const pdef_t *d = &PD[p];
    float v = pv[p];
    b[0] = 0;
    switch (d->kind == K_ENUM ? 99 : d->unit) {
    case 99: text_cat(b, d->names[(int)v]); break;
    case U_INT: signed_text(v, 0, b); break;
    case U_CENT: signed_text(v, 0, b); text_cat(b, " ct"); break;
    case U_PCT: fixed_text(v, 0, b); text_cat(b, " %"); break;
    case U_HZ: hz_text(v, b); break;
    case U_TIME:
        if (v < 1.0f) {
            fixed_text(v * 1000.0f, 0, b);
            text_cat(b, " ms");
        } else {
            fixed_text(v, 1, b);
            text_cat(b, " s");
        }
        break;
    case U_OCT: signed_text(v, 1, b); text_cat(b, " oct"); break;
    default: break;
    }
}

/* ------------------------------------------------------------------ state --- */
#define LESN 8
static struct {
    int32_t page, preset, octave, les, ok, film, chain, eq;
    int hold;
    uint32_t keys, order[NKEYS], norder, btn, enc_ms[NE], notes, seen, msg_until, at[NPG + 1];
    char msg[24];
} st;
enum { X_NO = 99, X_HAND = 100, X_EQ = 101 };     /* knobs that are not in the patch */
static const char *const EQ_N[4] = {"GATE", "PLUCK", "PERC", "PAD"};
static const float EQ_V[4][4] = {{0.003f, 0.3f, 100, 0.02f}, {0.001f, 0.7f, 0, 0.3f}, {0.001f, 0.11f, 0, 0.08f}, {0.75f, 0.5f, 85, 1.2f}};
static void set_eq(int i)
{
    int k;
    st.eq = i;
    for (k = 0; k < 4; k++) pv[P_AA + k] = EQ_V[i][k];
}
static void module(int m, int on)
{
    if (on && !pon[m]) st.at[m] = plat_ms();      /* it pops into the chain */
    pon[m] = (uint8_t)on;
}
static void load(const patch_t *p)
{
    int32_t i;
    for (i = 0; i < NP; i++) pv[i] = p->v[i];
    for (i = 0; i < NPG; i++) module(i, p->on[i]);
    hand = 1.0f;
    if (!pon[PG_AMP]) v_run = v_run || v_gate;
}
void app_say(const char *a, const char *b)
{
    int i = 0;
    while (*a && i < 21) st.msg[i++] = *a++;
    if (*b) st.msg[i++] = ' ';
    while (*b && i < 23) st.msg[i++] = *b++;
    st.msg[i] = 0;
    st.msg_until = plat_ms() + 1100u;
}
/* ---------------------------------------------------------------- the lessons --- */
typedef struct { int8_t page, mod; uint8_t k[4]; const char *l[3], *ok[2]; } les_t;       /* page NPG: the whole chain */
static const les_t LES[LESN] = {
    {PG_OSC, -1, {P_WAVE, X_NO, X_NO, X_NO}, {"Oscillator: a periodic waveform.", "Press a key, then compare three", "shapes with K1."}, {"Continuous signal, constant level.", "The shape sets the harmonics."}},
    {PG_AMP, -1, {X_NO, X_NO, X_NO, X_NO}, {"AMP as a switch, driven by the gate.", "Key down: on. Key up: off.", "Play two notes."}, {"Two states, 1 or 0. Every note", "has the same contour."}},
    {PG_AMP, PG_AMP, {P_AA, P_AD, P_AS, P_AR}, {"Envelope: the gain varies between", "0 and 1. Set A, D, S and R,", "then play."}, {"The gate starts it and releases it.", "The contour is now adjustable."}},
    {PG_AMP, PG_AMP, {X_EQ, X_NO, X_NO, X_NO}, {"Same waveform, four envelopes.", "Select with K1, play each one.", ""}, {"Identical oscillator. Only the", "amplitude contour differs."}},
    {PG_FILT, PG_FILT, {P_CUT, P_RES, X_NO, X_NO}, {"Low-pass filter, 12 dB/octave.", "K1: CUTOFF below 500 Hz.", "K2: resonance."}, {"Harmonics above the cutoff are", "attenuated. Grey: input level."}},
    {PG_LFO, -1, {P_LRATE, X_NO, X_NO, X_NO}, {"A second oscillator, below 20 Hz:", "too low to be heard as a pitch.", "Set its frequency with K1."}, {"Low-frequency oscillator, LFO.", "Not routed to anything yet."}},
    {PG_LFO, PG_LFO, {P_LRATE, P_LSHAPE, P_LDEST, P_LDEPTH}, {"The LFO modulates a parameter.", "K4: DEPTH. K3: TARGET.", "Compare two targets."}, {"Cutoff: filter modulation.", "Pitch: vibrato. Volume: tremolo."}},
    {NPG, -1, {P_WAVE, P_CUT, P_FAMT, P_LDEPTH}, {"Full signal path. Browse PRESET", "and compare the waveform after", "each stage."}, {"Source, filter, amplifier and", "modulators: subtractive synthesis."}},
};
static float mine[NP], rate0;                   /* the sound made during the steps, while PRESET shows others */
static void mine_back(void)
{
    int32_t k;
    for (k = 0; k < NP; k++) pv[k] = mine[k];
    module(PG_AMP, 1); module(PG_FILT, 1); module(PG_FENV, 0); module(PG_LFO, 1);
}
static void les_go(int i)                      /* every setting is kept from one step to the next, both ways */
{
    static const patch_t RAW = {"RAW", {W_SAW, 0, 0, 50, 16000, 0, F_LP, 0, 0.001f, 0.35f, 0, 0, 0.003f, 0.3f, 100, 0.02f, 2, 0, D_FILT, 0}, {1, 0, 0, 0, 0}};
    int32_t k;
    if (i >= LESN) { st.les = -1; st.chain = 1; app_say("free mode", ""); return; }
    if (st.les < 0) { for (k = 0; k < NP; k++) pv[k] = RAW.v[k]; st.eq = 0; st.preset = 0; st.hold = 0; }      /* the first step of all */
    else if (st.les == LESN - 1 && i < LESN - 1 && st.preset) { mine_back(); st.preset = 0; }
    st.les = i; st.ok = 0; st.notes = st.seen = 0; st.chain = LES[i].page == NPG;
    if (!st.chain) st.page = LES[i].page;
    hand = 1.0f; amp_env = i >= 2; lfo_idle = i == 5; rate0 = pv[P_LRATE];
    module(PG_AMP, i >= 1); module(PG_FILT, i >= 4); module(PG_FENV, 0); module(PG_LFO, i >= 5);
    if (i == 2) st.at[NPG] = plat_ms();
    if (i == 0) { v_run = 0; st.hold = 0; }
    if (!st.hold && !st.norder) v_gate = 0;
    tr_i = TRN;
    for (k = 0; k < TRN; k++) tr_vol[k] = tr_gate[k] = 0, tr_cut[k] = 0, tr_lfo[k] = 127;
}
static uint32_t bits(uint32_t v) { uint32_t n = 0; for (; v; v &= v - 1u) n++; return n; }
static void les_check(void)
{
    int ok = 0;
    if (st.les < 0 || st.ok) return;
    switch (st.les) {
    case 0: if (v_run) st.seen |= 1u << (int)pv[P_WAVE]; ok = bits(st.seen) >= 3u; break;
    case 1: ok = st.notes >= 2u && !st.norder; break;
    case 2: if (pv[P_AA] < 0.05f && pv[P_AS] > 90.0f && pv[P_AR] < 0.2f) st.notes = 0; ok = st.notes && !st.norder; break;
    case 3: if (st.norder && st.eq >= 0) st.seen |= 1u << st.eq; ok = bits(st.seen) >= 4u; break;
    case 4: ok = pv[P_CUT] < 500.0f; break;
    case 5: ok = pv[P_LRATE] != rate0; break;
    case 6: if (pv[P_LDEPTH] >= 20.0f) st.seen |= 1u << (int)pv[P_LDEST]; ok = bits(st.seen) >= 2u; break;
    default: ok = st.preset >= 2; break;
    }
    if (ok) st.ok = 1;
}
static void theme_flip(void);
/* ------------------------------------------------------------------ input --- */
static int32_t enc(int k)
{
    int32_t e = plat_enc(k);
    uint32_t now = plat_ms();
    if (!e) return 0;
    if (now - st.enc_ms[k] < 45u) e *= 3;
    st.enc_ms[k] = now;
    return e;
}
static uint8_t knob_at(int k)
{
    static const uint8_t M[4] = {P_WAVE, P_CUT, P_FAMT, P_LDEPTH};
    if (st.les == LESN - 1 && k == 2 && !pon[PG_FENV]) return X_NO;
    if (st.les >= 0) return LES[st.les].k[k];
    if (st.chain) return M[k];
    return (uint8_t)(st.page * 4 + k);
}
static void turn(int k, int32_t e)
{
    int p = knob_at(k); const pdef_t *d; float v;
    if (p == X_NO) return;
    if (p == X_HAND) { hand = fm_clampf(hand + 0.05f * (float)e, 0.0f, 1.0f); return; }
    if (p == X_EQ) { int i; set_eq(clamp(st.eq + (e > 0 ? 1 : -1), 0, 3)); if (!v_gate) { tr_i = TRN; for (i = 0; i < TRN; i++) tr_vol[i] = tr_gate[i] = 0; } return; }
    d = &PD[p]; v = pv[p];
    if (d->kind == K_EXP) v *= fm_exp2f((float)e * fm_log2f(d->step));
    else if (d->kind == K_ENUM) v += (float)(e > 0 ? 1 : -1);
    else v += (float)e * d->step;
    pv[p] = fm_clampf(v, d->lo, d->hi);
    if (p >= P_AA && p <= P_AR) st.eq = -1;
    if (st.les < 0) {                          /* turning a greyed module's knob switches it on */
        if (st.chain) { if (k) module(k == 1 ? PG_FILT : k == 2 ? PG_FENV : PG_LFO, 1); }
        else { module(st.page, 1); if (st.page == PG_FENV) module(PG_FILT, 1); }
    }
}
static void play_note(int struck)              /* the last key still held */
{
    if (st.norder) {
        v_note = clamp(53 + (int32_t)st.order[st.norder - 1u] + 12 * st.octave, 12, 108);
        if (struck && (st.norder == 1u || !pon[PG_AMP])) v_trig++;
        v_gate = 1; v_run = 1;
    } else if (!st.hold) v_gate = 0;
}
static void input(void)
{
    uint32_t btn = plat_buttons(), keys = plat_keys(), k, i, dn = btn & ~st.btn, bl; int32_t e; int struck = 0;
    for (k = 0; k < NKEYS; k++) {
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(st.keys & bit)) { st.notes++; struck = 1; if (st.norder < NKEYS) st.order[st.norder++] = k; }
        else if (!(keys & bit) && (st.keys & bit))
            for (i = 0; i < st.norder; i++) if (st.order[i] == k) { for (; i + 1u < st.norder; i++) st.order[i] = st.order[i + 1u]; st.norder--; break; }
    }
    if (keys != st.keys) { st.keys = keys; play_note(struck); }
    st.btn = btn;
    if (dn >> B_PLAY & 1u) {
        if (!pon[PG_AMP]) { v_run = !v_run; if (v_run) v_trig++; else { v_gate = 0; st.hold = 0; } }
        else { st.hold = !st.hold; if (st.hold && !v_gate) { v_trig++; v_gate = 1; } if (!st.hold && !st.norder) v_gate = 0; }
        app_say(pon[PG_AMP] ? "hold" : "sound", (pon[PG_AMP] ? st.hold : v_run) ? "on" : "off");
    }
    if (dn >> B_SEL & 1u) {
if (st.les == 1 || st.les == 2) { amp_env = !amp_env; st.at[NPG] = plat_ms(); dn &= ~(1u << B_SEL); }   /* gate against envelope */
    }
    if (dn >> B_SEL & 1u) {
        int m = st.les >= 0 ? LES[st.les].mod : st.chain || st.page == PG_OSC ? -1 : st.page;
        if (m >= 0) { module(m, !pon[m]); if (m == PG_AMP && !pon[m]) v_run = v_gate || st.hold; }
    }
    if (dn >> B_REC & 1u) { les_go(st.les + 1); }
    if ((e = enc(EN_ALGO)) != 0) les_go(clamp(st.les + (e > 0 ? 1 : -1), 0, LESN - 1));
    if (dn >> B_ARP & 1u) st.film = !st.film;
    if (dn >> B_GLO & 1u) theme_flip();
    if (dn & (1u << B_EDIT | 1u << B_FX | 1u << B_ENV | 1u << B_LFO)) {
        st.les = -1; st.chain = 0;
        st.page = dn >> B_EDIT & 1u ? PG_OSC : dn >> B_FX & 1u ? PG_FILT : dn >> B_LFO & 1u ? PG_LFO : st.page == PG_AMP ? PG_FENV : PG_AMP;
    }
    if (dn >> B_HOME & 1u) {
        if (st.les < 0 && st.chain) { st.preset = 0; load(&PRESET[0]); app_say("basic", "sound"); }
        st.les = -1; st.chain = 1;
    }
    if (dn & (1u << B_OCTDN | 1u << B_OCTUP)) { st.octave = clamp(st.octave + (dn >> B_OCTUP & 1u ? 1 : -1), -3, 2); app_say("octave", st.octave < 0 ? "down" : st.octave ? "up" : "0"); }
    if ((e = enc(EN_SELECT)) != 0) {
        static uint32_t at_ms;
        if (st.les >= 0) {                     /* one step a click, however fast it turns */
            if (plat_ms() - at_ms > 180u) les_go(e > 0 ? st.les + 1 : st.les > 0 ? st.les - 1 : 0);
        } else {                               /* the whole chain, then left to right as in the header */
            static const uint8_t O[NPG] = {PG_OSC, PG_FILT, PG_FENV, PG_AMP, PG_LFO}; int at = -1;
            if (!st.chain) for (at = 0; O[at] != st.page; at++) {}
            at = clamp(at + (e > 0 ? 1 : -1), -1, NPG - 1);
            st.chain = at < 0; if (at >= 0) st.page = O[at];
        }
        at_ms = plat_ms();
    }
    if ((e = enc(EN_PRESET)) != 0 && (st.les < 0 || st.les == LESN - 1)) {
        int own = st.les >= 0;                 /* in the steps, the first one is the sound made on the way */
        if (own && !st.preset) for (k = 0; k < NP; k++) mine[k] = pv[k];
        st.preset = clamp(st.preset + (e > 0 ? 1 : -1), 0, NPRESET - 1);
        if (own && !st.preset) mine_back(); else load(&PRESET[st.preset]);
        app_say(own && !st.preset ? "your sound" : PRESET[st.preset].name, "");
    }
    for (k = 0; k < 4u; k++) if ((e = enc(EN_K1 + (int)k)) != 0) turn((int)k, e);
    if (st.les < 0) { amp_env = 1; lfo_idle = 0; }
    tr_loop = (!pon[PG_AMP]) || (!st.chain && (st.page == PG_LFO || (st.page == PG_FENV && !pon[PG_FENV])));
    les_check();
    bl = ((pon[PG_AMP] ? st.hold : v_run) ? 1u << B_PLAY : 0u) | (st.film ? 1u << B_ARP : 0u) | (st.chain ? 1u << B_HOME : 0u);
    if (st.les >= 0) { if (!st.ok || (plat_ms() / 250u & 1u)) bl |= 1u << B_REC; }
    else if (!st.chain && pon[st.page]) bl |= 1u << B_SEL;
    plat_glow(1);
    plat_leds(bl | btn, keys);
}
void app_input_only(void) { input(); }

/* ------------------------------------------------------------------ screen --- */
/* light, dark (GLO): paper, ink, grey, hairline, oscillator, filter, amp, modulation, done, panel, its text */
static int th_dark = 1;
static const uint16_t theme_c[2][11] = {
    {RGB(245, 244, 240), RGB(28, 28, 32), RGB(140, 138, 134), RGB(216, 214, 208), RGB(52, 112, 204), RGB(238, 118, 48), RGB(28, 28, 32), RGB(214, 52, 92), RGB(34, 132, 98), RGB(28, 28, 32), RGB(245, 244, 240)},
    {RGB(12, 12, 16), RGB(240, 240, 244), RGB(142, 143, 154), RGB(52, 53, 62), RGB(92, 158, 255), RGB(255, 146, 70), RGB(240, 240, 244), RGB(255, 84, 122), RGB(24, 112, 84), RGB(32, 33, 42), RGB(240, 240, 244)}};
#define P_BG theme_c[th_dark][9]
#define P_TX theme_c[th_dark][10]
#define LOCK (th_dark ? RGB(92, 93, 106) : RGB(178, 176, 170))         /* a module not in use */
#define PAPER theme_c[th_dark][0]
#define INK theme_c[th_dark][1]
#define GREY theme_c[th_dark][2]
#define HAIR theme_c[th_dark][3]
#define C_OSC theme_c[th_dark][4]
#define C_FIL theme_c[th_dark][5]
#define C_AMP theme_c[th_dark][6]
#define C_HND theme_c[th_dark][7]
#define C_YES theme_c[th_dark][8]
/* the harmonic n's amplitude in the current waveform (1 for the strongest) */
static float harm(int wave, uint32_t nh)
{
    float n = (float)nh;
    switch (wave) {
    case W_SINE: return nh == 1u ? 1.0f : 0.0f;
    case W_TRI: return (nh & 1u) ? 1.0f / (n * n) : 0.0f;
    case W_SQR: return fm_fabsf(fm_sinf(3.14159265f * n * pv[P_PW] * 0.01f)) / n;
    default: return 1.0f / n;
    }
}

static float wave_at(int wave, float p)       /* one period, p in [0,1) */
{
    float pw = pv[P_PW] * 0.01f;
    switch (wave) {
    case W_SINE: return fm_sin_turns(p);
    case W_TRI: return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
    case W_SQR: return p < pw ? 1.0f : -1.0f;
    default: return 2.0f * p - 1.0f;
    }
}

/* the filter's gain at f, in dB (the analog prototype of the state-variable filter) */
static float filt_db(float f, float fc)
{
    float w = f / fc, k = 2.0f - 1.96f * pv[P_RES] * 0.01f, den = (1.0f - w * w) * (1.0f - w * w) + k * k * w * w, num;
    int t = (int)pv[P_FTYPE];
    if (!pon[PG_FILT])
        return 0.0f;
    num = t == F_HP ? w * w * w * w : t == F_BP ? k * k * w * w : 1.0f;
    return 3.0103f * fm_log2f(fm_maxf(num / den, 1e-12f));   /* 10 log10 */
}

static int32_t oy;                             /* the band's first row */
static inline uint16_t mix16(uint16_t b, uint16_t c, uint32_t a)
{
    uint32_t B = (b | (uint32_t)b << 16) & 0x07E0F81Fu, F = (c | (uint32_t)c << 16) & 0x07E0F81Fu;
    B = (B + (((F - B) * a) >> 5)) & 0x07E0F81Fu; return (uint16_t)(B | B >> 16);
}
static inline void bpx(int32_t x, int32_t y, uint16_t c, int32_t a)
{
    uint16_t *p; if (a <= 0 || (uint32_t)x >= cv_w || (uint32_t)y >= cv_h) return;
    p = &cv_px[(uint32_t)y * cv_w + (uint32_t)x]; *p = swap16(mix16(swap16(*p), c, a > 32 ? 32u : (uint32_t)a));
}
static void disc(float x, float y, float r, uint16_t c, float al)
{
    int32_t i, j; y -= (float)oy;
    if (y + r < -1.0f || y - r > (float)cv_h + 1.0f) return;
    for (j = (int32_t)(y - r) - 1; j <= (int32_t)(y + r) + 1; j++) for (i = (int32_t)(x - r) - 1; i <= (int32_t)(x + r) + 1; i++) {
        float dx = (float)i - x, dy = (float)j - y, d = r + 0.5f - fm_sqrtf(dx * dx + dy * dy);
        if (d > 0) bpx(i, j, c, (int32_t)(32.0f * al * (d > 1 ? 1 : d) + 0.5f));
    }
}
static void txt(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c) { cv_text(x, y - oy, f, s, c); }
static void txc(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c) { txt(x - text_w(f, s) / 2, y, f, s, c); }
static void thick(float x0, float y0, float x1, float y1, float w, uint16_t c, float al)
{
    float dx = x1 - x0, dy = y1 - y0, L = fm_sqrtf(dx * dx + dy * dy); int n = (int)(L / (w > 1 ? w * 0.6f : 0.8f)) + 1, i;
    for (i = 0; i <= n; i++) disc(x0 + dx * (float)i / (float)n, y0 + dy * (float)i / (float)n, w, c, al);
}

static void vsp(int32_t x, float a, float b, uint16_t c, float al)
{
    int32_t j; float t; a -= (float)oy; b -= (float)oy;
    if (a > b) { t = a; a = b; b = t; }
    if (b - a < 2.2f) { t = (a + b) * 0.5f; a = t - 1.1f; b = t + 1.1f; }
    if (b < 0.0f || a > (float)cv_h) return;
    for (j = (int32_t)a - 1; j <= (int32_t)b + 1; j++) { float lo = fm_maxf(a, (float)j), hi = fm_minf(b, (float)j + 1.0f); if (hi > lo) bpx(x, j, c, (int32_t)((hi - lo) * al * 32.0f + 0.5f)); }
}
static void box(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { cv_rect(x, y - oy, w, h, c); }
static float pop(int m, uint32_t now) { float t = (float)(now - st.at[m]) / 260.0f, u; if (!pon[m]) return 0.0f; if (t >= 1.0f || st.at[m] == 0u) return 1.0f; u = t - 1.0f; return 1.0f + 2.7f * u * u * u + 1.7f * u * u; }
static void node(float cx, const char *n, uint16_t c, int m, int sel, uint32_t now)
{
    float s = pop(m, now), w, r; int on = pon[m];
    if (!on) { s = 1.0f; c = sel ? GREY : HAIR; }
    w = 17.0f * s; r = 10.0f * s;
    if (s < 0.05f) return;
    thick(cx - w, 18, cx + w, 18, r, sel ? c : PAPER, 1);
    if (!sel) {
        int i; float px = 0, py = 0;
        thick(cx - w, 18 - r, cx + w, 18 - r, 0.7f, c, 1); thick(cx - w, 18 + r, cx + w, 18 + r, 0.7f, c, 1);
        for (i = 0; i <= 10; i++) {
            float a = 0.25f + 0.05f * (float)i, x = r * fm_sin_turns(a + 0.25f), y = r * fm_sin_turns(a);
            if (i) { thick(cx - w + px, 18 + py, cx - w + x, 18 + y, 0.7f, c, 1); thick(cx + w - px, 18 + py, cx + w - x, 18 + y, 0.7f, c, 1); }
            px = x; py = y;
        }
    }
    if (s > 0.8f) txc((int32_t)cx, 12, &FONT_XS, n, sel ? PAPER : on ? c : LOCK);
}
static void icon(float x, int lfo_, int on, uint32_t since, int sel, uint32_t now)      /* a modulator and its name, under what it moves */
{
    float px = 0, py = 0, y = 0, u = (float)(now - since) / 260.0f; int i; uint16_t c = on ? C_HND : LOCK;
    static const int8_t E[5][2] = {{-9, 43}, {-6, 35}, {-2, 39}, {4, 39}, {9, 43}};
    if (on && since && u < 1.0f) y = -5.0f * (1.0f - u);
    x -= 11.0f;
    if (lfo_) for (i = 0; i <= 16; i++) { float a = x + ((float)i - 8.0f) * 1.1f, b = 39.0f + y - 4.0f * fm_sin_turns((float)i / 8.0f); if (i) thick(px, py, a, b, 1.0f, c, 1); px = a; py = b; }
    else for (i = 0; i < 5; i++) { float a = x + (float)E[i][0], b = (float)E[i][1] + y; if (i) thick(px, py, a, b, 1.0f, c, 1); px = a; py = b; }
    txt((int32_t)x + 12, 33 + (int32_t)y, &FONT_XS, lfo_ ? "LFO" : "ENV", c);
    if (sel) thick(x - 8, 49, x + 30, 49, 0.8f, INK, 1);
}
static void strip(uint32_t now)                    /* the whole chain; what is not in use yet is grey */
{
    static const float X[3] = {41, 116, 191}; int d = (int)pv[P_LDEST], t = d == D_PITCH ? 0 : d == D_FILT ? 1 : 2, pg = st.chain ? -1 : st.page;
    thick(41, 18, 191, 18, 0.9f, INK, 1);
    node(X[0], "OSC", C_OSC, PG_OSC, pg == PG_OSC || (pg == PG_LFO && t == 0 && !lfo_idle), now);
    node(X[1], "FILTER", C_FIL, PG_FILT, pg == PG_FILT || pg == PG_FENV || (pg == PG_LFO && t == 1 && !lfo_idle), now);
    node(X[2], "AMP", C_AMP, PG_AMP, pg == PG_AMP || (pg == PG_LFO && t == 2 && !lfo_idle), now);
    {
        int fe = st.les < 0 || pon[PG_FENV], env = pon[PG_AMP] && amp_env;       /* (the steps leave the filter's envelope out) */
        if (fe) icon(X[1] - (t == 1 ? 22.0f : 0.0f), 0, pon[PG_FENV], st.at[PG_FENV], pg == PG_FENV, now);
        icon(X[2] - (t == 2 ? 22.0f : 0.0f), 0, env, st.les == 2 ? st.at[NPG] : st.at[PG_AMP], pg == PG_AMP && env, now);
        icon(X[t] + ((t == 1 && fe) || t == 2 ? 22.0f : 0.0f), 1, pon[PG_LFO], st.at[PG_LFO], pg == PG_LFO, now);
    }
}
static void wave_osc(float y0, float h)
{
    int wave = (int)pv[P_WAVE]; int32_t x; uint32_t k; float m = y0 + h / 2, py = m, A = h * 0.42f;
    box(12, (int32_t)m, 116, 1, HAIR);
    for (x = 0; x < 116; x++) {
        float p = (float)x / 58.0f, v; p -= (float)(int)p;
        if (wave == W_NOISE) { uint32_t q = (uint32_t)x * 2654435761u ^ 0x9E3779B9u; v = (float)(int32_t)(q * 1664525u + 1013904223u) * (1.0f / 2147483648.0f); } else v = wave_at(wave, p);
        v = m - v * A; if (x) vsp(12 + x, py, v, C_OSC, 1); py = v;
    }
    for (k = 1; k <= 12u; k++) {
        float a = wave == W_NOISE ? 0.4f + 0.4f * (float)((k * 2246822519u) >> 24) / 255.0f : harm(wave, k), H = fm_maxf(fm_minf(a, 1) * h * 0.80f, 1.5f);
        box(144 + (int32_t)(k - 1u) * 7, (int32_t)(y0 + h * 0.92f - H), 5, (int32_t)(H + 0.5f), a > 0.004f ? C_OSC : HAIR);
    }
}
static void view_filt(float y0, float h)
{
    float fc = o_fc, f0 = o_f0, b = y0 + h - 4, py = 0; uint32_t k; int wave = (int)pv[P_WAVE]; int32_t x;
#define FXX(f) (12.0f + 216.0f * fm_log2f((f) / 40.0f) / 8.64f)
    box(12, (int32_t)b, 216, 1, HAIR);
    for (k = 1; k <= 90u && wave != W_NOISE; k++) {
        float f = f0 * (float)k, a = harm(wave, k), d; if (f > 15500.0f) break; if (a <= 0) continue;
        d = fm_clampf((6.02f * fm_log2f(a) + filt_db(f, fc) + 48.0f) / 48.0f, 0, 1.12f) * h * 0.76f;
        box((int32_t)FXX(f), (int32_t)(b - fm_clampf((6.02f * fm_log2f(a) + 48.0f) / 48.0f, 0, 1) * h * 0.76f), 2, 1, GREY);     /* where it was */
        if (d > 0.5f) box((int32_t)FXX(f), (int32_t)(b - d), 2, (int32_t)(d + 0.5f), C_OSC);
    }
    if (pon[PG_FILT]) {
        for (x = 12; x <= 228; x++) { float f = 40.0f * fm_exp2f(8.64f * (float)(x - 12) / 216.0f), y = b - fm_clampf((filt_db(f, fc) + 48.0f) / 48.0f, 0, 1.22f) * h * 0.76f; if (x > 12) vsp(x, py, y, C_FIL, 1); py = y; }
        disc(FXX(fm_clampf(fc, 40, 16000)), b - fm_clampf((filt_db(fc, fc) + 48.0f) / 48.0f, 0, 1.22f) * h * 0.76f, 5, C_HND, 1);
    }
}
/* the envelope as a plug-in draws it: straight segments, a node at each corner, the level now travelling along it */
static void view_adsr(float y0, float h, int amp)
{
    static const char *const L[4] = {"A", "D", "S", "R"};
    int32_t base = amp ? P_AA : P_FA, k, x; int stage = amp ? aenv_stage : fenv_stage, act = -1;
    float S = pv[base + 2] * 0.01f, lv = amp ? o_aenv : o_fenv, T = y0 + 16, B = y0 + h - 16, w[4], X[5], Y[5], px, py = B, dx = 0, dy = 0;
    float tm[4]; tm[0] = pv[base]; tm[1] = pv[base + 1]; tm[2] = 0; tm[3] = pv[P_AR];
    for (k = 0; k < 4; k++) w[k] = k == 2 ? 24.0f : 6.0f + 32.0f * fm_minf(fm_log2f(1.0f + tm[k] / 0.004f) / 10.3f, 1.0f);
    { float sum = w[0] + w[1] + w[2] + w[3]; if (sum > 98.0f) for (k = 0; k < 4; k++) w[k] *= 98.0f / sum; }
    X[0] = 14; for (k = 0; k < 4; k++) X[k + 1] = X[k] + w[k];
    Y[0] = B; Y[1] = T; Y[2] = Y[3] = B - (B - T) * S; Y[4] = B;
    if (lv > 0.012f) {                         /* where the note is */
        if (stage == 0) { act = 0; dx = X[0] + w[0] * lv; }
        else if (stage == 1) { float f = S > 0.985f ? 1.0f : fm_clampf((1.0f - lv) / (1.0f - S), 0, 1); act = f > 0.97f ? 2 : 1; dx = act == 2 ? X[2] + w[2] * 0.5f : X[1] + w[1] * f; }
        else { act = 3; dx = X[3] + w[3] * (1.0f - fm_clampf(lv / fm_maxf(S, 0.05f), 0, 1)); }
        dy = B - (B - T) * fm_minf(lv, 1.0f);
    }
    txt(12, (int32_t)(y0 - 4), &FONT_XS, amp ? "envelope" : "filter env", GREY);
    box(12, (int32_t)B, 102, 1, HAIR);
    for (k = 0, px = X[0]; k < 4; k++) {
        for (x = (int32_t)X[k]; x < (int32_t)X[k + 1]; x++) {     /* the area under it */
            float y = Y[k] + (Y[k + 1] - Y[k]) * ((float)x - X[k]) / w[k]; int32_t q;
            for (q = (int32_t)y; q < (int32_t)B; q++) bpx(x, q - oy, C_HND, k == act ? 11 : 5);
        }
        thick(px, py, X[k + 1], Y[k + 1], 1.1f, C_HND, 1.0f);
        px = X[k + 1]; py = Y[k + 1];
        {   int hot = k == act, m; if (st.les >= 0 && !st.ok) for (m = 0; m < 4; m++) if (LES[st.les].k[m] == (k == 3 ? P_AR : base + k)) hot = 1;
            txc((int32_t)((X[k] + X[k + 1]) * 0.5f), (int32_t)B + 3, &FONT_XS, L[k], hot ? C_HND : GREY); }
    }
    for (k = 0; k < 5; k++) { disc(X[k], Y[k], 3.4f, C_HND, 1); disc(X[k], Y[k], 1.8f, PAPER, 1); }
    if (act >= 0) disc(dx, dy, 4.6f, INK, 1);
}
static uint32_t frame_ms = 45u;
static void view_trace(float y0, float h, int what, int32_t x0, int32_t w)     /* what: 0 amplitude, 1 cutoff, 2 pitch */
{
    int32_t q, i, n = tr_i, run = n < TRN; float T = y0 + 16, B = y0 + h - 16, m = (T + B) / 2, A = (B - T) / 2, py = 0;
    int by_hand = what == 0 && !pon[PG_AMP], line = what == 0 && w > 150, gap = 0; uint16_t c = what == 0 ? C_OSC : what == 1 ? C_FIL : C_OSC;
    box(x0, (int32_t)(what == 1 ? B : m), w, 1, HAIR);
    for (q = 0; q < w; q++) {
        float v; int old; i = q * TRN / w; old = i >= n;       /* past the pen: the last pass, faded */
        if (old && run && (!tr_loop || i < n + 6)) { gap = 1; continue; }
        old = old && run;
        if (what == 0) {
            v = (float)tr_vol[i] / 255.0f * A;
            if (v > 0.4f) vsp(x0 + q, m - v, m + v, c, (old ? 0.3f : 1.0f) * (q % (line && frame_ms > 60u ? 9 : 3) ? 0.42f : 1.0f));
            if (line && q && !gap && (v > 0.4f || py < m - 0.4f)) vsp(x0 + q, py, m - v, C_HND, old ? 0.35f : 1.0f);
            py = m - v;
        } else {
            v = what == 1 ? B - (float)tr_cut[i] / 255.0f * (B - T) : m - ((float)tr_lfo[i] - 127.5f) / 127.5f * A;
            if (what == 1) { int32_t j; for (j = (int32_t)v; j < (int32_t)B; j++) bpx(x0 + q, j - oy, c, old ? 2 : 6); }
            if (q && !gap) vsp(x0 + q, py, v, c, old ? 0.25f : 1.0f);
            py = v;
        }
        gap = 0;
        if (tr_gate[i] && pon[PG_AMP]) box(x0 + q, (int32_t)B + 7, 1, 5, old ? HAIR : C_HND);
    }
    txt(x0, (int32_t)(y0 - 4), &FONT_XS, by_hand ? "gain, manual" : what == 0 ? (w > 150 ? "amplitude" : "output") : what == 1 ? "cutoff" : "pitch", GREY);
    if (pon[PG_AMP]) txt(x0 + w - text_w(&FONT_XS, "gate"), (int32_t)(y0 - 4), &FONT_XS, "gate", C_HND);
}
/* an envelope and what it does, side by side */
static void view_gate(float y0, float h)             /* the amp as a switch: two states */
{
    float T = y0 + 16, B = y0 + h - 16; int on = v_gate; int32_t x, q;
    txt(12, (int32_t)(y0 - 4), &FONT_XS, "gate", GREY); box(12, (int32_t)B, 102, 1, HAIR);
    for (x = 38; x < 86; x++) for (q = (int32_t)T; q < (int32_t)B; q++) bpx(x, q - oy, C_HND, on ? 11 : 4);
    thick(14, B, 38, B, 1.1f, C_HND, 1); thick(38, B, 38, T, 1.1f, C_HND, 1); thick(38, T, 86, T, 1.1f, C_HND, 1); thick(86, T, 86, B, 1.1f, C_HND, 1); thick(86, B, 112, B, 1.1f, C_HND, 1);
    txc(62, (int32_t)B + 3, &FONT_XS, "ON", on ? C_HND : GREY); txc(24, (int32_t)B + 3, &FONT_XS, "OFF", on ? GREY : C_HND); txc(101, (int32_t)B + 3, &FONT_XS, "OFF", GREY);
    if (on) disc(62, T, 4.6f, INK, 1); else disc(24, B, 4.6f, INK, 1);
}
static void view_lfo(float y0, float h)              /* the LFO as an oscillator: its wave over two seconds, now at the right, and where it stands */
{
    float f = pv[P_LRATE], H = h - 58, m = y0 + 22 + H / 2, A = H * 0.46f, py = m, L = y0 + h - 21, xo, lp = o_lfoph; int32_t x; int sh = (int)pv[P_LSHAPE]; char t[24];
    hz_text(f, t); txt(12, (int32_t)(y0 - 6), &FONT_S, "LFO", C_HND); txt(44, (int32_t)(y0 - 6), &FONT_S, t, INK);
    txt(228 - text_w(&FONT_XS, "2 seconds"), (int32_t)(y0 - 4), &FONT_XS, "2 seconds", GREY);
    box(12, (int32_t)m, 210, 1, HAIR);
    for (x = 0; x <= 210; x++) { float p = lp - f * 2.0f * (float)(210 - x) / 210.0f, v; p -= (float)(int)p; if (p < 0.0f) p += 1.0f; v = m - A * lfo_shape(sh, p); if (x) vsp(12 + x, py, v, C_HND, 1); py = v; }
    disc(222, py, 5, INK, 1);
#define HX(q) (12.0f + 216.0f * fm_log2f((q) * 20.0f) / 15.2877f)      /* 0.05 Hz .. 2 kHz */
    thick(12, L, HX(20.0f), L, 1.2f, C_HND, 1); thick(HX(20.0f), L, 228, L, 1.2f, C_OSC, 1);
    thick(HX(20.0f), L - 6, HX(20.0f), L + 6, 0.8f, INK, 1);
    xo = HX(fm_clampf(o_f0, 20.0f, 2000.0f));
    disc(HX(f), L, 5, INK, 1); disc(xo, L, 4, C_OSC, 1);
    txc((int32_t)xo, (int32_t)L - 20, &FONT_XS, "OSC", C_OSC);
    txt(12, (int32_t)L + 6, &FONT_XS, "too low to hear", C_HND); txc((int32_t)HX(20.0f) + 4, (int32_t)L + 6, &FONT_XS, "20 Hz", INK); txt(228 - text_w(&FONT_XS, "audible"), (int32_t)L + 6, &FONT_XS, "audible", C_OSC);
}
static void view_env(float y0, float h, int amp)
{
    if (amp && pon[PG_AMP] && !amp_env) { view_gate(y0, h); view_trace(y0, h, 0, 128, 100); return; }
    if (!pon[amp ? PG_AMP : PG_FENV]) { view_trace(y0, h, amp ? 0 : 1, 12, 216); return; }
    view_adsr(y0, h, amp);
    view_trace(y0, h, amp ? 0 : 1, 128, 100);
}
static void view_chain(float y0, float h)
{
    static const char *const N[3] = {"osc", "filter", "amp"}; const float *src[3] = {cap_a, cap_b, cap}; const uint16_t C[3] = {C_OSC, C_FIL, C_OSC}; int r; uint32_t len = cap_len;
    for (r = 0; r < 3; r++) {
        float H = h / 3, m = y0 + H * ((float)r + 0.5f), py = m; int32_t x; int on = r == 0 || pon[r == 1 ? PG_FILT : PG_AMP];
        txt(12, (int32_t)m - 7, &FONT_XS, N[r], on ? C[r] : HAIR); box(64, (int32_t)m, 164, 1, HAIR);
        for (x = 0; x < 164; x++) { float v = m - fm_clampf(src[r][(uint32_t)x * (len - 1u) / 163u] * (r < 2 ? 1.8f : 1.5f), -1, 1) * H * 0.42f; if (x) vsp(64 + x, py, v, on ? C[r] : HAIR, 1); py = v; }
    }
}
static void knobs(int32_t y)
{
    int k; char t[24];
    for (k = 0; k < 4; k++) {
        int p = knob_at(k); int32_t x = 12 + 56 * k; const char *n;
        if (p == X_NO) continue;
        if (p == X_HAND) { n = "GAIN"; fixed_text(hand * 100.0f, 0, t); text_cat(t, " %"); }
        else if (p == X_EQ) { n = "ENVELOPE"; t[0] = 0; text_cat(t, st.eq < 0 ? "CUSTOM" : EQ_N[st.eq]); }
        else { n = st.les == 5 ? "FREQ" : st.chain && k > 1 ? (k == 2 ? "ENV" : "LFO") : PD[p].name; value_text(p, t); }
        if (st.les >= 0 && !st.chain) { disc((float)x + 3, (float)y + 8, 3, C_HND, 1); txt(x + 11, y, &FONT_XS, n, GREY); }
        else txt(x, y, &FONT_XS, n, GREY);
        txt(x, y + 13, text_w(&FONT_S, t) > 54 && k < 3 ? &FONT_XS : &FONT_S, t, INK);
    }
}
static void lesson_panel(void)
{
    const les_t *l = &LES[st.les]; int i; char t[12];
    box(0, 180, 240, 60, st.ok ? C_YES : P_BG);
    if (st.ok) { for (i = 0; i < 2; i++) txt(12, 183 + 17 * i, &FONT_S, l->ok[i], P_TX); txt(12, 221, &FONT_XS, st.les == LESN - 1 ? "SELECT: finish" : "SELECT: next", RGB(180, 236, 210)); }
    else for (i = 0; i < 3; i++) txt(12, 183 + 18 * i, &FONT_S, l->l[i], P_TX);
    uint_text((uint32_t)st.les + 1u, t); text_cat(t, "/8");
    if (st.ok) txt(230 - text_w(&FONT_XS, t), 221, &FONT_XS, t, RGB(180, 236, 210));
}
static void view_kinds(void)                        /* the four envelopes side by side, and the four values of the one in use */
{
    static const char *const L[4] = {"A", "D", "S", "R"}; int i, k; char t[24];
    for (k = 0; k < 4; k++) { value_text(P_AA + k, t); txt(12 + 56 * k, 158, &FONT_XS, L[k], C_HND); txt(22 + 56 * k, 158, &FONT_XS, t, INK); }
    for (i = 0; i < 4; i++) {
        const float *e = EQ_V[i]; float x0 = 12.0f + 56.0f * (float)i, x = x0, y = 210, B = 210, H = 24, w[4]; int on = i == st.eq; uint16_t c = on ? C_HND : GREY;
        for (k = 0; k < 4; k++) w[k] = k == 2 ? 12.0f : 1.0f + 14.0f * fm_minf(fm_log2f(1.0f + e[k] / 0.02f) / 6.0f, 1.0f);
        for (k = 0; k < 4; k++) {
            float nx = x + w[k], ny = k == 0 ? B - H : k == 3 ? B : B - H * e[2] * 0.01f; int32_t a, q;
            if (on) for (a = (int32_t)x; a < (int32_t)nx; a++) for (q = (int32_t)(y + (ny - y) * ((float)a - x) / w[k]); q < (int32_t)B; q++) bpx(a, q - oy, C_HND, 6);
            thick(x, y, nx, ny, on ? 1.2f : 0.8f, c, 1); x = nx; y = ny;
        }
        txt((int32_t)x0, 214, &FONT_XS, EQ_N[i], on ? INK : GREY);
    }
}
static void scene(uint32_t now)
{
    int text = st.les >= 0 && !st.film; float y0 = 56, h = text ? 88.0f : 134.0f; int32_t ky = text ? 148 : 204;
    strip(now);
    if (st.chain) view_chain(y0, h);
    else if (st.les == 5) view_lfo(y0, h);
    else if (st.les == 3 && !text) { view_env(y0, 98, 1); view_kinds(); }
    else switch (st.page) {
    case PG_OSC: wave_osc(y0, h); break;
    case PG_FILT: view_filt(y0, h); break;
    case PG_FENV: view_env(y0, h, 0); break;
    case PG_AMP: view_env(y0, h, 1); break;
    default: { int d = (int)pv[P_LDEST]; view_trace(y0, h, d == D_FILT ? 1 : d == D_VOL ? 0 : 2, 12, 216); break; }
    }
    if (st.les != 3 || text) knobs(ky);
    if (text) lesson_panel();
    else if (st.les >= 0) { int i; for (i = 0; i < LESN; i++) disc(85.0f + 10.0f * (float)i, 236, i == st.les ? 2.4f : 1.4f, i == st.les ? INK : LOCK, 1); }
    else if (now < st.msg_until) { box(0, 200, 240, 40, PAPER); txc(120, 208, &FONT_B, st.msg, INK); }
    else if (!st.chain && !st.film && !pon[st.page]) txt(12, 189, &FONT_XS, "off: turn a knob to switch it on", GREY);
    else if (st.chain && !st.film) txt(228 - text_w(&FONT_XS, "REC: steps"), 189, &FONT_XS, "REC: steps", GREY);
}
static void theme_flip(void) { th_dark = !th_dark; app_say(th_dark ? "dark" : "light", "theme"); }
void app_ui_init(void)
{
    int i; st.les = -1; st.chain = 1; st.film = 0; st.page = PG_OSC; st.preset = 0; st.hold = 0;
    load(&PRESET[0]); for (i = 0; i <= NPG; i++) st.at[i] = 0;
    for (i = 0; i < TRN; i++) tr_vol[i] = tr_cut[i] = tr_gate[i] = 0, tr_lfo[i] = 127;
    plat_usb_audio_full(1);                    /* the computer records at full level, wherever MASTER is */
    st.film = 1; les_go(0);                    /* straight to the first step, without text (ARP shows it) */
    lcd_fill(0, 0, 240, 240, PAPER);
}
void app_redraw(void) { frame_ms = 75u; }      /* the screen goes to a computer: fewer pictures a second, each one whole */
/* a band to the screen; mirrored: in slices of 12 rows, a different one first each time, so a busy top never starves the rest */
static void send_band(uint32_t y, uint32_t h)
{
    static uint32_t turn_; uint32_t i, n = h / 12u;
    if (frame_ms < 60u) { cv_blit(0, y); return; }
    if (!y) turn_++;
    for (i = 0; i < n; i++) { uint32_t k = (i + turn_ * 5u) % n; lcd_blit(0, y + k * 12u, 240, 12, cv_px + k * 12u * 240u); }
    lcd_sync();
}
void app_frame(void)
{
    static uint32_t at; uint32_t now = plat_ms();
    input();
    if (now - at < frame_ms) return;
    at = now;
    oy = 0; cv_begin(240, 144, PAPER); scene(now); send_band(0, 144);
    oy = 144; cv_begin(240, 96, PAPER); scene(now); send_band(144, 96);
    if (st.chain && cap_state != 2u) { cap_len = (uint32_t)fm_clampf(2.0f * SR / fm_maxf(o_f0, 1.0f), 64.0f, (float)CAP_MAX); cap_state = 1u; }
}
#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "les")) *got = st.les; else if (!strcmp(what, "ok")) *got = st.ok; else if (!strcmp(what, "page")) *got = st.chain ? -1 : st.page;
    else if (!strcmp(what, "gate")) *got = v_gate; else if (!strcmp(what, "run")) *got = v_run; else if (!strcmp(what, "cut")) *got = (int)pv[P_CUT]; else if (!strcmp(what, "att")) *got = (int)(pv[P_AA] * 1000.0f); else if (!strcmp(what, "depth")) *got = (int)pv[P_LDEPTH]; else if (!strcmp(what, "wave")) *got = (int)pv[P_WAVE]; else if (!strcmp(what, "rate")) *got = (int)(pv[P_LRATE] * 100.0f); else return 0;
    return 1;
}
#endif
