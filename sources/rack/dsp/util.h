/* SPDX-License-Identifier: MPL-2.0
 * Built on fm1-base (Copyright (C) 2026 Charles Vestal), MPL-2.0. */
#pragma once
#include "eng.h"
#include "plat.h"
#include "fastmath.h"
static inline uint32_t rnd(uint32_t *s) { return *s = *s * 1664525u + 1013904223u; }
static inline float rnf(uint32_t *s) { return (float)(rnd(s) >> 8) * (1.0f / 16777216.0f); }      /* 0..1 */
static inline float rnb(uint32_t *s) { return rnf(s) * 2.0f - 1.0f; }
static inline float k7(float v) { return fm_clampf(v, 0.0f, 127.0f) * (1.0f / 127.0f); }
static inline float kb(float v) { return fm_clampf((v - 64.0f) * (1.0f / 63.0f), -1.0f, 1.0f); }
static inline int ki(float v, int n) { int i = (int)(v + 0.5f); return i < 0 ? 0 : i >= n ? n - 1 : i; }     /* an index, 0..n-1 */
static inline float tmap(float v, float lo, float oct) { return lo * fm_exp2f(k7(v) * oct); }
static inline float hz7(float v) { return 20.0f * fm_exp2f(k7(v) * 10.0f); }
static inline float satf(float x)        /* tanh, near enough */
{
    x = fm_clampf(x, -3.0f, 3.0f);
    return x * (27.0f + x * x) / (27.0f + 9.0f * x * x);
}
static inline float lfo_shape(int sh, float p, float hold)
{
    return sh == LS_SINE ? fm_sin_turns(p) : sh == LS_TRI ? (p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p)
        : sh == LS_SAW ? 1.0f - 2.0f * p : sh == LS_SQR ? (p < 0.5f ? 1.0f : -1.0f) : hold;
}
