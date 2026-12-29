/* SPDX-License-Identifier: MPL-2.0
 * Built on fm1-base (Copyright (C) 2026 Charles Vestal), MPL-2.0. */
/* The effects: ten a track, each on or off, with its own memory. L, R in place, n = BK. */
#include "util.h"

const uint16_t RATE_T[NRATE] = {384, 192, 96, 48, 32, 24, 16, 12};
const uint16_t SYNC_T[NSYNC] = {1536, 768, 384, 192, 144, 96, 64, 72, 48, 32, 24, 16, 12};
static uint32_t frng = 991u;

#define CN 1024u
#define RN 1024u
typedef struct {
    struct { float s[2][4], env, f; } af;
    struct { float s[2][3][2]; } eq;
    struct { float up[2][8], dn[2][8], x[2], y[2], t[2], g, comp, seen, mix; int sh; } sa;
    struct { float h[2], t, per; } cr;
    struct { float e, g; } co;
    struct { float g[2]; } pa;
    struct { uint32_t w; float ph, d[2][2]; } ch;
    struct { float z[2][6], fb[2], ph, a[2]; } pr_;
    struct { uint32_t w, k, cyc, start, len; int state; float pos, rate, wet, left, fade, in[2], o[2]; int rep; } br;
    struct { uint32_t w; float lp[4], t[4], dc[4]; } rs;
} st_t;
PLAT_SPARE static st_t S_[NT];
PLAT_POOL static struct { int16_t c[2][CN], s[4][RN]; } M_[NT];
#define af (S->af)
#define eq (S->eq)
#define sa (S->sa)
#define cr (S->cr)
#define co (S->co)
#define pa (S->pa)
#define ch (S->ch)
#define pr_ (S->pr_)
#define br (S->br)
#define rs (S->rs)

static void zero(void *p, uint32_t n)
{
    uint32_t *q = (uint32_t *)p, i;
    for (i = 0; i < n / 4u; i++)
        q[i] = 0;
}
#define Z(x) zero(&(x), sizeof(x))
/* where the clock is in a cycle of t ticks: 0..1, and how many went by */
static float clk_phase(uint32_t t, uint32_t *cyc)
{
    if (cyc)
        *cyc = eng_clk / t;
    return ((float)(eng_clk % t) + eng_clkf) / (float)t;
}

/* ------------------------------------------------------------ filter --- */
static void fx_filter(st_t *S, const float *v, float *L, float *R, uint32_t n, int slot)
{
    uint32_t i, j;
    int ty = ki(v[4], NFT), c;
    float res = k7(v[1]), dr = 1.0f + 7.0f * k7(v[2]) * k7(v[2]), dg = 1.0f / fm_sqrtf(dr), fo = kb(v[3]) * 6.0f, base = k7(v[0]) * 10.0f, pk = 0.0f;
    for (j = 0; j < n; j++)
        pk = fm_maxf(pk, fm_fabsf(L[j] + R[j]) * 0.5f);
    af.env += (pk - af.env) * (pk > af.env ? 0.25f : 0.02f);
    for (i = 0; i < n; i += CTL) {
        float f, g, k, a1, a2, a3, c1, c2, c3;
        f = fm_clampf(base + fo * fm_minf(1.0f, af.env * 2.5f), 0.0f, 9.9f);
        af.f = af.f <= 0.0f ? f : af.f + (f - af.f) * 0.3f;
        g = fm_tanf(FM_PI * fm_minf(20.0f * fm_exp2f(af.f), 19000.0f) / SR);
        k = 2.0f - 1.9f * res * (ty == FT_LP24 ? 0.95f : 1.0f);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        c1 = 1.0f / (1.0f + g * (g + 1.55f)); c2 = g * c1; c3 = g * c2;
        for (c = 0; c < 2; c++) {
            float *x = (c ? R : L) + i, *s = af.s[c], s0 = s[0], s1 = s[1], s2 = s[2], s3 = s[3];
            for (j = 0; j < CTL; j++) {
                float in = x[j], v1, v2, v3;
                if (dr > 1.01f)
                    in = satf(in * dr) * dg;
                v3 = in - s1; v1 = a1 * s0 + a2 * v3; v2 = s1 + a2 * s0 + a3 * v3;
                s0 = 2.0f * v1 - s0; s1 = 2.0f * v2 - s1;
                if (ty == FT_LP24) {
                    v3 = v2 - s3; v1 = c1 * s2 + c2 * v3; v2 = s3 + c2 * s2 + c3 * v3;
                    s2 = 2.0f * v1 - s2; s3 = 2.0f * v2 - s3;
                    x[j] = v2;
                } else
                    x[j] = ty == FT_LP12 ? v2 : ty == FT_BP ? v1 * (0.6f + k) : ty == FT_HP ? in - k * v1 - v2 : in - k * v1;
            }
            s[0] = fm_flush(fm_clampf(s0, -8.0f, 8.0f)); s[1] = fm_flush(fm_clampf(s1, -8.0f, 8.0f));
            s[2] = fm_flush(fm_clampf(s2, -8.0f, 8.0f)); s[3] = fm_flush(fm_clampf(s3, -8.0f, 8.0f));
        }
    }
    o_fx[slot][F_FILTER] = af.f;
}

/* ------------------------------------------------------------ eq: three bands, each a cut, a shelf, a bell or a notch --- */
/* v: the EQ's eight knobs, w: the four others. m: what is left of the sound, its band, its lows */
static int eq_band(const float *v, const float *w, int b, float *hz, float *k, float *m)
{
    static const uint8_t F[3] = {4, 3, 5};
    int ty = ki(w[1 + b], 8);
    float a = fm_exp2f((v[b] - 64.0f) * (15.0f / 63.0f / 12.0412f)), q = 0.35f * fm_exp2f(k7(b == 2 ? w[0] : v[6 + b]) * 5.2f);          /* a: the root of the gain */
    *hz = hz7(v[F[b]]);
    *k = 1.0f / q;
    m[0] = 1.0f;
    m[1] = m[2] = 0.0f;
    switch (ty) {
    case EQ_LCUT: m[1] = -*k; m[2] = -1.0f; return 1;
    case EQ_HCUT: m[0] = 0.0f; m[2] = 1.0f; return 1;
    case EQ_NOTCH: m[1] = -*k; return 1;
    case EQ_BELL: *k /= a; m[1] = *k * (a * a - 1.0f); break;
    case EQ_LSHELF: *hz /= fm_sqrtf(a); m[1] = *k * (a - 1.0f); m[2] = a * a - 1.0f; break;
    case EQ_HSHELF: *hz *= fm_sqrtf(a); m[0] = a * a; m[1] = *k * (1.0f - a) * a; m[2] = 1.0f - a * a; break;
    default: return 0;
    }
    return fm_fabsf(v[b] - 64.0f) > 0.05f;
}
float eq_db(const float *v, const float *w, int b, float f)      /* what a band does at f, in decibels */
{
    float hz, k, m[3], x, d, re, im;
    if (!eq_band(v, w, b, &hz, &k, m))
        return 0.0f;
    x = f / hz;
    d = 1.0f - x * x;
    re = m[0] * d + m[2];
    im = x * (m[0] * k + m[1]);
    return 3.0103f * fm_log2f((re * re + im * im) / (d * d + k * k * x * x + 1e-9f) + 1e-7f);
}
static void fx_eq(st_t *S, const float *v, const float *w, float *L, float *R, uint32_t n)
{
    int b, c;
    uint32_t j;
    for (b = 0; b < 3; b++) {
        float hz, k, m[3], g, a1, a2, a3;
        if (!eq_band(v, w, b, &hz, &k, m)) {
            Z(eq.s[0][b]); Z(eq.s[1][b]);
            continue;
        }
        g = fm_tanf(FM_PI * fm_minf(hz, 20000.0f) / SR);
        a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2;
        for (c = 0; c < 2; c++) {
            float *x = c ? R : L, s0 = eq.s[c][b][0], s1 = eq.s[c][b][1];
            for (j = 0; j < n; j++) {
                float in = x[j], v3 = in - s1, v1 = a1 * s0 + a2 * v3, v2 = s1 + a2 * s0 + a3 * v3;
                s0 = 2.0f * v1 - s0;
                s1 = 2.0f * v2 - s1;
                x[j] = m[0] * in + m[1] * v1 + m[2] * v2;
            }
            eq.s[c][b][0] = fm_flush(fm_clampf(s0, -40.0f, 40.0f));
            eq.s[c][b][1] = fm_flush(fm_clampf(s1, -40.0f, 40.0f));
        }
    }
}

/* ------------------------------------------------------------ saturator, at twice the rate --- */
static inline float shape(int sh, float x, float bias)
{
    switch (sh) {
    case 0: return satf(x);
    case 1: return satf(x + bias) - satf(bias);
    case 2: return fm_clampf(x, -1.0f, 1.0f);
    case 3: { float q = x * 0.25f + 0.25f; q -= fm_floorf(q); return q < 0.5f ? 4.0f * q - 1.0f : 3.0f - 4.0f * q; }
    default: return fm_sinf(x * 1.5708f);
    }
}
float fx_curve(int type, float drive, float x) { return shape(type, x * fm_exp2f(6.0f * drive), 0.7f); }
static inline float ap(float x, float c, float *m) { float y = c * (x - m[1]) + m[0]; m[0] = x; m[1] = y; return y; }
#define HB0 0.0798664262f
#define HB1 0.2838293449f
#define HB2 0.5453536511f
#define HB3 0.8344118915f
static void fx_sat(st_t *S, const float *v, float *L, float *R, uint32_t n, int slot)
{
    float dv = k7(v[0]), tone = kb(v[2]), mix = k7(v[3]), pre = tone * 2.2f, m, dm, g;
    int sh = ki(v[1], 5), c;
    uint32_t j;
    if (sa.seen != dv || sa.sh != sh) {                /* as loud as what came in, whatever the drive */
        float s = 0.0f, d = 0.0f;
        sa.seen = dv;
        sa.sh = sh;
        sa.g = fm_exp2f(6.0f * dv);
        for (j = 0; j < 32u; j++) {
            float y = shape(sh, 0.3f * sa.g * fm_sin_turns((float)j / 32.0f), 0.7f);
            s += y * y;
            d += y;
        }
        d /= 32.0f;
        sa.comp = fm_clampf(0.2121f / fm_sqrtf(s / 32.0f - d * d + 1e-6f), 0.05f, 2.0f) * (1.0f - 0.3f * dv);
    }
    dm = (mix - sa.mix) / (float)n;
    g = sa.g;
    for (c = 0; c < 2; c++) {
        float *x = c ? R : L, *u = sa.up[c], *d = sa.dn[c], l = sa.t[c];
        m = sa.mix;
        for (j = 0; j < n; j++) {
            float in, o0, o1, y;
            l += (x[j] - l) * 0.18f;
            in = (x[j] + (tone > 0.0f ? (x[j] - l) * pre : (x[j] - l) * tone)) * g;
            o0 = shape(sh, ap(ap(in, HB0, u), HB2, u + 2), 0.7f);
            o1 = shape(sh, ap(ap(in, HB1, u + 4), HB3, u + 6), 0.7f);
            y = 0.5f * sa.comp * (ap(ap(o1, HB0, d), HB2, d + 2) + ap(ap(o0, HB1, d + 4), HB3, d + 6));
            sa.y[c] = y - sa.x[c] + 0.9975f * sa.y[c];
            sa.x[c] = y;
            m += dm;
            x[j] += (sa.y[c] - x[j]) * m;
        }
        sa.t[c] = fm_flush(l);
        sa.y[c] = fm_flush(sa.y[c]);
    }
    sa.mix = mix;
    (void)slot;
}

/* ------------------------------------------------------------ crusher --- */
static void fx_crush(st_t *S, const float *v, float *L, float *R, uint32_t n, int slot)
{
    float lev = fm_exp2f(fm_clampf(v[0], 1.0f, 12.0f)) * 0.5f, il = 1.0f / lev, per = fm_exp2f(k7(v[1]) * 6.0f), jit = k7(v[2]), mix = k7(v[3]);
    uint32_t j;
    if (cr.per <= 0.0f)
        cr.per = per;
    for (j = 0; j < n; j++) {
        cr.t += 1.0f;
        if (cr.t >= cr.per) {
            cr.t -= cr.per;
            if (cr.t > cr.per)
                cr.t = 0.0f;
            cr.per = fm_maxf(1.0f, per * (1.0f + 0.8f * jit * rnb(&frng)));
            cr.h[0] = fm_floorf(L[j] * lev * 1.5f + 0.5f) * il * 0.6667f;
            cr.h[1] = fm_floorf(R[j] * lev * 1.5f + 0.5f) * il * 0.6667f;
        }
        L[j] += (cr.h[0] - L[j]) * mix;
        R[j] += (cr.h[1] - R[j]) * mix;
    }
    (void)slot;
}

/* ------------------------------------------------------------ compressor --- */
static void fx_comp(st_t *S, const float *v, float *L, float *R, uint32_t n, int slot)
{
    float th = -48.0f + 48.0f * k7(v[0]), ra = 0.95f * fm_sqrtf(k7(v[1])), at = 1.0f - fm_expf(-8.0f / (SR * tmap(v[2], 0.0004f, 12.0f))),
          re = 1.0f - fm_expf(-8.0f / (SR * tmap(v[3], 0.02f, 7.0f))), mk = fm_db2lin(24.0f * k7(v[4])), mix = k7(v[5]);
    uint32_t i, j;
    for (i = 0; i < n; i += 8u) {
        float pk = 0.0f, db, over, tg, g0 = co.g, dg;
        for (j = 0; j < 8u; j++)
            pk = fm_maxf(pk, fm_maxf(fm_fabsf(L[i + j]), fm_fabsf(R[i + j])));
        db = 6.0206f * fm_log2f(pk + 1e-6f);
        over = db - th;
        over = over < -4.0f ? 0.0f : over < 4.0f ? (over + 4.0f) * (over + 4.0f) * (1.0f / 16.0f) : over;     /* a soft knee, 8 dB */
        tg = over * ra;
        co.e += (tg - co.e) * (tg > co.e ? at : re);
        co.g = fm_db2lin(-co.e);
        dg = (co.g - g0) * 0.125f;
        for (j = 0; j < 8u; j++) {
            float g;
            g0 += dg;
            g = 1.0f + (g0 * mk - 1.0f) * mix;
            L[i + j] *= g;
            R[i + j] *= g;
        }
    }
    o_fx[slot][F_COMP] = co.e;
}

/* ------------------------------------------------------------ auto pan --- */
static float pan_shape(int sh, float p)  /* 0 loud .. 1 quiet */
{
    p -= fm_floorf(p);
    if (sh == 0) return 0.5f - 0.5f * fm_cosf(FM_TWO_PI * p);
    if (sh == 1) return p < 0.5f ? 2.0f * p : 2.0f - 2.0f * p;
    if (sh == 2) return p < 0.02f ? p * 50.0f : (1.0f - p) * (1.0f - p) * 1.04f;       /* as a kick would push it down */
    return p < 0.5f ? 0.0f : 1.0f;
}
static void fx_pan(st_t *S, const float *v, float *L, float *R, uint32_t n, int slot)
{
    float am = k7(v[0]), p = clk_phase(SYNC_T[ki(v[1], NSYNC)], 0), ph = 0.5f * k7(v[2]), t[2], d[2];
    int sh = ki(v[3], 4), c;
    uint32_t j;
    t[0] = 1.0f - am * pan_shape(sh, p);
    t[1] = 1.0f - am * pan_shape(sh, p + ph);
    for (c = 0; c < 2; c++) {
        t[c] = pa.g[c] + (t[c] - pa.g[c]) * 0.45f;
        d[c] = (t[c] - pa.g[c]) / (float)n;
    }
    for (j = 0; j < n; j++) {
        pa.g[0] += d[0];
        pa.g[1] += d[1];
        L[j] *= pa.g[0];
        R[j] *= pa.g[1];
    }
    o_fx[slot][F_PAN] = p;
}

/* ------------------------------------------------------------ chorus --- */
static void fx_chorus(st_t *S, const float *v, float *L, float *R, uint32_t n, int slot)
{
    float rate = 0.05f * fm_exp2f(k7(v[0]) * 7.0f), am = k7(v[1]), fb = k7(v[2]) * 0.85f, mix = k7(v[3]), dt[2][2], dd[2][2];
    float dep = (20.0f + 330.0f * am * am) * fm_minf(1.0f, 1.2f / (rate + 0.4f));
    uint32_t j;
    int c, k;
    ch.ph += rate * (float)n / SR;
    ch.ph -= fm_floorf(ch.ph);
    for (c = 0; c < 2; c++)
        for (k = 0; k < 2; k++) {
            float t = (k ? 640.0f : 400.0f) + dep * fm_sin_turns(ch.ph + 0.25f * (float)c + 0.37f * (float)k);
            if (ch.d[c][k] <= 0.0f)
                ch.d[c][k] = t;
            dt[c][k] = ch.d[c][k];
            dd[c][k] = (t - ch.d[c][k]) / (float)n;
            ch.d[c][k] = t;
        }
    for (j = 0; j < n; j++) {
        for (c = 0; c < 2; c++) {
            float *x = c ? &R[j] : &L[j], y = 0.0f;
            for (k = 0; k < 2; k++) {
                float p, f;
                uint32_t i;
                dt[c][k] += dd[c][k];
                p = dt[c][k];
                i = (uint32_t)p;
                f = p - (float)i;
                y += (float)M_[slot].c[c][(ch.w - i) & (CN - 1u)] * (1.0f - f) + (float)M_[slot].c[c][(ch.w - i - 1u) & (CN - 1u)] * f;
            }
            y *= 0.6f / 16000.0f;
            M_[slot].c[c][ch.w & (CN - 1u)] = (int16_t)(fm_clampf(fb > 0.01f ? satf(*x + y * fb) : *x, -2.0f, 2.0f) * 16000.0f);
            *x = *x * (1.0f - 0.35f * mix) + y * mix;
        }
        ch.w++;
    }
    o_fx[slot][F_CHORUS] = ch.ph;
}

/* ------------------------------------------------------------ phaser: six stages --- */
static void fx_phaser(st_t *S, const float *v, float *L, float *R, uint32_t n, int slot)
{
    float rate = 0.03f * fm_exp2f(k7(v[0]) * 8.0f), am = k7(v[1]) * 2.4f, fb = k7(v[2]) * 0.9f, mix = k7(v[3]), cen = k7(v[4]) * 10.0f;
    uint32_t i, j;
    int c, k;
    for (i = 0; i < n; i += CTL) {
        pr_.ph += rate * (float)CTL / SR;
        pr_.ph -= fm_floorf(pr_.ph);
        for (c = 0; c < 2; c++) {
            float *x = (c ? R : L) + i, *z = pr_.z[c], w, a0 = pr_.a[c], a1, da, fz = pr_.fb[c];
            w = fm_tanf(FM_PI * fm_minf(20.0f * fm_exp2f(fm_clampf(cen + am * fm_sin_turns(pr_.ph + 0.2f * (float)c), 1.0f, 9.6f)), 16000.0f) / SR);
            a1 = (w - 1.0f) / (w + 1.0f);
            da = (a1 - a0) / (float)CTL;
            for (j = 0; j < CTL; j++) {
                float in = x[j], y = in + fz * fb;
                a0 += da;
                for (k = 0; k < 6; k++) {
                    float o = a0 * y + z[k];
                    z[k] = y - a0 * o;
                    y = o;
                }
                fz = satf(y);
                x[j] = in + (y - in * 0.3f) * mix * 0.8f;
            }
            for (k = 0; k < 6; k++)
                z[k] = fm_flush(z[k]);
            pr_.a[c] = a1;
            pr_.fb[c] = fm_flush(fz);
        }
    }
    o_fx[slot][F_PHASER] = pr_.ph;
}

/* ------------------------------------------------------------ echo, at 22.05 kHz --- */
#define DN 16384u
PLAT_POOL static int16_t dbuf[DN][2];
static struct { uint32_t w, k; float in[2], lp[2], hp[2], out[2], prev[2], t, wb; } ec;
void fx_echo(const float *v, const float *iL, const float *iR, float *L, float *R, uint32_t n, float bpm)
{
    float tt = (float)SYNC_T[ki(v[0], NSYNC)] / (float)TPB * 60.0f / bpm, fb = k7(v[1]) * 1.02f, tone = 0.08f + 0.85f * k7(v[2]) * k7(v[2]),
          pp = 1.0f, wob;
    uint32_t j;
    while (tt > 0.70f)
        tt *= 0.5f;
    tt *= 22050.0f;
    if (ec.t < 10.0f)
        ec.t = tt;
    ec.wb += (float)n * 0.7f / SR;
    ec.wb -= fm_floorf(ec.wb);
    wob = k7(v[3]) * k7(v[3]) * 60.0f * (fm_sin_turns(ec.wb) + 0.4f * fm_sin_turns(ec.wb * 3.0f));
    for (j = 0; j < n; j++) {
        float dl, dr;
        ec.in[0] += iL[j];
        ec.in[1] += iR[j];
        if (ec.k++ & 1u) {
            float p, f, ol, or_, a, b, m;
            uint32_t i0, i1;
            ec.t += fm_clampf(tt + wob - ec.t, -0.5f, 0.5f);
            p = fm_clampf(ec.t, 8.0f, (float)DN - 8.0f);
            i0 = (uint32_t)p;
            f = p - (float)i0;
            i1 = (ec.w - i0 - 1u) & (DN - 1u);
            i0 = (ec.w - i0) & (DN - 1u);
            ol = ((float)dbuf[i0][0] + ((float)dbuf[i1][0] - (float)dbuf[i0][0]) * f) / 24000.0f;
            or_ = ((float)dbuf[i0][1] + ((float)dbuf[i1][1] - (float)dbuf[i0][1]) * f) / 24000.0f;
            ec.lp[0] += (ol - ec.lp[0]) * tone;
            ec.lp[1] += (or_ - ec.lp[1]) * tone;
            ec.hp[0] += (ec.lp[0] - ec.hp[0]) * 0.025f;
            ec.hp[1] += (ec.lp[1] - ec.hp[1]) * 0.025f;
            a = ec.lp[0] - ec.hp[0];
            b = ec.lp[1] - ec.hp[1];
            m = (ec.in[0] + ec.in[1]) * 0.25f;
            ec.w = (ec.w + 1u) & (DN - 1u);
            dbuf[ec.w][0] = (int16_t)(satf(ec.in[0] * 0.5f * (1.0f - pp) + m * pp * 1.3f + (a + (b - a) * pp) * fb) * 24000.0f);
            dbuf[ec.w][1] = (int16_t)(satf(ec.in[1] * 0.5f * (1.0f - pp) + (b + (a - b) * pp) * fb) * 24000.0f);
            ec.in[0] = ec.in[1] = 0.0f;
            ec.prev[0] = ec.out[0];
            ec.prev[1] = ec.out[1];
            ec.out[0] = ol;
            ec.out[1] = or_;
            dl = 0.5f * (ec.prev[0] + ol);
            dr = 0.5f * (ec.prev[1] + or_);
        } else {
            dl = ec.out[0];
            dr = ec.out[1];
        }
        L[j] += dl;
        R[j] += dr;
    }
}

/* ------------------------------------------------------------ reverb: two diffusers a side, eight lines --- */
static const uint16_t RL[8] = {809, 1049, 1229, 1433, 1607, 1823, 2069, 2311};
static float rbuf[12336];
static float *rl[8];
PLAT_POOL static float dfa[2][512], dfb[2][256];
static struct { uint32_t ri[8], k; float d[8], lfo, hp[2]; } rv;
void fx_verb(const float *v, const float *iL, const float *iR, float *L, float *R, uint32_t n)
{
    float g[8], damp = 0.95f - 0.8f * k7(v[1]), t60 = 0.35f * fm_exp2f(k7(v[0]) * 5.6f), m0, m1,
          hc = 1.0f - fm_expf(-FM_TWO_PI * 30.0f * fm_exp2f(k7(v[2]) * 5.0f) / SR);
    uint32_t j;
    int k;
    for (k = 0; k < 8; k++)
        g[k] = fm_exp2f(-9.966f * (float)RL[k] / (SR * t60)) * 0.35355339f;
    rv.lfo += (float)n * 0.31f / SR;
    rv.lfo -= fm_floorf(rv.lfo);
    m0 = 12.0f + 10.0f * fm_sin_turns(rv.lfo);
    m1 = 12.0f + 10.0f * fm_sin_turns(rv.lfo + 0.27f);
    for (j = 0; j < n; j++) {
        float x, y, a[8], s0, s1;
        uint32_t q = rv.k++;
        rv.hp[0] += (iL[j] - rv.hp[0]) * hc;
        rv.hp[1] += (iR[j] - rv.hp[1]) * hc;
        x = (iL[j] - rv.hp[0]) * 0.5f;
        s0 = dfa[0][(q - 379u) & 511u]; x -= 0.6f * s0; dfa[0][q & 511u] = x; x = s0 + 0.6f * x;
        s0 = dfb[0][(q - 142u) & 255u]; x -= 0.6f * s0; dfb[0][q & 255u] = x; x = s0 + 0.6f * x;
        y = (iR[j] - rv.hp[1]) * 0.5f;
        s1 = dfa[1][(q - 441u) & 511u]; y -= 0.6f * s1; dfa[1][q & 511u] = y; y = s1 + 0.6f * y;
        s1 = dfb[1][(q - 113u) & 255u]; y -= 0.6f * s1; dfb[1][q & 255u] = y; y = s1 + 0.6f * y;
        for (k = 0; k < 8; k++) {
            float z;
            if (k == 2 || k == 5) {                    /* two of them sway, against ringing */
                float p = (float)rv.ri[k] + (k == 2 ? m0 : m1), f;
                uint32_t i0 = (uint32_t)p, i1;
                f = p - (float)i0;
                if (i0 >= RL[k])
                    i0 -= RL[k];
                i1 = i0 + 1u >= RL[k] ? 0u : i0 + 1u;
                z = rl[k][i0] + (rl[k][i1] - rl[k][i0]) * f;
            } else
                z = rl[k][rv.ri[k]];
            rv.d[k] += (z - rv.d[k]) * damp;
            a[k] = rv.d[k] * g[k];
        }
        {
            float b0 = a[0] + a[1], b1 = a[0] - a[1], b2 = a[2] + a[3], b3 = a[2] - a[3], b4 = a[4] + a[5], b5 = a[4] - a[5], b6 = a[6] + a[7], b7 = a[6] - a[7],
                  c0 = b0 + b2, c1 = b1 + b3, c2 = b0 - b2, c3 = b1 - b3, c4 = b4 + b6, c5 = b5 + b7, c6 = b4 - b6, c7 = b5 - b7, o[8];
            o[0] = c0 + c4; o[1] = c1 + c5; o[2] = c2 + c6; o[3] = c3 + c7;
            o[4] = c0 - c4; o[5] = c1 - c5; o[6] = c2 - c6; o[7] = c3 - c7;
            for (k = 0; k < 8; k++) {
                rl[k][rv.ri[k]] = o[k] + ((k & 1) ? y : x) + 1e-18f;
                if (++rv.ri[k] >= RL[k])
                    rv.ri[k] = 0;
            }
        }
        L[j] += (rv.d[0] + rv.d[2] - rv.d[4] + rv.d[6]) * 0.75f;
        R[j] += (rv.d[1] - rv.d[3] + rv.d[5] + rv.d[7]) * 0.75f;
    }
}

/* ------------------------------------------------------------ beat repeat, at 22.05 kHz, the two sides as one; there is only one for all the tracks --- */
PLAT_POOL static int8_t qbuf[DN];        /* a byte a sample, finer the softer it is */
static inline int8_t q_in(float x) { float r = fm_sqrtf(fm_minf(fm_fabsf(x) * (1.0f / 1.3f), 1.0f)) * 127.0f; return (int8_t)(x < 0.0f ? -(int)(r + 0.5f) : (int)(r + 0.5f)); }
static inline float q_out(int8_t q) { float r = (float)q; return r * fm_fabsf(r) * (1.3f / 16129.0f); }
static const uint16_t GR_T[6] = {96, 48, 32, 24, 12, 6}, IV_T[5] = {96, 192, 384, 768, 1536};
static void fx_repeat(st_t *S, const float *v, float *L, float *R, uint32_t n, int slot, float bpm)
{
    float tick = 60.0f / (bpm * (float)TPB) * 22050.0f, mix = k7(v[6]), pit = k7(v[4]), fd = k7(v[5]);
    uint32_t j, cyc;
    clk_phase(IV_T[ki(v[1], 5)], &cyc);
    if (cyc != br.cyc) {                               /* a new bar (or beat ..): the dice, then a grid's length to listen to */
        br.cyc = cyc;
        if (br.state != 2 && rnf(&frng) <= k7(v[2]) && v[2] > 0.5f) {
            br.state = 1;
            br.start = br.w;
            br.len = (uint32_t)fm_clampf((float)GR_T[ki(v[0], 6)] * tick, 64.0f, (float)DN - 64.0f);
            br.left = (float)IV_T[ki(v[1], 5)] * tick * (0.12f + 0.86f * k7(v[3]));
        }
    }
    for (j = 0; j < n; j++) {
        br.in[0] += L[j];
        br.in[1] += R[j];
        if (br.k++ & 1u) {
            if (br.state != 2) {
                qbuf[br.w & (DN - 1u)] = q_in((br.in[0] + br.in[1]) * 0.25f);
                br.w++;
                if (br.state == 1 && br.w - br.start >= br.len) {
                    br.state = 2;
                    br.pos = 0.0f;
                    br.rate = 1.0f;
                    br.fade = 1.0f;
                    br.rep = 0;
                }
            } else {
                uint32_t i = (uint32_t)br.pos, a = (br.start + i) & (DN - 1u), b = (a + 1u) & (DN - 1u);
                float f = br.pos - (float)i, e = fm_minf(1.0f, fm_minf(br.pos * 0.02f, ((float)br.len - br.pos) * 0.02f / br.rate)) * br.fade;
                br.o[0] = br.o[1] = (q_out(qbuf[a]) + (q_out(qbuf[b]) - q_out(qbuf[a])) * f) * e;
                br.pos += br.rate;
                br.left -= 1.0f;
                if (br.pos >= (float)br.len) {
                    br.pos = 0.0f;
                    br.rep++;
                    br.fade *= 1.0f - 0.45f * fd;
                }
                br.rate = pit > 0.005f ? fm_maxf(0.25f, 1.0f - pit * 0.14f * (float)br.rep) : 1.0f;
                if (br.left <= 0.0f)
                    br.state = 0;
            }
            br.in[0] = br.in[1] = 0.0f;
        }
        br.wet += fm_clampf((br.state == 2 ? mix : 0.0f) - br.wet, -0.004f, 0.01f);
        L[j] += (br.o[0] - L[j]) * br.wet;
        R[j] += (br.o[1] - R[j]) * br.wet;
    }
    o_fx[slot][F_REPEAT] = br.state == 2 ? br.pos / (float)br.len + (float)br.rep : -1.0f;
}

/* ------------------------------------------------------------ resonator: four combs on a chord --- */
static const int8_t RCH[5][4] = {{0, 0, 0, 0}, {0, 12, -12, 24}, {0, 7, 12, 19}, {0, 4, 7, 12}, {0, 3, 7, 12}};
static void fx_reso(st_t *S, const float *v, float *L, float *R, uint32_t n, int slot, float root)
{
    int fo = ki(v[4], 13), c = ki(v[5], 5), k;
    float note = (fo ? 47.0f + (float)fo : root) + (float)(ki(v[2], 128) - 64), dec = 0.06f * fm_exp2f(k7(v[0]) * 6.6f), lp = 0.12f + 0.84f * k7(v[1]),
          mix = k7(v[3]), t[4], g[4], dt[4];
    uint32_t j;
    for (k = 0; k < 4; k++) {
        float m = note + (float)RCH[c][k] + (c == 0 ? 0.04f * (float)(k * 2 - 3) : 0.0f), hz, len;
        while (m < 36.0f) m += 12.0f;
        while (m > 96.0f) m -= 12.0f;
        hz = 440.0f * fm_exp2f((m - 69.0f) / 12.0f);
        len = fm_clampf(SR / hz - (1.0f - lp) / lp, 3.0f, (float)RN - 4.0f);
        if (rs.t[k] < 1.0f)
            rs.t[k] = len;
        t[k] = rs.t[k];
        rs.t[k] += (len - rs.t[k]) * 0.08f;
        dt[k] = (rs.t[k] - t[k]) / (float)n;
        g[k] = fm_exp2f(-9.966f / (hz * dec));
    }
    for (j = 0; j < n; j++) {
        float in = (L[j] + R[j]) * 0.12f, o[4];
        for (k = 0; k < 4; k++) {
            uint32_t i;
            float f, y;
            t[k] += dt[k];
            i = (uint32_t)t[k];
            f = t[k] - (float)i;
            y = ((float)M_[slot].s[k][(rs.w - i) & (RN - 1u)] * (1.0f - f) + (float)M_[slot].s[k][(rs.w - i - 1u) & (RN - 1u)] * f) * (1.0f / 8000.0f);
            rs.lp[k] += (y - rs.lp[k]) * lp;
            y = in + rs.lp[k] * g[k];
            rs.dc[k] += (y - rs.dc[k]) * 0.003f;
            y = fm_clampf(y - rs.dc[k], -4.0f, 4.0f) + 1e-18f;
            M_[slot].s[k][rs.w & (RN - 1u)] = (int16_t)(y * 8000.0f);
            o[k] = y;
        }
        rs.w++;
        L[j] = L[j] * (1.0f - mix) + (o[0] + o[2] * 0.9f + 0.4f * o[1] + 0.3f * o[3]) * 1.3f * mix;
        R[j] = R[j] * (1.0f - mix) + (o[1] + o[3] * 0.9f + 0.4f * o[0] + 0.3f * o[2]) * 1.3f * mix;
    }
    o_fx[slot][F_RESO] = note;
}

/* ------------------------------------------------------------ all of them --- */
static float fa[NT][NFX];                /* how far in each is: on and off without a click */
static void fx_clear(int t, int type)
{
    st_t *S = &S_[t];
    switch (type) {
    case F_FILTER: Z(af); break;
    case F_EQ: Z(eq); break;
    case F_SAT: Z(sa); sa.seen = -1.0f; break;
    case F_CRUSH: Z(cr); break;
    case F_COMP: Z(co); co.g = 1.0f; break;
    case F_PAN: Z(pa); pa.g[0] = pa.g[1] = 1.0f; break;
    case F_CHORUS: Z(ch); Z(M_[t].c); break;
    case F_PHASER: Z(pr_); break;
    case F_REPEAT: Z(br); br.cyc = 0xFFFFFFFFu; br.start = 0; break;       /* it listens before it plays: nothing old is heard */
    case F_RESO: Z(rs); Z(M_[t].s); break;
    default: break;
    }
}
void fx_clear_sends(void) { Z(ec); Z(dbuf); Z(rv); Z(rbuf); Z(dfa); Z(dfb); }
const uint8_t FXO[NFX - 1] = {F_FILTER, F_SAT, F_CRUSH, F_EQ, F_COMP, F_RESO, F_PHASER, F_CHORUS, F_PAN, F_REPEAT};
int fx_cost(int t)
{
    static const uint8_t C[NFX] = {0, 3, 2, 4, 1, 1, 1, 3, 4, 1, 4};
    int i, c = 0;
    for (i = 1; i < NFX; i++)
        c += fa[t][i] > 0.0f ? C[i] : 0;
    return c;
}
static void fx_run(int t, int type, const float *v, float *L, float *R, uint32_t n, float bpm, float root)
{
    st_t *S = &S_[t];
    switch (type) {
    case F_FILTER: fx_filter(S, v, L, R, n, t); break;
    case F_EQ: fx_eq(S, v, v - P_XF(F_EQ) + P_EQQ, L, R, n); break;
    case F_SAT: fx_sat(S, v, L, R, n, t); break;
    case F_CRUSH: fx_crush(S, v, L, R, n, t); break;
    case F_COMP: fx_comp(S, v, L, R, n, t); break;
    case F_PAN: fx_pan(S, v, L, R, n, t); break;
    case F_CHORUS: fx_chorus(S, v, L, R, n, t); break;
    case F_PHASER: fx_phaser(S, v, L, R, n, t); break;
    case F_REPEAT: fx_repeat(S, v, L, R, n, t, bpm); break;
    case F_RESO: fx_reso(S, v, L, R, n, t, root); break;
    default: break;
    }
}
void fx_none(int t)
{
    int i;
    for (i = 0; i < NFX; i++)
        fa[t][i] = 0.0f;
}
int16_t spec_[2][NSPEC];
volatile uint32_t spec_w[2];
volatile int eng_spec;
static void spec_in(int t, const float *L, const float *R, uint32_t n)
{
    static float sum;
    static uint32_t k;
    float g = 16000.0f * 0.05f * fm_exp2f((float)eng_ty[t][Y_TRIM] * 0.06644f);
    uint32_t j;
    for (j = 0; j < n; j++) {
        float x = (L[j] + R[j]) * g;
        spec_[0][spec_w[0] % NSPEC] = (int16_t)fm_clampf(x, -32000.0f, 32000.0f);
        spec_w[0]++;
        sum += x;
        if (!(++k & 7u)) {
            spec_[1][spec_w[1] % NSPEC] = (int16_t)fm_clampf(sum * 0.125f, -32000.0f, 32000.0f);
            spec_w[1]++;
            sum = 0.0f;
        }
    }
}
void fx_all(int t, uint32_t on, const float *v, float *L, float *R, uint32_t n, float bpm, float root)
{
    int i;
    for (i = 0; i < NFX - 1; i++) {
        int f = FXO[i];
        uint32_t j, o = on >> (f - 1) & 1u;
        float a0 = fa[t][f], a1 = fm_clampf(a0 + (o ? 0.12f : -0.12f), 0.0f, 1.0f), da = (a1 - a0) / (float)n, l[BK], r[BK];
        if (f == F_COMP && eng_spec && t == (eng_sel & 3))             /* it comes after the EQ */
            spec_in(t, L, R, n);
        if (a0 <= 0.0f && !o)
            continue;
        if (a0 <= 0.0f)
            fx_clear(t, f);
        fa[t][f] = a1;
        if (a0 >= 1.0f && a1 >= 1.0f) {
            fx_run(t, f, v + P_XF(f), L, R, n, bpm, root);
            continue;
        }
        for (j = 0; j < n; j++) {
            l[j] = L[j];
            r[j] = R[j];
        }
        fx_run(t, f, v + P_XF(f), L, R, n, bpm, root);
        for (j = 0; j < n; j++) {
            a0 += da;
            L[j] = l[j] + (L[j] - l[j]) * a0;
            R[j] = r[j] + (R[j] - r[j]) * a0;
        }
    }
}
/* the whole mix held together: slow, wide, a few decibels */
void fx_glue(float amt, float *L, float *R, uint32_t n)
{
    static float e, g = 1.0f;
    uint32_t i, j;
    float th = -8.0f - 14.0f * amt, mk = fm_db2lin(5.0f * amt);
    if (amt < 0.01f && g > 0.999f)
        return;
    for (i = 0; i < n; i += 8u) {
        float pk = 0.0f, ov, g0 = g, dg;
        for (j = 0; j < 8u; j++)
            pk = fm_maxf(pk, fm_maxf(fm_fabsf(L[i + j]), fm_fabsf(R[i + j])));
        ov = fm_maxf(0.0f, 6.0206f * fm_log2f(pk + 1e-6f) - th) * 0.6f * fm_minf(1.0f, amt * 4.0f);
        e += (ov - e) * (ov > e ? 0.02f : 0.0012f);
        g = fm_db2lin(-e) * mk;
        dg = (g - g0) * 0.125f;
        for (j = 0; j < 8u; j++) {
            g0 += dg;
            L[i + j] *= g0;
            R[i + j] *= g0;
        }
    }
}
void fx_init(void)
{
    uint32_t i, o = 0;
    int t;
    for (i = 0; i < 8u; i++) {
        rl[i] = &rbuf[o];
        o += RL[i];
    }
    for (t = 0; t < NT; t++)
        fx_none(t);
    fx_clear_sends();
}
