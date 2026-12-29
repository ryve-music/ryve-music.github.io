/* SPDX-License-Identifier: MPL-2.0
 * Built on fm1-base (Copyright (C) 2026 Charles Vestal), MPL-2.0. */
/* RACK's screens (included by app.c). A frame is drawn four times, a band of 60 rows each: cv_oy moves the canvas. */
typedef struct { uint16_t desk, panel, title, ink, dim, line, disp, grid, ring, sel; } theme_t;
static const theme_t TH[3] = {
    {RGB(112, 112, 112), RGB(188, 188, 188), RGB(164, 164, 164), RGB(16, 16, 16), RGB(78, 78, 78), RGB(136, 136, 136), RGB(34, 34, 34), RGB(56, 56, 56), RGB(120, 120, 120), RGB(216, 216, 216)},
    {RGB(22, 22, 22), RGB(54, 54, 54), RGB(72, 72, 72), RGB(236, 236, 236), RGB(156, 156, 156), RGB(34, 34, 34), RGB(16, 16, 16), RGB(38, 38, 38), RGB(96, 96, 96), RGB(80, 80, 80)},
    {RGB(196, 196, 196), RGB(240, 240, 240), RGB(220, 220, 220), RGB(12, 12, 12), RGB(104, 104, 104), RGB(204, 204, 204), RGB(44, 44, 44), RGB(66, 66, 66), RGB(172, 172, 172), RGB(255, 255, 255)},
};
static const char *const TH_N[3] = {"Mid", "Dark", "Light"};
static const theme_t *th = &TH[0];
#define ORANGE RGB(255, 164, 44)
#define CYAN RGB(20, 200, 224)
#define GREEN RGB(110, 214, 60)
#define RED RGB(255, 62, 62)
#define BLACK RGB(10, 10, 10)
#define PALE RGB(206, 206, 206)
#define DIM_ RGB(82, 82, 82)
#define DARK RGB(48, 48, 48)
#define VIOLET RGB(166, 156, 255)        /* whatever has to do with an LFO */
static const uint16_t TC[NT] = {RGB(255, 164, 44), RGB(20, 200, 224), RGB(128, 220, 80), RGB(255, 138, 176)};      /* the tracks */
static uint16_t ac;                      /* .. the one shown */
static int32_t band;                     /* the band's first row */

/* --------------------------------------------------------------- drawing --- */
static inline int seen(int32_t y0, int32_t y1) { return y1 > band && y0 < band + 60; }
static inline uint16_t mix16(uint16_t b, uint16_t c, uint32_t a)
{
    uint32_t B = (b | (uint32_t)b << 16) & 0x07E0F81Fu, F = (c | (uint32_t)c << 16) & 0x07E0F81Fu;
    B = (B + (((F - B) * a) >> 5)) & 0x07E0F81Fu;
    return (uint16_t)(B | B >> 16);
}
static inline void bpx(int32_t x, int32_t y, uint16_t c, int32_t a)
{
    uint16_t *p;
    y -= band;
    if (a <= 0 || (uint32_t)x >= cv_w || (uint32_t)y >= cv_h)
        return;
    p = &cv_px[(uint32_t)y * cv_w + (uint32_t)x];
    *p = a >= 32 ? swap16(c) : swap16(mix16(swap16(*p), c, (uint32_t)a));
}
static void txt(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c) { if (seen(y - 2, y + f->h + 2)) cv_text(x, y, f, s, c); }
static void txc(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c) { txt(x - text_w(f, s) / 2, y, f, s, c); }
static void txr(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c) { txt(x - text_w(f, s), y, f, s, c); }
static void fit(int32_t x, int32_t y, int32_t w, const char *s, uint16_t c)         /* centred, in the largest face that fits */
{
    txc(x, y, text_w(&FONT_S, s) <= w ? &FONT_S : text_w(&FONT_XS, s) <= w ? &FONT_XS : &FONT_T, s, c);
}
static void box(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { if (seen(y, y + h)) cv_rect(x, y, w, h, c); }
static void rbox(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)            /* its corners taken off */
{
    if (!seen(y, y + h))
        return;
    cv_rect(x + 2, y, w - 4, h, c);
    cv_rect(x, y + 2, 2, h - 4, c);
    cv_rect(x + w - 2, y + 2, 2, h - 4, c);
    bpx(x + 1, y + 1, c, 26); bpx(x + w - 2, y + 1, c, 26); bpx(x + 1, y + h - 2, c, 26); bpx(x + w - 2, y + h - 2, c, 26);
    bpx(x + 1, y, c, 14); bpx(x + w - 2, y, c, 14); bpx(x, y + 1, c, 14); bpx(x + w - 1, y + 1, c, 14);
    bpx(x + 1, y + h - 1, c, 14); bpx(x + w - 2, y + h - 1, c, 14); bpx(x, y + h - 2, c, 14); bpx(x + w - 1, y + h - 2, c, 14);
}
static void frame(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { box(x, y, w, 1, c); box(x, y + h - 1, w, 1, c); box(x, y, 1, h, c); box(x + w - 1, y, 1, h, c); }
static void disc(float x, float y, float r, uint16_t c, float al)
{
    int32_t i, j;
    if (!seen((int32_t)(y - r) - 2, (int32_t)(y + r) + 2))
        return;
    for (j = (int32_t)(y - r) - 1; j <= (int32_t)(y + r) + 1; j++)
        for (i = (int32_t)(x - r) - 1; i <= (int32_t)(x + r) + 1; i++) {
            float dx = (float)i - x, dy = (float)j - y, q = dx * dx + dy * dy, d;
            if (q > (r + 0.5f) * (r + 0.5f))
                continue;
            d = r + 0.5f - fm_sqrtf(q);
            bpx(i, j, c, (int32_t)(32.0f * al * (d > 1.0f ? 1.0f : d) + 0.5f));
        }
}

/* a line through a row of heights, one a column, and the ground under it (to base) tinted */
#define DX 4
#define DW 232
static int32_t DY = 60, DH = 102;        /* the curves' room in the display, which starts at 38 with a line of words */
static void plot(int32_t x0, int32_t n, const float *y, uint16_t c, float base, int fill)
{
    int32_t i, j;
    for (i = 0; i < n; i++) {
        float a = y[i], b = i + 1 < n ? 0.5f * (y[i] + y[i + 1]) : a, d = i ? 0.5f * (y[i] + y[i - 1]) : a, lo = fm_minf(a, fm_minf(b, d)) - 0.8f, hi = fm_maxf(a, fm_maxf(b, d)) + 0.8f;
        int32_t y0 = (int32_t)lo, y1 = (int32_t)hi;
        y0 = y0 < DY ? DY : y0;                        /* never out of the display */
        y1 = y1 > DY + DH - 1 ? DY + DH - 1 : y1;
        if (fill) {
            int32_t p = (int32_t)fm_minf(a, base), q = (int32_t)fm_maxf(a, base);
            p = p < band ? band : p;
            q = q > band + 60 ? band + 60 : q;
            q = q > DY + DH ? DY + DH : q;
            for (j = p; j < q; j++)
                bpx(x0 + i, j, c, fill);
        }
        if (!seen(y0, y1 + 1))
            continue;
        for (j = y0; j <= y1; j++) {
            float cov = fm_minf((float)j + 1.0f, hi) - fm_maxf((float)j, lo);
            bpx(x0 + i, j, c, (int32_t)(32.0f * fm_clampf(cov, 0.0f, 1.0f)));
        }
    }
}

/* the knob: a ring over 270 degrees. For each pixel, how far round it is and how much of it the ring covers */
#define KS 38
PLAT_POOL static uint8_t k_ang[KS][KS], k_cov[KS][KS];
static void ui_init(void)
{
    int i, j;
    for (j = 0; j < KS; j++)
        for (i = 0; i < KS; i++) {
            float x = (float)i - 18.5f, y = (float)j - 18.5f, r = fm_sqrtf(x * x + y * y), best = -9.0f;
            int k, at = 0;
            for (k = 0; k <= 60; k++) {                /* the nearest of 61 directions, then between */
                float t = 0.375f + 0.75f * (float)k / 60.0f, d = x * fm_cosf(FM_TWO_PI * t) + y * fm_sinf(FM_TWO_PI * t);
                if (d > best) {
                    best = d;
                    at = k;
                }
            }
            {
                float t = 0.375f + 0.75f * (float)at / 60.0f, s = (-x * fm_sinf(FM_TWO_PI * t) + y * fm_cosf(FM_TWO_PI * t)) / (r + 0.001f) / (FM_TWO_PI * 0.75f) * 250.0f;
                int a = (int)((float)at * 250.0f / 60.0f + s + 0.5f);
                int gap = best < r * 0.985f && (at == 0 || at == 60);
                k_ang[j][i] = (uint8_t)(a < 0 ? 0 : a > 250 ? 250 : a);
                k_cov[j][i] = gap ? 0 : (uint8_t)(32.0f * fm_clampf(2.0f - fm_fabsf(r - 15.6f), 0.0f, 1.0f));
            }
        }
}
static void knob(int32_t cx, int32_t cy, float v, float from, uint16_t c, uint16_t ring, uint16_t needle)
{
    int32_t i, j;
    float t = 0.375f + 0.75f * v, nx = fm_cosf(FM_TWO_PI * t), ny = fm_sinf(FM_TWO_PI * t), lo = fm_minf(v, from) * 250.0f, hi = fm_maxf(v, from) * 250.0f;
    if (!seen(cy - 20, cy + 20))
        return;
    for (j = 0; j < KS; j++) {
        if (!seen(cy - 18 + j, cy - 17 + j))
            continue;
        for (i = 0; i < KS; i++) {
            float x = (float)i - 18.5f, y = (float)j - 18.5f, d;
            uint32_t cov = k_cov[j][i];
            if (cov) {
                float a = (float)k_ang[j][i], on = fm_clampf(fm_minf(a - lo + 1.5f, hi - a + 1.5f) * 0.4f, 0.0f, 1.0f);
                bpx(cx - 18 + i, cy - 18 + j, on > 0.0f ? mix16(ring, c, (uint32_t)(32.0f * on)) : ring, (int32_t)cov);
            }
            d = x * nx + y * ny;                       /* the needle */
            if (d > 3.0f && d < 15.0f) {
                float s = fm_fabsf(x * ny - y * nx);
                bpx(cx - 18 + i, cy - 18 + j, needle, (int32_t)(32.0f * fm_clampf(1.7f - s, 0.0f, 1.0f)));
            }
        }
    }
}

/* --------------------------------------------------------------- words --- */
static void cat(char *d, const char *s) { while (*d) d++; while (*s) *d++ = *s++; *d = 0; }
static void catu(char *b, uint32_t u)
{
    char t[12];
    int n = 0;
    while (*b) b++;
    do t[n++] = (char)('0' + u % 10u); while ((u /= 10u) && n < 11);
    while (n) *b++ = t[--n];
    *b = 0;
}
static void cats(char *b, int v) { if (v) cat(b, v < 0 ? "-" : "+"); catu(b, (uint32_t)(v < 0 ? -v : v)); }
static void catf(char *b, float v) { uint32_t u = (uint32_t)(v * 10.0f + 0.5f); catu(b, u / 10u); cat(b, "."); catu(b, u % 10u); }
static void cath(char *b, float f)
{
    if (f >= 1000.0f) { catf(b, f / 1000.0f); cat(b, " kHz"); }
    else if (f >= 10.0f) { catu(b, (uint32_t)(f + 0.5f)); cat(b, " Hz"); }
    else { uint32_t u = (uint32_t)(f * 100.0f + 0.5f); catu(b, u / 100u); cat(b, u % 100u < 10u ? ".0" : "."); catu(b, u % 100u); cat(b, " Hz"); }
}
static void catt(char *b, float s)
{
    if (s < 0.0095f) { catf(b, s * 1000.0f); cat(b, " ms"); }
    else if (s < 1.0f) { catu(b, (uint32_t)(s * 1000.0f + 0.5f)); cat(b, " ms"); }
    else { catf(b, s); cat(b, " s"); }
}
static float hz_v(float v) { return 20.0f * fm_exp2f(v / 12.7f); }
static void val_txt(int slot, const pd_t *q, float v, char *b)
{
    int i = (int)(v + 0.5f);
    static const char *const RA[16] = {"x0.25", "x0.5", "x1", "x1.5", "x2", "x3", "x3.5", "x4", "x5", "x6", "x7", "x8", "x9", "x11", "x14", "x16"};
    b[0] = 0;
    switch (q->kind) {
    case K_ENUM: cat(b, q->n[clamp(i, 0, q->hi)]); break;
    case K_INT: catu(b, (uint32_t)i); break;
    case K_OCT: cats(b, i - 3); break;
    case K_SEMI: cats(b, i - 64); cat(b, " st"); break;
    case K_BI: cats(b, (int)((v - 64.0f) * 100.0f / 63.0f + (v < 64.0f ? -0.5f : 0.5f))); cat(b, " %"); break;
    case K_HZ: cath(b, hz_v(v)); break;
    case K_LRATE: if (i >= LSYNC) cat(b, SY_N[clamp(i - LSYNC, 0, NSYNC - 1)]); else cath(b, 0.04f * fm_exp2f(v / 95.0f * 8.6f)); break;
    case K_TA: catt(b, (!slot ? 0.0008f : 0.0004f) * fm_exp2f(v / 127.0f * 12.0f)); break;
    case K_TD: catt(b, 0.02f * fm_exp2f(v / 127.0f * (!slot ? 9.0f : 7.0f))); break;
    case K_DB: { float d = (v - 64.0f) * (15.0f / 63.0f); cat(b, d < -0.05f ? "-" : d > 0.05f ? "+" : ""); catf(b, fm_fabsf(d)); cat(b, " dB"); break; }
    case K_Q: { uint32_t w = (uint32_t)(35.0f * fm_exp2f(v / 127.0f * 5.2f) + 0.5f); catu(b, w / 100u); cat(b, w % 100u < 10u ? ".0" : "."); catu(b, w % 100u); break; }
    case K_DBN: { float d = 48.0f - 48.0f * v / 127.0f; cat(b, d > 0.05f ? "-" : ""); catf(b, d); cat(b, " dB"); break; }
    case K_RATIO: cat(b, RA[i & 15]); break;
    default: catu(b, (uint32_t)(v * 100.0f / 127.0f + 0.5f)); cat(b, " %");
    }
}
/* --------------------------------------------------------------- the device's picture --- */
PLAT_POOL static float crv[2][DW];
static int ncrv, cfill;
static float cbase, mark_x, mark_y;
static float bend_wave(int wm, float wa, float p)
{
    float wb = 0.5f + 0.44f * wa, q;
    if (wa < 0.01f) return p;
    if (wm == 0) return p < wb ? p * 0.5f / wb : 0.5f + (p - wb) * 0.5f / (1.0f - wb);
    if (wm == 1) { q = p * (1.0f + 5.0f * wa * wa); return q - fm_floorf(q); }
    if (wm == 2) return fm_clampf(0.5f + (p - 0.5f) * (1.0f + 4.0f * wa), 0.0f, 0.9999f);
    return p;
}
static float wave_at(int t, float pos, float p)
{
    float q = fm_clampf(pos, 0.0f, 1.0f) * (float)(NFR - 1), m, x, i;
    int f = (int)q, k;
    const int16_t *a, *b;
    if (f > NFR - 2) f = NFR - 2;
    m = q - (float)f;
    a = eng_wave(t, f);
    b = eng_wave(t, f + 1);
    i = (p - fm_floorf(p)) * 256.0f;
    k = (int)i & 255;
    x = (float)a[k] + ((float)a[k + 1] - (float)a[k]) * (i - (float)(int)i);
    return (x + ((float)b[k] + ((float)b[k + 1] - (float)b[k]) * (i - (float)(int)i) - x) * m) / 32768.0f;
}
static float filt_mag(int ty, float f, float fc, float res)            /* decibels */
{
    float w = f / fc, k = 2.0f - 1.9f * res * (ty == FT_LP24 ? 0.94f : 1.0f), a = 1.0f - w * w, d = a * a + k * k * w * w + 1e-6f, n;
    n = ty == FT_BP ? k * k * w * w : ty == FT_HP ? w * w * w * w : ty == FT_NOTCH ? a * a + 1e-5f : 1.0f;
    d = n / d;
    if (ty == FT_LP24)
        d /= a * a + 2.4f * w * w;
    return 3.0103f * fm_log2f(d + 1e-7f);
}
static float tri(float p) { p -= fm_floorf(p); return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p; }
static float lfo_pic(int sh, float p)
{
    static const float R[8] = {0.3f, -0.7f, 0.9f, -0.2f, 0.5f, -0.9f, 0.1f, 0.6f};
    int c = (int)fm_floorf(p);
    p -= (float)c;
    return sh == LS_SINE ? fm_sin_turns(p) : sh == LS_TRI ? tri(p + 0.25f) : sh == LS_SAW ? 1.0f - 2.0f * p : sh == LS_SQR ? (p < 0.5f ? 1.0f : -1.0f) : R[(c * 2 + (p > 0.5f)) & 7];
}
static float shown(int t, int p)         /* a knob as it is now: its LFO in it */
{
    const pd_t *q = pd_in(&sg, t, p);
    lfo_t *l = lfo_of(t, p);
    float v = (float)*val_of(&sg, t, p), a;
    if (!l)
        return v;
    a = (float)l->dep / 127.0f;
    return fm_clampf(v + o_lfo[l - sg.lf] * a * a * ((float)q->hi - (float)q->lo) * 0.75f, (float)q->lo, (float)q->hi);
}
static void scope(void)
{
    uint32_t w = o_scw - DW;
    int i;
    for (i = 0; i < 24 && !(o_scope[(w - (uint32_t)i) % NSCOPE] >= 0 && o_scope[(w - (uint32_t)i - 1u) % NSCOPE] < 0); i++) ;
    w -= (uint32_t)i;
    for (i = 0; i < DW; i++)
        crv[0][i] = (float)DY + 0.5f * (float)DH - 0.56f * (float)DH * fm_clampf((float)o_scope[(w + (uint32_t)i) % NSCOPE] / 32000.0f, -0.8f, 0.8f);
}
static float ex[5], ey[5];               /* the envelope's corners */
static void env_shape(const float *v, float x0, float w, float top, float bot)
{
    float u[4], sum = 0.0f;
    int k;
    for (k = 0; k < 4; k++)
        sum += u[k] = k == 2 ? 26.0f : 8.0f + 40.0f * v[k] / 127.0f;
    for (k = 0; k < 4; k++)
        u[k] *= w / sum;                               /* it fills the display, whatever the times */
    ex[0] = x0;
    for (k = 0; k < 4; k++)
        ex[k + 1] = ex[k] + u[k];
    ey[0] = ey[4] = bot;
    ey[1] = top;
    ey[2] = ey[3] = bot - (bot - top) * v[2] / 127.0f;
}
static float env_y(float x)
{
    int k;
    for (k = 0; k < 4; k++)
        if (x < ex[k + 1])
            return ey[k] + (ey[k + 1] - ey[k]) * (x - ex[k]) / (ex[k + 1] - ex[k]);
    return ey[4];
}
#define NSP (DW / 2)
static uint8_t sp_[NSP];                 /* the spectrum behind the EQ, as high as it is drawn; it falls slowly */
static void spectrum(uint32_t now)
{
    static uint32_t was;
    float *t = lent(), *d = t + 2 * NSPEC;
    int i, fall = clamp((int)(now - was) / 12, 1, 80);
    was = now;
    eng_spectrum(t, d, NSP);
    for (i = 0; i < NSP; i++) {                        /* 72 dB; the highs lifted 3 dB an octave, as the ear and most music have it */
        int h = d[i] < -86.0f ? 0 : clamp((int)((d[i] + 3.0f * ((float)i * 10.0f / (float)NSP - 5.6f) + 84.0f) * (float)DH / 72.0f), 0, DH - 2);
        sp_[i] = (uint8_t)(h > (int)sp_[i] - fall ? h : (int)sp_[i] - fall);
    }
}
static void log_grid(void)               /* 20 Hz to 20 kHz: 1 to 9 of each ten, and the tens named */
{
    static const char *const N[3] = {"100", "1k", "10k"};
    int d, k;
    float f = 10.0f;
    for (d = 0; d < 4; d++, f *= 10.0f)
        for (k = 1; k < 10; k++) {
            float x = fm_log2f(f * (float)k / 20.0f) * 0.1f * (float)DW;
            if (x > 0.5f && x < (float)DW)
                box(DX + (int32_t)x, DY, 1, DH, k == 1 ? RGB(104, 104, 104) : th->grid);
            if (k == 1 && d)
                txt(DX + (int32_t)x + 3, DY, &FONT_T, N[d - 1], RGB(170, 170, 170));
        }
    box(DX, DY + DH / 2, DW, 1, RGB(84, 84, 84));
}
static void picture(void)                /* once a frame: the curves */
{
    float v[8];
    int i, t = cur_t(), el = cur_el();
    float mid = (float)DY + 0.5f * (float)DH, amp = 0.40f * (float)DH;
    ncrv = 1;
    cfill = 6;
    cbase = mid;
    mark_x = mark_y = -1.0f;
    if (st.view == V_GLO && st.gpg == 0) {
        scope();
        return;
    }
    if (el < 0) {
        ncrv = 0;
        return;
    }
    if (st.lfo) {                                      /* two turns of it, as deep as it goes */
        lfo_t *l = lfo_of(t, kp(t, el, st.tgt));
        float dep = l ? 0.12f + 0.88f * (float)l->dep / 127.0f : 0.0f;
        for (i = 0; i < DW; i++)
            crv[0][i] = mid - amp * 1.1f * dep * lfo_pic(l ? l->shp : 0, (float)i / (float)DW * 2.0f);
        if (l) {
            mark_x = (float)(DX + DW - 8);
            mark_y = mid - amp * 1.1f * dep * o_lfo[l - sg.lf];
        }
        return;
    }
    for (i = 0; i < 8; i++)
        v[i] = base_of(t, el) + i < (t == TG ? 8 : NP) ? shown(t, base_of(t, el) + i) : 0.0f;
    if (el == E_FILT) {
        float fc = fm_clampf(o_env[t] > 0.001f ? o_cut[t] : hz_v(v[0]), 20.0f, 20000.0f);
        for (i = 0; i < DW; i++)
            crv[0][i] = fm_clampf((float)DY + 26.0f - filt_mag(sg.t[t].y[Y_FT], 20.0f * fm_exp2f((float)i / (float)DW * 10.0f), fc, v[1] / 127.0f) * 1.7f, (float)DY + 2.0f, (float)(DY + DH + 2));
        cbase = (float)(DY + DH);
        mark_x = (float)DX + 0.1f * (float)DW * fm_log2f(fc / 20.0f);
        mark_y = crv[0][clamp((int)mark_x - DX, 0, DW - 1)];
        return;
    }
    if (el == E_ENV) {                                 /* straight lines, a node at each corner, as SYNTHLAB has it */
        env_shape(v, (float)DX + 8.0f, (float)DW - 17.0f, (float)DY + 5.0f, (float)(DY + DH) - 20.0f);
        for (i = 0; i < DW - 16; i++)
            crv[0][i] = env_y((float)DX + 8.0f + (float)i);
        cbase = (float)(DY + DH) - 20.0f;
        return;
    }
    if (el == E_MIX) {                                 /* what it sounds like */
        scope();
        return;
    }
    if (el == E_VERB) {
        float dec = 6.0f + 40.0f * v[0] / 127.0f;
        for (i = 0; i < DW; i++) {
            uint32_t r = (uint32_t)i * 2654435761u;
            float e = fm_expf(-(float)i * 0.09f * 10.0f / dec);
            crv[0][i] = mid - amp * e * (0.55f + 0.45f * (float)(r >> 24) / 255.0f);
            crv[1][i] = mid + amp * e * (0.55f + 0.45f * (float)(r >> 16 & 255u) / 255.0f) * (1.0f - 0.7f * v[1] / 127.0f);
        }
        ncrv = 2;
        cfill = 13;
        return;
    }
    if (el == E_SND && !dr(t)) {
        int ty = sg.t[t].y[Y_INS];
        float x;
        if (ty == I_STRING || ty == I_ENS) {
            scope();
            return;
        }
        for (i = 0; i < DW; i++) {
            float p = 2.0f * (float)i / (float)DW, q = p - fm_floorf(p);
            if (ty == I_WAVE) {
                x = wave_at(t, v[1] / 127.0f, bend_wave((int)v[4], v[2] / 127.0f, q) + ((int)v[4] == 3 ? v[2] * v[2] / 16129.0f * 1.2f * fm_sin_turns(q) : 0.0f));
                x = 0.8f * x + v[5] / 127.0f * 0.5f * fm_sin_turns(p * 0.5f);
            } else if (ty == I_ANALOG) {
                float w = 0.5f - 0.47f * fm_fabsf(v[1] / 127.0f - 0.5f) * 2.0f, s = v[0] / 127.0f, z = p * fm_exp2f((v[3] - 64.0f) / 12.0f), l2 = v[2] / 127.0f, y2;
                x = 2.0f * q - 1.0f;
                q += w; q -= fm_floorf(q);
                x = (x - s * (2.0f * q - 1.0f)) * (1.0f - 0.3f * s);
                z -= fm_floorf(z);
                y2 = 2.0f * z - 1.0f;
                z += w; z -= fm_floorf(z);
                y2 = (y2 - s * (2.0f * z - 1.0f)) * (1.0f - 0.3f * s);
                x = (x + l2 * y2 * 0.8f) / (1.0f + 0.7f * l2);
                x = 0.85f * x + v[5] / 127.0f * 0.4f * fm_sin_turns(p * 0.5f);
            } else {
                static const float RT[16] = {0.25f, 0.5f, 1, 1.5f, 2, 3, 3.5f, 4, 5, 6, 7, 8, 9, 11, 14, 16};
                float a = v[2] / 127.0f, b = v[5] / 127.0f, m2 = fm_sin_turns(p * RT[(int)v[4] & 15]) * b * b * 1.1f, m1 = p * RT[(int)v[1] & 15];
                int al = (int)v[0];
                if (al == 4) x = 0.5f * fm_sin_turns(p) + 0.5f * a * fm_sin_turns(m1) + 0.5f * b * fm_sin_turns(p * RT[(int)v[4] & 15]);
                else x = 0.9f * fm_sin_turns(p + fm_sin_turns(m1 + (al == 0 || al == 5 ? m2 : 0.0f)) * a * a * 1.2f + (al == 1 || al == 3 || al == 2 ? m2 : 0.0f));
            }
            crv[0][i] = mid - amp * fm_clampf(x, -1.1f, 1.1f);
        }
        return;
    }
    if (el != E_FX) {
        ncrv = 0;
        return;
    }
    switch (sg.t[t].y[Y_FX]) {
    case F_FILTER: {
        float fc = o_fx[t][F_FILTER] > 0.01f ? 20.0f * fm_exp2f(o_fx[t][F_FILTER]) : hz_v(v[0]);
        for (i = 0; i < DW; i++)
            crv[0][i] = fm_clampf((float)DY + 26.0f - filt_mag((int)v[4], 20.0f * fm_exp2f((float)i / (float)DW * 10.0f), fc, v[1] / 127.0f) * 1.7f, (float)DY + 2.0f, (float)(DY + DH + 2));
        cbase = (float)(DY + DH);
        mark_x = (float)DX + (float)DW * 0.1f * fm_log2f(fc / 20.0f);
        mark_y = crv[0][clamp((int)mark_x - DX, 0, DW - 1)];
        break;
    }
    case F_EQ: {                                       /* all three together; the band shown by itself under it */
        float w[4];
        int b;
        for (i = 0; i < 4; i++)
            w[i] = shown(t, P_EQQ + i);
        for (i = 0; i < DW; i++) {
            float f = 20.0f * fm_exp2f((float)i / (float)DW * 10.0f), d[3], all = 0.0f;
            for (b = 0; b < 3; b++)
                all += d[b] = eq_db(v, w, b, f);
            crv[0][i] = fm_clampf(mid - all * 2.1f, (float)DY + 2.0f, (float)(DY + DH) - 2.0f);
            crv[1][i] = fm_clampf(mid - d[clamp(st.lay, 0, 2)] * 2.1f, (float)DY + 2.0f, (float)(DY + DH) - 2.0f);
        }
        ncrv = 2;
        break;
    }
    case F_SAT:
        for (i = 0; i < DW; i++) {
            float x = ((float)i / (float)(DW - 1) * 2.0f - 1.0f) * 0.8f, w = v[3] / 127.0f;
            crv[0][i] = mid - amp * (x * (1.0f - w) + fx_curve((int)v[1], v[0] / 127.0f * 0.7f, x) * w);
            crv[0][i] = fm_clampf(crv[0][i], (float)DY + 2.0f, (float)(DY + DH) - 3.0f);
            crv[1][i] = mid - amp * x;
        }
        ncrv = 2;
        break;
    case F_CRUSH: {
        float lev = fm_exp2f(fm_clampf(v[0], 1.0f, 12.0f)) * 0.5f, per = 1.0f + v[1] * 0.16f;
        for (i = 0; i < DW; i++) {
            float x = fm_sin_turns((fm_floorf((float)i / per) * per) / (float)DW * 2.0f), y = fm_sin_turns((float)i / (float)DW * 2.0f);
            crv[0][i] = mid - amp * (y + (fm_floorf(x * lev + 0.5f) / lev - y) * v[3] / 127.0f);
        }
        break;
    }
    case F_COMP: {
        float thr = -48.0f + 48.0f * v[0] / 127.0f, ra = 0.95f * fm_sqrtf(v[1] / 127.0f), y0 = (float)(DY + DH) - 3.0f, k = ((float)DH - 8.0f) / 60.0f;
        for (i = 0; i < DW; i++) {
            float in = -60.0f + 60.0f * (float)i / 150.0f, ov = in - thr;
            crv[0][i] = i < 150 ? y0 - (60.0f + in - (ov > 0.0f ? ov * ra : 0.0f)) * k : y0;
        }
        cbase = y0;
        break;
    }
    case F_PAN: {
        float am = v[0] / 127.0f, ph = v[2] / 254.0f;
        int sh = (int)v[3];
        for (i = 0; i < DW; i++) {
            int k;
            for (k = 0; k < 2; k++) {
                float p = 2.0f * (float)i / (float)DW + (k ? ph : 0.0f), q;
                p -= fm_floorf(p);
                q = sh == 0 ? 0.5f - 0.5f * fm_cosf(FM_TWO_PI * p) : sh == 1 ? (p < 0.5f ? 2.0f * p : 2.0f - 2.0f * p) : sh == 2 ? (p < 0.02f ? p * 50.0f : (1.0f - p) * (1.0f - p)) : p < 0.5f ? 0.0f : 1.0f;
                crv[k][i] = (float)DY + 8.0f + am * q * ((float)DH - 16.0f);
            }
        }
        ncrv = 2;
        cbase = (float)(DY + DH);
        mark_x = (float)DX + o_fx[t][F_PAN] * 0.5f * (float)DW;
        break;
    }
    case F_PHASER: {
        float c = v[4] / 12.7f + v[1] / 127.0f * 2.4f * fm_sin_turns(o_fx[t][F_PHASER]), mx = v[3] / 127.0f;
        for (i = 0; i < DW; i++) {
            float o = (float)i / (float)DW * 10.0f - c, y = 0.0f;
            int k;
            for (k = -1; k <= 1; k++) { float d = (o - 1.5f * (float)k) * 2.6f; y += 1.0f / (1.0f + d * d); }
            crv[0][i] = (float)DY + 18.0f + 56.0f * mx * fm_minf(1.0f, y);
        }
        cbase = (float)(DY + DH);
        break;
    }
    case F_CHORUS:
        for (i = 0; i < DW; i++) {
            float p = 2.0f * (float)i / (float)DW - o_fx[t][F_CHORUS], a = 0.2f + 0.8f * v[1] / 127.0f;
            crv[0][i] = mid - 10.0f - amp * 0.6f * a * fm_sin_turns(p);
            crv[1][i] = mid + 10.0f - amp * 0.6f * a * fm_sin_turns(p + 0.25f);
        }
        ncrv = 2;
        cfill = 0;
        break;
    default: ncrv = 0;
    }
}
static void keys_pic(int32_t x, int32_t y, uint32_t on, uint32_t root, uint16_t c)       /* two octaves of a keyboard, lit by pitch */
{
    static const int8_t WH[7] = {0, 2, 4, 5, 7, 9, 11}, BL[5] = {1, 3, 6, 8, 10};
    static const uint8_t BX[5] = {10, 25, 55, 70, 85};
    int o, i;
    for (o = 0; o < 2; o++) {
        for (i = 0; i < 7; i++)
            box(x + o * 105 + i * 15, y, 14, 56, on >> (o * 12 + WH[i]) & 1u ? (root >> (o * 12 + WH[i]) & 1u ? ac : c) : PALE);
        for (i = 0; i < 5; i++) {
            box(x + o * 105 + BX[i] - 1, y, 11, 35, th->disp);
            box(x + o * 105 + BX[i], y, 9, 34, on >> (o * 12 + BL[i]) & 1u ? (root >> (o * 12 + BL[i]) & 1u ? ac : c) : RGB(70, 70, 70));
        }
    }
}

static void ground(void)
{
    int i;
    for (i = 1; i < 8; i++)
        box(DX + i * 29, DY, 1, DH, th->grid);
    box(DX, DY + DH / 2, DW, 1, th->grid);
}
static void side_pic(int t, uint16_t c)  /* the last two seconds: the source's peaks from the bottom; from the top, how far they push this track down */
{
    int src = clamp(sg.t[t].src, 1, NT + 1), i, last = 0;
    uint16_t sc = src < 3 ? TC[0] : TC[src - 2], fill = mix16(th->disp, sc, 13);
    uint32_t w = o_sidew;
    int32_t H = DH - 6, y0 = DY + 2, yt = y0 + (int32_t)((float)H * (48.0f - 48.0f * shown(t, P_THR) / 127.0f) / 48.0f);
    ground();
    for (i = 0; i < DW; i++) {
        uint32_t k = (w - (uint32_t)DW + (uint32_t)i) % NSIDE;
        int32_t a = clamp(((int)o_side[k][0] - 96) * H / 144, 0, H), b = (int32_t)o_side[k][1] * H / 255, p, q;      /* -48 dB to 0 */
        box(DX + i, y0 + H - a, 1, a, fill);
        if (a)
            box(DX + i, y0 + H - a, 1, 2, sc);
        if (y0 + H - a < yt)                           /* over the threshold: it counts */
            box(DX + i, y0 + H - a, 1, yt - (y0 + H - a), sc);
        p = i ? last : b;
        q = p < b ? p : b;
        p = p < b ? b : p;
        box(DX + i, y0 + q, 1, p - q + 2, RGB(255, 255, 255));
        last = b;
    }
    for (i = 0; i < DW; i += 6)
        box(DX + i, yt, 3, 1, RGB(200, 200, 200));
    if (!sg.t[t].p[P_SIDE]) {
        rbox(DX + 22, DY + 34, DW - 44, 34, th->disp);
        txc(120, DY + 35, &FONT_XS, "Turn Amount: at each hit of the", PALE);
        txc(120, DY + 50, &FONT_XS, "source, this track goes down", c);
    }
}
static void env_pic(uint16_t c)
{
    static const char *const L[4] = {"A", "D", "S", "R"};
    int32_t bot = DY + DH - 20;
    int i;
    box(DX + 6, bot, DW - 12, 1, RGB(84, 84, 84));
    plot(DX + 8, clamp((int)(ex[4] - ex[0]) + 1, 2, DW - 16), crv[0], c, cbase, 7);
    for (i = 0; i < 4; i++)
        txc((int32_t)((ex[i] + ex[i + 1]) * 0.5f), bot + 3, &FONT_XS, L[i], RGB(170, 170, 170));
    for (i = 0; i < 5; i++) {
        disc(ex[i], ey[i], 3.4f, c, 1.0f);
        disc(ex[i], ey[i], 1.7f, th->disp, 1.0f);
    }
}
static void fx_strip(void)               /* the ten effects, in the order the sound goes through them: lit, it is on */
{
    static const char *const N[NFX] = {"", "FLT", "EQ", "SAT", "CRU", "CMP", "PAN", "CHO", "PHA", "RPT", "RES"};
    uint32_t on = fx_on(&sg.t[st.trk]);
    int i, keys = st.btn >> B_FX & 1u;
    for (i = 0; i < NFX - 1; i++) {
        int f = FXO[i], o = (int)(on >> (f - 1) & 1u);
        int32_t x = DX + 2 + i * 23;
        char b[4] = "";
        rbox(x, 60, 22, 15, o ? ac : RGB(66, 66, 66));
        catu(b, (uint32_t)i + 1u);
        txc(x + 11, 61, &FONT_T, keys ? b : N[f], o ? BLACK : RGB(170, 170, 170));
        if (f == sg.t[st.trk].y[Y_FX])
            box(x + 1, 76, 20, 2, RGB(255, 255, 255));
    }
}
static float loud(int t) { return fm_clampf(1.0f + 0.13f * fm_log2f(o_lev[t] + 0.001f), 0.0f, 1.0f); }
static void out_wire(int32_t x, int32_t w, int on)     /* the way there, filled by what goes along it */
{
    float l = fm_clampf(1.0f + 0.13f * fm_log2f(o_out + 0.001f), 0.0f, 1.0f);
    int32_t i, k = w / 6, y = DY + DH / 2;
    for (i = 0; i < k; i++) {                          /* from the middle outwards */
        int32_t j = x < 120 ? k - 1 - i : i;
        box(x + 6 * i, y - 1, 4, 3, on && (float)j < l * (float)k ? ORANGE : DARK);
    }
}
static void out_pic(void)                              /* the speaker, RACK, the computer: where the sound goes */
{
    int32_t y = DY + DH / 2, i;
    int us = usb_on && plat_usb_alive();
    uint16_t a = spk_on ? ORANGE : DIM_, b = us ? ORANGE : DIM_;
    box(DX + 17, y - 7, 9, 15, a);                     /* a speaker */
    for (i = 0; i < 11; i++)
        box(DX + 26 + i, y - 7 - i, 1, 15 + 2 * i, a);
    if (spk_on)
        for (i = 0; i < 2; i++)
            box(DX + 41 + 6 * i, y - 6 - 5 * i, 3, 13 + 10 * i, a);
    out_wire(DX + 57, 30, spk_on);
    rbox(103, y - 17, 34, 35, PALE);                   /* RACK: its four tracks */
    for (i = 0; i < NT; i++)
        box(108 + 6 * i, y + 12 - (int32_t)(24.0f * loud(i)), 5, 1 + (int32_t)(24.0f * loud(i)), BLACK);
    out_wire(143, 30, us);
    box(DX + DW - 47, y - 17, 34, 25, b);              /* a computer */
    box(DX + DW - 44, y - 14, 28, 19, BLACK);
    box(DX + DW - 52, y + 11, 44, 5, b);
    if (us && plat_usb_audio_rec())
        disc((float)(DX + DW) - 30.0f, (float)y - 4.5f, 5.0f, RED, 1.0f);
}
static void part_pic(uint32_t now)
{
    float v[8];
    int i, t = cur_t(), el = cur_el(), ty;
    uint16_t c = st.lfo ? VIOLET : ac, c2 = ac == TC[1] ? ORANGE : CYAN;
    if (!seen(DY, DY + DH))
        return;
    if (st.view == V_GLO && st.gpg == 1) {             /* the notes of the key */
        static const uint16_t S[NSCALE] = {0xFFF, 0xAB5, 0x5AD, 0x6AD, 0x5AB, 0x9AD, 0x295, 0x4A9, 0x4E9};
        uint32_t m = 0;
        for (i = 0; i < 24; i++)
            if (S[sg.scale] >> ((i + 12 - sg.key) % 12) & 1)
                m |= 1u << i;
        keys_pic(DX + 11, DY + 22, m, sg.scale ? 4097u << sg.key : 0u, c2);
        return;
    }
    if (st.view == V_GLO && st.gpg == 4) {
        out_pic();
        return;
    }
    if (el < 0 || st.lfo) {
        ground();
        if (ncrv)
            plot(DX, DW, crv[0], c, cbase, cfill);
        if (st.lfo && mark_x > 0.0f)
            disc(mark_x, mark_y, 5.0f, RGB(255, 255, 255), 1.0f);
        else if (st.lfo)
            txc(120, DY + 20, &FONT_S, "Turn Depth: it starts to move", PALE);
        return;
    }
    for (i = 0; i < 8; i++)
        v[i] = base_of(t, el) + i < (t == TG ? 8 : NP) ? shown(t, base_of(t, el) + i) : 0.0f;
    if (el == E_SND && dr(t)) {                        /* the pads, lit as they are hit */
        static const char *const LN[8] = {"Kick", "Snare", "Clap", "Hat", "Open", "Tom", "Rim", "Perc"};
        static uint32_t was[16], at[16];
        for (i = 0; i < 16; i++) {
            int32_t x = DX + 4 + (i & 7) * 28, y = DY + 8 + (i >> 3) * 44;
            uint32_t h = o_pad[i];
            float f;
            if (h != was[i]) { was[i] = h; at[i] = now; }
            f = at[i] ? fm_clampf(1.0f - (float)(now - at[i]) / 180.0f, 0.0f, 1.0f) : 0.0f;
            rbox(x, y, 27, 35, mix16(RGB(66, 66, 66), i < 8 ? ac : c2, (uint32_t)(32.0f * f)));
            txc(x + 13, y + 19, &FONT_T, LN[i & 7], f > 0.5f ? BLACK : PALE);
            disc((float)x + 13.0f, (float)y + 10.0f, 3.0f, i < 8 ? ac : c2, f > 0.0f ? 0.2f : 0.9f);
        }
        return;
    }
    if (el == E_ARP) {
        int s = (int)(v[1] + 0.5f), n = clamp((int)v[3], 1, 4) * 3, on = sg.t[t].y[Y_ARP];
        static const uint16_t RT[8] = {384, 192, 96, 48, 32, 24, 16, 12};
        if (!on) {                                     /* what a key gives */
            static const int8_t C[NCHORD][3] = {{0, 0, 0}, {12, 0, 0}, {7, 0, 0}, {7, 12, 0}, {4, 7, 0}, {3, 7, 0}, {4, 7, 11}, {3, 7, 10}, {5, 7, 0}};
            uint32_t m = 1u;
            if (dr(t)) {
                txc(120, DY + 24, &FONT_S, "ARP rolls the pads you hold", PALE);
                return;
            }
            for (i = 0; i < 3; i++)
                m |= 1u << C[sg.t[t].y[Y_CHORD] % NCHORD][i];
            keys_pic(DX + 11, DY + 22, m, 1u, c2);
            return;
        }
        for (i = 0; i < 16; i++) {
            int k = s == 1 ? n - 1 - i % n : s == 2 ? (i % (2 * n - 2) < n ? i % (2 * n - 2) : 2 * n - 2 - i % (2 * n - 2)) : s == 3 ? (i * 7 + i / 3) % n : i % n, j;
            int here = (int)(o_clk / RT[(int)v[0] & 7] % 16u) == i;
            for (j = 0; j < (s == 4 ? 3 : 1); j++)
                box(DX + 5 + i * 14, DY + DH - 10 - (dr(t) ? 3 : s == 4 ? (i % clamp((int)v[3], 1, 4)) * 3 + j : k) * 72 / (n < 4 ? 6 : n + 1), (int32_t)(3.0f + 10.0f * v[2] / 127.0f), 5, here ? c2 : c);
        }
        return;
    }
    if (el == E_SIDE) {
        side_pic(t, c);
        return;
    }
    if (el == E_ENV) {
        env_pic(c);
        return;
    }
    ty = el == E_FX ? sg.t[t].y[Y_FX] : -1;
    if (ty == F_EQ) {
        uint16_t fill = mix16(th->disp, c, 11), top = mix16(th->disp, c, 20);
        for (i = 0; i < NSP; i++)
            if (sp_[i]) {
                box(DX + i * 2, DY + DH - sp_[i], 2, sp_[i], fill);
                box(DX + i * 2, DY + DH - sp_[i], 2, 1, top);
            }
        log_grid();
    } else
        ground();
    if (el == E_ECHO) {                                /* each echo, left and right */
        float a = 1.0f, fb = fm_minf(0.97f, v[1] / 127.0f), x = 8.0f, dx = 6.0f + (float)SYNC_T[clamp((int)v[0], 0, NSYNC - 1)] * 0.16f;
        while (dx > 60.0f) dx *= 0.5f;
        box(DX + 6, DY + 6, 4, DH - 12, PALE);
        for (i = 0; i < 40 && x + dx < (float)DW - 6.0f; i++) {
            int32_t h = (int32_t)(34.0f * a);
            x += dx;
            box(DX + (int32_t)x, DY + DH / 2 - h, 4, h, (i & 1) ? RGB(80, 60, 30) : c);
            box(DX + (int32_t)x, DY + DH / 2 + 1, 4, h, !(i & 1) ? RGB(16, 64, 72) : c2);
            a *= fb;
        }
        return;
    }
    if (ty == F_REPEAT) {                              /* the slice, and where it is in it */
        static const uint8_t N[6] = {4, 8, 12, 16, 32, 64};
        int n = N[clamp((int)v[0], 0, 5)], live = (int)((float)n * (0.12f + 0.86f * v[3] / 127.0f) + 0.5f), w = 224 / n;
        float at = o_fx[t][ty];
        for (i = 0; i < n; i++) {
            float f = fm_maxf(0.15f, i && i <= live ? 1.0f - 0.5f * v[4] / 127.0f * fm_minf(1.0f, (float)i / 6.0f) : 0.8f);
            box(DX + 4 + i * w, DY + DH / 2 - (int32_t)(32.0f * f), w > 3 ? w - 2 : 2, (int32_t)(64.0f * f), i && i <= live ? (at >= 0.0f && (int)at + 1 == i ? c2 : c) : RGB(84, 84, 84));
        }
        return;
    }
    if (ty == F_RESO) {
        static const int8_t RCH_[5][4] = {{0, 0, 0, 0}, {0, 12, -12, 24}, {0, 7, 12, 19}, {0, 4, 7, 12}, {0, 3, 7, 12}};
        float base = o_fx[t][ty] > 1.0f ? o_fx[t][ty] : 57.0f;
        for (i = 0; i < 4; i++) {
            float m = base + (float)RCH_[clamp((int)v[5], 0, 4)][i];
            int k;
            for (k = 1; k < 9; k++) {
                float x = (m - 36.0f) * 2.3f + 28.0f * fm_log2f((float)k);
                int32_t h = (int32_t)(70.0f * fm_exp2f(-(float)(k - 1) * (1.3f - v[1] / 127.0f)) * (0.5f + 0.5f * v[0] / 127.0f));
                if (x > 2.0f && x < (float)DW - 4.0f)
                    box(DX + (int32_t)x, DY + DH - 4 - h, 2, h, i ? c2 : c);
            }
        }
        return;
    }
    if (ty == F_EQ) {
        static const uint8_t F[3] = {P_XF(F_EQ) + 4, P_XF(F_EQ) + 3, P_XF(F_EQ) + 5};
        int lit = (int)(fx_on(&sg.t[t]) >> (F_EQ - 1) & 1u);
        if (lit)
            plot(DX, DW, crv[1], RGB(150, 150, 150), cbase, 0);
        plot(DX, DW, crv[0], lit ? RGB(255, 255, 255) : RGB(130, 130, 130), cbase, 0);        /* off: it is only a drawing */
        for (i = 0; i < 3; i++) {                      /* a handle a band, the one whose knobs are up whole */
            int32_t x = clamp((int)(shown(t, F[i]) / 127.0f * (float)DW), 5, DW - 6), on = i == clamp(st.lay, 0, 2);
            char b[2] = {(char)('1' + i), 0};
            if (sg.t[t].p[P_EQT + i] == EQ_OFF && !on)
                continue;
            rbox(DX + x - 6, (int32_t)crv[0][x] - 6, 13, 13, on ? RGB(255, 255, 255) : c);
            txc(DX + x + 1, (int32_t)crv[0][x] - 6, &FONT_T, b, BLACK);
        }
        return;
    }
    for (i = ncrv - 1; i >= 0; i--)
        plot(DX, DW, crv[i], i ? (ty == F_SAT ? RGB(110, 110, 110) : c2) : c, cbase, ty == F_SAT && i ? 0 : cfill);
    if (ty == F_COMP) {                                /* how much it holds back */
        char b[12] = "-";
        box(DX + 168, DY + 6, 14, DH - 12, th->grid);
        box(DX + 168, DY + 6, 14, (int32_t)fm_clampf(o_fx[t][ty] * 3.2f, 0.0f, (float)DH - 12.0f), c);
        catf(b, o_fx[t][ty]);
        cat(b, " dB");
        txt(DX + 188, DY + 32, &FONT_XS, b, PALE);
    }
    if (ty == F_PAN && mark_x > 0.0f)
        box((int32_t)mark_x, DY, 1, DH, PALE);
    else if (mark_x >= 0.0f)
        disc(mark_x, fm_minf(mark_y, (float)(DY + DH - 4)), 4.0f, PALE, 1.0f);
    else if (mark_y >= 0.0f)
        box(DX, (int32_t)mark_y, DW, 1, PALE);
}

/* --------------------------------------------------------------- the panels --- */
static void top_bar(uint32_t now)        /* play, record; the tracks (home has them already: what is heard); the tempo */
{
    char t[24] = "";
    int i;
    if (!seen(0, 20))
        return;
    rbox(3, 2, 20, 16, o_run ? GREEN : th->panel);
    for (i = 0; i < 9; i++)
        box(9 + i, 5 + (i + 1) / 2, 1, 10 - 2 * ((i + 1) / 2), o_run ? BLACK : th->dim);
    rbox(25, 2, 20, 16, th->panel);
    disc(34.5f, 9.5f, 4.5f, o_rec && (o_rec == 1 || (now >> 8 & 1u)) ? RED : th->dim, 1.0f);
    if ((int32_t)(st.msg_until - now) > 0) {
        rbox(47, 2, 146, 16, ORANGE);
        txc(120, 2, text_w(&FONT_S, st.msg) < 142 ? &FONT_S : &FONT_XS, st.msg, BLACK);
    } else if (st.view == V_HOME) {
        uint32_t w = o_scw - 240u;
        rbox(47, 2, 146, 16, th->disp);
        for (i = 0; i < 24 && !(o_scope[(w - (uint32_t)i) % NSCOPE] >= 0 && o_scope[(w - (uint32_t)i - 1u) % NSCOPE] < 0); i++) ;
        w -= (uint32_t)i;
        for (i = 0; i < 140; i++) {
            int32_t a = 10 - o_scope[(w + (uint32_t)i) % NSCOPE] / 3400, b = 10 - o_scope[(w + (uint32_t)i + 1u) % NSCOPE] / 3400, lo = a < b ? a : b, hi = a < b ? b : a;
            lo = lo < 3 ? 3 : lo;
            hi = hi > 16 ? 16 : hi;
            box(50 + i, lo, 1, hi - lo + 1, ORANGE);
        }
    } else if (st.view == V_GLO || st.view == V_SONGS) {
        rbox(47, 2, 146, 16, th->panel);
        txc(120, 2, &FONT_S, st.view == V_GLO ? "Global" : "Projects", th->ink);
    } else {
        int32_t w[NT], x0 = 47, sum = 0;
        const felucca_font_t *f = &FONT_XS;
        for (i = 0; i < NT; i++)
            sum += w[i] = text_w(f, tname(i));
        if (sum > 146 - 4 * NT)
            for (f = &FONT_T, sum = 0, i = 0; i < NT; i++)
                sum += w[i] = text_w(f, tname(i));
        for (i = 0; i < NT; i++) {                     /* SELECT goes along these: each as wide as its word */
            int32_t on = i == st.trk, mu = silent(i), wi = w[i] + (146 - sum) / NT;
            rbox(x0, 2, wi - 1, 16, on ? TC[i] : mu ? th->desk : th->panel);
            txc(x0 + wi / 2, 2, f, tname(i), on ? BLACK : mu ? th->line : th->ink);
            if (!mu)
                box(x0 + 2, 16, (int32_t)((float)(wi - 5) * loud(i)), 2, on ? BLACK : TC[i]);
            x0 += wi;
        }
    }
    rbox(195, 2, 42, 16, th->panel);
    catu(t, sg.bpm);
    txr(221, 2, &FONT_S, t, th->ink);
    i = o_run ? (int)(o_clk / TPB % 4u) : -1;
    box(226, 4, 3, 5, i == 0 ? ORANGE : th->line);
    box(231, 4, 3, 5, i == 1 ? ORANGE : th->line);
    box(231, 11, 3, 5, i == 2 ? ORANGE : th->line);
    box(226, 11, 3, 5, i == 3 ? ORANGE : th->line);
}
static void rows(uint32_t now)                   /* the parts of the track shown: PRESET goes along these */
{
    static const char *const EN_[7] = {"SOUND", "FILTER", "ENV", "FX", "SIDE", "MIX", "ARP"};
    static const uint8_t EW[7] = {41, 40, 29, 24, 34, 32, 34};         /* they take what their word needs */
    int i, n = 0, x;
    if (!seen(20, 38))
        return;
    if (st.view == V_GLO) {
        static const char *const GN[5] = {"SONG", "KEY", "ECHO", "REVERB", "OUT"};
        for (i = 0; i < 5; i++) {
            static const uint8_t GX[6] = {2, 49, 91, 139, 196, 238};
            rbox(GX[i], 20, GX[i + 1] - GX[i] - 1, 16, i == st.gpg ? th->ink : th->title);
            txc((GX[i] + GX[i + 1]) / 2, 21, &FONT_XS, GN[i], i == st.gpg ? th->panel : th->ink);
        }
        return;
    }
    if (st.view == V_SEQ) {
        for (i = 0; i < NCL; i++) {
            char b[8] = "CLIP ";
            int on = sg.clip[st.trk] == i, q = o_q[st.trk] == i;
            catu(b, (uint32_t)i + 1u);
            rbox(2 + 59 * i, 20, 58, 16, q && (now >> 7 & 1u) ? ac : on ? th->ink : th->title);
            txc(31 + 59 * i, 21, &FONT_XS, b, on ? th->panel : sg.nev[st.trk][i] ? th->ink : th->dim);
        }
        return;
    }
    n = !drm() ? 0 : 14;                               /* the drums have five */
    for (i = 0, x = 2; i <= E_ARP; i++) {
        int32_t w = EW[i] + n, x0 = x, on = st.view == V_EL && st.el == i, j;
        if (drm() && (i == E_FILT || i == E_ENV))
            continue;
        x += w;
        rbox(x0, 20, w - 1, 16, on ? th->ink : th->title);
        txc(x0 + w / 2, 21, &FONT_XS, EN_[i], on ? th->panel : (i == E_ARP && !sg.t[st.trk].y[Y_ARP]) || (i == E_FX && !fx_on(&sg.t[st.trk])) || (i == E_SIDE && !sg.t[st.trk].p[P_SIDE]) ? th->dim : th->ink);
        for (j = 0; j < NLFO; j++)                     /* something in it moves by itself */
            if (eng_lf[j].dep && eng_lf[j].trk == st.trk && el_of(st.trk, eng_lf[j].par) == i) {
                disc((float)(x0 + w) - 4.5f, 23.0f, 2.2f, VIOLET, 1.0f);
                break;
            }
    }
}
static void knob4(int k, const char *name, const char *val, float f, float from, uint16_t c)
{
    int32_t x = 30 + 60 * k;
    fit(x, 164, 58, name, th->ink);
    knob(x, 200, f, from, c, th->ring, th->ink);
    fit(x, 222, 58, val, th->ink);
}
static float unit(const pd_t *q, float v) { return fm_clampf((v - (float)q->lo) / (float)(q->hi > q->lo ? q->hi - q->lo : 1), 0.0f, 1.0f); }
static float zero_at(const pd_t *q) { return q->kind == K_BI || q->kind == K_SEMI || q->kind == K_DB || q->kind == K_OCT ? 0.5f : 0.0f; }
static void moving(int32_t x, int32_t y, const pd_t *q, int t, int p)              /* the LFO's dot, round the knob */
{
    float a = FM_TWO_PI * (0.375f + 0.75f * unit(q, shown(t, p)));
    disc((float)x + 0.5f + 16.0f * fm_cosf(a), (float)y + 0.5f + 16.0f * fm_sinf(a), 3.6f, VIOLET, 1.0f);
}
static void title(const char *a, const char *b, uint16_t c, int arrows, int page, int pages)          /* the display, its line of words */
{
    int32_t w, x1 = 228;
    rbox(2, 38, 236, 200, th->panel);
    rbox(DX, 40, DW, DY + DH - 40, th->disp);
    if (!seen(38, 60))
        return;
    w = text_w(&FONT_B, a);
    if (arrows) {                                      /* ALGO changes this */
        int i;
        for (i = 0; i < 5; i++) {
            box(10 + i, 50 - i, 1, 1 + 2 * i, c);
            box(22 + w + 4 - i, 50 - i, 1, 1 + 2 * i, c);
        }
        txt(19, 42, &FONT_B, a, c);
    } else
        txt(10, 42, &FONT_B, a, c);
    if (pages > 1) {                                   /* there are more knobs, four a page: PRESET goes through them */
        int i;
        for (i = 0; i < pages; i++)
            box(x1 + 2 - 9 * (pages - i), 47, 7, 7, i == page ? c : RGB(84, 84, 84));
        x1 -= 9 * pages + 6;
    }
    if (b)
        txr(x1, 43, &FONT_XS, b, RGB(160, 160, 160));
}
static void hint(const char *a, const char *b)         /* over the picture, while a button is held */
{
    if (!seen(DY, DY + DH))
        return;
    box(DX, DY, DW, DH, th->disp);
    txc(120, DY + 18, &FONT_S, a, PALE);
    txc(120, DY + 44, &FONT_S, b, ORANGE);
}
static int hints(uint32_t now)
{
    if (now - st.btn_at < 280u)
        return 0;
    if (st.btn >> B_SEL & 1u) hint("White keys 1-4:", "mute, solo, all");
    else if (st.btn >> B_REC & 1u && !st.rec_done) hint("Keep holding REC:", cl_n() ? "clears this clip" : "puts the clip back");
    else if (st.btn >> B_EDIT & 1u && !st.edit_done && st.view == V_SEQ) hint("Keep holding EDIT:", "copies this clip");
    else if (st.btn >> B_SEQ & 1u && st.view == V_SEQ && !st.seq_used) hint(!drm() ? "Turn Start:" : "Turn Grid:", drm() ? "steps of 1/16 or 1/8T" : tern() ? "it moves by 1/16T" : "it moves by 1/16");
    else if (st.btn >> B_SAVE & 1u) hint("White keys 1-8:", "keep the project there");
    else if (st.btn >> B_LFO & 1u && cur_el() >= 0) hint("Turn a knob:", "it moves by itself");
    else if (st.btn >> B_FX & 1u && st.fx_used && cur_el() != E_FX) hint("White keys 1-10:", "an effect on, off");
    else return 0;
    return 1;
}
static int strcmp_(const char *a, const char *b) { while (*a && *a == *b) a++, b++; return *a != *b; }
static void element(uint32_t now)
{
    int t = cur_t(), el = cur_el(), k, nl = nlay(t, el);
    const uint8_t *y = sg.t[st.trk].y;
    int eq3 = t < TG && el == E_FX && y[Y_FX] == F_EQ;
    char b[24];
    const char *n = dev_in(&sg, t, el)->name, *r = 0;
    if (st.lfo) {
        int p = kp(t, el, st.tgt);
        const pd_t *q;
        lfo_t *l;
        if (p < 0)
            return;
        q = pd_in(&sg, t, p);
        l = lfo_of(t, p);
        title("LFO", 0, VIOLET, 0, 0, 1);
        if (seen(40, 60)) {
            int32_t x1 = 226 - text_w(&FONT_B, q->name);
            txt(x1, 42, &FONT_B, q->name, VIOLET);
            box(44, 50, x1 - 52, 1, VIOLET);
            for (k = 0; k < 4; k++)
                box(x1 - 9 + k, 47 + k, 1, 7 - 2 * k, VIOLET);
        }
        if (!hints(now))
            part_pic(now);
        val_txt(el == E_FX, q, shown(t, p), b);
        knob4(0, "Knob", q->name, unit(q, (float)*val_of(&sg, t, p)), zero_at(q), t == TG ? ORANGE : ac);
        if (l && seen(180, 222))
            moving(30, 200, q, t, p);
        b[0] = 0;
        if (!l) {
            knob4(1, "Speed", "-", 0.0f, 0.0f, th->ring);
            knob4(2, "Depth", "Off", 0.0f, 0.0f, VIOLET);
            knob4(3, "Shape", "-", 0.0f, 0.0f, th->ring);
            return;
        }
        if (l->rate >= LSYNC) cat(b, SY_N[clamp(l->rate - LSYNC, 0, NSYNC - 1)]);
        else cath(b, 0.04f * fm_exp2f((float)l->rate / 95.0f * 8.6f));
        knob4(1, "Speed", b, (float)l->rate / (float)(LSYNC + NSYNC - 1), 0.0f, VIOLET);
        b[0] = 0;
        catu(b, ((uint32_t)l->dep * 100u + 63u) / 127u);
        cat(b, " %");
        knob4(2, "Depth", b, (float)l->dep / 127.0f, 0.0f, VIOLET);
        knob4(3, "Shape", LS_N[l->shp % NLS], (float)l->shp / (float)(NLS - 1), 0.0f, VIOLET);
        return;
    }
    if (t < TG) {
        if (el == E_SND) { n = snd_name(t); r = !dr(t) ? DI[y[Y_INS] % NIT].name : 0; }
        if (el == E_FILT) n = FT_N[y[Y_FT] % NFT];
        if (el == E_FX) r = fx_on(&sg.t[t]) >> (y[Y_FX] - 1) & 1u ? "on" : "off";
        if (eq3) n = (const char *const[3]){"EQ Low", "EQ Mid", "EQ High"}[clamp(st.lay, 0, 2)];
        if (el == E_SIDE) { n = sg.t[t].src < 2 ? "Kick" : tname(clamp(sg.t[t].src - 2, 0, NT - 1)); r = "pushes it down"; }
        if (el == E_ARP) { r = y[Y_ARP] ? "ARP: on" : "ARP: off"; n = !dr(t) ? CH_N[y[Y_CHORD] % NCHORD] : "Roll"; }
    }
    title(n, r, ac, t < TG && el != E_MIX && el != E_ENV && (!dr(t) || el != E_ARP), st.lay, nl);
    if (el == E_FX && t < TG && seen(60, 80))
        fx_strip();
    if (!hints(now))
        part_pic(now);
    if (!seen(160, 240))
        return;
    for (k = 0; k < 4; k++) {
        static const char *const EL_[4] = {"Shape", "Freq", "Gain", "Q"};
        int i = st.lay * 4 + k, p = kp(t, el, i);
        const pd_t *q;
        float v;
        if (t < TG && el == E_SND && i < 3) {          /* what the track is, and its sound */
            int ty = st.busy && st.op == OP_SND && st.op_t == t ? st.op_arg >> 8 : type_in(&sg, t), a = 0, m = 0, s = sg.t[t].snd;
            if (k == 0) knob4(0, "Type", TY_N[ty], (float)ty / (float)(NTY - 1), 0.0f, ac);
            if (k == 1) {
                a = snd_pos(ty, s, &m);
                b[0] = 0;
                catu(b, (uint32_t)a + 1u); cat(b, " of "); catu(b, (uint32_t)m);
                knob4(1, dr(t) ? "Kit" : "Sound", b, (float)a / (float)(m > 1 ? m - 1 : 1), 0.0f, ac);
            }
            if (k == 2 && !dr(t)) {
                b[0] = 0;
                cats(b, sg.t[t].oct);
                knob4(2, "Octave", b, (float)(sg.t[t].oct + 3) / 6.0f, 0.5f, ac);
            }
            continue;
        }
        if (!dr(t) && t < TG && el == E_MIX && i == 5)
            knob4(k, "Voices", MO_N[y[Y_MODE] % 3], (float)(y[Y_MODE] % 3) * 0.5f, 0.0f, ac);
        if (p < 0)
            continue;
        q = pd_in(&sg, t, p);
        v = (float)*val_of(&sg, t, p);
        val_txt(el == E_FX, q, v, b);
        if (eq3 && k == 2 && (sg.t[t].p[P_EQT + st.lay] < EQ_LSHELF || sg.t[t].p[P_EQT + st.lay] == EQ_NOTCH || sg.t[t].p[P_EQT + st.lay] == EQ_HCUT))
            b[0] = '-', b[1] = 0;                      /* a cut has no gain */
        if (i == st.tgt)                               /* the one LFO would take */
            box(12 + 60 * k, 235, 36, 2, VIOLET);
        knob4(k, eq3 ? EL_[k] : q->name, b, unit(q, v), zero_at(q), t == TG ? ORANGE : ac);
        if (lfo_of(t, p))
            moving(30 + 60 * k, 200, q, t, p);
    }
}
static void clip_thumb(int32_t x, int32_t y, int32_t w, int32_t h, int t, int c, uint16_t col)
{
    int i, n = sg.nev[t][c], lo = 127, hi = 0, syn = !dr(t);
    float k = (float)w / (float)bar_ticks(sg.bars[t][c]);
    if (!seen(y, y + h))
        return;
    for (i = 0; i < n; i++) {
        int m = syn ? (int)sev[t][c][i].note : ((int)sev[t][c][i].note - 36) & 7;
        lo = m < lo ? m : lo;
        hi = m > hi ? m : hi;
    }
    for (i = 0; i < n; i++) {
        ev_t e = sev[t][c][i];
        int m = syn ? (int)e.note : ((int)e.note - 36) & 7;
        int32_t a = (int32_t)((float)e.at * k), b = (int32_t)((float)(syn ? e.len * 3u : 12u) * k);
        if (a < w && e.at < bar_ticks(sg.bars[t][c]))
            box(x + a, y + h - 2 - (hi > lo ? (m - lo) * (h - 2) / (hi - lo) : (h - 2) / 2), b < 1 ? 1 : a + b > w ? w - a : b, 2, col);
    }
}
static void tip(int32_t x, int32_t y, uint16_t c)                       /* a small arrow that points right, its tip at x, y */
{
    int i;
    for (i = 0; i < 6; i++)
        box(x - i, y - i * 4 / 5, 1, 1 + 2 * (i * 4 / 5), c);
}
static float top_[NT];                   /* the highest each has been lately */
static void meter(int32_t x, int32_t w, int t, int mu, int lfo)        /* what the track gives, bottom to top, and its level's handle on it */
{
    int32_t y0 = 147, h = 69, i, on = mu ? 0 : (int32_t)(loud(t) * (float)h / 3.0f + 0.5f), hold = mu ? 0 : (int32_t)(top_[t] * (float)h / 3.0f + 0.5f), y;
    box(x, y0, w, h, th->disp);
    for (i = 0; i < h / 3; i++)                        /* a stack of small bars */
        box(x + 1, y0 + h - 3 - i * 3, w - 2, 2, i < on || (i && i == hold - 1) ? i > 20 ? RED : i > 17 ? ORANGE == TC[t] ? RGB(255, 220, 90) : ORANGE : TC[t] : RGB(62, 62, 62));
    y = y0 + h - 1 - (int32_t)((float)sg.t[t].p[P_LEV] / 127.0f * (float)(h - 1) + 0.5f);
    box(x, y, w, 1, RGB(255, 255, 255));
    tip(x - 2, y, th->ink);
    if (lfo) {
        y = y0 + h - 1 - (int32_t)(unit(pd_in(&sg, t, P_LEV), shown(t, P_LEV)) * (float)(h - 1) + 0.5f);
        box(x, y, w, 2, VIOLET);
        tip(x - 2, y, VIOLET);
    }
}
static void armed_pic(int32_t x, int32_t y, int on, int rec)           /* the track the keys play and REC records */
{
    rbox(x, y, 25, 17, on ? BLACK : th->title);
    disc((float)x + 12.0f, (float)y + 8.0f, 5.0f, on ? RED : th->dim, on ? 1.0f : 0.55f);
    if (!on || rec)                                    /* a ring; filled when it is this one */
        disc((float)x + 12.0f, (float)y + 8.0f, on ? 2.0f : 3.4f, on ? RGB(255, 255, 255) : th->title, 1.0f);
}
static void heard_pic(int32_t x, int32_t y, int m, int off)            /* a loudspeaker: heard, crossed out, or the only one */
{
    uint16_t bg = m == 1 ? RGB(255, 200, 40) : m == 2 ? RGB(60, 150, 255) : th->title, c = m ? BLACK : off ? th->dim : th->ink;
    int i;
    rbox(x, y, 25, 17, bg);
    if (m == 2) {
        txc(x + 13, y + 1, &FONT_S, "S", BLACK);
        return;
    }
    box(x + 5, y + 6, 3, 5, c);
    for (i = 0; i < 5; i++)
        box(x + 8 + i, y + 6 - i, 1, 5 + 2 * i, c);
    if (m == 1)
        for (i = 0; i < 6; i++) {
            box(x + 15 + i, y + 5 + i, 2, 2, c);
            box(x + 15 + i, y + 10 - i, 2, 2, c);
        }
    else if (!off) {
        box(x + 15, y + 6, 1, 5, c);
        box(x + 18, y + 4, 1, 9, c);
    }
}
static void home(uint32_t now)           /* the four tracks side by side, their clips under each other */
{
    static const char *const MX[4] = {"Level", "Echo", "Reverb", "Side"};
    static const uint8_t P[4] = {P_LEV, P_ECHO, P_VERB, P_SIDE};
    int t, c, keys = (st.btn >> B_HOME & 1u) && now - st.btn_at > 280u, sel = (st.btn >> B_SEL & 1u) && now - st.btn_at > 280u, blink = (int)(now >> 7 & 1u);
    static uint32_t was;
    char b[8];
    for (t = 0; t < NT && now != was; t++) {
        float f = loud(t), d = top_[t] - 0.0005f * (float)(now - was > 200u ? 200u : now - was);
        top_[t] = f > d ? f : d;
    }
    was = now;
    for (t = 0; t < NT; t++) {
        int32_t x = 2 + 59 * t, mu = silent(t), on = t == st.trk;
        uint16_t col = mu ? th->ring : TC[t];
        rbox(x, 21, 58, 217, on ? th->sel : th->panel);
        rbox(x, 21, 58, 18, col);                      /* its name; the keys play the one that is lit whole */
        if (!on)
            rbox(x + 2, 23, 54, 14, th->panel);
        txc(x + 29, 22, !on ? (text_w(&FONT_S, tname(t)) < 54 ? &FONT_S : &FONT_XS) : text_w(&FONT_B, tname(t)) < 54 ? &FONT_B : text_w(&FONT_S, tname(t)) < 54 ? &FONT_S : &FONT_XS, tname(t), on ? BLACK : mu ? th->dim : th->ink);
        for (c = 0; c < NCL; c++) {
            int32_t y = 43 + c * 25, now_c = sg.clip[t] == c, q = o_q[t] == c, n = sg.nev[t][c];
            uint16_t bg = now_c ? col : n ? th->title : th->panel;
            if (!seen(y, y + 24))
                continue;
            if (q && blink)
                bg = TC[t];
            if (!n && !now_c && !q) {
                frame(x + 3, y, 52, 22, th->line);
            } else {
                rbox(x + 3, y, 52, 22, bg);
                clip_thumb(x + 7, y + 4, 44, 14, t, c, now_c || (q && blink) ? BLACK : th->dim);
            }
            if (now_c && o_run && n) {                 /* where it is */
                uint32_t l = clip_len(t);
                box(x + 7 + (int32_t)((float)(o_clk % l) / (float)l * 44.0f), y + 1, 2, 20, RGB(255, 255, 255));
            }
            if (now_c && !n && on && !keys)
                txc(x + 29, y + 4, &FONT_XS, o_rec ? "play..." : "REC", BLACK);
            if (keys) {                                /* which key starts it */
                b[0] = 0;
                catu(b, (uint32_t)(t * 4 + c + 1));
                rbox(x + 17, y + 3, 24, 16, th->ink);
                txc(x + 29, y + 3, &FONT_S, b, th->panel);
            }
        }
        if (sel) {
            b[0] = 0;
            catu(b, (uint32_t)t + 1u);
            rbox(x + 5, 74, 48, 34, th->ink);
            txc(x + 29, 75, &FONT_S, b, th->panel);
            txc(x + 29, 91, &FONT_XS, (const char *const[3]){"mute", "solo", "all"}[sg.t[t].y[Y_MUTE] % 3], th->panel);
        }
        if (seen(144, 238)) {
            int p = P[st.hmix], big = !st.hmix, cx = big ? x + 17 : x + 20;
            const pd_t *q = pd_in(&sg, t, p);
            float v = (float)sg.t[t].p[p];
            meter(big ? x + 40 : x + 46, big ? 15 : 9, t, mu, big && lfo_of(t, p));
            if (big) fit(cx, 164, 29, MX[0], th->dim);
            else txc(cx, 145, &FONT_XS, MX[st.hmix], th->dim);
            if (!big) {
                knob(cx, 180, unit(q, v), 0.0f, col, th->ring, th->ink);
                if (lfo_of(t, p))
                    moving(cx, 180, q, t, p);
            }
            b[0] = 0;
            catu(b, (uint32_t)(v * 100.0f / 127.0f + 0.5f));
            txc(cx, big ? 180 : 201, &FONT_S, b, th->ink);
            armed_pic(x + 3, 219, on, on && o_rec);
            heard_pic(x + 30, 219, sg.t[t].y[Y_MUTE] % 3, mu);
        }
    }
}
static void note_name(char *b, int n) { cat(b, NO_N[n % 12]); catu(b, (uint32_t)(n / 12 - 1 < 0 ? 0 : n / 12 - 1)); }
static void seq(uint32_t now)            /* the clip. The drums: sixteen steps under it, the white keys. The others: where the next note goes */
{
    static const char *const LN[8] = {"Kick", "Snare", "Clap", "Hat", "Open", "Tom", "Rim", "Perc"}, *const BN[5] = {"1/4", "1/2", "1", "2", "4"};
    int t = st.trk, syn = !drm(), c = sg.clip[t] & 3, i, n = sg.nev[t][c], lo = 127, hi = 0, ns = (int)clip_len(t) - st.bar * 384, nb = nbars(), r, at0 = st.bar * 384, g = grid(), sb = spb();
    char b[24] = "Bar ", d[16] = "";
    uint32_t len = clip_len(t), pos = o_clk % len;
    float ry;
    catu(b, (uint32_t)st.bar + 1u);
    cat(b, " of ");
    catu(b, (uint32_t)nb);
    title(b, o_rec == 1 ? "Recording" : o_rec ? "Play to start" : syn ? "A key: a note" : "White keys: steps", o_rec ? RED : ac, nb > 1, 0, 1);
    if (seen(DY, DY + DH) && !hints(now)) {
        int32_t H = syn ? DH - 2 : DH - 24, X = syn ? DX + 20 : DX + 4, W = syn ? 208 : 224;          /* the keyboard on its left */
        for (i = 0; i < n; i++) {
            int m = syn ? (int)sev[t][c][i].note : ((int)sev[t][c][i].note - 36) & 15;
            lo = m < lo ? m : lo;
            hi = m > hi ? m : hi;
        }
        if (syn && !n) lo = hi = st.note;
        if (hi - lo < 11) { lo -= (11 - hi + lo) / 2; hi = lo + 11; }
        ry = (float)(H - 8) / (float)(hi - lo);
        if (syn) {
            uint32_t lit[4] = {0, 0, 0, 0};
            int m;
            for (i = 0; i < (int)NKEYS; i++)           /* the keys down, and what the clip plays */
                if (st.knote[i] && st.ktrk[i] == t)
                    lit[st.knote[i] >> 5 & 3] |= 1u << (st.knote[i] & 31u);
            for (i = 0; o_run && i < n; i++) {
                ev_t e = sev[t][c][i];
                if ((pos + len - e.at % len) % len < (uint32_t)e.len * 3u)
                    lit[e.note >> 5] |= 1u << (e.note & 31u);
            }
            for (m = hi + 1; m >= lo - 1; m--) {       /* a row a note */
                float mid = (float)DY + 4.5f + (float)(hi - m) * ry;
                int32_t y0 = (int32_t)(mid - ry * 0.5f), y1 = (int32_t)(mid + ry * 0.5f);
                int o = (m + 120) % 12, bk = 0x54A >> o & 1, l = m >= 0 && m < 128 && (lit[m >> 5] >> (m & 31) & 1u);
                y0 = y0 < DY ? DY : y0;
                y1 = y1 > DY + H ? DY + H : y1;
                if (y1 <= y0)
                    continue;
                box(DX + 2, y0, 17, y1 - y0, l && !bk ? ac : RGB(225, 225, 225));
                if (bk) {
                    box(DX + 2, y0, 11, y1 - y0, l ? ac : RGB(24, 24, 24));
                    box(X + 1, y0, W, y1 - y0, RGB(24, 24, 24));
                    if (ry > 3.0f)
                        box(DX + 13, (y0 + y1) / 2, 6, 1, RGB(120, 120, 120));
                } else if ((o == 4 || o == 11) && ry > 3.0f && y0 > DY)
                    box(DX + 2, y0, 17, 1, RGB(120, 120, 120));
            }
        }
        for (r = syn && tern() && st.len == 16 ? 16 : g, i = 0; i <= 384; i += r)
            box(X + i * W / 384, DY, 1, H, i % 96 ? th->grid : RGB(92, 92, 92));
        if (ns < 384)                                  /* past its end */
            box(X + 1 + ns * W / 384, DY, (384 - ns) * W / 384, H, RGB(70, 70, 70));
        if (syn && !o_rec) {                             /* K1 stands here */
            int a = cursor() - at0, z = a + st.len, s = a * W / 384;
            z = z > ns ? ns : z;
            box(X + 1 + s, DY, (z > 384 ? 384 : z) * W / 384 - s - 1, H, mix16(th->disp, ac, 7));
            box(X + 1 + s, DY, 2, H, ac);             /* as long as the next note */
            for (i = 0; i < 4; i++)
                box(X - 1 + s + i, DY + H - 5 + i, 7 - 2 * i > 0 ? 7 - 2 * i : 1, 1, RGB(255, 255, 255));
        }
        for (i = 0; i < n; i++) {                      /* the bar shown */
            ev_t e = sev[t][c][i];
            int m = syn ? (int)e.note : ((int)e.note - 36) & 15, at = (int)e.at - at0, w = syn ? (int)e.len * 3 * W / 384 : 13, x = at * W / 384, h = ry > 6.0f ? 5 : 3, k;
            int32_t y = DY + 2 + (int32_t)((float)(hi - m) * ry);
            uint16_t col = !syn && m != st.lane ? RGB(120, 120, 120) : mix16(RGB(90, 90, 90), ac, 12u + (uint32_t)e.vel * 2u / 3u);
            if (e.at >= len || at + (syn ? (int)e.len * 3 : 24) <= 0 || at >= 384)
                continue;
            if (!syn && e.len >= 256u && (r = (int)(e.len & 15u)) > 1) {          /* a roll: its hits */
                for (k = 0; k < r; k++)
                    box(X + 1 + x + k * (e.len & 16u ? 18 : 13) / r, y - 1, r > 4 ? 1 : 2, h + 2, col);
                continue;
            }
            if (x < 0) { w += x; x = 0; }
            if (x + w > W) w = W - x;
            box(X + 1 + x, y, w < 4 ? 4 : w - 1, h, col);
        }
        if (o_run && (int)(pos / 384u) == st.bar)
            box(X + (int32_t)(pos % 384u) * W / 384, DY, 1, H, o_rec ? RED : RGB(255, 255, 255));
        for (i = 0; !syn && i < sb; i++) {               /* the keys */
            int s = st.bar * sb + i, on = step_n(s) > 0, here = o_run && (int)pos / g == s, x = i * 224 / sb, w = (i + 1) * 224 / sb - x;
            if (i * g >= ns)
                break;
            r = roll_of(s);
            if (s == st.at)
                rbox(DX + 4 + x, DY + H + 1, w + 1, 21, RGB(255, 255, 255));
            rbox(DX + 5 + x, DY + H + 2, w - 1, 19, on ? (here ? RGB(255, 255, 255) : ac) : here ? RGB(150, 150, 150) : i % (sb / 4) ? RGB(62, 62, 62) : RGB(88, 88, 88));
            if (r > 1) {
                d[0] = 0;
                catu(d, (uint32_t)r);
                txc(DX + 4 + x + w / 2, DY + H + 5, &FONT_XS, d, BLACK);
            }
        }
    }
    b[0] = 0;
    if (syn) {                                           /* bar, beat, sixteenth */
        int s = cursor(), q = s % 96, f = q % 24;      /* a third of a beat: T; half of one: + */
        catu(b, (uint32_t)(s / 384) + 1u); cat(b, "."); catu(b, (uint32_t)(s / 96 % 4) + 1u); cat(b, "."); catu(b, (uint32_t)(!f ? q / 24 : q / 32) + 1u);
        cat(b, !f ? "" : q % 32 ? "T+" : "T");
        s = s * 100 / (int)clip_len(t);
        knob4(0, "Start", b, (float)s / 100.0f, 0.0f, ac);
        knob4(1, "Length", LEN_N[len_i()], (float)len_i() / (float)(NLEN - 1), 0.0f, ac);
    } else {
        cat(b, LN[st.lane & 7]);
        cat(b, st.lane > 7 ? " 2" : "");
        knob4(0, "Drum", b, (float)st.lane / 15.0f, 0.0f, ac);
        r = roll_of(st.at);
        b[0] = 0;
        if (r > 1) { cat(b, "x"); catu(b, (uint32_t)r); }
        else cat(b, "Off");
        for (i = 0; i < 5 && ROLL[i] < r; i++) ;
        if (!r || st.btn >> B_SEQ & 1u) knob4(1, "Grid", tern() ? "1/8T" : "1/16", (float)tern(), 0.0f, ac);
        else knob4(1, "Roll", b, (float)i / 5.0f, 0.0f, ac);
    }
    b[0] = 0;
    catu(b, ((uint32_t)st.vel * 100u + 63u) / 127u);
    cat(b, " %");
    knob4(2, "Force", b, (float)st.vel / 127.0f, 0.0f, ac);
    knob4(3, "Bars", BN[bars_i()], (float)bars_i() * 0.25f, 0.0f, ac);
}
static void global(uint32_t now)
{
    char t[12] = "";
    if (!st.gpg) { cat(t, "CPU "); catu(t, plat_cpu_pct()); cat(t, " %"); }
    if (st.gpg == 4) {
        title("Output", !plat_usb_alive() ? "No computer" : plat_usb_audio_rec() ? "Listening" : "Connected", ORANGE, 0, 0, 1);
        if (!hints(now))
            part_pic(now);
        knob4(0, "Sound", set.out == OUT_SPK ? "Speaker" : set.out == OUT_USB ? "USB" : "Both", set.out == OUT_SPK ? 0.0f : set.out == OUT_USB ? 1.0f : 0.5f, 0.0f, ORANGE);
        return;
    }
    title(st.gpg ? "Key" : "Master", st.gpg ? 0 : t, ORANGE, 0, 0, 1);
    if (!hints(now))
        part_pic(now);
    if (st.gpg) {
        knob4(0, "Key", NO_N[sg.key % 12], (float)sg.key / 11.0f, 0.0f, ORANGE);
        knob4(1, "Scale", SC_N[sg.scale % NSCALE], (float)sg.scale / (float)(NSCALE - 1), 0.0f, ORANGE);
        knob4(2, "Click", set.noclick ? "Off" : "Auto", set.noclick ? 0.0f : 1.0f, 0.0f, ORANGE);
        knob4(3, "Look", TH_N[set.theme % 3], (float)set.theme * 0.5f, 0.0f, ORANGE);
        return;
    }
    t[0] = 0;
    catu(t, sg.bpm);
    knob4(0, "Tempo", t, (float)(sg.bpm - 40) / 180.0f, 0.0f, ORANGE);
    t[0] = 0;
    catu(t, ((uint32_t)sg.swing * 100u + 63u) / 127u);
    cat(t, " %");
    knob4(1, "Swing", t, (float)sg.swing / 127.0f, 0.0f, ORANGE);
    t[0] = 0;
    catu(t, ((uint32_t)sg.gain * 100u + 63u) / 127u);
    cat(t, " %");
    knob4(2, "Volume", t, (float)sg.gain / 127.0f, 0.0f, ORANGE);
    t[0] = 0;
    catu(t, ((uint32_t)sg.g[G_GLUE] * 100u + 63u) / 127u);
    cat(t, " %");
    knob4(3, "Glue", t, (float)sg.g[G_GLUE] / 127.0f, 0.0f, ORANGE);
}
static void songs_page(void)
{
    int i;
    char t[40];
    rbox(2, 20, 236, 218, th->panel);
    for (i = 0; i < NUSER; i++) {
        int32_t y = 24 + i * 23, on = st.slot == i;
        uint16_t c = on ? BLACK : th->ink;
        if (!seen(y, y + 22))
            continue;
        rbox(5, y, 230, 21, on ? ORANGE : st.used[i] ? th->sel : mix16(th->panel, th->title, 16));
        t[0] = 0;
        catu(t, (uint32_t)i + 1u);
        txt(12, y + 3, &FONT_B, t, on ? BLACK : th->dim);
        t[0] = 0;
        if (st.used[i]) {
            catu(t, st.info[i].bpm); cat(t, " BPM, ");
            if (st.info[i].scale) { cat(t, NO_N[st.info[i].key]); cat(t, " "); cat(t, SC_N[st.info[i].scale]); cat(t, ", "); }
            catu(t, st.info[i].clips); cat(t, st.info[i].clips == 1 ? " clip" : " clips");
        } else
            cat(t, on ? "new, not kept yet" : "empty: start a new one");
        txt(30, y + 3, &FONT_S, t, st.used[i] || on ? c : th->ring);
        if (on && st.dirty && st.used[i])
            txr(230, y + 5, &FONT_XS, "changed", c);
    }
    txc(120, 212, &FONT_XS, "White key 1-8: open it", th->dim);
    txc(120, 224, &FONT_XS, "SAVE held + white key: keep it there", th->dim);
}

#include "logo.h"
#define LOGO_MS 1400u                    /* how long after the start it stays, unless something is touched */
#define LOGO_BG RGB(8, 9, 16)            /* the site's: a warm white on near black, whatever the look chosen is */
#define LOGO_INK RGB(244, 239, 228)
void app_splash(void)                    /* the logo, drawn by hand */
{
    const uint8_t *p = LOGO;
    int32_t x = 0, y = 0, b;
    uint32_t n = 0, v = 0;
    for (b = 0; b < 4; b++) {
        cv_begin(240, 60, LOGO_BG);
        while (y < LOGO_H && y + (240 - LOGO_H) / 2 < (b + 1) * 60) {
            if (!n) {
                v = *p >> 4;
                n = (*p++ & 15u) + 1u;
            }
            if (v)
                cv_px[(uint32_t)(y + (240 - LOGO_H) / 2 - b * 60) * 240u + (uint32_t)(x + (240 - LOGO_W) / 2)] = swap16(mix16(LOGO_BG, LOGO_INK, v * 32u / 15u));
            n--;
            if (++x == LOGO_W) {
                x = 0;
                y++;
            }
        }
        cv_blit(0, 60u * (uint32_t)b);
    }
}

static void ui_before(uint32_t now)
{
    int i;
    th = &TH[set.theme % 3];
    ac = st.view == V_GLO ? ORANGE : TC[st.trk];
    eng_all = st.view == V_HOME || st.view == V_GLO;
    DY = st.view == V_EL && st.el == E_FX && !st.lfo ? 80 : 60;
    DH = 162 - DY;
    if (st.view == V_EL || st.view == V_GLO)
        picture();
    i = st.view == V_EL && st.el == E_FX && !st.lfo && sg.t[st.trk].y[Y_FX] == F_EQ;
    if (i && eng_spec)
        spectrum(now);
    else
        wipe(sp_, sizeof sp_);
    eng_spec = i;
}
static void ui_scene(uint32_t now)
{
    top_bar(now);
    if (st.view == V_HOME) {
        home(now);
        return;
    }
    if (st.view == V_SONGS) {
        songs_page();
        return;
    }
    rows(now);
    if (!seen(38, 240))
        return;
    if (st.view == V_SEQ) seq(now);
    else if (cur_el() >= 0) element(now);
    else global(now);
}
