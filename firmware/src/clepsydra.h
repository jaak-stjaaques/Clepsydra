/* SPDX-License-Identifier: GPL-3.0-only */
/* CLEPSYDRA's water and its drums. Everything here runs in the audio interrupt (or is set up for it).
 *
 *   THE TAPS      six dripping taps, each a drum. A tap drips by the "dripping faucet" of chaos physics, the
 *                 logistic map x' = r x (1 - x): each drop's x sets the wait to the next one. FLOW is r. A low FLOW
 *                 drips STEADY (straight time); more, and the drops pair up long-short (SWING, 50 .. 66 %); more,
 *                 they split into FOUR, EIGHT, then CHAOS, with windows of THREE, FIVE, SIX inside it. The waits are
 *                 divided by the orbit's mean (tools/gen_tables.py works it out), so a tap's drops always average its
 *                 PULSE: however wild it drips, it stays with the bar. GRID snaps the drops to a grid (FREE: none).
 *                 SIZE: a drop that waited longer is bigger, and louder.
 *   THE ICE       REC freezes the water: the last LOOP bars you heard come back again and again (a snapshot of every
 *                 tap at each bar line, kept for the last 16 bars). REC again: it thaws and flows on from there.
 *   SPRAY (ARP)   a drop may splash into droplets: rolls and ratchets.
 *   TIDE (LFO)    a slow sine in bars over one thing of one tap, all of them, or all of them in a wave.
 *   THE DRUMS     eleven models, synthesised, no samples: KICK SNARE CLAP HAT TOM WOOD BELL SHAKER DROP ZAP STATIC.
 *
 * The main loop (dinghy.c) works out each tap's r from its FLOW, the TIDE, the VALVE (ENV) and the keys, and
 * publishes it here. Every number is an integer (no FPU). */
#include "clepsydra_tables.h"

#define TAPS 6u
#define Q15 32768
#define SUB 16u                                 /* the control rate: 16 frames */
#define BAR_TICKS 96u                           /* 24 a quarter (kit_clock.h), 4/4 */
#define TICK 65536u                             /* time is counted in 1/65536 ticks */
#define HIST 16u                                /* bars kept for the ice */
#define X_ONE (1u << 24)

enum { M_KICK, M_SNARE, M_CLAP, M_HAT, M_TOM, M_WOOD, M_BELL, M_SHAKER, M_DROP, M_ZAP, M_STATIC, MODELS };
static const struct {
    const char *name, *tone, *chr;
    uint16_t lo, span;                          /* TUNE: lo Hz, and how far it goes (1/64 octaves) */
    uint8_t gm;                                 /* the General MIDI drum note (MIDI out and in) */
} models[MODELS] = {
    {"KICK", "SWEEP", "CLICK", 32, 120, 36},
    {"SNARE", "BRIGHT", "SNAPPY", 120, 96, 38},
    {"CLAP", "RING", "SPREAD", 600, 128, 39},
    {"HAT", "BRIGHT", "NOISE", 2, 128, 42},     /* (HAT: TUNE scales the six metal oscillators, 1/2x .. 2x) */
    {"TOM", "SWEEP", "SKIN", 55, 192, 45},
    {"WOOD", "HOLLOW", "CLICK", 380, 192, 76},
    {"BELL", "BODY", "RING", 300, 112, 56},
    {"SHAKER", "GRAIN", "ATTACK", 1500, 200, 70},
    {"DROP", "RISE", "SPLASH", 180, 192, 77},
    {"ZAP", "SWEEP", "SPEED", 40, 192, 81},
    {"STATIC", "CRUSH", "CRACKLE", 300, 384, 54},
};
static const char *const model_short[MODELS] = {"KICK", "SNR", "CLAP", "HAT", "TOM", "WOOD", "BELL", "SHKR", "DROP", "ZAP", "STAT"};

static const uint8_t pulse_ticks[] = {3, 4, 6, 8, 12, 16, 24, 32, 48, 96, 192};
static const char *const pulse_names[] = {"1/32", "1/16 T", "1/16", "1/8 T", "1/8", "1/4 T", "1/4", "1/2 T", "1/2", "1 BAR", "2 BARS"};
#define PULSES (sizeof pulse_ticks)
static const uint8_t grid_ticks[] = {0, 3, 4, 6, 8, 12, 24};
static const char *const grid_names[] = {"FREE", "1/32", "1/16 T", "1/16", "1/8 T", "1/8", "1/4"};
#define GRIDS (sizeof grid_ticks)
static const uint8_t loop_bars[] = {1, 2, 4, 8, 16};
#define LOOPS (sizeof loop_bars)
static const uint8_t spray_drops[] = {2, 3, 4, 6, 8};
#define SPRAY_DROPS (sizeof spray_drops)
static const uint8_t spray_gap_half[] = {3, 4, 6, 8, 12};   /* half ticks: 1/64, 1/32 T, 1/32, 1/16 T, 1/16 */
static const char *const spray_gap_names[] = {"1/64", "1/32 T", "1/32", "1/16 T", "1/16"};
#define SPRAY_GAPS (sizeof spray_gap_half)
static const uint8_t echo_clocks[] = {3, 4, 6, 8, 9, 12, 18, 24, 36};
static const char *const echo_names[] = {"1/32", "1/16 T", "1/16", "1/8 T", "1/16 D", "1/8", "1/8 D", "1/4", "1/4 D"};
#define ECHOS (sizeof echo_clocks)
static const uint8_t valve_bars[] = {0, 1, 2, 4, 8, 16, 32};
#define VALVES (sizeof valve_bars)
enum { VALVE_ONCE, VALVE_HOLD, VALVE_MODES };
static const char *const valve_mode_names[VALVE_MODES] = {"ONCE", "HOLD"};
static const uint8_t tide_half_bars[] = {1, 2, 4, 8, 16, 32, 64, 128};
static const char *const tide_rate_names[] = {"1/2 BAR", "1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS", "32 BARS", "64 BARS"};
#define TIDE_RATES (sizeof tide_half_bars)
enum { TT_FLOW, TT_TUNE, TT_DECAY, TT_TONE, TT_LEVEL, TT_PAN, TIDE_TARGETS };
static const char *const tide_target_names[TIDE_TARGETS] = {"FLOW", "TUNE", "DECAY", "TONE", "LEVEL", "PAN"};
enum { TW_ALL, TW_WAVE, TW_TAP1 };              /* which taps: all, all in a wave, or one (TW_TAP1 + k) */
#define TIDE_WHICH (TW_TAP1 + TAPS)

/* a tap: everything PRESETS loads and SAVE keeps */
typedef struct {
    uint8_t model, flow, pulse, grid;           /* HOME, SEQ */
    uint8_t offset, size, level, pan;           /* offset: 1/32 of a bar; pan: 0 left .. 50 .. 100 right */
    uint8_t tune, decay, tone, chr;             /* EDIT */
    uint8_t echo, room, seed, mute;             /* FX sends; the SHAKE; muted */
    uint8_t spray, drops, gap, fade;            /* ARP: SPRAY */
} tap_t;
typedef struct {
    tap_t tap[TAPS];
    uint8_t loop, echo_time, drive, feedback;   /* GLO's LOOP; FX */
    uint8_t valve_rise, valve_fall, valve_depth, valve_mode;   /* ENV: the VALVE */
    uint8_t tide_target, tide_which, tide_rate, tide_depth;    /* LFO: the TIDE */
} patch_t;

static patch_t pat;

/* ------------------------------------------------------------------------------------------------ helpers */
static inline int32_t sinq(uint32_t ph)         /* 2^32 a cycle -> -32767..32767 */
{
    uint32_t i = ph >> 22, f = (ph >> 6) & 0xFFFFu;
    int32_t a = sine1k[i], b = sine1k[i + 1u];
    return a + (((b - a) * (int32_t)f) >> 16);
}
static inline int32_t mul15(int32_t a, int32_t b) { return (int32_t)(((int64_t)a * b) >> 15); }
static inline int32_t clampi(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline uint32_t mul24u(uint32_t a, uint32_t b) { return (uint32_t)(((uint64_t)a * b) >> 24); }
static uint32_t rnd_next(uint32_t *s) { *s = *s * 1664525u + 1013904223u; return *s >> 16; }

static uint32_t hz_inc(uint32_t hz_q16)         /* Hz (Q16) -> the phase step a frame (2^32 / 44100 = 97391.5) */
{
    return (uint32_t)(((uint64_t)hz_q16 * 97392u) >> 16);
}

static uint32_t tune_hz_q16(uint8_t model, int32_t tune)   /* TUNE 0..100 -> Hz, Q16 */
{
    uint32_t e = (uint32_t)clampi(tune, 0, 100) * models[model].span / 100u, oct = e >> 6;
    uint32_t m = exp2_q16[e & 63u];             /* 1 .. 2, Q16 */
    return (models[model].lo * m) << oct;
}

/* ----------------------------------------------------------------------------------------------- the drums */
typedef struct {
    uint8_t on, model;
    int32_t vel;                                /* Q15: the drop's size x the tap's LEVEL */
    int32_t gl, gr, es, rs;                     /* Q15: the pan, the ECHO and ROOM sends */
    uint32_t ph[6], inc[6];
    uint32_t inc0, sweep;                       /* pitch: inc0 + sweep x the pitch envelope */
    uint32_t env, em, penv, pm, aux, axm;       /* Q24: the level, the pitch and a second envelope, x a block */
    int32_t z1, z2, z3, k1, k2, k3;             /* filters and their coefficients (Q15) */
    int32_t tone, chr;                          /* Q15 */
    uint32_t t, nz, wait, span;                 /* frames since the drop; the noise; frames to wait; a length */
    int32_t dc, last, hold;                     /* the declick (what the voice said when it was struck again) */
} voice_t;
static voice_t vo[TAPS];


static uint32_t dec_of(int32_t index) { return dec_q24[clampi(index, 0, 100)]; }

/* a drop: the drum struck. tune, decay, tone, chr 0..100; vel Q15; pan -32767..32767 */
static void drum_strike(voice_t *v, uint8_t model, int32_t tune, int32_t decay, int32_t tone, int32_t chr,
                        int32_t vel, int32_t pan, int32_t echo, int32_t room, uint32_t wait)
{
    uint32_t nz = v->nz ? v->nz : 0x1234567u, hz = tune_hz_q16(model, tune);
    int32_t dc = v->on ? v->last : 0;
    for (uint32_t i = 0; i < sizeof *v; i++) ((uint8_t *)v)[i] = 0;
    v->nz = nz;
    v->dc = dc;
    v->on = 1;
    v->model = model;
    v->vel = vel;
    uint32_t a = (uint32_t)(pan + 32768) << 14;  /* an equal-power pan from the sine */
    v->gl = sinq(a + 0x40000000u);
    v->gr = sinq(a);
    v->es = echo * 327;
    v->rs = room * 327;
    v->tone = clampi(tone, 0, 100) * 327;
    v->chr = clampi(chr, 0, 100) * 327;
    v->wait = wait;
    v->env = X_ONE;
    v->em = dec_of(decay);
    v->penv = v->aux = X_ONE;
    v->inc0 = hz_inc(hz);
    switch (model) {
    case M_KICK:                                /* a sine that falls from up to 9x its note in ~40 ms; a click */
        v->sweep = v->inc0 / 100u * (uint32_t)(800 * clampi(tone, 0, 100) / 100 + 40);
        v->pm = dec_of(40);
        v->axm = dec_of(2);
        break;
    case M_SNARE:                               /* two sines (the shell) and noise (the wires) */
        v->inc[1] = v->inc0 / 1000u * 1470u;
        v->sweep = v->inc0 / 4u;
        v->pm = dec_of(14);
        v->axm = dec_of(clampi(decay - 18, 0, 100));
        v->k1 = 3000 + clampi(tone, 0, 100) * 200;                 /* the wires' high-pass */
        break;
    case M_CLAP: {                              /* noise through a band-pass, in three bursts, then a tail */
        v->k1 = (int32_t)(hz >> 16) * 14 / 3;   /* the band's frequency, Q15 (2 pi f / FS) */
        v->k2 = 22000 - clampi(tone, 0, 100) * 180;                /* its damping: less = rings more */
        v->span = 260u + (uint32_t)clampi(chr, 0, 100) * 6u;       /* frames between the bursts */
        break;
    }
    case M_HAT: {                               /* six square waves at a TR-808's ratios, and noise; high-passed */
        static const uint16_t hz808[6] = {205, 304, 370, 523, 540, 800};
        uint32_t scale = tune_hz_q16(M_HAT, tune);   /* 2 .. 8 (Q16): 1/2x .. 2x of 4 */
        for (uint32_t i = 0; i < 6; i++) v->inc[i] = hz_inc((uint32_t)(((uint64_t)hz808[i] * scale) >> 2));
        v->k1 = 9000 + clampi(tone, 0, 100) * 180;   /* the high-pass, two of them */
        break;
    }
    case M_TOM:
        v->sweep = v->inc0 / 100u * (uint32_t)(150 * clampi(tone, 0, 100) / 100 + 10);
        v->pm = dec_of(45);
        v->axm = dec_of(6);
        break;
    case M_WOOD:                                /* a struck block: two partials (1 : 2.76), a click */
        v->inc[1] = v->inc0 / 100u * 276u;
        v->em = dec_of(decay * 3 / 5);
        v->axm = dec_of(1);
        break;
    case M_BELL:                                /* the TR-808's cowbell: two squares (1 : 1.48), filtered */
        v->inc[1] = v->inc0 / 1000u * 1484u;
        v->k1 = 4000 + clampi(tone, 0, 100) * 200;   /* its low-pass */
        break;
    case M_SHAKER:                              /* high-passed noise, grains of it, with a soft attack */
        v->k1 = (int32_t)clampi((int32_t)(hz >> 16) * 14 / 3, 2000, 30000);
        v->span = 1u + (uint32_t)clampi(tone, 0, 100) / 7u;       /* frames a grain is held */
        v->k2 = 1 + clampi(chr, 0, 100) * 18;                      /* attack, frames */
        break;
    case M_DROP:                                /* a water drop: a bubble's sine that rises as it rings */
        v->sweep = v->inc0 / 100u * (uint32_t)(300 * clampi(tone, 0, 100) / 100 + 30);
        v->pm = dec_of(clampi(decay - 10, 0, 100));
        v->axm = dec_of(3);
        break;
    case M_ZAP:                                 /* a laser: a sine that falls a long way, fast */
        v->sweep = v->inc0 / 10u * (uint32_t)(300 * clampi(tone, 0, 100) / 100 + 20);
        v->pm = dec_of(28 - clampi(chr, 0, 100) / 4);
        break;
    default:                                    /* STATIC: noise held (a sample rate of TUNE), crushed, crackling */
        v->span = 1u + 44100u / ((hz >> 16) + 1u);
        v->k1 = 1 + clampi(tone, 0, 100) * 14 / 100;           /* bits off: 1 .. 15 */
        break;
    }
}

static inline int32_t noise(voice_t *v) { v->nz = v->nz * 1664525u + 1013904223u; return (int32_t)v->nz >> 16; }

/* SUB frames of one voice into mono[] (mono-ly; the pan and the sends after) */
static void drum_render(voice_t *v, int32_t *mono)
{
    for (uint32_t i = 0; i < SUB; i++) mono[i] = 0;
    uint32_t start = v->wait < SUB ? v->wait : SUB;
    v->wait = v->wait > SUB ? v->wait - SUB : 0;
    for (uint32_t i = 0; i < start; i++) { mono[i] = v->dc; v->dc -= v->dc >> 4; }
    if (start >= SUB) return;
    /* the envelopes, once a block: the level glides from e0 to e1 over the 16 frames */
    int32_t e0 = (int32_t)(v->env >> 9), e1, a0 = (int32_t)(v->aux >> 9), a1;
    v->env = mul24u(v->env, v->em);
    v->aux = mul24u(v->aux, v->axm);
    e1 = (int32_t)(v->env >> 9);
    a1 = (int32_t)(v->aux >> 9);
    int32_t p = (int32_t)(v->penv >> 9);        /* Q15 */
    v->penv = mul24u(v->penv, v->pm);
    int32_t de = (e1 - e0) / (int32_t)SUB, da = (a1 - a0) / (int32_t)SUB, e = e0, ax = a0;
    int32_t vel = v->vel;
    for (uint32_t i = start; i < SUB; i++, e += de, ax += da) {
        int32_t s;
        switch (v->model) {
        case M_KICK: {
            uint32_t inc = v->inc0 + (uint32_t)(((uint64_t)v->sweep * (uint32_t)p) >> 15);
            s = sinq(v->ph[0]);
            v->ph[0] += inc;
            s = s + mul15(mul15(noise(v), ax), v->chr);      /* the click */
            s = mul15(s, e);
            break;
        }
        case M_SNARE: {
            uint32_t inc = v->inc0 + (uint32_t)(((uint64_t)v->sweep * (uint32_t)p) >> 15);
            int32_t body = sinq(v->ph[0]) / 2 + sinq(v->ph[1]) / 3;
            v->ph[0] += inc;
            v->ph[1] += v->inc[1];
            int32_t n = noise(v);
            v->z1 += ((n - v->z1) * v->k1) >> 15;              /* the wires: noise minus its low end */
            int32_t wires = n - v->z1;
            s = mul15(mul15(body, ax), 32767 - v->chr / 2) + mul15(mul15(wires, e), 6000 + v->chr * 4 / 5);
            break;
        }
        case M_CLAP: {
            int32_t n = noise(v);                 /* a state-variable band-pass (Chamberlin) */
            v->z1 += (v->k1 * v->z2) >> 15;       /* low */
            int32_t high = n - v->z1 - ((v->k2 * v->z2) >> 15);
            v->z2 += (v->k1 * high) >> 15;        /* band */
            v->z2 = clampi(v->z2, -60000, 60000);
            int32_t amp = e;
            if (v->t < 3u * v->span) {            /* the three claps: sharp, then each dies away */
                int32_t b = 32767 - (int32_t)((v->t % v->span) * 32767u / v->span);
                b = mul15(b, b);
                if (b > amp) amp = b;
            }
            s = mul15(mul15(v->z2, v->k2 + 4000) * 5 / 2, amp);
            break;
        }
        case M_HAT: {
            int32_t m = 0;
            for (uint32_t k = 0; k < 6; k++) { m += (v->ph[k] >> 31) ? 5000 : -5000; v->ph[k] += v->inc[k]; }
            int32_t n = noise(v);
            int32_t x = mul15(m, 32767 - v->chr) + mul15(n, v->chr);
            v->z1 += ((x - v->z1) * v->k1) >> 15;  /* two high-passes */
            x -= v->z1;
            v->z2 += ((x - v->z2) * v->k1) >> 15;
            x -= v->z2;
            s = mul15(x * 5, e);
            break;
        }
        case M_TOM: {
            uint32_t inc = v->inc0 + (uint32_t)(((uint64_t)v->sweep * (uint32_t)p) >> 15);
            s = sinq(v->ph[0]);
            v->ph[0] += inc;
            v->z1 += ((noise(v) - v->z1) * 6000) >> 15;   /* the skin: dark noise, short */
            s = mul15(s, e) + mul15(mul15(v->z1 * 3, ax), v->chr);
            break;
        }
        case M_WOOD: {
            s = sinq(v->ph[0]) + mul15(sinq(v->ph[1]), 4000 + v->tone / 2);
            v->ph[0] += v->inc0;
            v->ph[1] += v->inc[1];
            s = mul15(s * 2 / 3, e) + mul15(mul15(noise(v), ax), v->chr);
            break;
        }
        case M_BELL: {
            int32_t x = ((v->ph[0] >> 31) ? 12000 : -12000) + mul15((v->ph[1] >> 31) ? 12000 : -12000, 16000 + v->chr / 2);
            v->ph[0] += v->inc0;
            v->ph[1] += v->inc[1];
            v->z1 += ((x - v->z1) * v->k1) >> 15;          /* low-pass */
            v->z2 += ((v->z1 - v->z2) * 2500) >> 15;      /* minus a little low end */
            s = mul15((v->z1 - v->z2) * 3 / 2, e);
            break;
        }
        case M_SHAKER: {
            if (v->t % v->span == 0u) v->hold = noise(v);
            int32_t x = v->hold;
            v->z1 += ((x - v->z1) * v->k1) >> 15;
            x -= v->z1;
            int32_t att = v->t < (uint32_t)v->k2 ? (int32_t)(v->t * 32767u / (uint32_t)v->k2) : 32767;
            s = mul15(mul15(x * 2, e), att);
            break;
        }
        case M_DROP: {
            uint32_t inc = v->inc0 + (uint32_t)(((uint64_t)v->sweep * (uint32_t)(32767 - p)) >> 15);
            s = sinq(v->ph[0]);
            v->ph[0] += inc;
            v->z1 += ((noise(v) - v->z1) * 12000) >> 15;
            s = mul15(s, e) + mul15(mul15(v->z1, ax), v->chr);
            break;
        }
        case M_ZAP: {
            uint32_t inc = v->inc0 + (uint32_t)(((uint64_t)v->sweep * (uint32_t)p) >> 15);
            s = sinq(v->ph[0]);
            v->ph[0] += inc;
            s = mul15(s, e);
            break;
        }
        default: {                                /* STATIC */
            if (v->t % v->span == 0u) {
                int32_t n = noise(v);
                uint32_t gate = rnd_next(&v->nz) & 0xFFFFu;
                v->hold = gate < 65536u - (uint32_t)v->chr * 3u / 2u ? n : 0;   /* CRACKLE: more gaps */
                v->hold = (int32_t)((uint32_t)v->hold & ~((1u << v->k1) - 1u));   /* CRUSH */
            }
            s = mul15(v->hold, e);
            break;
        }
        }
        v->t++;
        s = mul15(s, vel) + v->dc;
        v->dc -= v->dc >> 4;
        v->last = s;
        mono[i] = s;
    }
    if (v->env < 1200u && v->dc > -8 && v->dc < 8) v->on = 0;   /* (-82 dB: done) */
}

/* -------------------------------------------------------------------------------------------- the dripping */
/* published by the main loop, read here */
static volatile int32_t valve_q4;               /* FLOW the VALVE adds now, in quarter steps */
static volatile uint8_t still_now, flood_now, tide_live = 1;   /* the keys STILL, FLOOD held; the TIDE on */
#define FLOOD_FLOW 93u
static volatile uint32_t tap_xstart[TAPS];      /* where a tap starts (its seed, already on its orbit), Q24 */
static volatile uint8_t tap_live[TAPS];         /* heard (not muted, not hushed) */
static volatile int32_t nudge_total[TAPS];      /* OFFSET's moves so far, in 1/65536 ticks (the main loop adds) */
static volatile uint32_t shake_seq[TAPS];       /* SHAKE: a new start (x = tap_xstart) each time it counts up */
static volatile uint32_t hand_seq[TAPS];        /* a drop by hand (MIDI in, EDIT's audition) */
static volatile uint8_t ice_req;                /* 1 freeze, 2 thaw (the ISR takes it at the next bar line) */
static volatile uint8_t spray_on = 1;
static volatile uint32_t tide_inc;              /* the TIDE's phase step per 1/65536 tick, Q8 */
static volatile int16_t tide_val[TAPS];         /* the TIDE now, x DEPTH, -32767..32767, each tap */

/* published here, for the screen and the main loop */
static volatile uint32_t dr_pos, dr_bar, dr_frozen, dr_running, dr_loop_bar;
static volatile uint16_t dr_xhist[TAPS][8];     /* each tap's last eight x (Q16), for the FIG TREE */
static volatile uint32_t dr_count[TAPS];        /* drops so far */

typedef struct {
    uint32_t x, t, q, last, ratio, rnd;         /* x (Q24); the next drop's time, unsnapped (t) and snapped (q);
                                                 * the last drop's; its wait / PULSE (Q16); SPRAY's dice */
    uint8_t has_last, sp_left;
    uint32_t sp_at, sp_gap;
    int32_t sp_vel;
    int32_t nudged;
    uint32_t shakes, hands;
} drip_t;
static drip_t dp[TAPS];
typedef struct { uint32_t x, t_rel, q_rel, ratio, rnd; } snap_t;
static snap_t hist[HIST][TAPS], ice[TAPS];
static uint32_t ice_loop;                       /* the ice's length, bars */
static uint32_t hist_tide[HIST], ice_tide;      /* the TIDE too: frozen, a loop comes back exactly */
static struct { uint32_t pos, frac, base_tick, bar, running, frozen, loop_at, tick; } tm;   /* tick: since base_tick */

/* what dripped, for the main loop (MIDI out, the key lights, the screen) */
typedef struct { uint8_t tap, vel; } drop_ev_t;
static drop_ev_t dropq[32];
static volatile uint32_t drop_w, drop_r;

/* the clock's ticks in this block (kit_clock.h calls app_tick from clock_audio) */
static uint32_t tk_n, tk_tick[8], tk_ofs[8];
static void app_tick(uint32_t tick, uint32_t ofs)
{
    if (tk_n < 8u) { tk_tick[tk_n] = tick; tk_ofs[tk_n] = ofs; tk_n++; }
}

static uint32_t frames_per_tick(void)
{
    uint32_t q = clk_q ? clk_q : clock_quarter();
    return q / CLK_PPQN;
}

static uint32_t tide_ph;

static int32_t tide_at(uint32_t k)              /* the TIDE on tap k now, x DEPTH: -32767..32767 */
{
    uint8_t w = pat.tide_which;
    if (!tide_live || !(w == TW_ALL || w == TW_WAVE || w == TW_TAP1 + k)) return 0;
    return sinq(tide_ph + (w == TW_WAVE ? k * 0x2AAAAAAAu : 0u)) * pat.tide_depth / 100;
}

static uint32_t flow_q4(uint32_t k)             /* tap k's FLOW now (quarter steps): its own, the TIDE, the VALVE, the keys.
                                                 * Worked out here at each drop, so a frozen loop comes back exactly */
{
    if (still_now) return 0;
    if (flood_now) return FLOOD_FLOW * 4u;
    int32_t f = (int32_t)pat.tap[k].flow * 4 + valve_q4;
    if (pat.tide_target == TT_FLOW) f += tide_at(k) * 200 / 32768;   /* +- 50 FLOW at DEPTH 100 */
    return (uint32_t)clampi(f, 0, 400);
}

static uint32_t snap_to(uint32_t t, uint32_t k)  /* to the tap's GRID, the nearest line */
{
    uint32_t g = (uint32_t)grid_ticks[pat.tap[k].grid % GRIDS] * TICK;
    if (!g) return t;
    return (t + g / 2u) / g * g;
}

static uint32_t logistic(uint32_t x, uint32_t r)  /* x' = r x (1 - x), Q24; kept off 0 and 1 (they would stick) */
{
    uint32_t xx = (uint32_t)(((uint64_t)x * (X_ONE - x)) >> 24);
    uint32_t y = (uint32_t)(((uint64_t)r * xx) >> 24);
    if (y < 4096u) y = 4096u + (x & 4095u);
    if (y > X_ONE - 4096u) y = X_ONE - 4096u - (x & 4095u);
    return y;
}

static void drip_next(uint32_t k)               /* the next drop after this one: its wait from x */
{
    drip_t *d = &dp[k];
    uint32_t f = flow_q4(k);
    d->x = logistic(d->x, flow_r_q24[f]);
    uint32_t ratio = (uint32_t)(((uint64_t)(d->x >> 8) * flow_inv_mean[f]) >> 16);   /* x / mean, Q16 */
    if (ratio < 3000u) ratio = 3000u;
    d->ratio = ratio;
    d->t += (uint32_t)pulse_ticks[pat.tap[k].pulse % PULSES] * ratio;
    d->q = snap_to(d->t, k);
}

static void drip_start(uint32_t k, uint32_t at)  /* the first drop of a tap, from its seed */
{
    drip_t *d = &dp[k];
    d->x = tap_xstart[k];
    d->t = at + (uint32_t)pat.tap[k].offset * 3u * TICK;
    d->q = snap_to(d->t, k);
    d->ratio = 65536u;
    d->has_last = 0;
    d->sp_left = 0;
    d->rnd = 0x9e3779b9u * (k + 1u) + pat.tap[k].seed;
}

static int32_t tide_of(uint32_t k, uint8_t target)   /* the TIDE on this tap's thing, -32767..32767 (or 0) */
{
    return pat.tide_target == target ? tide_at(k) : 0;
}

static void drop_sound(uint32_t k, int32_t vel, uint32_t wait)
{
    tap_t *t = &pat.tap[k];
    int32_t tt = tide_of(k, TT_TUNE), td = tide_of(k, TT_DECAY), to = tide_of(k, TT_TONE);
    int32_t tl = tide_of(k, TT_LEVEL), tp = tide_of(k, TT_PAN);
    int32_t level = clampi((int32_t)t->level * 327 + tl / 2, 0, 32767);
    int32_t pan = clampi(((int32_t)t->pan - 50) * 655 + tp, -32767, 32767);
    drum_strike(&vo[k], t->model % MODELS, (int32_t)t->tune + tt * 25 / 32768, (int32_t)t->decay + td * 25 / 32768,
                (int32_t)t->tone + to * 40 / 32768, t->chr, mul15(vel, level), pan, t->echo, t->room, wait);
    if (drop_w - drop_r < 32u) {
        drop_ev_t *e = &dropq[drop_w % 32u];
        e->tap = (uint8_t)k;
        e->vel = (uint8_t)clampi(vel >> 8, 1, 127);
        drop_w++;
    }
    dr_count[k]++;
}

static void drop_fall(uint32_t k, uint32_t wait) /* tap k drips now */
{
    drip_t *d = &dp[k];
    tap_t *t = &pat.tap[k];
    /* SIZE: a drop that waited less than its PULSE is smaller (quieter) */
    int32_t r15 = (int32_t)(d->ratio > 65536u ? 65536u : d->ratio) >> 1;
    int32_t vel = 32767 - (int32_t)t->size * (32767 - r15) / 100;
    vel = clampi(vel, 4000, 32767);
    for (uint32_t i = 7; i > 0; i--) dr_xhist[k][i] = dr_xhist[k][i - 1];
    dr_xhist[k][0] = (uint16_t)(d->x >> 8);
    if (tap_live[k]) {
        drop_sound(k, vel, wait);
        /* SPRAY: the drop splashes into droplets */
        if (spray_on && t->spray && rnd_next(&d->rnd) % 100u < t->spray) {
            d->sp_left = (uint8_t)(spray_drops[t->drops % SPRAY_DROPS] - 1u);
            d->sp_gap = (uint32_t)spray_gap_half[t->gap % SPRAY_GAPS] * (TICK / 2u);
            d->sp_at = d->q + d->sp_gap;
            d->sp_vel = vel;
        }
    }
}

static void ice_take(uint32_t bar_pos)          /* the bar line: every tap from the ice */
{
    tide_ph = ice_tide;
    for (uint32_t k = 0; k < TAPS; k++) {
        drip_t *d = &dp[k];
        d->x = ice[k].x;
        d->t = bar_pos + ice[k].t_rel;
        d->q = bar_pos + ice[k].q_rel;
        d->ratio = ice[k].ratio;
        d->rnd = ice[k].rnd;
        d->sp_left = 0;
    }
}

static void bar_line(uint32_t bar_pos)          /* each bar line: keep a snapshot; the ice, if it is frozen */
{
    uint32_t b = tm.bar;
    if (ice_req == 1u && !tm.frozen) {          /* REC: the last LOOP bars, from now on, again and again */
        uint32_t L = loop_bars[pat.loop % LOOPS], from = b >= L ? b - L : 0u;
        if (b - from > HIST) from = b - HIST;
        if (b == 0u) from = 0;
        for (uint32_t k = 0; k < TAPS; k++) ice[k] = hist[from % HIST][k];
        ice_tide = hist_tide[from % HIST];
        ice_loop = L;
        tm.frozen = 1;
        tm.loop_at = b;
        ice_req = 0;
        if (b) ice_take(bar_pos);
    } else if (ice_req == 2u) {
        tm.frozen = 0;
        ice_req = 0;
    } else if (ice_req == 1u) ice_req = 0;
    if (tm.frozen) {
        ice_loop = loop_bars[pat.loop % LOOPS];
        if ((b - tm.loop_at) % ice_loop == 0u && b != tm.loop_at) ice_take(bar_pos);
        else if (b == tm.loop_at && b == 0u) ice_take(bar_pos);
    }
    hist_tide[b % HIST] = tide_ph;
    for (uint32_t k = 0; k < TAPS; k++) {
        snap_t *s = &hist[b % HIST][k];
        s->x = dp[k].x;
        s->t_rel = dp[k].t - bar_pos;
        s->q_rel = dp[k].q - bar_pos;
        s->ratio = dp[k].ratio;
        s->rnd = dp[k].rnd;
    }
    dr_bar = b;
    dr_loop_bar = tm.frozen ? (b - tm.loop_at) % ice_loop : 0u;
}

static void taps_restart(void)                  /* PLAY, a DAW's START: every tap from its seed, at the downbeat */
{
    tm.pos = tm.frac = 0;
    tm.bar = 0;
    tm.running = 1;
    tide_ph = 0;
    for (uint32_t k = 0; k < TAPS; k++) {
        drip_start(k, 0);
        dp[k].nudged = nudge_total[k];
        dp[k].shakes = shake_seq[k];
    }
    if (tm.frozen) { tm.loop_at = 0; ice_take(0); }
    bar_line(0);
}

static void taps_shift(uint32_t by)             /* keep the numbers small: everything 64 bars back */
{
    tm.pos -= by;
    for (uint32_t k = 0; k < TAPS; k++) { dp[k].t -= by; dp[k].q -= by; dp[k].last -= by; dp[k].sp_at -= by; }
}

static inline int due(uint32_t at, uint32_t end) { return (int32_t)(at - end) < 0; }

/* ---------------------------------------------------------------------------------------- the whole sound */
static void voices_sub(uint32_t f0, int32_t *outbuf, int32_t *echo_buf, int32_t *room_buf)
{
    int32_t mono[SUB];
    for (uint32_t k = 0; k < TAPS; k++) {
        voice_t *v = &vo[k];
        if (!v->on) continue;
        drum_render(v, mono);
        for (uint32_t i = 0; i < SUB; i++) {
            int32_t s = mono[i];
            outbuf[2u * (f0 + i)] += (s * v->gl) >> 15;
            outbuf[2u * (f0 + i) + 1u] += (s * v->gr) >> 15;
            echo_buf[f0 + i] += (s * v->es) >> 16;
            room_buf[f0 + i] += (s * v->rs) >> 16;
        }
    }
}

static void taps_until(uint32_t p0, uint32_t p1) /* every drop and droplet due before p1 (from p0: their frame) */
{
    uint32_t span = p1 - p0 ? p1 - p0 : 1u;
    for (uint32_t k = 0; k < TAPS; k++) {
        drip_t *d = &dp[k];
        /* the main loop's OFFSET moves and SHAKEs */
        int32_t nd = nudge_total[k] - d->nudged;
        if (nd) {
            d->nudged += nd;
            d->t += (uint32_t)nd;
            d->q = snap_to(d->t, k);
            if (tm.frozen) { ice[k].t_rel += (uint32_t)nd; ice[k].q_rel = snap_to(ice[k].t_rel, k); }
        }
        if (shake_seq[k] != d->shakes) {
            d->shakes = shake_seq[k];
            d->x = tap_xstart[k];
            if (tm.frozen) ice[k].x = d->x;
        }
        for (uint32_t guard = 0; guard < 4u && due(d->q, p1); guard++) {
            uint32_t at = d->q;
            uint32_t ofs = due(at, p0) ? 0u : (at - p0) * SUB / span;
            if (!d->has_last || (int32_t)(at - d->last) > 0) {   /* (two drops on one grid line: one) */
                drop_fall(k, ofs > SUB - 1u ? SUB - 1u : ofs);
                d->last = at;
                d->has_last = 1;
            }
            drip_next(k);
        }
        if (d->sp_left && due(d->sp_at, p1)) {   /* a droplet */
            uint32_t ofs = due(d->sp_at, p0) ? 0u : (d->sp_at - p0) * SUB / span;
            tap_t *tp = &pat.tap[k];
            d->sp_vel = d->sp_vel * (100 - (int32_t)tp->fade / 2) / 100;
            if (tap_live[k] && d->sp_vel > 1500) drop_sound(k, d->sp_vel, ofs > SUB - 1u ? SUB - 1u : ofs);
            d->sp_left--;
            d->sp_at += d->sp_gap;
        }
    }
}

static void taps_block(uint32_t frames, int32_t *outbuf, int32_t *echo_buf, int32_t *room_buf)
{
    uint32_t fpt = frames_per_tick();
    uint32_t df = fpt ? (SUB << 16) / fpt : 0;  /* 1/65536 ticks a block of 16 frames */
    uint32_t t = 0;
    if (!clk_run) { tm.running = 0; dr_running = 0; }
    for (uint32_t f = 0; f < frames; f += SUB) {
        uint8_t ticked = 0;
        while (t < tk_n && tk_ofs[t] < f + SUB) {   /* the clock's ticks put the water exactly where the beat is */
            uint32_t tick = tk_tick[t++];
            ticked = 1;
            if (tick == 0u || !tm.running) { tm.base_tick = tick; tm.tick = 0; taps_restart(); continue; }
            uint32_t rel = tick - tm.base_tick;
            if (rel >= 128u * BAR_TICKS) {
                tm.base_tick += 64u * BAR_TICKS;
                rel -= 64u * BAR_TICKS;
                taps_shift(64u * BAR_TICKS * TICK);
            }
            tm.tick = rel;
            tm.frac = 0;
            if (rel % BAR_TICKS == 0u) {        /* a bar line: what is due before it first, then the snapshot */
                taps_until(tm.pos, rel * TICK);
                tm.pos = rel * TICK;
                tm.bar++;
                bar_line(rel * TICK);
            }
        }
        if (tm.running && clk_run) {
            if (!ticked) { tm.frac += df; if (tm.frac > TICK - 1u) tm.frac = TICK - 1u; }
            else tm.frac = df / 2u;
            uint32_t p0 = tm.pos, p1 = tm.tick * TICK + tm.frac;
            if (!due(p0, p1)) p1 = p0 + 1u;     /* (never backwards) */
            taps_until(p0, p1);
            tide_ph += (uint32_t)(((uint64_t)(p1 - p0) * tide_inc) >> 8);
            tm.pos = p1;
        }
        /* hands (MIDI in, auditions): even when stopped */
        for (uint32_t k = 0; k < TAPS; k++)
            if (hand_seq[k] != dp[k].hands) { dp[k].hands = hand_seq[k]; drop_sound(k, 28000, 0); }
        voices_sub(f, outbuf, echo_buf, room_buf);
    }
    tk_n = 0;
    /* the TIDE, for the main loop and the next drops */
    for (uint32_t k = 0; k < TAPS; k++) tide_val[k] = (int16_t)tide_at(k);
    dr_pos = tm.pos;
    dr_frozen = tm.frozen;
    dr_running = tm.running && clk_run;
}

static int drums_quiet(void)
{
    for (uint32_t k = 0; k < TAPS; k++) if (vo[k].on) return 0;
    return 1;
}

/* the EDIT page's picture: the drum, struck alone, out of the interrupt (its own voice; nothing is heard) */
static void drum_preview(const tap_t *t, uint8_t *peaks, uint32_t columns, uint32_t frames_per_column)
{
    static voice_t pv;
    int32_t mono[SUB];
    pv.nz = 0x2468ACEu;
    pv.on = 0;
    drum_strike(&pv, t->model % MODELS, t->tune, t->decay, t->tone, t->chr, 32767, 0, 0, 0, 0);
    uint32_t c = 0, n = 0;
    int32_t peak = 0;
    while (c < columns) {
        if (pv.on) drum_render(&pv, mono); else for (uint32_t i = 0; i < SUB; i++) mono[i] = 0;
        for (uint32_t i = 0; i < SUB; i++) {
            int32_t m = mono[i] < 0 ? -mono[i] : mono[i];
            if (m > peak) peak = m;
        }
        n += SUB;
        if (n >= frames_per_column) {
            peaks[c++] = (uint8_t)clampi(peak >> 7, 0, 255);
            peak = 0;
            n = 0;
        }
    }
}
