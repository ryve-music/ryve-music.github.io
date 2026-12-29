/* SPDX-License-Identifier: MPL-2.0
 * Built on fm1-base (Copyright (C) 2026 Charles Vestal), MPL-2.0. */
/* What each part of a track shows: its name, its knobs. tools/make_songs.py reads this too: one knob a brace. */
static const char *const REC_N[NREC] = {"Analog", "Pulse", "Vowel", "Comb", "FM", "Sync", "Glass", "Fold", "Steps", "Drift", "Organ", "Peak"};
static const char *const WRP_N[4] = {"Bend", "Sync", "Squeeze", "FM"};
static const char *const FT_N[NFT] = {"Low 24", "Low 12", "Band", "High", "Notch"};
static const char *const LS_N[NLS] = {"Sine", "Triangle", "Saw", "Square", "Random"};
static const char *const MO_N[3] = {"Poly", "Mono", "Legato"};
static const char *const AL_N[6] = {"Stack", "Pair", "Twin", "Keys", "Organ", "Bell"};
static const char *const EN_N[3] = {"Section", "Solo", "Machine"};
static const char *const EQ_N[8] = {"-", "Off", "Low cut", "Low shelf", "Bell", "Notch", "High shelf", "High cut"};
static const char *const EX_N[4] = {"Pluck", "Mallet", "Bow", "Air"};
static const char *const KIT_N_[NKITS] = {"Studio", "Eight", "Glass", "Dust"};
static const char *const RT_N[NRATE] = {"1/1", "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
static const char *const SY_N[NSYNC] = {"4 bars", "2 bars", "1 bar", "1/2", "1/4.", "1/4", "1/4T", "1/8.", "1/8", "1/8T", "1/16", "1/16T", "1/32"};
static const char *const AM_N[5] = {"Up", "Down", "Bounce", "Random", "Chord"};
static const char *const NO_N[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static const char *const SC_N[NSCALE] = {"Free", "Major", "Minor", "Dorian", "Phrygian", "Harmonic", "Penta maj", "Penta min", "Blues"};
static const char *const SH_N[5] = {"Warm", "Tube", "Hard", "Fold", "Sine"};
static const char *const PS_N[4] = {"Sine", "Triangle", "Duck", "Gate"};
static const char *const GR_N[6] = {"1/4", "1/8", "1/8T", "1/16", "1/32", "1/64"};
static const char *const IV_N[5] = {"1/4", "1/2", "1 bar", "2 bars", "4 bars"};
static const char *const RC_N[5] = {"Unison", "Octaves", "Fifths", "Major", "Minor"};
static const char *const RK_N[13] = {"Keys", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};

static const char *const CH_N[NCHORD] = {"One note", "Octave", "Fifth", "Power", "Major", "Minor", "Major 7", "Minor 7", "Sus 4"};

enum { K_NO, K_PCT, K_BI, K_ENUM, K_INT, K_HZ, K_LRATE, K_TA, K_TD, K_SEMI, K_DB, K_OCT, K_RATIO, K_DBN, K_Q };
typedef struct { const char *name; uint8_t kind, lo, hi, def; const char *const *n; } pd_t;
typedef struct { const char *name; pd_t p[8]; } dev_ty;
#define TUNE {"Tune", K_SEMI, 40, 88, 64, 0}
static const dev_ty DI[NIT] = {
    [I_WAVE] = {"Wavetable", {
        {"Table", K_ENUM, 0, 11, 0, REC_N}, {"Position", K_PCT, 0, 127, 30, 0}, {"Warp", K_PCT, 0, 127, 0, 0}, {"Width", K_PCT, 0, 127, 0, 0},
        {"Warp by", K_ENUM, 0, 3, 0, WRP_N}, {"Sub", K_PCT, 0, 127, 0, 0}, {"Noise", K_PCT, 0, 127, 0, 0}, TUNE}},
    [I_ANALOG] = {"Analog", {
        {"Shape", K_PCT, 0, 127, 0, 0}, {"Width", K_PCT, 0, 127, 64, 0}, {"Second", K_PCT, 0, 127, 60, 0}, {"Pitch 2", K_SEMI, 40, 88, 64, 0},
        {"Detune", K_PCT, 0, 127, 35, 0}, {"Sub", K_PCT, 0, 127, 0, 0}, {"Noise", K_PCT, 0, 127, 0, 0}, TUNE}},
    [I_FM] = {"FM", {
        {"Algo", K_ENUM, 0, 5, 1, AL_N}, {"Ratio", K_RATIO, 0, 15, 2, 0}, {"Amount", K_PCT, 0, 127, 50, 0}, {"Feedback", K_PCT, 0, 127, 0, 0},
        {"Ratio 2", K_RATIO, 0, 15, 4, 0}, {"Amount 2", K_PCT, 0, 127, 20, 0}, {"Decay", K_TD, 0, 127, 70, 0}, TUNE}},
    [I_STRING] = {"String", {
        {"Played by", K_ENUM, 0, 3, 0, EX_N}, {"Ring", K_PCT, 0, 127, 80, 0}, {"Bright", K_PCT, 0, 127, 80, 0}, {"Position", K_PCT, 0, 127, 30, 0},
        {"Body", K_PCT, 0, 127, 40, 0}, {0}, {0}, TUNE}},
    [I_ENS] = {"Strings", {
        {"Played by", K_ENUM, 0, 2, 0, EN_N}, {"Bow", K_PCT, 0, 127, 40, 0}, {"Bright", K_PCT, 0, 127, 70, 0}, {"Vibrato", K_PCT, 0, 127, 60, 0},
        {"Width", K_PCT, 0, 127, 90, 0}, {"Body", K_PCT, 0, 127, 70, 0}, {"Octave", K_PCT, 0, 127, 20, 0}, TUNE}},
};
static const dev_ty DD = {"Drum kit", {
        {"Tune", K_BI, 1, 127, 64, 0}, {"Decay", K_PCT, 0, 127, 127, 0}, {"Tone", K_BI, 1, 127, 64, 0}, {"Punch", K_PCT, 0, 127, 0, 0},
        {"Kick", K_PCT, 0, 127, 100, 0}, {"Snare", K_PCT, 0, 127, 100, 0}, {"Hats", K_PCT, 0, 127, 100, 0}, {"Perc", K_PCT, 0, 127, 100, 0}}};
static const dev_ty DF[NFX] = {
    [F_NONE] = {"No effect", {{0}}},
    [F_FILTER] = {"Auto Filter", {
        {"Freq", K_HZ, 0, 127, 90, 0}, {"Reso", K_PCT, 0, 127, 40, 0}, {"Drive", K_PCT, 0, 127, 0, 0}, {"Follow", K_BI, 1, 127, 64, 0},
        {"Type", K_ENUM, 0, 4, 1, FT_N}, {0}, {0}, {0}}},
    [F_EQ] = {"EQ", {
        {"Low gain", K_DB, 0, 127, 64, 0}, {"Mid gain", K_DB, 0, 127, 64, 0}, {"High gain", K_DB, 0, 127, 64, 0}, {"Mid freq", K_HZ, 0, 127, 72, 0},
        {"Low freq", K_HZ, 0, 127, 34, 0}, {"High freq", K_HZ, 0, 127, 100, 0}, {"Low Q", K_Q, 0, 127, 25, 0}, {"Mid Q", K_Q, 0, 127, 32, 0}}},
    [F_SAT] = {"Saturator", {
        {"Drive", K_PCT, 0, 127, 50, 0}, {"Shape", K_ENUM, 0, 4, 0, SH_N}, {"Tone", K_BI, 1, 127, 64, 0}, {"Dry/Wet", K_PCT, 0, 127, 127, 0}, {0}, {0}, {0}, {0}}},
    [F_CRUSH] = {"Crusher", {
        {"Bits", K_INT, 1, 12, 8, 0}, {"Rate", K_PCT, 0, 127, 40, 0}, {"Jitter", K_PCT, 0, 127, 0, 0}, {"Dry/Wet", K_PCT, 0, 127, 127, 0}, {0}, {0}, {0}, {0}}},
    [F_COMP] = {"Compressor", {
        {"Thresh", K_DBN, 0, 127, 70, 0}, {"Ratio", K_PCT, 0, 127, 70, 0}, {"Attack", K_TA, 20, 100, 55, 0}, {"Release", K_TD, 0, 90, 40, 0},
        {"Makeup", K_PCT, 0, 127, 50, 0}, {"Dry/Wet", K_PCT, 0, 127, 127, 0}, {0}, {0}}},
    [F_PAN] = {"Auto Pan", {
        {"Amount", K_PCT, 0, 127, 80, 0}, {"Rate", K_ENUM, 0, 12, 5, SY_N}, {"Phase", K_PCT, 0, 127, 127, 0}, {"Shape", K_ENUM, 0, 3, 0, PS_N}, {0}, {0}, {0}, {0}}},
    [F_CHORUS] = {"Chorus", {
        {"Rate", K_PCT, 0, 127, 40, 0}, {"Amount", K_PCT, 0, 127, 60, 0}, {"Feedback", K_PCT, 0, 127, 0, 0}, {"Dry/Wet", K_PCT, 0, 127, 64, 0}, {0}, {0}, {0}, {0}}},
    [F_PHASER] = {"Phaser", {
        {"Rate", K_PCT, 0, 127, 35, 0}, {"Amount", K_PCT, 0, 127, 80, 0}, {"Feedback", K_PCT, 0, 127, 60, 0}, {"Dry/Wet", K_PCT, 0, 127, 64, 0},
        {"Center", K_HZ, 20, 110, 70, 0}, {0}, {0}, {0}}},
    [F_REPEAT] = {"Beat Repeat", {
        {"Grid", K_ENUM, 0, 5, 3, GR_N}, {"Every", K_ENUM, 0, 4, 2, IV_N}, {"Chance", K_PCT, 0, 127, 127, 0}, {"Length", K_PCT, 0, 127, 40, 0},
        {"Pitch", K_PCT, 0, 127, 0, 0}, {"Fade", K_PCT, 0, 127, 0, 0}, {"Dry/Wet", K_PCT, 0, 127, 127, 0}, {0}}},
    [F_RESO] = {"Resonator", {
        {"Decay", K_PCT, 0, 127, 80, 0}, {"Color", K_PCT, 0, 127, 80, 0}, {"Pitch", K_SEMI, 40, 88, 64, 0}, {"Dry/Wet", K_PCT, 0, 127, 50, 0},
        {"Follow", K_ENUM, 0, 12, 0, RK_N}, {"Chord", K_ENUM, 0, 4, 2, RC_N}, {0}, {0}}},
};
static const pd_t EQX[4] = {{"High Q", K_Q, 0, 127, 25, 0}, {"Low shape", K_ENUM, 1, 7, EQ_LSHELF, EQ_N}, {"Mid shape", K_ENUM, 1, 7, EQ_BELL, EQ_N}, {"High shape", K_ENUM, 1, 7, EQ_HSHELF, EQ_N}};     /* the EQ's four more: P_EQQ.. */
static const uint8_t EQP[12] = {P_EQT, P_XF(F_EQ) + 4, P_XF(F_EQ), P_XF(F_EQ) + 6, P_EQT + 1, P_XF(F_EQ) + 3, P_XF(F_EQ) + 1, P_XF(F_EQ) + 7, P_EQT + 2, P_XF(F_EQ) + 5, P_XF(F_EQ) + 2, P_EQQ};     /* .. and all twelve as they are shown: four a band */
static const dev_ty D_FILT = {"Filter", {
        {"Cutoff", K_HZ, 0, 127, 100, 0}, {"Reso", K_PCT, 0, 127, 20, 0}, {"Env", K_BI, 1, 127, 64, 0}, {"Env time", K_TD, 0, 127, 60, 0}, {0}, {0}, {0}, {0}}};
static const dev_ty D_ENV = {"Envelope", {
        {"Attack", K_TA, 0, 127, 3, 0}, {"Decay", K_TD, 0, 127, 70, 0}, {"Sustain", K_PCT, 0, 127, 90, 0}, {"Release", K_TD, 0, 127, 45, 0}, {0}, {0}, {0}, {0}}};
static const dev_ty D_SIDE = {"Sidechain", {
        {"Amount", K_PCT, 0, 127, 0, 0}, {"Thresh", K_DBN, 0, 127, 48, 0}, {"Attack", K_TA, 0, 80, 14, 0}, {"Release", K_TD, 20, 110, 62, 0}, {0}, {0}, {0}, {0}}};
static const dev_ty D_MIX = {"Mix", {
        {"Echo", K_PCT, 0, 127, 0, 0}, {"Reverb", K_PCT, 0, 127, 0, 0}, {"Level", K_PCT, 0, 127, 100, 0}, {"Pan", K_BI, 1, 127, 64, 0},
        {"Glide", K_PCT, 0, 127, 0, 0}, {0}, {0}, {0}}};
static const dev_ty D_MIX0 = {"Mix", {
        {"Echo", K_PCT, 0, 127, 0, 0}, {"Reverb", K_PCT, 0, 127, 0, 0}, {"Level", K_PCT, 0, 127, 100, 0}, {"Pan", K_BI, 1, 127, 64, 0},
        {0}, {0}, {0}, {0}}};                          /* the drums: nothing glides */
static const dev_ty D_ARP = {"Arp", {
        {"Rate", K_ENUM, 0, 7, 5, RT_N}, {"Style", K_ENUM, 0, 4, 0, AM_N}, {"Gate", K_PCT, 0, 127, 70, 0}, {"Octaves", K_INT, 1, 4, 1, 0}, {0}, {0}, {0}, {0}}};
static const dev_ty D_ECHO = {"Echo", {
        {"Time", K_ENUM, 0, 12, 7, SY_N}, {"Feedback", K_PCT, 0, 127, 60, 0}, {"Tone", K_PCT, 0, 127, 80, 0}, {"Wobble", K_PCT, 0, 127, 10, 0}, {0}, {0}, {0}, {0}}};
static const dev_ty D_VERB = {"Reverb", {
        {"Decay", K_PCT, 0, 127, 70, 0}, {"Damp", K_PCT, 0, 127, 50, 0}, {"Low cut", K_PCT, 0, 127, 30, 0}, {0}, {0}, {0}, {0}, {0}}};

/* what a track can be: which sounds it is offered. A project of before has the first four, in this order */
enum { T_DRUM, T_BASS, T_KEYS, T_LEAD, T_PAD, T_STR, NTY };
static const char *const TY_N[NTY] = {"Drums", "Bass", "Chords", "Lead", "Pads", "Strings"};

/* the parts of a track, in the order the sound goes through them, and its arpeggiator; then what the tracks share */
enum { E_SND, E_FILT, E_ENV, E_FX, E_SIDE, E_MIX, E_ARP, E_ECHO, E_VERB, NEL };
static const uint8_t E_BASE[NEL] = {P_SND, P_CUT, P_A, P_X, P_SIDE, P_ECHO, P_ARATE, G_TIME, G_DEC};
