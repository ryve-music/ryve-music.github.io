/* SPDX-License-Identifier: MPL-2.0
 * Built on fm1-base (Copyright (C) 2026 Charles Vestal), MPL-2.0. */
/* The clock, the clips, the arpeggiators, the instruments, the mixer. */
#include "util.h"
#include "../data/drums.h"

PLAT_POOL song_t sg;
PLAT_POOL ev_t sev[NT][NCL][NEV];
PLAT_POOL volatile float eng_v[NG][NP];
volatile uint8_t eng_ty[NT][NY], eng_dr[NT] = {1, 0, 0, 0};
elfo_t eng_lf[NLFO];
volatile int eng_quality, eng_sel, eng_all, eng_click = 1, o_est[NT], o_full;
volatile int o_run, o_rec, o_q[NT] = {-1, -1, -1, -1}, o_nv;
volatile uint32_t o_clk, o_pad[NPAD], o_scw;
volatile float o_lev[NT], o_out, o_env[NT], o_cut[NT], o_fx[NT][NFX], o_lfo[NLFO];
PLAT_POOL volatile uint8_t o_side[NSIDE][2];
volatile uint32_t o_sidew;
PLAT_POOL volatile int16_t o_scope[NSCOPE];
uint32_t eng_clk;
float eng_clkf;
static uint32_t grng = 77777u;
PLAT_POOL static float sm[NG][NP], sv[NG][NP];     /* the knobs, the ones that turn smoothly smoothed; and with their LFOs */
static inline float u7(uint32_t v) { return (float)v * (1.0f / 127.0f); }

/* ------------------------------------------------------------ the wavetables --- */
#define NMIP 8
static const uint16_t MN[NMIP] = {1024, 512, 512, 256, 128, 64, 64, 64};
static const uint16_t MH[NMIP] = {256, 128, 64, 32, 16, 8, 4, 2};
static const uint8_t MS_[NMIP] = {22, 23, 23, 24, 25, 26, 26, 26};      /* 32 - log2 of the size */
#define FRLEN (1024 + 512 + 512 + 256 + 128 + 64 * 3 + NMIP)             /* a guard sample a level */
static uint16_t mo[NMIP];
PLAT_POOL static union { int16_t w[NFR][FRLEN]; float k[NV][1024]; } mem_[NS];     /* a synthesizer's wavetable, or its strings: never both */
PLAT_SPARE static float tw_c[512], tw_s[512];
static float *fre, *fim;                 /* 1024 each, while a table is made: lent by the screen (eng_table) */
PLAT_POOL static float hre[257], him[257];

static void fft(float *re, float *im, uint32_t n, float dir)
{
    uint32_t i, j = 0, k, m, len, st;
    for (i = 1; i < n; i++) {
        for (m = n >> 1; j & m; m >>= 1)
            j ^= m;
        j |= m;
        if (i < j) {
            float t = re[i];
            re[i] = re[j];
            re[j] = t;
            t = im[i];
            im[i] = im[j];
            im[j] = t;
        }
    }
    for (len = 2; len <= n; len <<= 1) {
        uint32_t h = len >> 1;
        st = 1024u / len;
        for (k = 0; k < h; k++) {
            float c = tw_c[k * st], s = dir * tw_s[k * st];
            for (i = k; i < n; i += len) {
                float xr = re[i + h] * c - im[i + h] * s, xi = re[i + h] * s + im[i + h] * c;
                re[i + h] = re[i] - xr;
                im[i + h] = im[i] - xi;
                re[i] += xr;
                im[i] += xi;
            }
        }
    }
}

static float smooth_rand(uint32_t seed, float x)     /* a random curve through x, 0..1 */
{
    int32_t i = (int32_t)x;
    float f = x - (float)i, a, b;
    uint32_t s = seed + (uint32_t)i * 7919u;
    rnd(&s);
    a = rnf(&s);
    s = seed + (uint32_t)(i + 1) * 7919u;
    rnd(&s);
    b = rnf(&s);
    f = f * f * (3.0f - 2.0f * f);
    return a + (b - a) * f;
}

/* frame fr of a recipe: its harmonics in hre (cosines), him (sines) */
static void recipe(int r, float x, float y, uint32_t seed, float t)
{
    uint32_t h, i, s = seed * 2654435761u + 12345u;
    int timed = 0;
    float k;
    for (h = 0; h <= 256u; h++)
        hre[h] = him[h] = 0.0f;
    switch (r) {
    case 0:                                            /* saw to square, through a tilt */
        for (h = 1; h <= 256u; h++) {
            float n = (float)h, a = 1.0f / n;
            if (!(h & 1u))
                a *= 1.0f - t;
            him[h] = a * fm_exp2f(-n * x * 0.03f) * ((h & 1u) || y < 0.5f ? 1.0f : -1.0f);
        }
        break;
    case 1:                                            /* pulse, from square to thin */
        k = 0.5f - (0.30f + 0.17f * x) * t;
        for (h = 1; h <= 256u; h++)
            hre[h] = fm_sinf(FM_PI * (float)h * k) / (float)h * fm_exp2f(-(float)h * y * 0.02f);
        break;
    case 2: {                                          /* a voice: two vowels, and the way between them */
        static const float V[5][3] = {{7, 11, 25}, {4, 18, 26}, {3, 22, 30}, {5, 8, 24}, {3, 7, 22}};
        const float *a = V[seed % 5u], *b = V[(seed / 5u + 1u + seed) % 5u];
        for (h = 1; h <= 256u; h++) {
            float n = (float)h, g = 0.04f;
            for (i = 0; i < 3u; i++) {
                float f = (a[i] + (b[i] - a[i]) * t) * (0.5f + 0.5f * x), d = (n - f) / (1.1f + 0.16f * f + 1.5f * y);
                g += (i == 0 ? 1.0f : i == 1 ? 0.7f : 0.45f) * fm_exp2f(-d * d);
            }
            him[h] = g * fm_rsqrtf(n);
        }
        break;
    }
    case 3:                                            /* a comb that moves through a saw */
        for (h = 1; h <= 256u; h++) {
            float c = 0.5f + 0.5f * fm_cosf((float)h * FM_PI * (0.06f + (0.1f + 0.7f * x) * t));
            him[h] = (0.08f + c * c) / (float)h * fm_exp2f(-(float)h * y * 0.02f);
        }
        break;
    case 4: {                                          /* two sines, one bending the other */
        float ra = (float)(1u + (uint32_t)(x * 6.99f)), ix = 0.2f + (1.0f + 4.5f * y) * t;
        for (i = 0; i < 1024u; i++) {
            float p = (float)i / 1024.0f;
            fre[i] = fm_sin_turns(p + ix * 0.159155f * fm_sin_turns(ra * p));
        }
        timed = 1;
        break;
    }
    case 5: {                                          /* hard sync */
        k = 1.0f + (0.8f + 4.0f * x) * t;
        for (i = 0; i < 1024u; i++) {
            float p = (float)i / 1024.0f, q = p * k, w = fm_minf(1.0f, (1.0f - p) * 10.0f);
            q -= fm_floorf(q);
            fre[i] = (y < 0.5f ? 2.0f * q - 1.0f : fm_sin_turns(q) * 1.4f) * w;
        }
        timed = 1;
        break;
    }
    case 6:                                            /* glass: a few partials that fade into others */
        him[1] = 1.0f;
        for (i = 0; i < 9u; i++) {
            uint32_t n = 2u + (uint32_t)(rnf(&s) * rnf(&s) * (12.0f + 50.0f * x));
            float a = rnf(&s), b = rnf(&s);
            him[n] += (a + (b - a) * t) * (1.0f - 0.6f * y * (float)n / 64.0f) * 0.7f * fm_rsqrtf(0.4f * (float)n);
        }
        break;
    case 7:                                            /* a folded sine */
        for (i = 0; i < 1024u; i++) {
            float p = fm_sin_turns((float)i / 1024.0f);
            fre[i] = fm_sinf((1.2f + (3.0f + 8.0f * x) * t) * p + 1.2f * y);
        }
        timed = 1;
        break;
    case 8: {                                          /* steps: a digital wave into another */
        float a[32], b[32];
        uint32_t m = 8u << (uint32_t)(x * 2.99f);
        for (i = 0; i < 32u; i++) {
            a[i] = rnb(&s);
            b[i] = rnb(&s);
        }
        for (i = 0; i < 1024u; i++) {
            float p = (float)i / 1024.0f * (float)m, f;
            uint32_t j = (uint32_t)p, j1 = (j + 1u) % m;
            float v0 = a[j] + (b[j] - a[j]) * t, v1 = a[j1] + (b[j1] - a[j1]) * t;
            f = fm_clampf(((p - (float)j) - (1.0f - y)) / (y + 0.01f), 0.0f, 1.0f);
            fre[i] = v0 + (v1 - v0) * f + 0.8f * fm_sin_turns((float)i / 1024.0f);
        }
        timed = 1;
        break;
    }
    case 9:                                            /* a random spectrum that drifts */
        for (h = 1; h <= 256u; h++) {
            float n = (float)h, l = fm_log2f(n + 1.0f), ph = rnf(&s),
                  a = smooth_rand(seed * 31u, l * (2.0f + 5.0f * x) + 2.5f * t), g;
            g = a * a * a * fm_exp2f(-l * (0.7f + 0.9f * y)) * 2.0f;
            if (h == 1u)
                g = fm_maxf(g, 0.35f);
            hre[h] = g * fm_sin_turns(ph);
            him[h] = g * fm_sin_turns(ph + 0.25f);
        }
        break;
    case 10: {                                         /* drawbars */
        static const uint8_t D[8] = {1, 2, 3, 4, 6, 8, 12, 16};
        for (i = 0; i < 8u; i++) {
            float a = rnf(&s), b = rnf(&s);
            a = a * a;
            b = b * b;
            him[D[i]] = (i == 0 ? 0.8f : 0.0f) + (a + (b - a) * t) * (1.0f - 0.08f * (float)i * (1.0f - x));
        }
        for (h = 1; h <= 64u; h++)
            him[h] += y * 0.12f / (float)h;
        break;
    }
    default: {                                         /* a resonance climbing a saw */
        float c = 1.0f + (6.0f + 40.0f * x) * t * t + 1.5f * t;
        for (h = 1; h <= 256u; h++) {
            float n = (float)h, d = (n - c) / (0.7f + 0.12f * c), lo = n < c ? 1.0f : fm_exp2f(-(n - c) * 0.35f);
            him[h] = (lo + (1.5f + 3.0f * y) * fm_exp2f(-d * d) * (1.0f + 0.1f * c)) / n;
        }
        break;
    }
    }
    if (timed) {
        for (i = 0; i < 1024u; i++)
            fim[i] = 0.0f;
        fft(fre, fim, 1024, -1.0f);
        for (h = 1; h <= 256u; h++) {
            hre[h] = fre[h] / 512.0f;
            him[h] = -fim[h] / 512.0f;
        }
    }
}

static void gen_table(int s, const uint8_t *v)       /* v: recipe, x, y, seed */
{
    int f, l;
    uint32_t i, h;
    for (f = 0; f < NFR; f++) {
        float g = 0.0f, pk = 0.0f;
        recipe(v[0], u7(v[1]), u7(v[2]), v[3], (float)f / (float)(NFR - 1));
        for (h = 1; h <= 256u; h++)
            g += hre[h] * hre[h] + him[h] * him[h];
        g = 0.34f / fm_sqrtf(g * 0.5f + 1e-9f);
        for (l = 0; l < NMIP; l++) {
            uint32_t n = MN[l];
            int16_t *d = &mem_[s].w[f][mo[l]];
            for (i = 0; i < n; i++)
                fre[i] = fim[i] = 0.0f;
            for (h = 1; h <= MH[l]; h++) {             /* the top of each level eased out, against ringing */
                float a = g * (h * 4u > MH[l] * 3u && l ? 0.75f : 1.0f);
                fre[h] = a * hre[h];
                fim[h] = -a * him[h];
            }
            fft(fre, fim, n, 1.0f);
            if (l == 0) {
                for (i = 0; i < n; i++)
                    pk = fm_maxf(pk, fm_fabsf(fre[i]));
                pk = pk > 0.98f ? 0.98f / pk : 1.0f;
            }
            for (i = 0; i < n; i++)
                d[i] = (int16_t)(fm_clampf(fre[i] * pk, -0.999f, 0.999f) * 32767.0f);
            d[n] = d[0];
        }
    }
}
const int16_t *eng_wave(int t, int fr) { return &mem_[t].w[fr][mo[3]]; }
void eng_table(int t, int r, float *tmp)
{
    static const uint8_t Q[NREC][3] = {{0, 0, 0}, {90, 20, 0}, {64, 20, 7}, {50, 20, 0}, {30, 70, 0}, {60, 0, 0}, {60, 40, 11}, {50, 10, 0}, {70, 30, 5}, {70, 40, 23}, {90, 20, 3}, {50, 60, 0}};
    uint8_t v[4] = {(uint8_t)r, Q[r][0], Q[r][1], Q[r][2]};
    fre = tmp;
    fim = tmp + 1024;
    gen_table(t, v);
}

/* two real spectra out of one transform: all of it (86 Hz a bin), and the lows (11 Hz a bin) */
void eng_spectrum(float *tmp, float *db, int n)
{
    float *re = tmp, *im = tmp + NSPEC;
    uint32_t i, w0 = spec_w[0], w1 = spec_w[1];
    int x;
    for (i = 0; i < NSPEC; i++) {
        float w = (0.5f - 0.5f * fm_cosf(FM_TWO_PI * (float)i / (float)NSPEC)) * (4.0f / (32000.0f * (float)NSPEC));
        re[i] = (float)spec_[0][(w0 + i) % NSPEC] * w;
        im[i] = (float)spec_[1][(w1 + i) % NSPEC] * w;
    }
    fft(re, im, NSPEC, -1.0f);
    for (i = 1; i < NSPEC / 2u; i++) {                 /* their squares, one in each half */
        uint32_t k = NSPEC - i;
        float a = re[i] + re[k], b = im[i] - im[k], c = im[i] + im[k], d = re[k] - re[i];
        re[i] = 0.25f * (a * a + b * b);
        im[i] = 0.25f * (c * c + d * d);
    }
    re[0] = im[0] = re[NSPEC / 2u] = im[NSPEC / 2u] = 0.0f;
    for (x = 0; x < n; x++) {
        float f0 = 20.0f * fm_exp2f((float)x / (float)n * 10.0f), f1 = 20.0f * fm_exp2f((float)(x + 1) / (float)n * 10.0f), v[2];
        int k;
        for (k = 0; k < 2; k++) {                      /* the highest bin it spans, or between two of them */
            const float *q = k ? im : re;
            float hz = (k ? SR / 8.0f : SR) / (float)NSPEC, p = fm_minf(f0 / hz, 254.0f), e = fm_minf(f1 / hz, 255.0f);
            int a = (int)p, b = (int)e;
            v[k] = q[a] + (q[a + 1] - q[a]) * (p - (float)a);
            for (a++; a <= b; a++)
                v[k] = fm_maxf(v[k], q[a]);
        }
        {
            float m = fm_clampf((f0 - 900.0f) / 700.0f, 0.0f, 1.0f);
            db[x] = 3.0103f * fm_log2f(v[1] + (v[0] - v[1]) * m + 1e-9f);
        }
    }
}

/* ------------------------------------------------------------ what a block needs of a synthesizer --- */
typedef struct {
    int ins;
    float b, c, d, e, f, g, h, a;        /* as each oscillator reads them */
    int i0, i3, uni;
    float semi2, tune, r1, r2, cx;
    float ur[NU], ul[NU], uh[NU], ex[NU];
    float cut, res, fenv, da, cd, sus, cr, cmd, gli;
    int ft, mode;
} rt_t;
static rt_t rt[NS];
static float dcoef(float sec) { return fm_expf(-(float)CTL * 4.6f / (SR * sec)); }
static const float RATIO[16] = {0.25f, 0.5f, 1.0f, 1.5f, 2.0f, 3.0f, 3.5f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f, 9.0f, 11.0f, 14.0f, 16.0f};

static void make_rt(rt_t *r, int t)
{
    const float *v = sv[t];
    int i, q = eng_quality;
    r->ins = eng_ty[t][Y_INS];
    r->cut = k7(v[P_CUT]) * 10.0f;
    r->res = k7(v[P_RES]);
    r->fenv = kb(v[P_FENV]) * 6.0f;
    r->ft = clamp(eng_ty[t][Y_FT], 0, NFT - 1);
    r->da = (float)CTL / (SR * tmap(v[P_A], 0.0008f, 12.0f));
    r->cd = dcoef(tmap(v[P_D], 0.02f, 9.0f));
    r->sus = k7(v[P_S]) * k7(v[P_S]);
    r->cr = dcoef(tmap(v[P_R], 0.02f, 9.0f));
    r->cmd = dcoef(tmap(v[P_FDEC], 0.02f, 9.0f));
    r->gli = v[P_GLIDE] > 0.5f ? 1.0f - dcoef(tmap(v[P_GLIDE], 0.01f, 6.0f)) : 1.0f;
    r->mode = clamp(eng_ty[t][Y_MODE], 0, 2);
    r->tune = fm_clampf(v[7] - 64.0f, -24.0f, 24.0f);
    if (r->ins == I_WAVE) {                            /* table, position, warp, width; warp by, sub, noise */
        float c;
        r->b = k7(v[1]); r->c = k7(v[2]); r->f = k7(v[3]); r->i3 = ki(v[4], 4); r->g = k7(v[5]); r->h = k7(v[6]);
        c = r->f * r->f * 0.6f;                        /* +-60 cents at most */
        r->uni = v[3] < 2.0f ? 1 : v[3] < 50.0f ? 3 : 5;
        if (q > 1 && r->uni > 3) r->uni = 3;
        if (q > 3) r->uni = 1;
        for (i = 0; i < r->uni; i++) {
            float gn = fm_rsqrtf((float)r->uni), u = r->uni > 1 ? 2.0f * (float)i / (float)(r->uni - 1) - 1.0f : 0.0f, w = (i & 1) ? -u : u, side = 0.85f * w * fm_minf(1.0f, 0.4f + r->f * 2.0f);
            r->ur[i] = fm_exp2f(u * c / 12.0f + ((i * 5) % 3 - 1) * c * 0.004f);
            r->ul[i] = gn * fm_sqrtf(1.0f - side) / 32768.0f;
            r->uh[i] = gn * fm_sqrtf(1.0f + side) / 32768.0f;
        }
    } else if (r->ins == I_ANALOG) {                   /* shape, width, second, its pitch; detune, sub, noise */
        float c;
        r->a = r->c = k7(v[0]); r->b = k7(v[1]); r->e = k7(v[2]); r->f = k7(v[4]); r->g = k7(v[5]); r->h = k7(v[6]);
        c = r->f * r->f * 0.5f;
        r->semi2 = fm_exp2f((v[3] - 64.0f) / 12.0f);
        r->ur[0] = fm_exp2f(c * 0.55f / 12.0f);
        r->ur[1] = 1.0f / r->ur[0];
        r->ur[2] = fm_exp2f(c / 12.0f);
        r->ur[3] = 1.0f / r->ur[2];
    } else if (r->ins == I_FM) {                       /* algorithm, ratio, amount, feedback; second ratio, amount, decay */
        r->i0 = ki(v[0], 6); r->c = k7(v[2]); r->d = k7(v[3]); r->f = k7(v[5]);
        r->r1 = RATIO[ki(v[1], 16)];
        r->r2 = RATIO[ki(v[4], 16)];
        r->cx = dcoef(tmap(v[6], 0.02f, 9.0f));
        r->ur[0] = 1.0004f;
        r->ur[1] = 1.0f / r->ur[0];
    } else if (r->ins == I_ENS) {                      /* played by, bow, bright, vibrato; width, body, octave */
        r->i0 = ki(v[0], 3); r->b = k7(v[1]); r->c = k7(v[2]); r->d = k7(v[3]); r->e = k7(v[4]); r->f = k7(v[5]); r->a = k7(v[6]);
        r->uni = r->i0 == 1 ? 1 : r->i0 == 2 || q > 1 ? 3 : 5;
        if (q > 3 && r->uni > 2) r->uni = 2;
        for (i = 0; i < r->uni; i++) {
            float u = r->uni > 1 ? 2.0f * (float)i / (float)(r->uni - 1) - 1.0f : 0.0f, side = 0.9f * r->e * ((i & 1) ? -u : u), gn = 0.62f * fm_rsqrtf((float)r->uni);
            r->ul[i] = gn * fm_sqrtf(1.0f - side);
            r->uh[i] = gn * fm_sqrtf(1.0f + side);
            r->ur[i] = r->i0 == 2 ? 0.0f : (((float)((i * 2) % 5) - 2.0f) * 0.045f + (float)(i % 3 - 1) * 0.012f) * (0.35f + 0.65f * r->e);     /* how far each player is out, in semitones */
        }
        r->ex[0] = 1.0f - fm_expf(-FM_TWO_PI * 700.0f * fm_exp2f(r->c * 4.6f) / SR);
    } else {                                           /* played by, ring, bright, position; body */
        r->i0 = ki(v[0], 4); r->b = k7(v[1]); r->c = k7(v[2]); r->d = k7(v[3]); r->f = k7(v[4]);
    }
}

/* ------------------------------------------------------------ a voice --- */
#define KSN 1024u
typedef struct {
    uint8_t on, gate, note, est, die;
    uint32_t age, rng;
    float vel, env, menv, xenv, pit, tgt, cut;
    uint32_t pa[NU + 1], pb[2], ps;      /* FM: two sets of three */
    float s[2][4], fb[2];
    float vpos, vcut, vpan, vdet;        /* this note's own small differences */
    float klp, kdc, ex, exlp, body[4];
    uint32_t w;
} voice_t;
PLAT_POOL static voice_t vc[NS][NV];
static uint32_t age_;
static float mach_[2];                   /* the string machine's two turns */

static void voice_start(int s, int k, int note, float vel, int legato, float from)
{
    voice_t *v = &vc[s][k];
    int i, ins = rt[s].ins;
    v->die = 0;
    if (!v->on) {
        for (i = 0; i < NU; i++)
            v->pa[i] = rnd(&grng);                     /* free phases: a wide unison, no two notes the same */
        v->pa[0] = 0;
        v->pb[0] = rnd(&grng);
        v->pb[1] = rnd(&grng);
        v->ps = 0;
        for (i = 0; i < 4; i++)
            v->s[0][i] = v->s[1][i] = v->body[i] = 0.0f;
        v->env = 0.0f;
        v->klp = v->kdc = v->exlp = 0.0f;
        v->cut = -1.0f;
        if (ins == I_STRING)
            for (i = 0; i < (int)KSN; i++)
                mem_[s].k[k][i] = 0.0f;
    }
    v->note = (uint8_t)note;
    v->tgt = (float)note;
    if (from > 0.0f)
        v->pit = from;
    v->gate = 1;
    if (!legato) {
        v->vel = vel;
        v->est = 0;
        v->menv = v->xenv = 1.0f;
        v->fb[0] = v->fb[1] = 0.0f;
        if (ins == I_FM) {                          /* the same attack each time */
            v->pa[0] = v->pa[1] = v->pa[2] = 0;
            v->pa[3] = v->pa[4] = v->pa[5] = 0;
        }
        v->ex = 1.0f;
        if (ins == I_ENS)
            v->w = 0;                                  /* the vibrato comes in after a while */
        v->vpos = rnb(&grng);
        v->vcut = rnb(&grng);
        v->vpan = rnb(&grng);
        v->vdet = rnb(&grng);
    }
    v->rng = rnd(&grng) | 1u;
    v->on = 1;
}

static inline float rd(const int16_t *a, const int16_t *b, float m, uint32_t ph, uint32_t sh, uint32_t mask, float sc)
{
    uint32_t i = ph >> sh;
    float f = (float)(int32_t)(ph & mask) * sc, x = (float)a[i], y = (float)b[i];
    x += ((float)a[i + 1u] - x) * f;
    y += ((float)b[i + 1u] - y) * f;
    return x + (y - x) * m;
}
static inline uint32_t f2p(float x) { return (uint32_t)(int32_t)(x * 16777216.0f) << 8; }
static inline float turns(uint32_t p) { return (float)(int32_t)p * (1.0f / 4294967296.0f); }
#define INC(hz) ((uint32_t)((hz) * (4294967296.0f / SR)))

static int mip_for(float hz)             /* the level whose top harmonic folds no lower than ~14 kHz */
{
    int l = 0;
    while (l < NMIP - 1 && (float)MH[l] * hz > 30000.0f)
        l++;
    return l;
}

static void osc_wave(voice_t *v, const rt_t *r, float *a, float *b, float hz, const int16_t (*tb)[FRLEN])
{
    float bm[CTL], pos = fm_clampf(r->b + 0.04f * v->vpos, 0.0f, 1.0f), wa = r->c;
    int wm = wa < 0.01f ? -1 : clamp(r->i3, 0, 3);
    uint32_t j;
    for (j = 0; j < CTL; j++)
        bm[j] = 0.0f;
    if (wm == 3) {                                     /* a sine to bend it */
        uint32_t d0 = INC(hz);
        for (j = 0; j < CTL; j++) {
            bm[j] = fm_sin_turns(turns(v->pb[0]));
            v->pb[0] += d0;
        }
    }
    {
        float p = pos * (float)(NFR - 1), m, wf = 1.0f, wb = 0.5f + 0.44f * wa, wr = 1.0f + 5.0f * wa * wa, wq = 1.0f + 4.0f * wa, fmA = wa * wa * 1.2f, sc, b0, b1;
        int fr0 = (int)p, l, u;
        const int16_t *t0, *t1;
        uint32_t sh, mask;
        if (fr0 > NFR - 2)
            fr0 = NFR - 2;
        m = p - (float)fr0;
        wf = wm == 0 ? 0.5f / (1.0f - wb) : wm == 1 ? wr : wm == 2 ? wq : wm == 3 ? 1.0f + 6.0f * fmA : 1.0f;
        l = mip_for(hz * fm_minf(wf, 5.0f));
        sh = MS_[l];
        mask = (1u << sh) - 1u;
        sc = 1.0f / (float)(1u << sh);
        t0 = &tb[fr0][mo[l]];
        t1 = &tb[fr0 + 1][mo[l]];
        b0 = 0.5f / wb;
        b1 = 0.5f / (1.0f - wb);
        for (u = 0; u < r->uni; u++) {
            uint32_t ph = v->pa[u], d = INC(hz * r->ur[u]);
            float gl = r->ul[u], gr = r->uh[u], x;
            for (j = 0; j < CTL; j++, ph += d) {
                float q;
                switch (wm) {
                case 0:
                    q = (float)(ph >> 8) * (1.0f / 16777216.0f);
                    q = q < wb ? q * b0 : 0.5f + (q - wb) * b1;
                    x = rd(t0, t1, m, f2p(q), sh, mask, sc);
                    break;
                case 1: {
                    float w;
                    q = (float)(ph >> 8) * (1.0f / 16777216.0f);
                    w = (1.0f - q) * 8.0f;
                    x = rd(t0, t1, m, f2p(q * wr), sh, mask, sc);
                    if (w < 1.0f)
                        x *= w * w * (3.0f - 2.0f * w);
                    break;
                }
                case 2:
                    q = fm_clampf(0.5f + ((float)(ph >> 8) * (1.0f / 16777216.0f) - 0.5f) * wq, 0.0f, 0.9999f);
                    x = rd(t0, t1, m, f2p(q), sh, mask, sc);
                    break;
                case 3:
                    x = rd(t0, t1, m, ph + f2p(bm[j] * fmA), sh, mask, sc);
                    break;
                default:
                    x = rd(t0, t1, m, ph, sh, mask, sc);
                }
                a[j] += x * gl;
                b[j] += x * gr;
            }
            v->pa[u] = ph;
        }
    }
}

static inline float saw(uint32_t p, float dt, float idt)       /* a band-limited saw: its corner rounded over two samples */
{
    float t = (float)(p >> 8) * (1.0f / 16777216.0f), x = 2.0f * t - 1.0f;
    if (t < dt) {
        t *= idt;
        x -= t + t - t * t - 1.0f;
    } else if (t > 1.0f - dt) {
        t = (t - 1.0f) * idt;
        x -= t * t + t + t + 1.0f;
    }
    return x;
}
static void osc_analog(voice_t *v, const rt_t *r, float *a, float *b, float hz)
{
    static const float GL[4] = {0.62f, 0.34f, 0.24f, 0.58f}, GR[4] = {0.34f, 0.62f, 0.58f, 0.24f};
    int u;
    uint32_t j;
    for (u = 0; u < (eng_quality > 2 ? 3 : 4); u++) {
        float f = hz * (u < 2 ? 1.0f : r->semi2) * r->ur[u], sh = u < 2 ? r->a : r->c, lv = u < 2 ? 1.0f - 0.3f * r->e : r->e * 0.9f, dt, idt, gl, gr, s0;
        uint32_t d, w = f2p(0.5f - 0.47f * fm_clampf(fm_fabsf(r->b - 0.5f) * 2.0f, 0.0f, 1.0f)), p = v->pa[u];
        if (lv < 0.01f)
            continue;
        f = fm_minf(f, 12000.0f);
        d = INC(f);
        dt = f / SR;
        idt = 1.0f / dt;
        gl = GL[u] * lv * 0.6f;
        gr = GR[u] * lv * 0.6f;
        s0 = 1.0f - 0.35f * sh;
        for (j = 0; j < CTL; j++, p += d) {
            float x = saw(p, dt, idt) * s0;
            if (sh > 0.01f)
                x -= saw(p + w, dt, idt) * sh * s0;
            a[j] += x * gl;
            b[j] += x * gr;
        }
        v->pa[u] = p;
    }
}

static void osc_fm(voice_t *v, const rt_t *r, float *a, float *b, float hz)
{
    float key = fm_clampf(1.0f - (v->pit - 60.0f) * 0.012f, 0.35f, 1.3f), i1, i2, fb = r->d * r->d * 0.22f, xe = v->xenv, vs = 0.45f + 0.55f * v->vel;
    int c;
    uint32_t j;
    i1 = (r->c * r->c * 1.6f) * key * vs;         /* depths, in turns */
    i2 = r->f * r->f * 1.4f * key * vs * xe;
    i1 *= 0.35f + 0.65f * xe;
    for (c = 0; c < 2; c++) {
        float *o = c ? b : a, f = v->fb[c];
        uint32_t *p = &v->pa[c * 3], d = INC(hz * r->ur[c]), d1 = INC(fm_minf(hz * r->ur[c] * r->r1, 15000.0f)), d2 = INC(fm_minf(hz * r->ur[c] * r->r2 * (r->i0 == 5 ? 1.414f : 1.0f), 15000.0f));
        for (j = 0; j < CTL; j++) {
            float m1, m2 = fm_sin_turns(turns(p[2])), x, t0 = turns(p[0]), t1 = turns(p[1]) + f * fb;
            switch (r->i0) {
            case 0: m1 = fm_sin_turns(t1 + m2 * i2); f = m1; x = fm_sin_turns(t0 + m1 * i1); break;                       /* one into the next */
            case 1: m1 = fm_sin_turns(t1); f = m1; x = fm_sin_turns(t0 + m1 * i1 + m2 * i2); break;                       /* two into one */
            case 2: m1 = fm_sin_turns(t1); f = m1; x = 0.6f * (fm_sin_turns(t0 + m1 * i1) + fm_sin_turns(2.0f * t0 + m2 * i2)); break;     /* two pairs */
            case 3: m1 = fm_sin_turns(t1); f = m1; x = 0.78f * fm_sin_turns(t0 + m1 * i1 * 0.6f) + 0.4f * fm_sin_turns(t0 + m2 * i2 * 0.5f); break;     /* tines */
            case 4: m1 = fm_sin_turns(t1); f = m1; x = 0.55f * fm_sin_turns(t0) + 0.8f * r->c * m1 + 0.8f * r->f * m2; break;       /* added, as drawbars */
            default: m1 = fm_sin_turns(t1 * 1.0f + m2 * i2 * 0.4f); f = m1; x = fm_sin_turns(t0 + m1 * i1) * (0.65f + 0.5f * m2 * r->f * xe); break;    /* no scale's ratio */
            }
            p[0] += d; p[1] += d1; p[2] += d2;
            o[j] += x * 0.55f;
        }
        v->fb[c] = f;
        if (eng_quality > 1) {           /* too much for the CPU: the same on both sides */
            for (j = 0; j < CTL; j++)
                b[j] += a[j];
            break;
        }
    }
    v->xenv *= r->cx;
}

static void osc_string(voice_t *v, const rt_t *r, float *a, float *b, float hz, float *k)
{
    float br = r->c, lp = 0.10f + 0.86f * br, t60 = 0.12f * fm_exp2f(r->b * 7.0f), per = SR / hz, dec, pl = 0.06f + 0.44f * r->d,
          bow = v->gate ? fm_minf(1.0f, v->env) : 0.0f, gq = fm_exp2f(-9.966f / (hz * t60));
    uint32_t j;
    dec = r->i0 == 1 ? 1.0f / (per * 0.5f) : 1.0f / per;
    for (j = 0; j < CTL; j++) {
        float in = 0.0f;
        /* what sets it going */
        if (r->i0 == 0) {
            if (v->ex > 0.0f) {
                v->exlp += (rnb(&v->rng) - v->exlp) * (0.06f + 0.5f * br * br);
                in = v->exlp * (2.4f - 1.2f * br) * v->vel;
                v->ex -= dec;
            }
        } else if (r->i0 == 1) {
            if (v->ex > 0.0f) {
                in = fm_sin_turns(0.5f * (1.0f - v->ex)) * 0.30f * v->vel;
                v->ex -= dec;
            }
        } else if (r->i0 == 2) {
            v->exlp += (rnb(&v->rng) - v->exlp) * 0.12f;
            in = bow * (0.10f * (turns(v->pb[0]) * 2.0f) + 0.10f * v->exlp) * (0.4f + 0.6f * v->vel);
            v->pb[0] += INC(hz);
        } else {
            v->exlp += (rnb(&v->rng) - v->exlp) * (0.05f + 0.5f * br);
            in = bow * v->exlp * 0.16f * (0.4f + 0.6f * v->vel);
        }
        {
            float len = per - (1.0f - lp) / lp + 0.00265f * per, g = gq, f, y, o;
            uint32_t i;
            len = fm_clampf(len, 2.0f, (float)KSN - 4.0f);
            i = (uint32_t)len;
            f = len - (float)i;
            y = k[(v->w - i) & (KSN - 1u)] * (1.0f - f) + k[(v->w - i - 1u) & (KSN - 1u)] * f;
            v->klp += (y - v->klp) * lp;
            y = in + v->klp * g;
            if (r->i0 > 1)
                y = satf(y);
            v->kdc += (y - v->kdc) * hz * 2.37e-6f;
            y -= v->kdc;
            k[v->w & (KSN - 1u)] = y + 1e-18f;
            i = (uint32_t)(per * pl);                  /* heard from a point along it */
            o = y - 0.8f * k[(v->w - (i < KSN - 2u ? i : KSN - 2u)) & (KSN - 1u)];
            v->w++;
            if (r->f > 0.01f) {                        /* the box it is on: two broad resonances */
                float y1, y2;
                v->body[0] += 0.0157f * v->body[1]; v->body[1] += 0.0157f * (o - v->body[0] - 0.35f * v->body[1]); y1 = v->body[1];
                v->body[2] += 0.0330f * v->body[3]; v->body[3] += 0.0330f * (o - v->body[2] - 0.40f * v->body[3]); y2 = v->body[3];
                o += (y1 + 0.7f * y2) * r->f * 0.5f;
            }
            a[j] += o * 0.8f;
            b[j] += o * 0.8f;
        }
    }
    for (j = 0; j < 4; j++)
        v->body[j] = fm_flush(v->body[j]);
}

/* A string section: a saw for each player, each with a pitch and a vibrato of its own, an octave above mixed in, the noise of the
 * bow, and the box of the instrument round it all. Solo: one player, whose vibrato comes late. Machine: the string machines of the
 * seventies, one oscillator through three slow and three fast turns a third apart. */
static void osc_ens(voice_t *v, const rt_t *r, float *a, float *b, float hz)
{
    static const float VR[NU] = {5.1f, 5.7f, 4.6f, 6.1f, 5.4f}, DR[NU] = {0.23f, 0.31f, 0.17f, 0.37f, 0.27f};
    float tm = (float)v->w * (1.0f / SR), late = fm_clampf((tm - (r->i0 == 1 ? 0.25f : 0.05f)) * 2.2f, 0.0f, 1.0f), oct = r->a, sc = 1.0f / (1.0f + 0.6f * oct), og = r->uni > 3 ? 0.78f : 0.6f, lp = r->ex[0] * (1.0f - 0.25f * v->vpos * r->d),
          bn = r->b * (0.05f + 0.55f * v->ex * v->ex), bf, st = v->env;
    int u, j;
    for (u = 0; u < r->uni; u++) {
        float ph = turns(v->pb[1]) + (float)u * 0.381f, vib, d, dt, idt, g0 = r->ul[u] * sc, g1 = r->uh[u] * sc;
        uint32_t p = v->pa[u], q;
        if (r->i0 == 2) {                              /* the same for every note: it is one machine */
            float th = (float)u / 3.0f, x = mach_[0] + th, y = mach_[1] + th;
            x -= fm_floorf(x);
            y -= fm_floorf(y);
            vib = (0.16f * fm_sin_turns(x) + 0.05f * fm_sin_turns(y)) * (0.3f + 1.2f * r->d);
        } else {
            float x = tm * VR[u] + ph, y = tm * DR[u] + ph * 1.7f;
            x -= fm_floorf(x);
            y -= fm_floorf(y);
            vib = r->ur[u] + (r->i0 == 1 ? 0.42f : 0.26f) * r->d * late * fm_sin_turns(x) * (0.8f + 0.2f * fm_sin_turns(y)) + 0.035f * fm_sin_turns(y);
            vib -= (1.0f - fm_minf(1.0f, tm * 14.0f)) * r->b * (0.25f + 0.2f * (float)(u % 3));       /* the bow takes hold of the string */
        }
        d = hz * fm_exp2f(vib * (1.0f / 12.0f));
        dt = d / SR;
        idt = 1.0f / dt;
        q = INC(d);
        for (j = 0; j < (int)CTL; j++) {
            float x = saw(p, dt, idt);
            if (oct > 0.01f && u < 3)                  /* three of them are enough up there */
                x += oct * og * saw(p + p, dt * 2.0f, idt * 0.5f);
            p += q;
            a[j] += x * g0;
            b[j] += x * g1;
        }
        v->pa[u] = p;
    }
    bf = fm_minf(0.5f, 6.0f * hz * 2.0f / SR);
    for (j = 0; j < (int)CTL; j++) {
        float x = 0.5f * (a[j] + b[j]), s = 0.5f * (a[j] - b[j]), nz, y;
        v->exlp += (rnb(&v->rng) - v->exlp) * bf;
        nz = v->exlp * bn * (0.4f + 0.6f * st);
        x += nz;
        v->klp += (x - v->klp) * lp;                   /* how bright: the bow near the bridge, or far */
        v->kdc += (s - v->kdc) * lp;
        y = v->klp;
        /* the box: air at 280 Hz, wood at 460 Hz, the bridge at 2.4 kHz */
        v->body[0] += 0.0399f * v->body[1]; v->body[1] += 0.0399f * (y - v->body[0] - 0.55f * v->body[1]);
        v->body[2] += 0.0655f * v->body[3]; v->body[3] += 0.0655f * (y - v->body[2] - 0.45f * v->body[3]);
        v->fb[0] += 0.342f * v->fb[1]; v->fb[1] += 0.342f * (y - v->fb[0] - 0.8f * v->fb[1]);
        y = y * (1.0f - 0.35f * r->f) + r->f * (0.40f * v->body[1] + 0.38f * v->body[3] + 0.45f * v->fb[1]);
        a[j] = y + v->kdc;
        b[j] = y - v->kdc;
    }
    v->ex *= 0.9955f;
    v->w += CTL;
    for (j = 0; j < 4; j++)
        v->body[j] = fm_flush(v->body[j]);
    v->fb[0] = fm_flush(v->fb[0]); v->fb[1] = fm_flush(v->fb[1]);
    v->klp = fm_flush(v->klp); v->kdc = fm_flush(v->kdc);
}

volatile float eng_bend[NT];
static float npit[NS] = {57.0f, 57.0f, 57.0f, 57.0f};           /* the newest note's pitch */
static void voice_run(int s, int vi, float *L, float *R, uint32_t n, int show)
{
    voice_t *v = &vc[s][vi];
    const rt_t *r = &rt[s];
    const float bend = eng_bend[s];
    uint32_t i, j;
    for (i = 0; i < n; i += CTL) {
        float e0 = v->env, e1, hz, cut, amp0, amp1, pan, a[CTL], b[CTL], fc;
        if (v->die)
            v->env *= 0.72f;                           /* its place is wanted elsewhere */
        else if (!v->gate)
            v->env *= r->cr;
        else if (v->est == 0) {
            v->env += r->da;
            if (v->env >= 1.0f) {
                v->env = 1.0f;
                v->est = 1;
            }
        } else
            v->env = r->sus + (v->env - r->sus) * r->cd;
        v->menv *= r->cmd;
        e1 = v->env;
        if (e1 < (v->die ? 0.004f : 0.00015f) && (!v->gate || v->est || v->die)) {
            v->on = 0;
            return;
        }
        v->pit += (v->tgt - v->pit) * r->gli;
        hz = 440.0f * fm_exp2f((v->pit - 69.0f + r->tune + bend + 0.012f * v->vdet) / 12.0f);
        hz = fm_clampf(hz, 20.0f, 12000.0f);
        for (j = 0; j < CTL; j++)
            a[j] = b[j] = 0.0f;
        switch (r->ins) {
        case I_WAVE: osc_wave(v, r, a, b, hz, (const int16_t (*)[FRLEN])mem_[s].w); break;
        case I_ANALOG: osc_analog(v, r, a, b, hz); break;
        case I_FM: osc_fm(v, r, a, b, hz); break;
        case I_ENS: osc_ens(v, r, a, b, hz); break;
        default: osc_string(v, r, a, b, hz, mem_[s].k[vi]); break;
        }
        if (r->ins <= I_ANALOG) {
            if (r->g > 0.01f) {
                uint32_t d = INC(hz * 0.5f);
                for (j = 0; j < CTL; j++) {
                    float x = fm_sin_turns(turns(v->ps)) * r->g * 0.5f;
                    v->ps += d;
                    a[j] += x;
                    b[j] += x;
                }
            }
            if (r->h > 0.01f)
                for (j = 0; j < CTL; j++) {
                    a[j] += rnb(&v->rng) * r->h * r->h * 0.35f;
                    b[j] += rnb(&v->rng) * r->h * r->h * 0.35f;
                }
        }
        /* --- the filter: wide open it is left out --- */
        cut = r->cut + r->fenv * v->menv + 0.10f * v->vcut + (v->vel - 0.8f) * 1.2f;
        if (r->ins == I_STRING || r->ins == I_FM)
            cut += 0.3f;
        cut = fm_clampf(cut, 0.0f, 9.9f);
        v->cut = v->cut < 0.0f ? cut : v->cut + (cut - v->cut) * 0.35f;
        fc = 20.0f * fm_exp2f(v->cut);
        if (!(r->ft <= FT_LP12 && r->cut > 9.95f && r->fenv >= 0.0f)) {
            float g = fm_tanf(FM_PI * fm_minf(fc, 19000.0f) / SR), k = 2.0f - 1.9f * r->res * (r->ft == FT_LP24 ? 0.94f : 1.0f), a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1,
                  a3 = g * a2, k2 = 1.55f, c1 = 1.0f / (1.0f + g * (g + k2)), c2 = g * c1, c3 = g * c2;
            int ch;
            for (ch = 0; ch < 2; ch++) {
                float *x = ch ? b : a, *s = v->s[ch], s0 = s[0], s1 = s[1], s2 = s[2], s3 = s[3];
                for (j = 0; j < CTL; j++) {
                    float in = x[j], v1, v2, v3;
                    v3 = in - s1;
                    v1 = a1 * s0 + a2 * v3;
                    v2 = s1 + a2 * s0 + a3 * v3;
                    s0 = 2.0f * v1 - s0;
                    s1 = 2.0f * v2 - s1;
                    if (r->ft == FT_LP24) {
                        v3 = v2 - s3;
                        v1 = c1 * s2 + c2 * v3;
                        v2 = s3 + c2 * s2 + c3 * v3;
                        s2 = 2.0f * v1 - s2;
                        s3 = 2.0f * v2 - s3;
                        x[j] = v2;
                    } else
                        x[j] = r->ft == FT_LP12 ? v2 : r->ft == FT_BP ? v1 * (0.6f + k) : r->ft == FT_HP ? in - k * v1 - v2 : in - k * v1;
                }
                s[0] = fm_flush(fm_clampf(s0, -8.0f, 8.0f));
                s[1] = fm_flush(fm_clampf(s1, -8.0f, 8.0f));
                s[2] = fm_flush(fm_clampf(s2, -8.0f, 8.0f));
                s[3] = fm_flush(fm_clampf(s3, -8.0f, 8.0f));
            }
        }
        amp0 = 0.42f * (0.35f + 0.65f * v->vel);
        amp1 = (e1 - e0) * amp0 / (float)CTL;
        amp0 *= e0;
        pan = 0.08f * v->vpan;
        {
            float pl = pan > 0.0f ? 1.0f - pan : 1.0f, pr = pan < 0.0f ? 1.0f + pan : 1.0f;
            for (j = 0; j < CTL; j++) {
                L[i + j] += a[j] * amp0 * pl;
                R[i + j] += b[j] * amp0 * pr;
                amp0 += amp1;
            }
        }
        if (show) {
            o_cut[s] = fc;
            o_env[s] = e1;
            o_est[s] = !v->gate ? 2 : v->est ? 1 : 0;
            npit[s] = v->pit + r->tune;
        }
    }
}

/* ------------------------------------------------------------ the drum rack: sixteen pads, two kits --- */
typedef struct { const uint8_t *d; uint32_t i, n; int p, ix, on; float a, b, fr, rate, env, dec, gl, gr, rs, last; } pad_t;
PLAT_SPARE static pad_t pd_[NT][NPAD];
static const float LPAN[NLANE] = {0.0f, 0.0f, 0.06f, 0.18f, 0.18f, -0.22f, -0.28f, 0.32f};
static const float LGAIN[NLANE] = {0.62f, 0.44f, 0.36f, 0.25f, 0.23f, 0.42f, 0.27f, 0.28f};
static const uint8_t LGRP[NLANE] = {4, 5, 5, 6, 6, 7, 7, 7};      /* the knob that sets its level */
static const int8_t IX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
static const int16_t SS[89] = {7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157,
    173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749,
    3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767};
static struct { float lp[2], hp[2]; } dt_[NT];
static float kick_[NT], duck_[NT];           /* the kick's own peak; how far each track is pushed down */

static void pad_hit(int t, int note, float vel)
{
    const float *q = sv[t];
    int i = (note - 36) & 15, l = i & 7, k = (eng_ty[t][Y_INS] + (i >> 3)) % NKIT * NLANE + l;
    pad_t *pd = pd_[t], *v = &pd[i];
    float lv = k7(q[LGRP[l]]), g = LGAIN[l] * lv * lv * 1.6f * (0.12f + 0.88f * vel * vel);
    v->rs += v->on ? v->last : 0.0f;                   /* what was sounding fades, and does not click */
    v->d = &DRUM_D[DRUM[k].at];
    v->n = DRUM[k].n;
    v->ix = DRUM[k].i0;
    v->i = 0;
    v->p = 0;
    v->a = v->b = 0.0f;
    v->fr = 1.0f;
    v->rate = fm_exp2f(kb(q[0]));
    v->env = 1.0f;
    v->dec = q[1] >= 126.0f ? 1.0f : fm_expf(-1.0f / (SR * 0.012f * fm_exp2f(k7(q[1]) * 6.0f)));
    v->gl = g * (1.0f - LPAN[l]);
    v->gr = g * (1.0f + LPAN[l]);
    v->on = 1;
    if (l == 3 && pd[i + 1].on)                        /* a closed hat closes the open one */
        pd[i + 1].dec = 0.9975f;
    if (t == (eng_sel & 3))
        o_pad[i]++;
}
static void drums_run(int t, float *L, float *R, uint32_t n)
{
    const float *q = sv[t];
    pad_t *pd = pd_[t];
    int l, c;
    uint32_t j;
    float tone = kb(q[2]), pu = k7(q[3]);
    kick_[t] = 0.0f;
    for (l = 0; l < NPAD; l++) {
        pad_t *v = &pd[l];
        float top = 0.0f;
        if (!v->on && fm_fabsf(v->rs) < 0.0001f)
            continue;
        for (j = 0; j < n; j++) {
            float x = 0.0f;
            if (v->on) {
                while (v->fr >= 1.0f) {
                    int cc, s, dd;
                    if (v->i >= v->n) {
                        v->on = 0;
                        v->b = 0.0f;
                        break;
                    }
                    cc = v->d[v->i >> 1] >> ((v->i & 1u) * 4u) & 15;
                    v->i++;
                    s = SS[v->ix];
                    dd = (s >> 3) + ((cc & 4) ? s : 0) + ((cc & 2) ? s >> 1 : 0) + ((cc & 1) ? s >> 2 : 0);
                    v->p = clamp((cc & 8) ? v->p - dd : v->p + dd, -32768, 32767);
                    v->ix = clamp(v->ix + IX[cc & 7], 0, 88);
                    v->a = v->b;
                    v->b = (float)v->p * (1.0f / 32000.0f);
                    v->fr -= 1.0f;
                }
                x = (v->a + (v->b - v->a) * v->fr) * v->env;
                v->fr += v->rate;
                v->env *= v->dec;
            }
            v->last = x;
            x += v->rs;
            v->rs *= 0.985f;
            top = fm_maxf(top, fm_fabsf(x));
            L[j] += x * v->gl;
            R[j] += x * v->gr;
        }
        if (!(l & 7))
            kick_[t] = fm_maxf(kick_[t], 3.0f * top * fm_maxf(v->gl, v->gr));      /* as loud as the kit is after its effects */
        if (v->env < 0.0003f)
            v->on = 0;
        v->rs = fm_flush(v->rs);
    }
    for (c = 0; c < 2; c++) {
        float *x = c ? R : L, lp = dt_[t].lp[c], hp = dt_[t].hp[c], fl = tone < 0.0f ? fm_exp2f(tone * 6.5f) : 1.0f, fh = tone > 0.0f ? 0.003f * fm_exp2f(tone * 5.0f) : 0.0f, dr = 1.0f + 5.0f * pu,
              mk = (1.0f + 0.9f * pu) / dr;
        for (j = 0; j < n; j++) {
            float y = x[j];
            lp += (y - lp) * fl;
            y = lp;
            hp += (y - hp) * fh;
            y -= hp;
            x[j] = pu > 0.01f ? satf(y * dr) * mk * (1.0f + pu) : y;
        }
        dt_[t].lp[c] = fm_flush(lp);
        dt_[t].hp[c] = fh > 0.0f ? fm_flush(hp) : 0.0f;
    }
}

/* ------------------------------------------------------------ notes: the keys and the clips, through the scale, the chord, the arpeggiator --- */
#define QN 128u
static volatile uint32_t nq[QN];
static volatile uint32_t nq_w, nq_r;
static volatile uint32_t flush_;
static volatile int play_req = -1, rec_req = -1, clr_req = -1, la_req[NT] = {-1, -1, -1, -1};
static uint8_t cnt[NS][128];             /* how many hold each note of the instrument */
static uint8_t held[NS][16];             /* for one voice at a time: the last is heard */
static uint32_t nheld[NS];
static float last_pit[NS] = {57.0f, 57.0f, 57.0f, 57.0f};

void eng_note(int t, int note, int vel)
{
    if (nq_w - nq_r < QN && note >= 0 && note < 128) {
        nq[nq_w % QN] = (uint32_t)note | (uint32_t)clamp(vel, 0, 127) << 8 | (uint32_t)(t & 3) << 16;
        nq_w++;
    }
}

static void v_on(int s, int note, float vel)
{
    static const uint8_t CAP[5] = {9, 8, 6, 5, 4};     /* voices, all three together */
    int i, k, b = -1, lim = eng_quality > 2 ? 3 : eng_quality > 1 ? 4 : NV, all = 0;
    uint32_t old = 0;
    voice_t *vs = vc[s];
    float from = rt[s].gli < 1.0f ? last_pit[s] : (float)note;
    if (rt[s].mode) {
        int was = vs[0].on && vs[0].gate;
        for (i = 1; i < NV; i++)
            vs[i].gate = 0;
        voice_start(s, 0, note, vel, was && rt[s].mode == 2, vs[0].on && rt[s].gli < 1.0f ? 0.0f : from);
        vs[0].age = ++age_;
        last_pit[s] = (float)note;
        b = 0;
    } else {
        for (i = 0; i < NV; i++)                       /* the same note again, else a free voice, else the oldest */
            if (vs[i].on && vs[i].note == note) {
                b = i;
                break;
            }
        for (i = 0; b < 0 && i < lim; i++)
            if (!vs[i].on)
                b = i;
        if (b < 0)
            for (i = 0; i < lim; i++) {
                uint32_t a = age_ - vs[i].age + (vs[i].gate ? 0u : 100000u);
                if (b < 0 || a > old) {
                    old = a;
                    b = i;
                }
            }
        voice_start(s, b, note, vel, 0, from);
        vs[b].age = ++age_;
        last_pit[s] = (float)note;
    }
    for (k = 0; k < NS; k++)
        for (i = 0; i < NV; i++)
            all += vc[k][i].on && !vc[k][i].die;
    if (all > CAP[clamp(eng_quality, 0, 4)]) {         /* too many: one let go goes, else the oldest of the track that plays the most: a lead held over chords stays */
        voice_t *w = 0;
        old = 0;
        for (k = 0; k < NS; k++) {
            uint32_t m = 0;
            for (i = 0; i < NV; i++)
                m += vc[k][i].on && !vc[k][i].die && vc[k][i].gate;
            for (i = 0; i < NV; i++) {
                voice_t *x = &vc[k][i];
                uint32_t a = age_ - x->age + (x->gate ? m * 1000000u : 100000000u);
                if (x->on && !x->die && x != &vs[b] && a > old) {
                    old = a;
                    w = x;
                }
            }
        }
        if (w)
            w->die = 1;
    }
}
static void ins_note(int t, int note, int vel)
{
    int s = t, i;
    uint32_t k;
    uint8_t *h;
    if (note < 0 || note > 127)
        return;
    if (eng_dr[t]) {
        if (vel)
            pad_hit(t, note, (float)vel / 127.0f);
        return;
    }
    h = held[s];
    if (vel) {
        if (cnt[s][note] < 255)
            cnt[s][note]++;
        for (k = 0; k < nheld[s]; k++)
            if (h[k] == note || nheld[s] == 16u) {     /* it moves to the end; or the first makes room */
                for (; k + 1u < nheld[s]; k++)
                    h[k] = h[k + 1u];
                nheld[s]--;
                break;
            }
        h[nheld[s]++] = (uint8_t)note;
        v_on(s, note, (float)vel / 127.0f);
        return;
    }
    if (!cnt[s][note] || --cnt[s][note])
        return;
    for (k = 0; k < nheld[s]; k++)
        if (h[k] == note) {
            for (; k + 1u < nheld[s]; k++)
                h[k] = h[k + 1u];
            nheld[s]--;
            break;
        }
    if (rt[s].mode && nheld[s] && vc[s][0].on && vc[s][0].gate && vc[s][0].note == note) {        /* back to the key still down */
        int b = h[nheld[s] - 1u];
        voice_start(s, 0, b, vc[s][0].vel, 1, rt[s].gli < 1.0f ? 0.0f : (float)b);
        last_pit[s] = (float)b;
        return;
    }
    for (i = 0; i < NV; i++)
        if (vc[s][i].on && vc[s][i].note == note)
            vc[s][i].gate = 0;
}

/* the arpeggiators; on the drums it rolls the pads held */
static struct { uint8_t h[16], v[16]; uint32_t n; int i, on[16]; uint32_t non, off, last; } ar[NT];
static uint8_t cho[NS][128][4], chd[NS][128];          /* what each key sent, so its end lets go of the same */
static const uint16_t SCM[NSCALE] = {0xFFF, 0xAB5, 0x5AD, 0x6AD, 0x5AB, 0x9AD, 0x295, 0x4A9, 0x4E9};
static const int8_t CH[NCHORD][3] = {{0, 0, 0}, {12, 0, 0}, {7, 0, 0}, {7, 12, 0}, {4, 7, 0}, {3, 7, 0}, {4, 7, 11}, {3, 7, 10}, {5, 7, 0}};

static int in_scale(int n)               /* the nearest note of the song's scale, at or under */
{
    int k, sc = clamp(sg.scale, 0, NSCALE - 1);
    for (k = 0; k < 12; k++)
        if (SCM[sc] >> (((n - k - sg.key) % 12 + 12) % 12) & 1)
            return n - k;
    return n;
}
static void arp_quiet(int t)
{
    while (ar[t].non)
        ins_note(t, ar[t].on[--ar[t].non], 0);
}
static void arp_in(int t, int note, int vel)
{
    uint32_t i;
    if (!eng_ty[t][Y_ARP]) {
        ins_note(t, note, vel);
        return;
    }
    for (i = 0; i < ar[t].n; i++)
        if (ar[t].h[i] == note) {
            for (; i + 1u < ar[t].n; i++) {
                ar[t].h[i] = ar[t].h[i + 1u];
                ar[t].v[i] = ar[t].v[i + 1u];
            }
            ar[t].n--;
            break;
        }
    if (vel && ar[t].n < 16u) {
        if (!ar[t].n) {
            ar[t].i = -1;
            if (!o_run)
                ar[t].last = 0xFFFFFFFFu;              /* nothing plays: the first note is on time by definition */
        }
        ar[t].h[ar[t].n] = (uint8_t)note;
        ar[t].v[ar[t].n++] = (uint8_t)vel;
    }
    if (!ar[t].n)
        arp_quiet(t);
}
static uint8_t who[NS][128];            /* who holds each key: 1 the clip, 2 the hands */
static void note_in(int t, int note, int vel, uint32_t by)
{
    int k, s = t, c;
    if (note < 0 || note > 127)
        return;
    if (eng_dr[t]) {
        arp_in(t, note, vel);
        return;
    }
    who[s][note] = (uint8_t)(vel ? who[s][note] | by : who[s][note] & ~by);
    if (!vel && who[s][note])                          /* the other one still holds it */
        return;
    for (k = 0; k < 4; k++)
        if (chd[s][note] >> k & 1)
            arp_in(t, cho[s][note][k], 0);
    chd[s][note] = 0;
    if (!vel)
        return;
    c = clamp(eng_ty[t][Y_CHORD], 0, NCHORD - 1);
    for (k = 0; k < 4; k++) {
        int o = in_scale(note), j;
        if (k) {
            if (!CH[c][k - 1])
                break;
            o = in_scale(o + CH[c][k - 1]);
        }
        for (j = 0; j < k; j++)
            if ((chd[s][note] >> j & 1) && cho[s][note][j] == o)
                break;
        if (j < k || o < 0 || o > 127)
            continue;
        cho[s][note][k] = (uint8_t)o;
        chd[s][note] |= (uint8_t)(1u << k);
        arp_in(t, o, vel);
    }
}
static uint32_t swung(uint32_t t)        /* the off-beat sixteenths come late */
{
    uint32_t r = t % 48u, s = (uint32_t)(sg.swing & 127u) * 12u / 127u;
    if (t % 24u)                                       /* a triplet stays where it is */
        return t;
    return t - r + (r < 24u ? r * (24u + s) / 24u : 24u + s + (r - 24u) * (24u - s) / 24u);
}
static void arp_tick(int t)              /* once a tick */
{
    const float *v = sv[t];
    uint32_t len = RATE_T[ki(v[P_ARATE], NRATE)], st = eng_clk / len, i, k, m;
    int sty = ki(v[P_ASTY], 5), vel, noct = !eng_dr[t] ? clamp(ki(v[P_AOCT], 5), 1, 4) : 1;
    uint8_t o[16];
    if (ar[t].non && ar[t].off && !--ar[t].off)
        arp_quiet(t);
    if (!ar[t].n)
        return;
    if (len == 24u && (st & 1u) && eng_clk < swung(st * len))
        return;
    if (st == ar[t].last)
        return;
    ar[t].last = st;
    for (i = 0; i < ar[t].n; i++) {                    /* the keys held, low to high */
        for (k = i; k && ar[t].h[o[k - 1u]] > ar[t].h[i]; k--)
            o[k] = o[k - 1u];
        o[k] = (uint8_t)i;
    }
    m = ar[t].n * (uint32_t)noct;
    ar[t].i++;
    arp_quiet(t);
    if (sty == 4 || eng_dr[t]) {
        for (i = 0; i < ar[t].n && ar[t].non < 16u; i++) {
            int nn = ar[t].h[i] + 12 * (ar[t].i % noct);
            ins_note(t, nn, ar[t].v[i]);
            ar[t].on[ar[t].non++] = nn;
        }
    } else {
        k = (uint32_t)ar[t].i % m;
        if (sty == 1)
            k = m - 1u - k;
        else if (sty == 2 && m > 2u) {
            k = (uint32_t)ar[t].i % (2u * m - 2u);
            k = k < m ? k : 2u * m - 2u - k;
        } else if (sty == 3)
            k = (rnd(&grng) >> 12) % m;
        vel = ar[t].v[o[k % ar[t].n]];
        i = ar[t].h[o[k % ar[t].n]] + 12u * (k / ar[t].n);
        if (i > 127u)
            i -= 12u;
        ins_note(t, (int)i, clamp((ar[t].i & 3) ? vel * 9 / 10 : vel, 1, 127));
        ar[t].on[ar[t].non++] = (int)i;
    }
    ar[t].off = (uint32_t)fm_maxf(2.0f, (float)len * k7(v[P_AGATE]) - 0.5f);
}
static struct { uint8_t note, on; uint16_t left; } cs[NT][16];         /* the clips' notes sounding */
static void notes_off(int t)
{
    int i;
    for (i = 0; i < 16; i++)
        cs[t][i].on = 0;
    ar[t].n = ar[t].non = 0;
    ar[t].last = 0xFFFFFFFFu;
    for (i = 0; i < 128; i++)
        cnt[t][i] = chd[t][i] = who[t][i] = 0;
    for (i = 0; i < NV; i++)
        vc[t][i].gate = 0;
    nheld[t] = 0;
}

/* ------------------------------------------------------------ the clips --- */
PLAT_POOL static struct { int ev; uint32_t at; } rh[128];              /* being recorded: ev + 1 */
PLAT_POOL static uint8_t skip[NEV];      /* put a little ahead by the grid: heard already */
PLAT_POOL static struct { int t, c, n; ev_t ev[NEV]; } undo;
static int armed, rec_t, rec_c;
uint32_t bar_ticks(int b) { return b == 17 ? TPB : b == 18 ? 2u * TPB : (uint32_t)(b >= 4 ? 4 : b >= 2 ? 2 : 1) * 4u * TPB; }
uint32_t clip_len(int t) { return bar_ticks(sg.bars[t][sg.clip[t] & 3]); }

static void clip_off(int t)
{
    int i;
    for (i = 0; i < 16; i++)
        if (cs[t][i].on) {
            cs[t][i].on = 0;
            note_in(t, cs[t][i].note, 0, 1u);
        }
}
static void rec_end(void)
{
    int i;
    for (i = 0; i < 128; i++)
        rh[i].ev = 0;
    for (i = 0; i < NEV; i++)
        skip[i] = 0;
}
static void rec_note(int t, int note, int vel)
{
    int c = sg.clip[t] & 3;
    uint32_t len = clip_len(t), pos = eng_clk % len, at, g = !(sg.t[t].tern >> c & 1u) ? 24u : !eng_dr[t] ? 16u : 32u;
    ev_t *e;
    if (t != rec_t || c != rec_c) {
        rec_end();
        rec_t = t;
        rec_c = c;
    }
    if (vel) {
        int n = sg.nev[t][c];
        if (n >= NEV) {
            o_full = 1;
            return;
        }
        at = (pos + g / 2u) / g * g;                   /* to the nearest sixteenth, or triplet */
        e = &sev[t][c][n];
        skip[n] = at >= pos;
        e->at = at % len;
        e->len = 8u;
        e->note = (uint32_t)note;
        e->vel = (uint32_t)clamp(vel / 4, 1, 31);
        rh[note].ev = n + 1;
        rh[note].at = eng_clk;
        __asm__ volatile("" ::: "memory");
        sg.nev[t][c] = (uint8_t)(n + 1);
    } else if (rh[note].ev) {
        int k = rh[note].ev - 1;
        uint32_t d = eng_clk - rh[note].at;
        rh[note].ev = 0;
        if (!eng_dr[t] && k < sg.nev[t][c] && sev[t][c][k].note == (uint32_t)note)
            sev[t][c][k].len = (uint32_t)clamp((int32_t)(d < len ? d : len) / 3, 2, 511);
    }
}
static void clip_tick(int t)             /* once a tick, while it runs */
{
    int c, n, i, k, dr = eng_dr[t];
    uint32_t len, pos;
    for (i = 0; i < 16; i++)
        if (cs[t][i].on && !--cs[t][i].left) {
            cs[t][i].on = 0;
            note_in(t, cs[t][i].note, 0, 1u);
        }
    if (o_q[t] >= 0 && eng_clk % (4u * TPB) == 0u) {   /* the clip that waited for the bar */
        clip_off(t);
        sg.clip[t] = (uint8_t)o_q[t];
        o_q[t] = -1;
    }
    c = sg.clip[t] & 3;
    n = sg.nev[t][c] > NEV ? NEV : sg.nev[t][c];
    len = clip_len(t);
    pos = eng_clk % len;
    for (i = 0; i < n; i++) {
        ev_t e = sev[t][c][i];
        uint32_t d = pos - swung(e.at), hits = dr && e.len >= 256u ? (uint32_t)clamp((int)(e.len & 15u), 1, 12) : 1u, w = dr && e.len >= 256u && (e.len & 16u) ? 32u : 24u;
        if (e.at >= len || (d && (d >= w || d * hits % w >= hits)))
            continue;                                  /* a roll: so many hits in its step */
        if (!d && t == rec_t && c == rec_c && skip[i]) {
            skip[i] = 0;
            continue;
        }
        for (k = 0; k < 16; k++)                       /* the same note still on: it ends first */
            if (cs[t][k].on && cs[t][k].note == e.note) {
                cs[t][k].on = 0;
                note_in(t, (int)e.note, 0, 1u);
            }
        for (k = 0; k < 16 && cs[t][k].on; k++) ;
        if (k == 16)
            continue;
        note_in(t, (int)e.note, d ? (int)e.vel * 3 + 3 : (int)e.vel * 4 + 3, 1u);
        cs[t][k].note = (uint8_t)e.note;
        cs[t][k].left = (uint16_t)(dr ? w / hits : e.len ? e.len * 3u : 1u);
        cs[t][k].on = 1;
    }
}
static uint32_t out_, chase_;            /* the tracks the render has let go of, a bit each; those just taken back */
static void chase(int t)                 /* another sound while it plays: the notes the clip is in the middle of start with it */
{
    int c = sg.clip[t] & 3, n = sg.nev[t][c] > NEV ? NEV : sg.nev[t][c], i, k = 0;
    uint32_t len = clip_len(t), pos = eng_clk % len;
    for (i = 0; i < n && k < 16; i++) {
        ev_t e = sev[t][c][i];
        uint32_t d = (pos + len - swung(e.at) % len) % len;
        if (e.at >= len || !d || d + 6u >= e.len * 3u || cs[t][k].on)
            continue;
        note_in(t, (int)e.note, (int)e.vel * 4 + 3, 1u);
        cs[t][k].note = (uint8_t)e.note;
        cs[t][k].left = (uint16_t)(e.len * 3u - d);
        cs[t][k++].on = 1;
    }
}
static void run(int on)
{
    int t;
    if (on == o_run)
        return;
    if (on) {
        eng_clk = 0;
        eng_clkf = 0.0f;
        for (t = 0; t < NT; t++)
            ar[t].last = 0xFFFFFFFFu;
    } else {
        o_rec = 0;
        for (t = 0; t < NT; t++) {
            clip_off(t);
            if (o_q[t] >= 0)
                sg.clip[t] = (uint8_t)o_q[t];
            o_q[t] = -1;
        }
    }
    rec_end();
    o_run = on;
}
static void clips(void)
{
    int t;
    for (t = 0; t < NT; t++)
        if (!(out_ >> t & 1u))
            clip_tick(t);
}
static int ck_on;                        /* the click, all through this recording: there were no drums to follow */
static void rec_on(void)
{
    int t;
    o_rec = 1;
    ck_on = eng_click;
    for (t = 0; t < NT; t++)
        if (eng_dr[t] && sg.nev[t][sg.clip[t] & 3] && !eng_ty[t][Y_MUTE])
            ck_on = 0;
}
static void requests(void)
{
    int t, i;
    uint32_t f = flush_;
    for (t = 0; chase_ && t < NT; t++)
        if ((chase_ >> t & 1u) && o_run && !eng_dr[t])
            chase(t);
    chase_ = 0;
    if (f) {
        flush_ = 0;
        for (t = 0; t < NT; t++)
            if (f >> t & 1u) {
                clip_off(t);
                notes_off(t);
            }
    }
    if (clr_req >= 0) {
        int c;
        t = clr_req & 3;
        c = sg.clip[t] & 3;
        clr_req = -1;
        clip_off(t);
        rec_end();
        if (sg.nev[t][c]) {
            undo.t = t;
            undo.c = c;
            undo.n = sg.nev[t][c];
            for (i = 0; i < undo.n; i++)
                undo.ev[i] = sev[t][c][i];
            sg.nev[t][c] = 0;
        } else if (undo.t == t && undo.c == c && undo.n) {
            for (i = 0; i < undo.n; i++)
                sev[t][c][i] = undo.ev[i];
            sg.nev[t][c] = (uint8_t)undo.n;
        }
    }
    for (t = 0; t < NT; t++)
        if (la_req[t] >= 0) {
            if (o_run)
                o_q[t] = la_req[t] == sg.clip[t] ? -1 : la_req[t];
            else
                sg.clip[t] = (uint8_t)(la_req[t] & 3);
            la_req[t] = -1;
        }
    if (play_req >= 0) {
        armed = 0;
        if (play_req && o_rec)
            rec_on();
        else
            o_rec = 0;
        i = play_req;
        play_req = -1;
        if (i != o_run) {
            run(i);
            if (i)
                clips();
        }
    }
    if (rec_req >= 0) {
        if (!rec_req)
            armed = 0, o_rec = 0;
        else if (o_run)
            rec_on();
        else
            armed = 1, o_rec = 2;
        rec_req = -1;
    }
    while (nq_r != nq_w) {
        uint32_t e = nq[nq_r % QN];
        int note = (int)(e & 127u), vel = (int)(e >> 8 & 127u);
        t = (int)(e >> 16 & 3u);
        nq_r++;
        if (out_ >> t & 1u)
            continue;
        if (vel && armed) {
            armed = 0;
            run(1);
            clips();
            rec_on();
        }
        if (o_run && o_rec == 1 && t == eng_sel)
            rec_note(t, note, vel);
        note_in(t, note, vel, 2u);
    }
}
static void ticks(uint32_t n)            /* the clock moved on, and what it sets off */
{
    int t;
    for (t = 0; t < NT; t++)                           /* a first note does not wait for a tick */
        if (eng_ty[t][Y_ARP] && ar[t].last == 0xFFFFFFFFu && ar[t].n) {
            if (!o_run && !ar[(t + 1) & 3].n && !ar[(t + 2) & 3].n && !ar[(t + 3) & 3].n)
                eng_clk = 0, eng_clkf = 0.0f;
            arp_tick(t);
        }
    eng_clkf += (float)n * (float)clamp(sg.bpm, 40, 220) * (float)TPB / (60.0f * SR);
    while (eng_clkf >= 1.0f) {
        eng_clkf -= 1.0f;
        eng_clk++;
        if (o_run)
            clips();
        for (t = 0; t < NT; t++)
            if (eng_ty[t][Y_ARP])
                arp_tick(t);
    }
    o_clk = eng_clk;
}

/* ------------------------------------------------------------ the knobs, and an LFO on any of them --- */
static struct { float ph, hold, y; } lo_[NLFO];
static int snap_ = 1;
static void knobs(uint32_t n)
{
    int t, p, i;
    for (t = 0; t < NG; t++)
        for (p = 0; p < (t == TG ? 8 : NP); p++) {
            float x = eng_v[t][p], d = x - sm[t][p];
            sv[t][p] = sm[t][p] = snap_ || d > 40.0f || d < -40.0f || fm_fabsf(d) < 0.02f ? x : sm[t][p] + d * 0.12f;
        }
    snap_ = 0;
    for (i = 0; i < NLFO; i++) {
        int dep = eng_lf[i].dep, sh = eng_lf[i].shp, r = eng_lf[i].rate;
        float lo = (float)eng_lf[i].lo, hi = (float)eng_lf[i].hi, a = (float)dep * (1.0f / 127.0f);
        t = eng_lf[i].trk;
        p = eng_lf[i].par;
        if (!dep || t >= NG || p >= NP) {
            o_lfo[i] = 0.0f;
            continue;
        }
        if (r >= LSYNC) {
            uint32_t c = SYNC_T[clamp(r - LSYNC, 0, NSYNC - 1)];
            float q = ((float)(eng_clk % c) + eng_clkf) / (float)c;
            if (q < lo_[i].ph)
                lo_[i].hold = rnb(&grng);
            lo_[i].ph = q;
        } else {
            lo_[i].ph += 0.04f * fm_exp2f((float)r / 95.0f * 8.6f) * (float)n / SR;
            if (lo_[i].ph >= 1.0f) {
                lo_[i].ph -= 1.0f;
                lo_[i].hold = rnb(&grng);
            }
        }
        lo_[i].y += (lfo_shape(sh, lo_[i].ph, lo_[i].hold) - lo_[i].y) * 0.45f;       /* its corners: a few milliseconds */
        o_lfo[i] = lo_[i].y;
        sv[t][p] = fm_clampf(sv[t][p] + lo_[i].y * a * a * (hi - lo) * 0.75f, lo, hi);
    }
}

/* ------------------------------------------------------------ the render --- */
PLAT_SPARE static float tb[NT][2][BK];              /* what each track gives */
static float fd[NT];                     /* .. faded for a change: 0 it is silent */
static float fon[NT];                    /* its effect, let in */
static volatile uint32_t hold_ = 15u, held_ = 15u;
static int newest[NS];
static float now_bpm = 120.0f;

static void track_run(int t)
{
    float *L = tb[t][0], *R = tb[t][1], pk = 0.0f;
    uint32_t j;
    int i;
    for (j = 0; j < BK; j++)
        L[j] = R[j] = 0.0f;
    if (eng_dr[t])
        drums_run(t, L, R, BK);
    else
        for (i = 0; i < NV; i++)
            if (vc[t][i].on)
                voice_run(t, i, L, R, BK, i == newest[t]);
    fx_all(t, eng_ty[t][Y_ON] | (uint32_t)eng_ty[t][Y_ON2] << 8, sv[t], L, R, BK, now_bpm, eng_dr[t] ? 48.0f : npit[t]);
    for (j = 0; j < BK; j++) {
        if (!(fm_fabsf(L[j]) < 40.0f)) L[j] = 0.0f;    /* never out of hand, whatever a knob asks */
        if (!(fm_fabsf(R[j]) < 40.0f)) R[j] = 0.0f;
        pk = fm_maxf(pk, fm_maxf(fm_fabsf(L[j]), fm_fabsf(R[j])));
    }
    fon[t] = pk;
}
static void job(uint32_t mask)           /* these tracks: on the second core when it runs */
{
    int t;
    for (t = 0; t < NT; t++)
        if (mask >> t & 1u)
            track_run(t);
}
static int track_cost(int t)
{
    static const uint8_t C[NIT] = {4, 4, 3, 2, 6};
    int i, c = 0;
    if (eng_dr[t]) {
        for (i = 0; i < NPAD; i++)
            c += pd_[t][i].on;
        c = 1 + (c + 1) / 2;
    } else
        for (i = 0; i < NV; i++)
            c += vc[t][i].on ? C[clamp(rt[t].ins, 0, NIT - 1)] + (rt[t].ins == I_WAVE ? rt[t].uni / 2 : 0) : 0;
    return c + fx_cost(t);
}

static float lim_g = 1.0f, out_g, tg_g, hpx[2], hpy[2], gl_[NT], gr_[NT], mu_[NT] = {1, 1, 1, 1}, sL[2][BK], sR[2][BK];
static uint32_t ck_b = 0xFFFFFFFFu, ck_p, ck_d;
static float ck_e;
static void quiet(int t)                 /* a track let go of: nothing of it is left */
{
    int i;
    notes_off(t);
    kick_[t] = 0.0f;
    for (i = 0; i < NPAD; i++) {
        pd_[t][i].on = 0;
        pd_[t][i].rs = 0.0f;
    }
    for (i = 0; i < NV; i++)
        vc[t][i].on = 0;
}

static void sides(void)                  /* the sidechains: each track under the peaks of its source, muted or not */
{
    static uint32_t k;
    static uint8_t top, low;
    static int was;
    static float pk_[NT + 1];
    float db[NT + 1];
    int t, i, c;
    for (i = 0; i <= NT; i++) {                        /* 0 the kick, 1.. the tracks */
        float x = 0.0f;
        t = i ? i - 1 : 0;
        if (i)
            x = fon[t];
        else
            for (c = NT - 1; c >= 0; c--)              /* the kick of whichever tracks are drums */
                if (eng_dr[c] && kick_[c] >= x) {
                    x = kick_[c];
                    t = c;
                }
        pk_[i] = fm_maxf(x, pk_[i] * (1.0f - (float)BK / (SR * 0.04f)));        /* a low note's own wave does not count */
        db[i] = 6.0206f * fm_log2f(pk_[i] * 0.05f * fm_exp2f((float)eng_ty[t][Y_TRIM] * 0.06644f) + 0.0001f);
    }
    for (t = 0; t < NT; t++) {
        const float *v = sv[t];
        float to;
        c = clamp(sg.t[t].src, 1, NT + 1) - 1;
        to = fm_clampf((db[c] + 48.0f - 48.0f * k7(v[P_THR])) * (1.0f / 9.0f), 0.0f, 1.0f);
        float sec = to > duck_[t] ? tmap(v[P_SATK], 0.0008f, 12.0f) : tmap(v[P_SREL], 0.02f, 9.0f);
        duck_[t] += (to - duck_[t]) * (1.0f - fm_expf(-(float)BK * 4.6f / (SR * sec)));
        duck_[t] = fm_flush(duck_[t]);
        if (t == (eng_sel & 3)) {                      /* its picture */
            int a = clamp((int)((db[c] + 80.0f) * 3.0f), 0, 255), b = clamp((int)(fm_minf(1.0f, k7(v[P_SIDE]) * 1.1f) * duck_[t] * 255.0f), 0, 255);
            if (was != t * 8 + c) {
                was = t * 8 + c;
                for (i = 0; i < NSIDE; i++)
                    o_side[i][0] = o_side[i][1] = 0;
            }
            top = a > top ? (uint8_t)a : top;
            low = b > low ? (uint8_t)b : low;
            if (++k >= (uint32_t)(SR * 0.009f) / BK) {
                o_side[o_sidew % NSIDE][0] = top;
                o_side[o_sidew % NSIDE][1] = low;
                o_sidew++;
                k = top = low = 0;
            }
        }
    }
}
void eng_render(int32_t *lr, uint32_t total, float gain)
{
    uint32_t at, j;
    for (at = 0; at < total; at += BK) {
        float L[BK], R[BK], eL[BK], eR[BK], pk, tg;
        uint32_t n = BK, h = hold_, his = 0;
        int t, i, on2, c1 = 9, c2 = 0, cost[NT], nv = 0;
        for (t = 0; t < NT; t++) {
            if ((h >> t & 1u) && fd[t] <= 0.0f && !(out_ >> t & 1u)) {
                quiet(t);
                out_ |= 1u << t;
            } else if (!(h >> t & 1u)) {
                chase_ |= out_ & 1u << t;
                out_ &= ~(1u << t);
            }
        }
        held_ = out_ & h;
        if (out_ == 15u) {                             /* the song is not ours to read */
            nq_r = nq_w;
            snap_ = 1;
            for (j = 0; j < 2u * n; j++)
                lr[2u * at + j] = 0;
            for (j = 0; j < n; j++)
                sL[0][j] = sL[1][j] = sR[0][j] = sR[1][j] = 0.0f;
            o_out *= 0.9f;
            continue;
        }
        now_bpm = (float)clamp(sg.bpm, 40, 220);
        for (i = 0; i < 2; i++) {
            mach_[i] += (i ? 5.9f : 0.62f) * (float)n / SR;
            mach_[i] -= mach_[i] >= 1.0f ? 1.0f : 0.0f;
        }
        knobs(n);
        for (t = 0; t < NT; t++)
            if (!eng_dr[t])
                make_rt(&rt[t], t);
        requests();
        ticks(n);
        for (t = 0; t < NS; t++)
            for (i = 0, newest[t] = 0; i < NV; i++) {
                nv += vc[t][i].on;
                if (vc[t][i].on && vc[t][i].age >= vc[t][newest[t]].age)
                    newest[t] = i;
            }
        o_nv = nv;
        for (t = 0; t < NT; t++)
            cost[t] = out_ >> t & 1u ? 0 : track_cost(t);
        for (i = 0; i < NT; i++) {                     /* the dearest first, to the core with less to do */
            int b = -1;
            for (t = 0; t < NT; t++)
                if (cost[t] > 0 && (b < 0 || cost[t] > cost[b]))
                    b = t;
            if (b < 0)
                break;
            if (c2 <= c1) {
                his |= 1u << b;
                c2 += cost[b];
            } else
                c1 += cost[b];
            cost[b] = -1 - cost[b];
        }
        for (t = 0; t < NT; t++)
            if (out_ >> t & 1u)
                for (j = 0; j < n; j++)
                    tb[t][0][j] = tb[t][1][j] = 0.0f;
        on2 = his && plat_cpu2_on() && plat_cpu2_run(job, his);
        job(~out_ & 15u & ~his);
        for (j = 0; j < n; j++)
            eL[j] = eR[j] = 0.0f;
        fx_echo(sv[TG], sL[0], sR[0], eL, eR, n, now_bpm);       /* what was sent a step ago */
        for (j = 0; j < n; j++) {
            sL[1][j] += eL[j] * 0.2f;
            sR[1][j] += eR[j] * 0.2f;
        }
        fx_verb(&sv[TG][G_DEC], sL[1], sR[1], eL, eR, n);
        if (his && (!on2 || plat_cpu2_wait() != 0))
            job(his);
        for (j = 0; j < n; j++) {
            L[j] = eL[j];
            R[j] = eR[j];
            sL[0][j] = sL[1][j] = sR[0][j] = sR[1][j] = 0.0f;
        }
        sides();
        for (t = 0; t < NT; t++) {
            const float *v = sv[t];
            float lv = k7(v[P_LEV]), pn = kb(v[P_PAN]), mu = eng_ty[t][Y_MUTE] ? 0.0f : 1.0f, g, a, b, da, db, f0 = fd[t], df, e = k7(v[P_ECHO]), r = k7(v[P_VERB]);
            const float *x = tb[t][0], *y = tb[t][1];
            mu_[t] += fm_clampf(mu - mu_[t], -0.12f, 0.12f);
            fd[t] = fm_clampf(f0 + ((h >> t & 1u) ? -0.16f : 0.16f), 0.0f, 1.0f);
            df = (fd[t] - f0) / (float)n;
            if (out_ >> t & 1u)
                fd[t] = f0 = df = 0.0f;
            g = lv * lv * 1.6f * mu_[t] * (0.05f * fm_exp2f((float)eng_ty[t][Y_TRIM] * 0.06644f)) * (1.0f - fm_minf(1.0f, k7(v[P_SIDE]) * 1.1f) * duck_[t]);
            a = g * (pn > 0.0f ? 1.0f - pn : 1.0f);
            b = g * (pn < 0.0f ? 1.0f + pn : 1.0f);
            da = (a - gl_[t]) / (float)n;
            db = (b - gr_[t]) / (float)n;
            e *= e;
            r *= r;
            for (j = 0; j < n; j++) {
                float l, q;
                gl_[t] += da;
                gr_[t] += db;
                f0 += df;
                l = x[j] * gl_[t] * f0;
                q = y[j] * gr_[t] * f0;
                L[j] += l;
                R[j] += q;
                sL[0][j] += l * e;
                sR[0][j] += q * e;
                sL[1][j] += l * r;
                sR[1][j] += q * r;
            }
            gl_[t] = a;
            gr_[t] = b;
            pk = fon[t] * g;
            if (out_ >> t & 1u)
                pk = 0.0f;
            o_lev[t] += (pk - o_lev[t]) * (pk > o_lev[t] ? 0.5f : 0.05f);
        }
        fx_glue(k7(sv[TG][G_GLUE]), L, R, n);
        if (o_run && o_rec == 1 && ck_on) {
            uint32_t b = eng_clk / TPB;
            if (b != ck_b) {
                ck_b = b;
                ck_e = 1.0f;
                ck_d = INC(b % 4u ? 1050.0f : 1580.0f);
            }
        } else
            ck_b = 0xFFFFFFFFu;
        if (ck_e > 0.001f)
            for (j = 0; j < n; j++) {
                float x = fm_sin_turns(turns(ck_p)) * ck_e * 0.05f;
                ck_p += ck_d;
                ck_e *= 0.9985f;
                L[j] += x;
                R[j] += x;
            }
        tg_g = 0.05f * fm_exp2f((float)(sg.gain & 127u) * 0.06644f);
        {
            const float *x = eng_all ? L : tb[eng_sel & 3][0], *y = eng_all ? R : tb[eng_sel & 3][1];
            float k = eng_all ? 0.6f * tg_g : 0.5f;
            for (j = 0; j < n; j += 2u) {
                o_scope[o_scw % NSCOPE] = (int16_t)(fm_clampf((x[j] + y[j]) * k, -1.0f, 1.0f) * 32000.0f);
                o_scw++;
            }
        }
        for (pk = 0.0f, j = 0; j < n; j++) {           /* nothing under 25 Hz to the speaker */
            float a = L[j] * tg_g, b = R[j] * tg_g;
            if (!(fm_fabsf(a) < 50.0f) || !(fm_fabsf(b) < 50.0f))
                a = b = 0.0f;
            L[j] = a - hpx[0] + 0.9964f * hpy[0];
            R[j] = b - hpx[1] + 0.9964f * hpy[1];
            hpx[0] = a;
            hpx[1] = b;
            hpy[0] = L[j] = fm_flush(L[j]);
            hpy[1] = R[j] = fm_flush(R[j]);
            pk = fm_maxf(pk, fm_maxf(fm_fabsf(L[j]), fm_fabsf(R[j])));
        }
        o_out += (pk - o_out) * (pk > o_out ? 0.5f : 0.04f);
        tg = pk > 0.8f ? 0.8f / pk : 1.0f;
        {
            float g0 = lim_g, dg;
            lim_g = tg < lim_g ? tg : lim_g + (tg - lim_g) * 0.012f;
            dg = (lim_g - g0) / (float)n;
            for (j = 0; j < n; j++) {
                float a, b;
                g0 += dg;
                out_g += (gain - out_g) * 0.004f;
                a = fm_clampf(L[j] * g0, -1.5f, 1.5f);
                b = fm_clampf(R[j] * g0, -1.5f, 1.5f);
                a -= 0.1481481f * a * a * a;           /* a rounded top, whole scale at 1.5 */
                b -= 0.1481481f * b * b * b;
                lr[2u * (at + j)] = (int32_t)(a * out_g);
                lr[2u * (at + j) + 1u] = (int32_t)(b * out_g);
            }
        }
    }
}

/* ------------------------------------------------------------ from the main loop --- */
void eng_hold(uint32_t tracks)
{
    held_ &= tracks;
    hold_ = tracks;
}
int eng_held(uint32_t tracks) { return (held_ & tracks) == tracks; }
void eng_rebuild(int t)
{
    fx_none(t);
    dt_[t].lp[0] = dt_[t].lp[1] = dt_[t].hp[0] = dt_[t].hp[1] = 0.0f;
}
void eng_flush(int t) { flush_ |= 1u << t; }
void eng_play(int on) { play_req = on; }
void eng_rec(int on) { rec_req = on; }
void eng_launch(int t, int clip) { la_req[t & 3] = clip; }
void eng_clip_clear(int t) { clr_req = t; }
void eng_panic(void) { flush_ = 15u; }

void eng_init(void)
{
    uint32_t i, o = 0;
    for (i = 0; i < 512u; i++) {
        tw_c[i] = fm_cosf(FM_TWO_PI * (float)i / 1024.0f);
        tw_s[i] = fm_sinf(FM_TWO_PI * (float)i / 1024.0f);
    }
    for (i = 0; i < NMIP; i++) {
        mo[i] = (uint16_t)o;
        o += MN[i] + 1u;
    }
    for (i = 0; i < NT; i++)
        ar[i].last = 0xFFFFFFFFu;
    fx_init();
}
#ifdef PLAT_HOST
int eng_gates(int t)                     /* for the tests: the voices of a track still held */
{
    int i, n = 0;
    for (i = 0; i < NV; i++)
        n += vc[t][i].on && vc[t][i].gate && !vc[t][i].die;
    return n;
}
#endif
