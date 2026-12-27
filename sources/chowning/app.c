/* SPDX-License-Identifier: MPL-2.0
 * Built on fm1-base (Copyright (C) 2026 Charles Vestal), MPL-2.0. */
/* CHOWNING: two sine oscillators. The carrier (OSC 1) is heard; the modulator (OSC 2) pushes its frequency up and
 * down by DEV hertz, FREQ_M times a second:
 *     out(t) = sin(phase),  d(phase)/dt = 2 pi (fc + dev cos(2 pi fm t))
 * Slow modulator: a vibrato. Fast (audio rate): a new timbre, sidebands at fc +- n fm.
 * The oscilloscope is not a capture of the output that scrolls: it is drawn from the same formula, triggered on the
 * carrier, so it stands still. Below ~6 Hz the modulator's phase moves on it at its real speed (you see the vibrato
 * breathe); from 6 to 15 Hz it slows to a stop, and above it the picture is frozen.
 *
 * Controls:  keys play the carrier (OCT- / OCT+ shift them)   PLAY  sound on / off (a drone)
 *            K1 carrier (semitones)   K2 modulator (semitones)   SELECT modulator (fine)
 *            K3 depth (deviation, Hz)  ALGO depth (fine)   K4 modulator locked to a ratio of the carrier
 *            PRESET oscilloscope zoom (carrier periods)   ARP the 1967 experiment, automatic (22 s)   HOME reset */
#include "fastmath.h"

#define SR 44100.0f
#define TWO_PI 6.2831853f

/* --------------------------------------------------------------- the sound --- */
static volatile float t_fc = 220.0f, t_fm = 0.5f, t_dev = 8.0f;   /* targets, set by the UI */
static volatile int sounding;                                    /* 1: the carrier is heard */
static float s_fc = 220.0f, s_fm = 0.5f, s_dev = 8.0f;           /* the audio's smoothed copies */
static float ph_c, ph_m, level, gain_now;
static float dc_x, dc_y;                                         /* the DC blocker's memory (ratio 1 puts a sideband at 0 Hz) */

void app_render(int32_t *lr, uint32_t n, uint32_t master_q12)
{
    uint32_t i;
    float fc = t_fc, fm = t_fm, dev = t_dev, target = sounding ? 0.3f : 0.0f;
    float gain = (float)master_q12 / 4096.0f * 8300000.0f;
    uint32_t pkt;
    int port;
    while (plat_midi_in(&pkt, &port)) {      /* (MIDI in is read and ignored: the keys are the instrument) */
    }
    for (i = 0; i < n; i++) {
        float s, f;
        s_fc += (fc - s_fc) * 0.0015f;       /* ~15 ms glides: no clicks when a knob turns */
        s_fm += (fm - s_fm) * 0.0015f;
        s_dev += (dev - s_dev) * 0.0015f;
        level += (target - level) * 0.002f;
        gain_now += (gain - gain_now) * 0.004f;
        ph_m += s_fm / SR;
        if (ph_m >= 1.0f)
            ph_m -= 1.0f;
        f = s_fc + s_dev * fm_cosf(TWO_PI * ph_m);   /* the instantaneous frequency: true FM */
        ph_c += f / SR;
        ph_c -= (float)(int32_t)ph_c;
        if (ph_c < 0.0f)
            ph_c += 1.0f;
        s = fm_sinf(TWO_PI * ph_c) * level;
        dc_y = s - dc_x + 0.9993f * dc_y;    /* a high-pass at ~5 Hz: no offset on the speaker */
        dc_x = s;
        s = dc_y * gain_now;
        lr[2 * i] = (int32_t)s;
        lr[2 * i + 1] = (int32_t)s;
    }
}

void app_panic(void)
{
    sounding = 0;
    level = 0.0f;
}

void app_init(void) {}

/* ------------------------------------------------------------------ state --- */
#define FM_MIN 0.1f
#define FM_MAX 4000.0f
#define DEV_MIN 0.5f
#define DEV_MAX 4000.0f
static const float RATIO[] = {0.5f, 1.0f, 2.0f, 3.0f, 1.4142136f, 3.1415927f};
static const char *const RATIO_NAME[] = {"1/2", "1", "2", "3", "RAC 2", "PI"};
#define NRATIO 6

static struct {
    int32_t note;            /* the carrier's MIDI note */
    int32_t octave;          /* the keys' octave, -2 .. +2 */
    float fm, dev;           /* the modulator's frequency and the depth (deviation), Hz */
    int32_t ratio;           /* -1 free, else RATIO[ratio] x carrier */
    int32_t zoom;            /* carrier periods across the oscilloscope */
    int drone;               /* PLAY */
    uint32_t sweep_t0;       /* ARP: the experiment's start (0: not running) */
    float sweep_s;           /* its progress, seconds */
    float phd;               /* the modulator's phase on the screen, in turns */
    uint32_t keys, btn, last_ms, enc_ms[NE];
    char msg[2][24];
    uint32_t msg_until;
    int redraw;
} st;

static float note_hz(int32_t n) { return 440.0f * fm_exp2f((float)(n - 69) / 12.0f); }
static float fc_now(void) { return note_hz(st.note); }

static void apply(void)                       /* the UI's state to the sound */
{
    float fc = fc_now();
    if (st.ratio >= 0)
        st.fm = fc * RATIO[st.ratio];
    if (st.fm < FM_MIN)
        st.fm = FM_MIN;
    if (st.fm > FM_MAX)
        st.fm = FM_MAX;
    if (st.dev > DEV_MAX)
        st.dev = DEV_MAX;
    t_fc = fc;
    t_fm = st.fm;
    t_dev = st.dev;
    sounding = st.drone || st.keys != 0u;
    st.redraw = 1;
}

static void defaults(void)
{
    st.note = 57;            /* A3, 220 Hz */
    st.fm = 0.5f;
    st.dev = 8.0f;
    st.ratio = -1;
    st.zoom = 4;
    st.sweep_t0 = 0;
    st.phd = 0.0f;
}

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

static void fixed_text(float v, int dec, char *b)   /* v >= 0 with dec decimals */
{
    static const uint32_t P[] = {1u, 10u, 100u, 1000u};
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

static void hz_text(float f, char *b) { fixed_text(f, f < 10.0f ? 2 : f < 1000.0f ? 1 : 0, b); }
static void idx_text(float v, char *b) { fixed_text(v, v < 10.0f ? 2 : v < 100.0f ? 1 : 0, b); }

static void note_name(int32_t note, char *b)
{
    static const char *const N[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    char o[12];
    b[0] = 0;
    text_cat(b, N[note % 12]);
    uint_text((uint32_t)(note / 12 - 1), o);
    text_cat(b, o);
}

void app_say(const char *a, const char *b)
{
    uint32_t i;
    for (i = 0; i < 23u && a && a[i]; i++)
        st.msg[0][i] = a[i];
    st.msg[0][i] = 0;
    for (i = 0; i < 23u && b && b[i]; i++)
        st.msg[1][i] = b[i];
    st.msg[1][i] = 0;
    st.msg_until = plat_ms() + 1300u;
    st.redraw = 1;
}

/* what the ear gets, in a word */
static const char *zone(float fm, float dev, float fc)
{
    uint32_t q;
    float r = fm / fc;
    if (dev < DEV_MIN)
        return "SINUS PUR";
    if (fm < 12.0f)
        return "VIBRATO";
    if (fm < 30.0f)
        return "RUGOSITE";
    for (q = 1u; q <= 4u; q++) {               /* a simple ratio p/q: the sidebands land on harmonics */
        float x = r * (float)q, d = x - (float)(int32_t)(x + 0.5f);
        if (d < 0.0f)
            d = -d;
        if (d < 0.002f * (float)q)
            return "HARMONIQUE";
    }
    return "INHARMONIQUE";
}

/* ---------------------------------------------------------- the experiment --- */
/* ARP: 0-4 s a slow wobble (0.5 Hz, +-8 Hz); 4-10 s the wobble speeds up to a vibrato (6 Hz); 10-22 s the modulator
 * climbs to the carrier's frequency and the depth to twice it (index 2): the vibrato becomes a timbre */
#define SWEEP_S 22.0f
static void sweep_step(void)
{
    float s = (float)(plat_ms() - st.sweep_t0) / 1000.0f, fc = fc_now();
    st.sweep_s = s;
    if (s < 4.0f) {
        st.fm = 0.5f;
        st.dev = 8.0f;
    } else if (s < 10.0f) {
        st.fm = 0.5f * fm_exp2f(3.5849625f * (s - 4.0f) / 6.0f);          /* x12 */
        st.dev = 8.0f;
    } else if (s < SWEEP_S) {
        float u = (s - 10.0f) / 12.0f;
        st.fm = 6.0f * fm_exp2f(fm_log2f(fc / 6.0f) * u);
        st.dev = 8.0f * fm_exp2f(fm_log2f(2.0f * fc / 8.0f) * u);
    } else {
        st.fm = fc;
        st.dev = 2.0f * fc;
        st.sweep_t0 = 0;
        st.ratio = 1;                          /* it ends locked to ratio 1 */
        app_say("RATIO 1", "INDICE 2");
    }
    apply();
}

static void sweep_stop(void)
{
    if (st.sweep_t0) {
        st.sweep_t0 = 0;
        st.redraw = 1;
    }
}

/* ------------------------------------------------------------------ input --- */
static int32_t enc(int k)                     /* detents, faster when turned fast */
{
    int32_t e = plat_enc(k);
    uint32_t now = plat_ms();
    if (!e)
        return 0;
    if (now - st.enc_ms[k] < 45u)
        e *= 3;
    st.enc_ms[k] = now;
    return e;
}

static void input(void)
{
    uint32_t btn = plat_buttons(), keys = plat_keys(), k, pressed = btn & ~st.btn;
    int32_t e;
    char t[24];
    for (k = 0; k < NKEYS; k++) {             /* a key: the carrier's note (the last one pressed) */
        uint32_t bit = 1u << k;
        if ((keys & bit) && !(st.keys & bit)) {
            st.note = clamp(53 + (int32_t)k + 12 * st.octave, 21, 108);
            plat_midi_send(0x09u | 0x90u << 8 | (uint32_t)st.note << 16 | 100u << 24, TO_USB);
        } else if (!(keys & bit) && (st.keys & bit)) {
            int32_t n = clamp(53 + (int32_t)k + 12 * st.octave, 21, 108);
            plat_midi_send(0x08u | 0x80u << 8 | (uint32_t)n << 16, TO_USB);
        }
    }
    if (keys != st.keys) {
        st.keys = keys;
        apply();
    }
    if (pressed >> B_PLAY & 1u) {
        st.drone = !st.drone;
        if (!st.drone)
            sweep_stop();
        apply();
        app_say("SON", st.drone ? "ON" : "OFF");
    }
    if (pressed >> B_ARP & 1u) {
        if (st.sweep_t0) {
            sweep_stop();
            app_say("EXPERIENCE", "STOP");
        } else {
            st.sweep_t0 = plat_ms() | 1u;
            st.ratio = -1;
            st.drone = 1;
            sweep_step();
            app_say("EXPERIENCE", "1967");
        }
    }
    if (pressed >> B_HOME & 1u) {
        int32_t z = st.zoom;
        defaults();
        st.zoom = z;
        apply();
        app_say("RESET", "");
    }
    if (pressed >> B_OCTDN & 1u)
        st.octave = clamp(st.octave - 1, -2, 2);
    if (pressed >> B_OCTUP & 1u)
        st.octave = clamp(st.octave + 1, -2, 2);
    if (pressed & (1u << B_OCTDN | 1u << B_OCTUP)) {
        t[0] = st.octave < 0 ? '-' : '+';
        t[1] = (char)('0' + (st.octave < 0 ? -st.octave : st.octave));
        t[2] = 0;
        app_say("OCTAVE", t);
    }
    st.btn = btn;

    if ((e = enc(EN_K1)) != 0) {              /* the carrier, by semitones */
        st.note = clamp(st.note + e, 21, 108);
        apply();
    }
    if ((e = enc(EN_K2)) != 0) {              /* the modulator, by semitones */
        sweep_stop();
        st.ratio = -1;
        st.fm *= fm_exp2f((float)e / 12.0f);
        apply();
    }
    if ((e = enc(EN_SELECT)) != 0) {          /* the modulator, fine (a tenth of a semitone) */
        sweep_stop();
        st.ratio = -1;
        st.fm *= fm_exp2f((float)e / 120.0f);
        apply();
    }
    if ((e = enc(EN_K3)) != 0) {              /* the depth, by sixths of an octave; 0 below DEV_MIN */
        sweep_stop();
        if (st.dev < DEV_MIN)
            st.dev = e > 0 ? DEV_MIN : 0.0f;
        else {
            st.dev *= fm_exp2f((float)e / 6.0f);
            if (st.dev < DEV_MIN)
                st.dev = 0.0f;
        }
        apply();
    }
    if ((e = enc(EN_ALGO)) != 0) {            /* the depth, fine */
        sweep_stop();
        if (st.dev < DEV_MIN)
            st.dev = e > 0 ? DEV_MIN : 0.0f;
        else {
            st.dev *= fm_exp2f((float)e / 60.0f);
            if (st.dev < DEV_MIN)
                st.dev = 0.0f;
        }
        apply();
    }
    if ((e = enc(EN_K4)) != 0) {              /* the modulator locked to a ratio of the carrier */
        sweep_stop();
        st.ratio = st.ratio < 0 ? (e > 0 ? 0 : NRATIO - 1) : clamp(st.ratio + (e > 0 ? 1 : -1), 0, NRATIO - 1);
        apply();
        app_say("RATIO", RATIO_NAME[st.ratio]);
    }
    if ((e = enc(EN_PRESET)) != 0) {          /* the oscilloscope's zoom */
        st.zoom = clamp(st.zoom + (e > 0 ? 1 : -1), 1, 16);
        st.redraw = 1;
    }
    plat_glow(1);
    plat_leds((st.drone ? 1u << B_PLAY : 0u) | (st.sweep_t0 ? 1u << B_ARP : 0u) | btn, keys);
}

void app_input_only(void) { input(); }

/* ------------------------------------------------------------------ screen --- */
#define COL_C RGB(120, 170, 245)          /* the carrier: blue */
#define COL_M RGB(245, 96, 64)            /* the modulator: red */
#define COL_OUT RGB(250, 246, 238)        /* the result */
#define COL_LBL RGB(150, 146, 138)
#define COL_RULE RGB(52, 54, 60)
#define COL_REF RGB(58, 92, 150)          /* the carrier alone, faint, behind the result */

/* the time across the screen: zoom carrier periods */
static float window_s(void) { return (float)st.zoom / t_fc; }

static void wave(int32_t x0, int32_t y0, int32_t w, int32_t h, float (*f)(float), uint16_t c)
{
    int32_t x, py = 0;
    float W = window_s();
    for (x = 0; x < w; x++) {
        float t = W * (float)x / (float)(w - 1);
        int32_t y = y0 + h / 2 - (int32_t)(f(t) * (float)(h / 2 - 1));
        if (x)
            cv_line(x0 + x - 1, py, x0 + x, y, c);
        py = y;
    }
}

static float w_carrier(float t)
{
    float p = t_fc * t;
    return fm_sinf(TWO_PI * (p - (float)(int32_t)p));
}
static float w_mod(float t)
{
    float p = t_fm * t + st.phd;
    return fm_sinf(TWO_PI * (p - (float)(int32_t)p));
}
/* the result, from the carrier's upward zero crossing: phase(t) = 2 pi fc t + I (sin(2 pi fm t + phd) - sin(phd)) */
static float w_out(float t)
{
    float I = t_dev / t_fm, p;
    if (I > 2000.0f)
        I = 2000.0f;
    p = t_fc * t;
    p -= (float)(int32_t)p;
    p += I * (fm_sinf(TWO_PI * (t_fm * t + st.phd)) - fm_sinf(TWO_PI * st.phd)) / TWO_PI;
    p -= (float)(int32_t)p;
    if (p < 0.0f)
        p += 1.0f;
    return fm_sinf(TWO_PI * p);
}

static int32_t value(int32_t x, int32_t y, const felucca_font_t *f, const char *v, const char *unit, uint16_t c)
{
    x = cv_text(x, y, f, v, c);
    if (unit)
        x = cv_text(x + 3, y + (f == &FONT_M ? 8 : 2), &FONT_XS, unit, COL_LBL);
    return x;
}

static void draw(void)
{
    char t[24], n[8];
    uint32_t now = plat_ms();
    float fc = t_fc, fm = t_fm, dev = t_dev;
    /* header: the name and what is going on, or a message for a moment */
    cv_begin(240, 26, C_BLACK);
    if (now < st.msg_until) {
        int32_t x = cv_text(8, 5, &FONT_B, st.msg[0], C_WHITE);
        cv_text(x + 8, 5, &FONT_B, st.msg[1], COL_M);
    } else {
        cv_text(8, 5, &FONT_B, APP_NAME, C_WHITE);
        if (st.sweep_t0) {                    /* the experiment's progress */
            int32_t w = (int32_t)(70.0f * st.sweep_s / SWEEP_S);
            cv_text(112, 7, &FONT_XS, "1967", COL_M);
            cv_rect(150, 11, 82, 4, COL_RULE);
            cv_rect(150, 11, clamp(w * 82 / 70, 0, 82), 4, COL_M);
        } else {
            const char *s = sounding ? "SON" : "SILENCE";
            cv_text(232 - text_w(&FONT_XS, s), 7, &FONT_XS, s, sounding ? COL_OUT : COL_LBL);
        }
    }
    cv_rect(0, 25, 240, 1, COL_RULE);
    cv_blit(0, 0);

    /* the two oscillators, their frequencies and their waves over the oscilloscope's time; the depth row */
    cv_begin(240, 108, C_BLACK);
    cv_text(8, 3, &FONT_XS, "OSC 1  PORTEUSE", COL_C);
    hz_text(fc, t);
    value(8, 16, &FONT_M, t, "Hz", C_WHITE);
    note_name(st.note, n);
    cv_text(118 - text_w(&FONT_XS, n), 3, &FONT_XS, n, COL_LBL);
    cv_rect(126, 4, 1, 38, COL_RULE);
    wave(132, 4, 102, 38, w_carrier, COL_C);

    cv_text(8, 49, &FONT_XS, "OSC 2  MODULANTE", COL_M);
    hz_text(fm, t);
    value(8, 62, &FONT_M, t, "Hz", C_WHITE);
    if (st.ratio >= 0) {
        cv_text(118 - text_w(&FONT_XS, "LOCK"), 72, &FONT_XS, "LOCK", COL_M);
    }
    cv_rect(126, 50, 1, 38, COL_RULE);
    wave(132, 50, 102, 38, w_mod, COL_M);

    cv_rect(0, 91, 240, 1, COL_RULE);
    cv_text(8, 94, &FONT_XS, "PROF", COL_LBL);
    hz_text(dev, t);
    value(36, 94, &FONT_XS, t, "Hz", C_WHITE);
    cv_text(96, 94, &FONT_XS, "INDICE", COL_LBL);
    idx_text(dev / fm, t);
    cv_text(138, 94, &FONT_XS, t, C_WHITE);
    cv_text(176, 94, &FONT_XS, "RATIO", COL_LBL);
    if (st.ratio >= 0)
        cv_text(212, 94, &FONT_XS, RATIO_NAME[st.ratio], COL_M);
    else {
        float r = fm / fc;
        fixed_text(r, r < 1.0f ? 3 : r < 10.0f ? 2 : 1, t);
        cv_text(212, 94, &FONT_XS, t, C_WHITE);
    }
    cv_blit(0, 26);

    /* the oscilloscope: the result, still */
    cv_begin(240, 106, C_BLACK);
    cv_rect(0, 0, 240, 1, COL_RULE);
    cv_text(8, 4, &FONT_XS, zone(fm, dev, fc), COL_OUT);
    uint_text((uint32_t)st.zoom, t);
    text_cat(t, st.zoom > 1 ? " PERIODES" : " PERIODE");
    cv_text(232 - text_w(&FONT_XS, t), 4, &FONT_XS, t, COL_LBL);
    cv_rect(4, 61, 232, 1, COL_RULE);
    wave(4, 22, 232, 80, w_carrier, COL_REF);
    wave(4, 22, 232, 80, w_out, COL_OUT);
    wave(4, 23, 232, 80, w_out, COL_OUT);   /* two pixels thick */
    cv_blit(0, 134);
}

void app_ui_init(void)
{
    defaults();
    apply();
    lcd_fill(0, 0, 240, 240, C_BLACK);
    st.last_ms = plat_ms();
    st.redraw = 1;
}

void app_frame(void)
{
    static uint32_t drawn_at;
    uint32_t now = plat_ms();
    float dt = (float)(now - st.last_ms) / 1000.0f, g, fm;
    st.last_ms = now;
    input();
    if (st.sweep_t0)
        sweep_step();
    /* the modulator's phase on the screen: real speed below 6 Hz, slowing to a stop at 15 Hz */
    fm = t_fm;
    g = fm <= 6.0f ? 1.0f : fm >= 15.0f ? 0.0f : (15.0f - fm) / 9.0f;
    if (g > 0.0f) {
        st.phd += fm * g * dt;
        st.phd -= (float)(int32_t)st.phd;
        st.redraw = 1;
    }
    if (st.msg_until && now >= st.msg_until) {
        st.msg_until = 0;
        st.redraw = 1;
    }
    if (st.redraw && now - drawn_at >= 30u) {
        st.redraw = 0;
        drawn_at = now;
        draw();
    }
}

#ifdef PLAT_HOST
int app_expect(const char *what, int *got)
{
    if (!strcmp(what, "fc_x10"))
        *got = (int)(t_fc * 10.0f + 0.5f);
    else if (!strcmp(what, "fm_x100"))
        *got = (int)(t_fm * 100.0f + 0.5f);
    else if (!strcmp(what, "dev_x10"))
        *got = (int)(t_dev * 10.0f + 0.5f);
    else if (!strcmp(what, "sounding"))
        *got = sounding;
    else if (!strcmp(what, "sweeping"))
        *got = st.sweep_t0 != 0;
    else if (!strcmp(what, "ratio"))
        *got = st.ratio;
    else
        return 0;
    return 1;
}
#endif
