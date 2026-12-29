/* SPDX-License-Identifier: MPL-2.0
 * Built on fm1-base (Copyright (C) 2026 Charles Vestal), MPL-2.0. */
/* RACK's sound. Four tracks, each drums or a synthesizer. Each is the same short row: a sound, a filter, an envelope, the
 * ten effects in a row, each on or off, then its level and what it sends to the echo and the reverb they share. Any knob can have an LFO of its own. The main
 * loop owns sg (the song as saved) and writes eng_v, eng_ty, eng_lf from it; the render reads those, and the clips. */
#pragma once
#include <stdint.h>

#define SR 44100.0f
#define BK 64u                           /* the render's step: notes start on one */
#define CTL 16u                          /* the envelopes' step */
#define NT 4                             /* tracks */
#define NG 5                             /* .. and what they share, as if it were a fifth */
#define TG 4
#define NS NT                            /* any of them can be a synthesizer, or drums */
#define NV 5                             /* voices of one */
#define NU 5                             /* unison lines, at most */
#define NCL 4                            /* clips of a track */
#define NEV 192                          /* notes of a clip */
#define TPB 96                           /* clock ticks a beat */
#define NLFO 16
#define NPAD 16

/* a track's knobs */
enum { P_SND, P_CUT = 8, P_RES, P_FENV, P_FDEC, P_A, P_D, P_S, P_R, P_SIDE = 16, P_THR, P_SATK, P_SREL, P_EQQ, P_EQT, P_ECHO = 24, P_VERB, P_LEV, P_PAN, P_GLIDE, P_ARATE = 32, P_ASTY, P_AGATE, P_AOCT, P_X = 40, NP = P_X + 80 };
/* what they share */
enum { G_TIME, G_FB, G_TONE, G_WOB, G_DEC, G_DAMP, G_LOW, G_GLUE };
/* a track's kinds */
enum { Y_INS, Y_FT, Y_MODE, Y_FX, Y_CHORD, Y_ARP, Y_MUTE, Y_TRIM, Y_ON, Y_ON2, NY };       /* Y_FX: the effect shown; Y_ON, Y_ON2: those that are on, a bit each */
enum { I_WAVE, I_ANALOG, I_FM, I_STRING, I_ENS, NIT };
enum { F_NONE, F_FILTER, F_EQ, F_SAT, F_CRUSH, F_COMP, F_PAN, F_CHORUS, F_PHASER, F_REPEAT, F_RESO, NFX };
#define P_XF(f) (P_X + ((f) - 1) * 8)     /* an effect's eight knobs. The EQ has four more: P_EQQ, and P_EQT the shape of each band */
enum { EQ_OFF = 1, EQ_LCUT, EQ_LSHELF, EQ_BELL, EQ_NOTCH, EQ_HSHELF, EQ_HCUT };     /* 0: a project from before */
extern const uint8_t FXO[NFX - 1];       /* the order the sound goes through them */
enum { FT_LP24, FT_LP12, FT_BP, FT_HP, FT_NOTCH, NFT };
enum { LS_SINE, LS_TRI, LS_SAW, LS_SQR, LS_RND, NLS };
#define NREC 12                          /* wavetables */
#define NFR 6                            /* .. frames of one */
#define LSYNC 96                         /* an LFO's rate from here on: in time with the tempo */
#define NSYNC 13
#define NRATE 8
#define NKITS 4
#define NCHORD 9
#define NSCALE 9                         /* 0: every note */

typedef struct { uint8_t y[NY], p[NP]; int8_t oct; uint8_t snd, tern, src; } trk_t;       /* tern: the clips counted in threes, a bit each; src: what pushes it down, 1 the kick, 2.. the tracks; 0 a project of before; tern's high half: the track's type + 1, 0 the one its place says */
typedef struct { uint8_t trk, par, rate, dep, shp, rsv; } lfo_t;      /* dep 0: free */
typedef struct { uint32_t at : 11, len : 9, note : 7, vel : 5; } ev_t;           /* len in 3 ticks, vel in 4s; on the drums len is 256 + how many hits, for a roll; + 16: in a third of a beat */
typedef struct {
    uint32_t magic;
    char name[14];
    uint8_t bpm, swing, gain, key, scale, rsv;
    trk_t t[NT];
    uint8_t g[8];
    lfo_t lf[NLFO];
    uint8_t clip[NT], bars[NT][NCL], nev[NT][NCL];
} song_t;
extern song_t sg;
extern ev_t sev[NT][NCL][NEV];

extern volatile float eng_v[NG][NP];
extern volatile uint8_t eng_ty[NT][NY], eng_dr[NT];      /* eng_dr: this track is drums; changed while it is held */
typedef struct { volatile uint8_t trk, par, rate, dep, shp, lo, hi; } elfo_t;
extern elfo_t eng_lf[NLFO];

void eng_init(void);
/* silent until the first eng_hold(0): the FM-1 renders before the app has loaded anything */
void eng_hold(uint32_t tracks);          /* these fade, then the render lets go of them; the others play */
int eng_held(uint32_t tracks);           /* 1: it has let go of all of them */
void eng_rebuild(int t);                 /* held: the track's sound is new (its wavetable: eng_table) */
void eng_table(int t, int r, float *tmp);        /* wavetable r, for this track; while it plays, too. tmp: 2048 floats to work in */
void eng_note(int t, int note, int vel); /* the keys: vel 0 off. From the main loop */
void eng_flush(int t);                   /* its notes let go */
void eng_panic(void);
void eng_render(int32_t *lr, uint32_t n, float gain);
void eng_play(int on);
void eng_rec(int on);                    /* on while stopped: the first note starts */
void eng_launch(int t, int clip);        /* on the next bar; now when nothing plays */
void eng_clip_clear(int t);              /* the clip it is on .. and again: puts it back */

extern volatile float eng_bend[NT];       /* the computer's pitch wheel, semitones */
extern volatile int eng_quality, eng_sel;       /* the track shown: what is recorded, and seen */
/* for the screen */
extern volatile int o_run, o_rec, o_q[NT];      /* o_q: the clip that waits for the bar, -1 */
extern volatile uint32_t o_clk;          /* the clock, always running */
extern volatile float o_lev[NT], o_out, o_env[NT], o_cut[NT], o_fx[NT][NFX], o_lfo[NLFO];
#define NSIDE 256
extern volatile uint8_t o_side[NSIDE][2];        /* the sidechain of the track shown: its source's peaks in thirds of a dB over -80, how far it is pushed down */
extern volatile uint32_t o_sidew;
extern volatile uint32_t o_pad[NPAD];
extern volatile int o_nv;
#define NSCOPE 256
extern volatile int16_t o_scope[NSCOPE];
extern volatile uint32_t o_scw;
const int16_t *eng_wave(int t, int fr);  /* 256 samples (and the first again) of a frame */
float fx_curve(int type, float drive, float x);  /* the saturator's shape, for its picture */
uint32_t bar_ticks(int b);               /* a clip's length as it is kept: 1, 2, 4 bars; 17 a quarter of one, 18 a half */
uint32_t clip_len(int t);                /* ticks */
extern volatile int eng_all, eng_click;  /* the picture is of everything, not of the track shown; a click while recording with no drums */
extern volatile int o_est[NT], o_full;   /* the newest note: attack 0, then 1, let go 2; a recording found its clip full */

/* fx.c */
#define NSPEC 512u
extern volatile int eng_spec;            /* the EQ is on the screen: what leaves it is kept, below */
void eng_spectrum(float *tmp, float *db, int n);        /* n heights from 20 Hz to 20 kHz, each as far from the last by ear; tmp: 1024 floats to work in */
extern int16_t spec_[2][NSPEC];          /* as it is, and at an eighth of the rate for the lows */
extern volatile uint32_t spec_w[2];
void fx_init(void);
float eq_db(const float *v, const float *w, int b, float f);     /* its eight knobs, the four others: what band b does at f, for the picture */
void fx_clear_sends(void);
int fx_cost(int t);
void fx_all(int t, uint32_t on, const float *v, float *L, float *R, uint32_t n, float bpm, float root);       /* those that are on, one after the other */
void fx_none(int t);                     /* held: they start from nothing */
void fx_glue(float amt, float *L, float *R, uint32_t n);
void fx_echo(const float *v, const float *iL, const float *iR, float *L, float *R, uint32_t n, float bpm);      /* added to L, R */
void fx_verb(const float *v, const float *iL, const float *iR, float *L, float *R, uint32_t n);
extern const uint16_t RATE_T[NRATE], SYNC_T[NSYNC];      /* ticks */
extern uint32_t eng_clk;                 /* ticks */
extern float eng_clkf;                   /* .. and through one */
