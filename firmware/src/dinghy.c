/* SPDX-License-Identifier: GPL-3.0-only */
/* CLEPSYDRA: an FM-1 firmware on Dinghy. A drum machine of six dripping taps.
 *
 * A clepsydra is a water clock: the Greeks kept time by the drops. Here every tap is a drum, and it drips by the
 * dripping faucet of chaos physics (the logistic map). Turn its FLOW up and its drops go from STEADY (straight time)
 * to SWING (long-short), to FOUR, EIGHT, and on into CHAOS, with windows of THREE inside it. However it drips, a tap
 * keeps its PULSE on average: it stays with the bar. A drop that waited longer is bigger: it plays louder.
 *
 *   HOME  the six taps; the selected one's FLOW, PULSE, LEVEL, PAN       SEQ   the FIG TREE: FLOW, GRID, OFFSET, SIZE
 *   EDIT  the drum: TUNE, DECAY and two of its own (ALGORITHM: the drum) FX    ECHO, ROOM (each tap's own), TIME, DRIVE
 *   ARP   SPRAY: a drop splashes into droplets (rolls)                   ENV   the VALVE: a build-up over bars
 *   LFO   the TIDE: a slow sine in bars                                  GLO   TEMPO, LOOP, SYNC, MIDI CH
 *   REC   freezes the water: the last LOOP bars again and again. SEL shakes a tap (a new pattern).
 *   KEYS  four a tap: STEADY, SWING, FOUR, CHAOS (the lit one again: mute); F5 FLOOD, F#5 STILL, G5 HUSH (held)
 *
 * The files: clepsydra.h (the dripping, the drums; the audio interrupt), effects.h (echo and room in parallel), this
 * file (the keys, the kits, the pages). platform.c and the kit_*.h are Dinghy's. */
#include <stdint.h>
#define APP_NAME "CLEPSYDRA"
static void app_idle(void);
static void clock_rt(uint32_t st);
#define LCD_IDLE app_idle                       /* while the screen's DMA runs: MIDI in */
#define MIDI_RT_HOOK(st) clock_rt(st)           /* clock and transport as they arrive: kit_clock.h */
#define LCD_MIRROR 1                            /* FM-1 Mirror: kit_mirror.h */
#define CV_MAX (240u * 150u)
#define BACKUP_TAG0 'C'
#define BACKUP_TAG1 'Y'
#include "platform.c"
#if BOARD_SMK37
#include "smk_wheel.h"
#endif

static void app_tick(uint32_t tick, uint32_t ofs);
#define CLOCK_TICK(tick, ofs) app_tick(tick, ofs)
#include "kit_clock.h"
#include "clepsydra.h"
#include "effects.h"

static void live_note(uint32_t on, uint32_t note, uint32_t vel);
static void live_panic(void);
static void midi_program(uint32_t p);
#define MIDI_NOTE(on, note, vel) live_note(on, note, vel)
#define MIDI_PANIC() live_panic()
#define MIDI_PROGRAM(p) midi_program(p)
#include "kit_midi.h"

/* ------------------------------------------------------------------------------------------------ the sound */
static int32_t output_level(int32_t sample)
{
    int32_t m = sample < 0 ? -sample : sample;  /* a soft ceiling (as LOOPHEADS) */
    if (m > 20000) {
        int32_t excess = m - 20000;
        m = 20000 + 12000 * excess / (12000 + excess);
    }
    return sample < 0 ? -m : m;
}

static int32_t drive_q8 = 256;                  /* DRIVE: 1x .. 8x into a soft clip (from the main loop) */
static int32_t echo_buf[HALF_FRAMES], room_buf[HALF_FRAMES];

static void app_audio(int32_t *out, uint32_t frames)
{
    clock_audio(frames);                        /* the transport first: its ticks move the water */
    for (uint32_t i = 0; i < frames; i++) echo_buf[i] = room_buf[i] = 0;
    taps_block(frames, out, echo_buf, room_buf);
    int32_t g = drive_q8;
    for (uint32_t i = 0; i < 2u * frames; i++) {
        int32_t s = out[i] * 3 / 4;             /* (headroom: six drums at once) */
        if (g > 256) {                          /* DRIVE: louder into the ceiling, then back down a little */
            s = output_level((s * g) >> 8);
            s = s * (256 + 768 * 256 / g) / 1024;
        }
        out[i] = s;
    }
    effects_process(out, echo_buf, room_buf, frames);
    int32_t vol = midi_vol_q15();
    for (uint32_t i = 0; i < 2u * frames; i++) out[i] = (output_level(out[i]) * vol) >> 15;
}

#include "kit_mirror.h"
#define BACKUP_STOP() (live_panic(), clock_stop())
#include "kit_backup.h"

/* ---------------------------------------------------------------------------------------------- settings */
#define LONG_MS 700u                            /* a press this long is a "hold" */
#define EDIT_HOLD_MS 300u                       /* EDIT held this long on the EDIT page: a new sound */
#define SET_VER 1u
static struct { uint8_t ver, ch, sync_int, tempo; } set = {SET_VER, 0, 0, 112};

static char *put_num(char *p, int32_t v, int sign)
{
    char tmp[12];
    uint32_t n = 0, u = (uint32_t)(v < 0 ? -v : v);
    if (v < 0) *p++ = '-';
    else if (sign && v > 0) *p++ = '+';
    do { tmp[n++] = (char)('0' + u % 10u); u /= 10u; } while (u);
    while (n) *p++ = tmp[--n];
    *p = 0;
    return p;
}

static char *put_str(char *p, const char *s)
{
    while (*s) *p++ = *s++;
    *p = 0;
    return p;
}

/* ----------------------------------------------------------------------------------------- FLOW and the keys */
enum { RG_STEADY, RG_SWING, RG_FOUR, RG_CHAOS, REGIMES };
static const uint8_t regime_flow[REGIMES] = {2, 20, 42, 67};     /* where a key puts a tap's FLOW */
static const char *const regime_names[REGIMES] = {"STEADY", "SWING", "FOUR", "CHAOS"};
#define KEY_FLOOD 24u                           /* F5: hold, every tap floods (a fill) */
#define KEY_STILL 25u                           /* F#5: hold, every tap drips STEADY */
#define KEY_HUSH 26u                            /* G5: hold, only the selected tap */

static uint8_t regime_of(uint8_t flow) { return flow < 6u ? RG_STEADY : flow < 34u ? RG_SWING : flow < 55u ? RG_FOUR : RG_CHAOS; }

static char *flow_text(char *b, uint8_t flow)   /* "20 SWING 61%", "42 FOUR", "67 CHAOS" */
{
    static const char *const per_name[17] = {"CHAOS", "STEADY", "SWING", "THREE", "FOUR", "FIVE", "SIX", "SEVEN",
                                             "EIGHT", "NINE", "TEN", "CHAOS", "TWELVE", "CHAOS", "CHAOS", "CHAOS",
                                             "SIXTEEN"};
    char *p = put_num(b, flow, 0);
    *p++ = ' ';
    uint8_t per = flow_period[flow > 100u ? 100u : flow];
    p = put_str(p, per_name[per > 16u ? 0u : per]);
    if (per == 2u) { *p++ = ' '; p = put_num(p, flow_swing[flow], 0); p = put_str(p, "%"); }
    return p;
}

/* ------------------------------------------------------------------------------------------------- the kits
 * 8 to start from, and 8 USER slots that SAVE fills (kept in flash). A kit is the whole instrument: the six taps
 * (how they drip, their drums, their sends and SPRAY), the LOOP, the FX, the VALVE and the TIDE. */
#define FACTORY 8u
#define USERS 8u
static const char *const factory_names[FACTORY] = {
    "FIRST DROP", "WATER CLOCK", "MONSOON", "LEAKY ROOF", "CISTERN", "BROKEN TAP", "RAIN STICK", "SIX DRIPS"
};
/*  model   flow pulse grid  off size lvl pan  tune dec tone chr  echo room seed mute  spray drops gap fade */
#define T(m, fl, pu, gr, of, sz, lv, pn, tu, de, to, ch, ec, ro, sd, mu, sp, dr, ga, fa) \
    {m, fl, pu, gr, of, sz, lv, pn, tu, de, to, ch, ec, ro, sd, mu, sp, dr, ga, fa}
static const patch_t factory[FACTORY] = {
    {{T(M_KICK,    2, 6, 3,  0,  0, 92, 50,  28, 46, 55, 40,   0,  0, 11, 0,   0, 0, 2, 50),
      T(M_CLAP,    2, 8, 3,  8, 20, 70, 50,  45, 40, 35, 50,   0, 25, 22, 0,   0, 0, 2, 50),
      T(M_HAT,    20, 4, 0,  0, 60, 58, 62,  55, 20, 55, 35,   0,  0, 33, 0,  12, 1, 2, 40),
      T(M_SHAKER, 42, 2, 1,  0, 70, 36, 36,  40, 22, 30, 30,   0, 10, 44, 0,   0, 0, 2, 50),
      T(M_DROP,   67, 6, 3,  4, 50, 42, 70,  40, 40, 60, 20,  40, 30, 55, 0,   0, 0, 2, 50),
      T(M_WOOD,   30, 5, 3,  2, 40, 40, 28,  50, 30, 50, 40,  20, 20, 66, 1,   0, 0, 2, 50)},
     1, 5, 0, 45,   4, 0, 60, VALVE_ONCE,   TT_FLOW, TW_TAP1 + 2, 4, 0},
    {{T(M_KICK,    2, 6, 3,  0,  0, 90, 50,  30, 50, 45, 30,   0,  0, 11, 0,   0, 0, 2, 50),
      T(M_SNARE,   2, 8, 3,  8,  0, 72, 50,  40, 42, 50, 55,   0, 20, 22, 0,   0, 0, 2, 50),
      T(M_HAT,     2, 2, 3,  0, 40, 55, 60,  50, 16, 60, 30,   0,  0, 33, 0,   0, 0, 2, 50),
      T(M_HAT,     2, 8, 3,  4,  0, 40, 40,  48, 55, 50, 40,   0, 10, 44, 0,   0, 0, 2, 50),
      T(M_WOOD,    2, 6, 3,  2, 30, 40, 70,  55, 28, 50, 40,  20,  0, 55, 1,   0, 0, 2, 50),
      T(M_BELL,    2, 9, 3, 14,  0, 35, 30,  50, 40, 50, 50,  30, 20, 66, 1,   0, 0, 2, 50)},
     1, 5, 0, 40,   3, 0, 70, VALVE_ONCE,   TT_FLOW, TW_ALL, 4, 0},
    {{T(M_KICK,   60, 4, 3,  0, 60, 92, 50,  25, 50, 60, 50,   0,  0, 71, 0,   0, 0, 2, 50),
      T(M_SNARE,  80, 6, 3,  8, 40, 76, 52,  45, 38, 60, 65,   0, 25, 12, 0,  20, 0, 3, 50),
      T(M_HAT,    70, 2, 3,  0, 80, 55, 64,  60, 14, 70, 30,   0,  0, 93, 0,  30, 2, 1, 30),
      T(M_HAT,    42, 8, 3,  4, 20, 38, 36,  55, 50, 55, 45,   0, 10, 14, 0,   0, 0, 2, 50),
      T(M_TOM,    90, 6, 3,  6, 70, 55, 30,  45, 45, 50, 30,   0, 20, 35, 0,  10, 1, 3, 50),
      T(M_CLAP,   30, 9, 3, 12,  0, 50, 70,  50, 35, 40, 50,  30, 40, 56, 1,   0, 0, 2, 50)},
     1, 4, 25, 45,  3, 0, 70, VALVE_ONCE,   TT_FLOW, TW_WAVE, 5, 30},
    {{T(M_DROP,   67, 6, 0,  0, 70, 66, 40,  40, 45, 60, 30,  45, 40, 17, 0,   0, 0, 2, 50),
      T(M_DROP,   80, 4, 0,  3, 70, 50, 64,  60, 35, 70, 20,  40, 45, 28, 0,   0, 0, 2, 50),
      T(M_WOOD,   42, 6, 3,  2, 50, 46, 30,  45, 30, 60, 30,  30, 30, 39, 0,  10, 0, 2, 60),
      T(M_KICK,    2, 9, 3,  0,  0, 70, 50,  22, 70, 30, 20,   0, 10, 40, 0,   0, 0, 2, 50),
      T(M_SHAKER, 20, 4, 0,  0, 60, 30, 72,  35, 30, 40, 50,   0, 30, 51, 0,   0, 0, 2, 50),
      T(M_BELL,   90, 8, 3,  6, 60, 30, 50,  60, 30, 40, 40,  60, 50, 62, 1,   0, 0, 2, 50)},
     2, 6, 0, 60,   5, 3, 50, VALVE_ONCE,   TT_TUNE, TW_WAVE, 6, 40},
    {{T(M_KICK,    2, 8, 3,  0,  0, 92, 50,  20, 62, 50, 25,   0, 10, 11, 0,   0, 0, 2, 50),
      T(M_WOOD,   20, 8, 3,  8, 40, 55, 56,  42, 25, 60, 50,  70, 30, 22, 0,   0, 0, 2, 50),
      T(M_HAT,    20, 4, 0,  2, 60, 40, 62,  45, 30, 45, 25,  10,  0, 33, 0,   0, 0, 2, 50),
      T(M_TOM,    67, 6, 3,  6, 70, 50, 36,  30, 55, 40, 30,  50, 40, 44, 0,   0, 0, 2, 50),
      T(M_SNARE,  42, 9, 3, 24, 30, 45, 44,  35, 45, 40, 40,  80, 50, 55, 1,   0, 0, 2, 50),
      T(M_CLAP,    2, 9, 3,  8,  0, 40, 50,  40, 50, 60, 60,  60, 60, 66, 1,   0, 0, 2, 50)},
     2, 6, 0, 70,   4, 2, 50, VALVE_HOLD,   TT_DECAY, TW_ALL, 4, 30},
    {{T(M_ZAP,    80, 4, 1,  0, 60, 60, 40,  40, 30, 50, 60,  20,  0, 81, 0,  25, 1, 0, 40),
      T(M_STATIC, 90, 2, 1,  0, 70, 50, 60,  60, 20, 50, 40,   0, 10, 92, 0,  30, 2, 1, 30),
      T(M_KICK,   50, 6, 3,  0, 50, 85, 50,  30, 40, 70, 60,   0,  0, 13, 0,   0, 0, 2, 50),
      T(M_CLAP,   67, 6, 3,  8, 40, 55, 50,  60, 25, 70, 30,  20, 20, 24, 0,  20, 0, 2, 50),
      T(M_HAT,    95, 1, 1,  0, 80, 40, 70,  70, 10, 70, 60,   0,  0, 35, 0,  40, 4, 0, 20),
      T(M_DROP,   97, 6, 1,  4, 60, 45, 30,  70, 25, 90, 40,  40, 20, 46, 1,   0, 0, 2, 50)},
     0, 2, 45, 40,  2, 0, 80, VALVE_ONCE,   TT_TONE, TW_WAVE, 3, 50},
    {{T(M_SHAKER, 20, 2, 0,  0, 70, 55, 40,  45, 25, 30, 40,   0, 20, 11, 0,  25, 2, 3, 30),
      T(M_SHAKER, 42, 4, 0,  1, 70, 45, 60,  60, 18, 60, 20,   0, 20, 22, 0,  15, 1, 2, 40),
      T(M_HAT,    67, 2, 0,  0, 80, 40, 70,  55, 14, 60, 50,   0, 10, 33, 0,  30, 2, 1, 30),
      T(M_KICK,   20, 6, 3,  0, 40, 80, 50,  26, 45, 50, 30,   0,  0, 44, 0,   0, 0, 2, 50),
      T(M_WOOD,   80, 6, 3,  2, 60, 40, 30,  60, 28, 40, 30,  20, 20, 55, 0,  10, 0, 3, 50),
      T(M_TOM,    30, 9, 3,  6, 40, 45, 50,  40, 50, 30, 20,  10, 30, 66, 1,   0, 0, 2, 50)},
     1, 5, 0, 45,   4, 2, 60, VALVE_ONCE,   TT_PAN, TW_WAVE, 3, 60},
    {{T(M_KICK,    2, 6, 3,  0,  0, 88, 50,  28, 48, 50, 40,   0,  0, 11, 0,   0, 0, 2, 50),
      T(M_HAT,    20, 4, 0,  0, 60, 55, 60,  55, 18, 55, 35,   0,  0, 22, 0,   0, 0, 2, 50),
      T(M_SNARE,  42, 6, 3,  8, 50, 60, 46,  42, 40, 55, 55,   0, 20, 33, 0,   0, 0, 2, 50),
      T(M_WOOD,   52, 4, 3,  2, 50, 40, 30,  50, 28, 50, 40,  20,  0, 44, 0,   0, 0, 2, 50),
      T(M_BELL,   80, 6, 3,  4, 60, 32, 70,  55, 35, 50, 50,  30, 20, 55, 0,   0, 0, 2, 50),
      T(M_DROP,   67, 6, 3,  6, 60, 40, 40,  45, 40, 60, 20,  40, 30, 66, 0,   0, 0, 2, 50)},
     1, 5, 0, 45,   4, 0, 60, VALVE_ONCE,   TT_FLOW, TW_WAVE, 5, 0},
};
#undef T
static struct { uint32_t magic; patch_t user[USERS]; } store;
#define PRESET_MAGIC 0x43505331u                /* "CPS1" */
#define PRESET_BLOB 0u
static uint8_t preset, last_user = FACTORY;

static void preset_name(uint8_t p, char *b)
{
    if (p < FACTORY) { put_str(b, factory_names[p]); return; }
    put_str(b, "USER ");
    b[5] = (char)('1' + p - FACTORY);
    b[6] = 0;
}

/* a kit read from flash is checked value by value: a damaged slot never points past the end of a table */
static int patch_ok(const patch_t *s)
{
    for (uint32_t k = 0; k < TAPS; k++) {
        const tap_t *t = &s->tap[k];
        if (!(t->model < MODELS && t->flow <= 100 && t->pulse < PULSES && t->grid < GRIDS && t->offset < 32 &&
              t->size <= 100 && t->level <= 100 && t->pan <= 100 && t->tune <= 100 && t->decay <= 100 &&
              t->tone <= 100 && t->chr <= 100 && t->echo <= 100 && t->room <= 100 && t->mute <= 1 &&
              t->spray <= 100 && t->drops < SPRAY_DROPS && t->gap < SPRAY_GAPS && t->fade <= 100))
            return 0;
    }
    return s->loop < LOOPS && s->echo_time < ECHOS && s->drive <= 100 && s->feedback <= 90 &&
           s->valve_rise < VALVES && s->valve_fall < VALVES && s->valve_depth <= 100 && s->valve_mode < VALVE_MODES &&
           s->tide_target < TIDE_TARGETS && s->tide_which < TIDE_WHICH && s->tide_rate < TIDE_RATES &&
           s->tide_depth <= 100;
}

static int32_t nudge_main[TAPS];                /* (the main loop's own copy of nudge_total) */
static void set_offset(uint32_t k, int32_t to)  /* OFFSET: the tap moves now, by as much */
{
    to = clampi(to, 0, 31);
    int32_t d = to - (int32_t)pat.tap[k].offset;
    pat.tap[k].offset = (uint8_t)to;
    nudge_main[k] += d * 3 * (int32_t)TICK;
    nudge_total[k] = nudge_main[k];
}

static void preset_load(uint8_t p)
{
    if (p >= FACTORY + USERS) p = 0;
    preset = p;
    patch_t next = p < FACTORY ? factory[p] : store.user[p - FACTORY];
    if (!patch_ok(&next)) next = factory[p % FACTORY];
    /* the offsets move the running taps (the others start from the new kit at the next PLAY) */
    uint8_t old_off[TAPS];
    for (uint32_t k = 0; k < TAPS; k++) old_off[k] = pat.tap[k].offset;
    pat = next;
    for (uint32_t k = 0; k < TAPS; k++) {
        uint8_t to = pat.tap[k].offset;
        pat.tap[k].offset = old_off[k];
        set_offset(k, to);
    }
    if (p >= FACTORY) last_user = p;
}

static void presets_init(void)
{
    if (blob_load(PRESET_BLOB, &store, sizeof store) < 0 || store.magic != PRESET_MAGIC) {
        store.magic = PRESET_MAGIC;
        for (uint32_t i = 0; i < USERS; i++) store.user[i] = factory[i];
    }
    for (uint32_t i = 0; i < USERS; i++) if (!patch_ok(&store.user[i])) store.user[i] = factory[i];
}

static void midi_program(uint32_t p) { preset_load((uint8_t)(p % (FACTORY + USERS))); }

/* ------------------------------------------------------------------------------------- the water, each pass */
static uint8_t picked;                          /* SELECT: the tap the knobs work on */
static uint8_t hold_flood, hold_still, hold_hush;
static uint8_t tide_on = 1;
static struct { uint8_t state; uint32_t from_q16; uint16_t level; } valve;   /* level Q16 */
enum { VS_CLOSED, VS_WAITING, VS_RISING, VS_OPEN, VS_FALLING };
static uint8_t eff_flow[TAPS];                  /* each tap's FLOW now, with everything (for the screen) */

static uint32_t bars_now_q16(void)              /* bars since PLAY, Q16 */
{
    uint32_t pos = dr_pos % (BAR_TICKS * TICK);
    return (dr_bar << 16) + pos / BAR_TICKS;
}

static void valve_open(void)
{
    if (valve.state == VS_CLOSED || valve.state == VS_FALLING) valve.state = VS_WAITING;
    else if (valve.state == VS_OPEN || valve.state == VS_RISING) { valve.state = VS_FALLING; valve.from_q16 = bars_now_q16(); }
    else valve.state = VS_CLOSED;
}

static void valve_poll(void)
{
    uint32_t now = bars_now_q16();
    uint32_t rise_bars = valve_bars[pat.valve_rise % VALVES], fall_bars = valve_bars[pat.valve_fall % VALVES];
    uint32_t rise = rise_bars << 16, fall = fall_bars << 16;   /* Q16 bars */
    if (!dr_running) {
        if (valve.state == VS_WAITING) return;  /* (it opens on the first bar line after PLAY) */
        if (valve.state != VS_CLOSED) { valve.state = VS_CLOSED; valve.level = 0; }
        return;
    }
    switch (valve.state) {
    case VS_WAITING:                            /* the next bar line */
        if ((now & 0xFFFFu) < 0x1000u) { valve.state = VS_RISING; valve.from_q16 = now & ~0xFFFFu; }
        break;
    case VS_RISING: {
        uint32_t t = now - valve.from_q16;
        if (!rise || t >= rise) {
            valve.level = 65535;
            if (pat.valve_mode == VALVE_HOLD) valve.state = VS_OPEN;
            else { valve.state = VS_FALLING; valve.from_q16 = valve.from_q16 + rise; }
        } else valve.level = (uint16_t)(t / rise_bars > 65535u ? 65535u : t / rise_bars);   /* (32-bit division only) */
        break;
    }
    case VS_FALLING: {
        uint32_t t = now - valve.from_q16;
        if (!fall || t >= fall) { valve.level = 0; valve.state = VS_CLOSED; }
        else valve.level = (uint16_t)(65535u - (t / fall_bars > 65535u ? 65535u : t / fall_bars));
        break;
    }
    case VS_OPEN: valve.level = 65535; break;
    default: valve.level = 0; break;
    }
}

static uint32_t xstart_of(uint32_t r, uint8_t seed, uint8_t k)   /* a seed, on its orbit */
{
    uint32_t x = (X_ONE / 900u) * (40u + seed * 3u + k * 7u);   /* 0.04 .. 0.93 */
    for (uint32_t i = 0; i < 600u; i++) x = logistic(x, r);
    return x;
}

static void water_publish(void)                 /* the VALVE, the keys, the seeds, the TIDE's step; whether heard */
{
    static uint32_t start_key[TAPS] = {~0u, ~0u, ~0u, ~0u, ~0u, ~0u};
    valve_q4 = (int32_t)(((uint32_t)pat.valve_depth * 4u * valve.level) >> 16);
    still_now = hold_still;
    flood_now = hold_flood;
    tide_live = tide_on;
    for (uint32_t k = 0; k < TAPS; k++) {
        tap_t *t = &pat.tap[k];
        eff_flow[k] = (uint8_t)(flow_q4(k) / 4u);   /* (for the screen) */
        uint32_t key = (uint32_t)t->flow << 8 | t->seed;
        if (key != start_key[k]) { start_key[k] = key; tap_xstart[k] = xstart_of(flow_r_q24[t->flow * 4u], t->seed, (uint8_t)k); }
        tap_live[k] = !t->mute && (!hold_hush || k == picked);
    }
    /* the TIDE's step: a cycle in RATE half bars */
    uint32_t period = (uint32_t)tide_half_bars[pat.tide_rate % TIDE_RATES] * (BAR_TICKS / 2u) * TICK;
    tide_inc = 0xFFFFFFFFu / (period >> 8);
}

/* ---------------------------------------------------------------------------------- MIDI in: drops by hand */
static void live_note(uint32_t on, uint32_t note, uint32_t vel)
{
    (void)vel;
    if (!on) return;
    for (uint32_t k = 0; k < TAPS; k++)
        if (models[pat.tap[k].model % MODELS].gm == note) { hand_seq[k]++; return; }
    if (note >= 60u && note < 60u + TAPS) hand_seq[note - 60u]++;   /* (C4 .. F4: the six taps, whatever drum) */
}

static void live_panic(void) { for (uint32_t k = 0; k < TAPS; k++) vo[k].on = 0; }

/* -------------------------------------------------------------------------------------------- the screen
 * As LOOPHEADS, BUOY, PLUMB: IBM Plex Mono, the title and the battery on top, then the LOOP line (on every page: the
 * bar, and whether the water flows or is frozen), a picture, the four knobs numbered underneath, a hint at the
 * bottom. Two colours carry the idea: water blue is time (the dripping), clay is the drums (the sound): a clepsydra
 * was a clay pot. */
#include "ui_font.h"
#include "clepsydra_boot_logo.h"

#define C_BG RGB(8, 14, 20)
#define C_WATER RGB(98, 202, 224)
#define C_WATER_DIM RGB(36, 84, 98)
#define C_CLAY RGB(222, 128, 86)
#define C_CLAY_DIM RGB(110, 62, 44)
#define C_KEY RGB(236, 232, 222)
#define C_OFF RGB(140, 152, 160)
#define C_RULE RGB(40, 56, 66)
#define C_GRAPH RGB(20, 32, 40)
#define C_ICE RGB(214, 240, 255)
#define UI_LEFT 15u
#define UI_WIDTH 210u
#define UI_FOOTER_Y 218u
#define UI_BATTERY_WIDTH 27u
#define LINE_Y 46u                              /* the loop line: 210 x 16 */
#define PIC_Y 68u                               /* the picture: 224 x 60 */
#define PIC_H 60u
#define ROW_Y 134u                              /* the four knob rows */
#define ROW_H 19u
#define BOOT_LOGO_MS 1800u
#define BOX_X 8u
#define BOX_W 224u

enum { P_HOME, P_ARP, P_SEQ, P_EDIT, P_ENV, P_LFO, P_FX, P_GLO };

static void ui_text(uint32_t x, uint32_t y, uint32_t width, const felucca_font_t *font,
                    const char *text, uint16_t color, int align)
{
    draw_text_box_bg(x, y, width, font, text, color, align, C_BG);
}

static void ui_divider(uint32_t y, uint16_t color) { lcd_fill(UI_LEFT, y, UI_WIDTH, 1, color); }
static void ui_footer(const char *hint, uint16_t color) { ui_text(UI_LEFT, UI_FOOTER_Y, UI_WIDTH, &UI_SMALL, hint, color, 1); }

static void ui_row(uint32_t knob, const char *label, const char *value, uint16_t value_colour)
{
    char n[3] = {(char)('1' + knob), ' ', 0};
    cv_begin(UI_WIDTH, UI_BODY.h, C_BG);
    if (*label) {
        int32_t x = cv_text(0, 0, &UI_BODY, n, C_OFF, C_BG);
        cv_text(x, 0, &UI_BODY, label, C_KEY, C_BG);
        cv_text((int32_t)UI_WIDTH - text_w(&UI_BODY, value), 0, &UI_BODY, value, value_colour, C_BG);
    }
    cv_blit(UI_LEFT, ROW_Y + knob * ROW_H);
}

#if !BOARD_SMK37
static uint8_t read_battery_level(uint32_t now)
{
    static uint32_t last_read;
    static int32_t average;
    static uint8_t level = UINT8_MAX;
    if (now - last_read >= 250u) {
        last_read = now;
        int32_t raw = fm1_adc_read(FM1_ADC_BATT);
        if (raw > 0) {
            average = average ? average + (raw * 16 - average) / 4 : raw * 16;
            level = average >= 591 * 16 ? 3 : average >= 561 * 16 ? 2 : average >= 531 * 16 ? 1 : 0;
        }
    }
    return level;
}

static void draw_battery(uint8_t level)
{
    uint16_t outline = level == UINT8_MAX ? C_RULE : C_OFF;
    cv_begin(UI_BATTERY_WIDTH, 12, C_BG);
    cv_rect(0, 0, 24, 12, outline);
    cv_rect(1, 1, 22, 10, C_BG);
    cv_rect(24, 4, 3, 4, outline);
    if (level != UINT8_MAX)
        for (uint32_t i = 0; i < level; i++) cv_rect(3 + i * 6, 3, 5, 6, C_WATER);
    cv_blit(UI_LEFT + UI_WIDTH - UI_BATTERY_WIDTH, 17);
}
#endif

static void draw_boot_logo(void)
{
    lcd_fill(0, 0, 240, 240, C_BG);
    uint32_t run = 0, remaining = 0;
    uint16_t color = 0;
    for (uint32_t y = 0; y < BOOT_LOGO_HEIGHT; y += cv_h) {
        cv_begin(BOOT_LOGO_WIDTH, BOOT_LOGO_HEIGHT - y, C_BG);
        uint16_t *pixel = cv_px;
        uint32_t pixels = cv_w * cv_h;
        while (pixels) {
            if (!remaining) {
                remaining = boot_logo_runs[run++];
                color = swap16(boot_logo_runs[run++]);
            }
            uint32_t count = remaining < pixels ? remaining : pixels;
            remaining -= count;
            pixels -= count;
            while (count--) *pixel++ = color;
        }
        cv_blit(BOOT_LOGO_X, BOOT_LOGO_Y + y);
    }
    ui_text(UI_LEFT, 214, UI_WIDTH, &UI_SMALL, "v" APP_VER, C_OFF, 1);
}

static void fmt(char *b, int32_t v, const char *unit) { put_str(put_num(b, v, 0), unit); }

static void fmt_ms(char *b, uint32_t ms)
{
    if (ms < 1000u) { fmt(b, (int32_t)ms, " MS"); return; }
    char *p = put_num(b, (int32_t)(ms / 1000u), 0);
    if (ms < 10000u && ms % 1000u) { *p++ = '.'; *p++ = (char)('0' + ms % 1000u / 100u); }
    put_str(p, " S");
}

static char *fmt_offset(char *b, uint8_t k32)   /* 1/32 of a bar, reduced: "ON THE ONE", "+1/4", "+3/16" */
{
    if (!k32) return put_str(b, "ON THE ONE");
    uint32_t n = k32, d = 32;
    while (!(n & 1u) && d > 1u) { n >>= 1; d >>= 1; }
    char *p = put_str(b, "+");
    p = put_num(p, (int32_t)n, 0);
    *p++ = '/';
    return put_num(p, (int32_t)d, 0);
}

static char *tap_name(char *b, uint32_t k)      /* "1 KICK" */
{
    char *p = put_num(b, (int32_t)k + 1, 0);
    *p++ = ' ';
    return put_str(p, models[pat.tap[k].model % MODELS].name);
}

static void cv_box(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)   /* LOOPHEADS' frame */
{
    cv_rect(x, y, w, 2, c);
    cv_rect(x, y + h - 2, w, 2, c);
    cv_rect(x, y + 2, 2, h - 4, c);
    cv_rect(x + w - 2, y + 2, 2, h - 4, c);
}

static void cv_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    for (int32_t dy = -r; dy <= r; dy++)
        for (int32_t dx = -r; dx <= r; dx++)
            if (dx * dx + dy * dy <= r * r + r / 2) cv_pset(cx + dx, cy + dy, c);
}

static void cv_drop(int32_t cx, int32_t cy, int32_t r, uint16_t c)   /* a drop: round below, a point on top */
{
    cv_disc(cx, cy, r, c);
    for (int32_t i = 1; i <= r + 1; i++) cv_rect(cx - (r + 1 - i) * r / (r + 1), cy - r - i + 1, 2 * ((r + 1 - i) * r / (r + 1)) + 1, 1, c);
}

static void cv_ripple(int32_t cx, int32_t cy, int32_t rx, int32_t ry, uint16_t c)   /* a flat ring on the water */
{
    for (uint32_t a = 0; a < 48u; a++) {
        uint32_t ph = a * (0xFFFFFFFFu / 48u);
        cv_pset(cx + sinq(ph + 0x40000000u) * rx / 32768, cy + sinq(ph) * ry / 32768, c);
    }
}

/* --- the LOOP line, on every page: the bar, the ice */
static void draw_loop_line(void)
{
    char b[24], *p = b;
    uint32_t L = loop_bars[pat.loop % LOOPS], frozen = dr_frozen, running = dr_running;
    uint32_t bar = frozen ? dr_loop_bar : dr_bar % L;
    *p = 0;
    if (!running) put_str(b, "STOPPED");
    else { p = put_str(p, frozen ? "ICE " : "BAR "); p = put_num(p, (int32_t)bar + 1, 0); *p++ = '/'; put_num(p, (int32_t)L, 0); }
    uint16_t c = frozen ? C_ICE : C_WATER;
    cv_begin(UI_WIDTH, 16, C_BG);
    int32_t wl = cv_text(0, 1, &UI_SMALL, b, running ? c : C_OFF, C_BG);
    const char *state = ice_req == 1u ? "FREEZING" : ice_req == 2u ? "THAWING" : frozen ? "FROZEN" : "FLOWING";
    int32_t ws = text_w(&UI_SMALL, state);
    int32_t x0 = 70 > wl + 6 ? 70 : wl + 6, x1 = (int32_t)UI_WIDTH - ws - 8;
    int32_t w = (x1 - x0 - (int32_t)(L - 1u) * 2) / (int32_t)L;
    if (w < 1) w = 1;
    uint32_t frac = (dr_pos % (BAR_TICKS * TICK)) / BAR_TICKS;   /* Q16 of a bar */
    for (uint32_t i = 0; i < L; i++) {
        int32_t x = x0 + (int32_t)i * (w + 2);
        cv_rect(x, 7, w, 3, C_RULE);
        if (!running) continue;
        if (i < bar) cv_rect(x, 7, w, 3, frozen ? C_ICE : C_WATER_DIM);
        else if (i == bar) cv_rect(x, 7, (int32_t)((frac * (uint32_t)w) >> 16) + 1, 3, c);
    }
    cv_text((int32_t)UI_WIDTH - ws, 1, &UI_SMALL, state, frozen || ice_req == 1u ? C_ICE : C_OFF, C_BG);
    cv_blit(UI_LEFT, LINE_Y);
}

/* --- HOME: the six taps. A drop falls from each spout as it drips, into its pool. */
static uint32_t drop_at[TAPS];                  /* when each tap last dripped (ms), for the screen */
static uint8_t drop_vel[TAPS];
static int32_t lane_x(uint32_t k) { return 19 + (int32_t)k * 37; }

static void draw_taps_pic(uint32_t now)
{
    cv_begin(BOX_W, PIC_H, C_BG);
    cv_rect(0, 0, BOX_W, 2, C_CLAY_DIM);         /* the pipe */
    for (uint32_t k = 0; k < TAPS; k++) {
        int32_t x = lane_x(k);
        tap_t *t = &pat.tap[k];
        uint8_t live = tap_live[k];
        uint16_t spout = live ? C_CLAY : C_RULE;
        cv_rect(x - 3, 2, 7, 5, spout);         /* the tap */
        cv_rect(x - 1, 7, 3, 2, spout);
        if (t->mute) { cv_line(x - 4, 1, x + 4, 9, C_OFF); cv_line(x - 4, 9, x + 4, 1, C_OFF); }
        cv_rect(x - 14, 41, 29, 1, live ? C_WATER_DIM : C_GRAPH);   /* the pool */
        uint32_t age = now - drop_at[k];
        if (live && drop_at[k] && age < 200u) {   /* falling */
            int32_t y = 13 + (int32_t)(age * age) * 24 / (200 * 200);
            cv_drop(x, y, 2 + drop_vel[k] / 45, C_WATER);
        } else if (live && drop_at[k] && age < 600u) {   /* the rings it made */
            int32_t a = (int32_t)age - 200, r = 3 + a / 26;
            cv_ripple(x, 41, r, r / 4 + 1, a < 200 ? C_WATER : C_WATER_DIM);
            if (a > 120) cv_ripple(x, 41, r / 2, r / 8 + 1, C_WATER_DIM);
        } else if (live) cv_disc(x, 11, 1, C_WATER_DIM);   /* a drop growing */
        cv_text(x - text_w(&UI_SMALL, model_short[t->model % MODELS]) / 2, 46, &UI_SMALL, model_short[t->model % MODELS],
                k == picked ? C_KEY : live ? C_OFF : C_RULE, C_BG);
        if (k == picked) cv_box(x - 18, 0, 37, PIC_H, C_CLAY_DIM);
    }
    cv_blit(BOX_X, PIC_Y);
}

static void draw_home_rows(void)
{
    char v[24];
    tap_t *t = &pat.tap[picked];
    flow_text(v, t->flow);
    ui_row(0, "FLOW", v, C_WATER);
    ui_row(1, "PULSE", pulse_names[t->pulse % PULSES], C_WATER);
    fmt(v, t->level, "%");
    ui_row(2, "LEVEL", v, C_CLAY);
    int32_t pn = (int32_t)t->pan - 50;
    char *p = v;
    if (!pn) put_str(v, "CENTRE");
    else { p = put_str(p, pn < 0 ? "L " : "R "); put_num(p, (pn < 0 ? -pn : pn) * 2, 0); }
    ui_row(3, "PAN", v, C_CLAY);
}

/* --- SEQ: the FIG TREE (the logistic map's bifurcation diagram). Left to right is FLOW; up and down, where the drops
 * fall on their orbit. The line is the tap's FLOW now, the bright dots its last drops. */
static void draw_fig_pic(void)
{
    static const uint16_t shade[4] = {0, RGB(18, 40, 48), RGB(30, 72, 84), RGB(56, 120, 136)};
    cv_begin(BOX_W, PIC_H, C_BG);
    uint32_t i = 0;
    for (uint32_t c = 0; c < FIG_W; c++)
        for (uint32_t y = 0; y < FIG_H; y += 4, i++) {
            uint8_t b = fig_tree[i];
            for (uint32_t j = 0; j < 4u; j++) { uint8_t lv = b >> (2u * j) & 3u; if (lv) cv_pset((int32_t)c, (int32_t)(y + j), shade[lv]); }
        }
    for (uint32_t r = 0; r < REGIMES; r++) {     /* where the keys put it */
        int32_t x = (int32_t)regime_flow[r] * (int32_t)(FIG_W - 1u) / 100;
        cv_rect(x, PIC_H - 3, 1, 3, C_RULE);
    }
    int32_t xb = (int32_t)pat.tap[picked].flow * (int32_t)(FIG_W - 1u) / 100;
    int32_t xe = (int32_t)eff_flow[picked] * (int32_t)(FIG_W - 1u) / 100;
    for (int32_t y = 0; y < (int32_t)PIC_H; y += 3) cv_pset(xb, y, C_CLAY_DIM);
    cv_rect(xe, 0, 1, PIC_H, C_CLAY);
    for (uint32_t h = 0; h < 8u; h++) {
        uint32_t x = dr_xhist[picked][h];
        if (!x) continue;
        int32_t y = (int32_t)(((65536u - x) * PIC_H) >> 16);
        cv_disc(xe, clampi(y, 1, (int32_t)PIC_H - 2), h == 0 ? 2 : 1, h == 0 ? C_KEY : C_WATER);
    }
    cv_blit(BOX_X, PIC_Y);
}

static void draw_seq_rows(void)
{
    char v[24];
    tap_t *t = &pat.tap[picked];
    flow_text(v, t->flow);
    ui_row(0, "FLOW", v, C_WATER);
    ui_row(1, "GRID", grid_names[t->grid % GRIDS], C_WATER);
    fmt_offset(v, t->offset);
    ui_row(2, "OFFSET", v, C_WATER);
    fmt(v, t->size, "%");
    ui_row(3, "SIZE", v, C_CLAY);
}

/* --- EDIT: the drum, struck alone: its loudness over a little more than its DECAY */
static uint8_t preview[BOX_W];
static uint32_t preview_key = ~0u, preview_at, preview_ms = 700;

static void draw_edit_pic(void)
{
    cv_begin(BOX_W, PIC_H, C_BG);
    cv_rect(0, 30, BOX_W, 1, C_GRAPH);
    for (uint32_t c = 0; c < BOX_W; c++) {
        int32_t h = preview[c] * 29 / 255;
        if (h) cv_rect((int32_t)c, 30 - h, 1, 2 * h + 1, c < 2 ? C_KEY : C_CLAY);
    }
    uint32_t ms = dec_ms[pat.tap[picked].decay];   /* the DECAY mark (it falls 60 dB by then) */
    if (ms < preview_ms) { int32_t x = (int32_t)(ms * BOX_W / preview_ms); for (int32_t y = 0; y < (int32_t)PIC_H; y += 3) cv_pset(x, y, C_RULE); }
    cv_blit(BOX_X, PIC_Y);
}

static void draw_edit_rows(void)
{
    char v[16];
    tap_t *t = &pat.tap[picked];
    uint8_t m = t->model % MODELS;
    uint32_t hz = tune_hz_q16(m, t->tune);
    if (m == M_HAT) {                           /* a factor of the 808's metal */
        uint32_t x100 = (hz * 25u) >> 16;
        char *p = put_num(v, (int32_t)(x100 / 100u), 0);
        *p++ = '.'; *p++ = (char)('0' + x100 % 100u / 10u); *p++ = (char)('0' + x100 % 10u);
        put_str(p, " X");
    } else fmt(v, (int32_t)(hz >> 16), " HZ");
    ui_row(0, "TUNE", v, C_CLAY);
    fmt_ms(v, dec_ms[t->decay]);
    ui_row(1, "DECAY", v, C_CLAY);
    fmt(v, t->tone, "%");
    ui_row(2, models[m].tone, v, C_CLAY);
    fmt(v, t->chr, "%");
    ui_row(3, models[m].chr, v, C_CLAY);
}

/* --- ENV: the VALVE. How much it opens every tap's FLOW over the bars, and where it is now */
static void draw_valve_pic(void)
{
    uint32_t rise = valve_bars[pat.valve_rise % VALVES], fall = valve_bars[pat.valve_fall % VALVES];
    uint32_t hold = pat.valve_mode == VALVE_HOLD ? 4u : 0u, total = rise + hold + fall + 2u;
    int32_t W = (int32_t)UI_WIDTH, top = 6 + (100 - (int32_t)pat.valve_depth) * 44 / 100, base = 52;
    int32_t xa = W / (int32_t)total, xb = xa + (int32_t)rise * W / (int32_t)total;
    int32_t xc = xb + (int32_t)hold * W / (int32_t)total, xd = xc + (int32_t)fall * W / (int32_t)total;
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    cv_rect(0, base, W, 1, C_RULE);
    for (uint32_t b = 0; b <= total; b++) cv_rect((int32_t)b * W / (int32_t)total, base + 2, 1, 3, C_RULE);   /* bars */
    int32_t xs[5] = {0, xa, xb, xc, xd}, ys[5] = {base, base, top, top, base};
    for (uint32_t i = 0; i < 4u; i++) {
        int32_t w = xs[i + 1] - xs[i];
        for (int32_t col = 0; col < w; col++) {
            int32_t y = ys[i] + (ys[i + 1] - ys[i]) * col / (w ? w : 1);
            cv_rect(xs[i] + col, y, 1, base - y, C_GRAPH);
        }
        cv_line(xs[i], ys[i], xs[i + 1], ys[i + 1], C_WATER);
    }
    cv_line(xd, base, W - 1, base, C_WATER);
    if (pat.valve_mode == VALVE_HOLD) for (int32_t x = xb; x < xc; x += 4) cv_pset(x, top - 3, C_OFF);
    if (valve.state >= VS_RISING) {
        int32_t y = base - (base - top) * (int32_t)valve.level / 65535;
        uint32_t t = (bars_now_q16() - valve.from_q16) >> 8;   /* bars Q8 */
        int32_t x = valve.state == VS_RISING ? xa + (int32_t)(t * (uint32_t)(xb - xa) / (rise ? rise * 256u : 1u))
                  : valve.state == VS_OPEN ? (xb + xc) / 2 : xc + (int32_t)(t * (uint32_t)(xd - xc) / (fall ? fall * 256u : 1u));
        cv_disc(clampi(x, 0, W - 1), y, 3, C_KEY);
    } else if (valve.state == VS_WAITING) cv_disc(xa, base, 3, C_OFF);
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_valve_rows(void)
{
    char v[16];
    uint8_t r = valve_bars[pat.valve_rise % VALVES], f = valve_bars[pat.valve_fall % VALVES];
    if (r) fmt(v, r, r == 1 ? " BAR" : " BARS");
    ui_row(0, "RISE", r ? v : "AT ONCE", C_WATER);
    if (f) fmt(v, f, f == 1 ? " BAR" : " BARS");
    ui_row(1, "FALL", f ? v : "SNAP SHUT", C_WATER);
    fmt(v, pat.valve_depth, " FLOW");
    ui_row(2, "DEPTH", v, C_WATER);
    ui_row(3, "MODE", valve_mode_names[pat.valve_mode % VALVE_MODES], C_WATER);
}

/* --- LFO: the TIDE: one cycle, and where each tap is on it */
static const char *tide_which_name(uint8_t w, char *b)
{
    if (w == TW_ALL) return "ALL TAPS";
    if (w == TW_WAVE) return "ALL, A WAVE";
    tap_name(b, w - TW_TAP1);
    return b;
}

static void draw_tide_pic(void)
{
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    cv_rect(0, 30, UI_WIDTH, 1, C_RULE);
    int32_t depth = tide_on ? pat.tide_depth : 0, prev = 30;
    uint16_t c = depth ? C_WATER : C_WATER_DIM;
    for (uint32_t x = 0; x < UI_WIDTH; x++) {
        int32_t y = 30 - sinq(x * (0xFFFFFFFFu / UI_WIDTH)) * (depth ? depth : 20) * 24 / (32768 * 100);
        if (x) cv_line((int32_t)x - 1, prev, (int32_t)x, y, c);
        prev = y;
    }
    for (uint32_t k = 0; k < TAPS; k++) {       /* the taps on it */
        uint8_t w = pat.tide_which;
        if (!(w == TW_ALL || w == TW_WAVE || w == TW_TAP1 + k)) continue;
        uint32_t ph = tide_ph + (w == TW_WAVE ? k * 0x2AAAAAAAu : 0u);
        int32_t x = (int32_t)((ph >> 16) * UI_WIDTH >> 16);
        int32_t y = 30 - sinq(ph) * (depth ? depth : 20) * 24 / (32768 * 100);
        cv_disc(x, y, k == picked ? 3 : 2, k == picked ? C_KEY : C_CLAY);
    }
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_tide_rows(void)
{
    char v[16];
    ui_row(0, "TARGET", tide_target_names[pat.tide_target % TIDE_TARGETS], C_WATER);
    ui_row(1, "TAPS", tide_which_name(pat.tide_which, v), C_WATER);
    char w[16];
    ui_row(2, "RATE", tide_rate_names[pat.tide_rate % TIDE_RATES], C_WATER);
    fmt(w, pat.tide_depth, "%");
    ui_row(3, "DEPTH", w, C_WATER);
}

/* --- ARP: SPRAY. A drop and the droplets it splashes into */
static void draw_spray_pic(void)
{
    tap_t *t = &pat.tap[picked];
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    cv_rect(0, 52, UI_WIDTH, 1, C_RULE);
    int32_t gap = spray_gap_half[t->gap % SPRAY_GAPS] * 4, x = 12, h = 44;
    uint8_t on = spray_on && t->spray;
    for (uint32_t i = 0; i < spray_drops[t->drops % SPRAY_DROPS] && x < (int32_t)UI_WIDTH - 4; i++) {
        cv_rect(x - 2, 52 - h, 5, h, i == 0 ? C_CLAY : on ? C_WATER : C_WATER_DIM);
        cv_drop(x, 52 - h - 5, 2, i == 0 ? C_CLAY : on ? C_WATER : C_WATER_DIM);
        x += gap;
        h = h * (100 - (int32_t)t->fade / 2) / 100;
        if (h < 2) break;
    }
    char b[24];
    put_str(put_num(b, t->spray, 0), on ? "% OF DROPS" : t->spray ? "% (SPRAY OFF)" : " (NEVER)");
    cv_text((int32_t)UI_WIDTH - text_w(&UI_SMALL, b), 0, &UI_SMALL, b, on ? C_WATER : C_OFF, C_BG);
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_spray_rows(void)
{
    char v[12];
    tap_t *t = &pat.tap[picked];
    fmt(v, t->spray, "%");
    ui_row(0, "CHANCE", v, C_WATER);
    fmt(v, spray_drops[t->drops % SPRAY_DROPS], "");
    ui_row(1, "DROPLETS", v, C_WATER);
    ui_row(2, "GAP", spray_gap_names[t->gap % SPRAY_GAPS], C_WATER);
    fmt(v, t->fade, "%");
    ui_row(3, "FADE", v, C_CLAY);
}

/* --- FX: a drop, its echoes, the room after it; DRIVE squares it */
static void draw_fx_pic(void)
{
    tap_t *t = &pat.tap[picked];
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    cv_rect(0, 56, UI_WIDTH, 1, C_RULE);
    int32_t tail = 20 + t->room * 19 / 10;
    for (int32_t x = 0; x < tail && x < (int32_t)UI_WIDTH - 6; x++) {
        int32_t h = (int32_t)t->room * 30 / 100 * (tail - x) / tail;
        if (h > 0) cv_rect(6 + x, 56 - h, 1, h, C_GRAPH);
    }
    int32_t hit = 50 - (int32_t)pat.drive / 5;  /* DRIVE: the drop flattens at the top */
    cv_rect(6, 56 - hit, 3, hit, C_KEY);
    if (pat.drive) cv_rect(4, 56 - hit, 7, 2, C_CLAY);
    int32_t step = 6 + (int32_t)echo_clocks[pat.echo_time % ECHOS] * 2, level = t->echo * 46 / 100;
    for (int32_t x = 6 + step; x < (int32_t)UI_WIDTH && level > 1; x += step) {
        cv_rect(x, 56 - level, 2, level, C_CLAY);
        level = level * (int32_t)pat.feedback / 100;
    }
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_fx_rows(void)
{
    char v[12];
    tap_t *t = &pat.tap[picked];
    fmt(v, t->echo, "%");
    ui_row(0, "ECHO", v, C_CLAY);
    fmt(v, t->room, "%");
    ui_row(1, "ROOM", v, C_CLAY);
    ui_row(2, "TIME", echo_names[pat.echo_time % ECHOS], C_WATER);
    fmt(v, pat.drive, "%");
    ui_row(3, "DRIVE", v, C_CLAY);
}

/* --- GLO: the tempo, and the loop's bars */
static void draw_glo_pic(void)
{
    char b[16];
    cv_begin(UI_WIDTH, PIC_H, C_BG);
    uint32_t bpm10 = clock_bpm10();
    put_str(put_num(b, (int32_t)((bpm10 + 5u) / 10u), 0), clk_ext() ? " MIDI" : " BPM");
    cv_text(0, 0, &UI_LARGE, b, C_WATER, C_BG);
    uint32_t L = loop_bars[pat.loop % LOOPS];
    int32_t w = ((int32_t)UI_WIDTH - (int32_t)(L - 1u) * 3) / (int32_t)L;
    for (uint32_t i = 0; i < L; i++) {
        int32_t x = (int32_t)i * (w + 3);
        uint8_t now = dr_running && (dr_frozen ? dr_loop_bar : dr_bar % L) == i;
        cv_rect(x, 34, w, 22, dr_frozen ? (now ? C_ICE : C_WATER_DIM) : now ? C_WATER : C_GRAPH);
    }
    cv_blit(UI_LEFT, PIC_Y);
}

static void draw_glo_rows(void)
{
    char v[16];
    uint32_t bpm10 = clock_bpm10();
    fmt(v, (int32_t)((bpm10 + 5u) / 10u), clk_ext() ? " MIDI" : " BPM");
    ui_row(0, "TEMPO", v, C_WATER);
    uint8_t L = loop_bars[pat.loop % LOOPS];
    fmt(v, L, L == 1 ? " BAR" : " BARS");
    ui_row(1, "LOOP", v, C_ICE);
    ui_row(2, "SYNC", set.sync_int ? "INTERNAL" : "AUTO", C_WATER);
    if (set.ch) fmt(v, set.ch, "");
    ui_row(3, "MIDI CH", set.ch ? v : "OMNI", C_KEY);
}

/* ------------------------------------------------------------------------------------- knobs and keys */
static int32_t step_clamp(int32_t v, int32_t d, int32_t lo, int32_t hi)
{
    v += d;
    return v < lo ? lo : v > hi ? hi : v;
}

static uint8_t pct(uint8_t v, int32_t d) { return (uint8_t)step_clamp(v, d * 2, 0, 100); }

static void edit_page(uint8_t page, const int32_t s[4])
{
    tap_t *t = &pat.tap[picked];
    switch (page) {
    case P_HOME:
        t->flow = (uint8_t)step_clamp(t->flow, s[0], 0, 100);
        t->pulse = (uint8_t)step_clamp(t->pulse, s[1], 0, PULSES - 1);
        t->level = pct(t->level, s[2]);
        t->pan = pct(t->pan, s[3]);
        break;
    case P_SEQ:
        t->flow = (uint8_t)step_clamp(t->flow, s[0], 0, 100);
        t->grid = (uint8_t)step_clamp(t->grid, s[1], 0, GRIDS - 1);
        if (s[2]) set_offset(picked, (int32_t)t->offset + s[2]);
        t->size = pct(t->size, s[3]);
        break;
    case P_EDIT:
        t->tune = (uint8_t)step_clamp(t->tune, s[0], 0, 100);
        t->decay = (uint8_t)step_clamp(t->decay, s[1], 0, 100);
        t->tone = pct(t->tone, s[2]);
        t->chr = pct(t->chr, s[3]);
        break;
    case P_ENV:
        pat.valve_rise = (uint8_t)step_clamp(pat.valve_rise, s[0], 1, VALVES - 1);
        pat.valve_fall = (uint8_t)step_clamp(pat.valve_fall, s[1], 0, VALVES - 1);
        pat.valve_depth = (uint8_t)step_clamp(pat.valve_depth, s[2] * 5, 0, 100);
        pat.valve_mode = (uint8_t)step_clamp(pat.valve_mode, s[3], 0, VALVE_MODES - 1);
        break;
    case P_LFO:
        pat.tide_target = (uint8_t)step_clamp(pat.tide_target, s[0], 0, TIDE_TARGETS - 1);
        pat.tide_which = (uint8_t)step_clamp(pat.tide_which, s[1], 0, TIDE_WHICH - 1);
        pat.tide_rate = (uint8_t)step_clamp(pat.tide_rate, s[2], 0, TIDE_RATES - 1);
        pat.tide_depth = pct(pat.tide_depth, s[3]);
        if (s[3] > 0) tide_on = 1;
        break;
    case P_ARP:
        t->spray = (uint8_t)step_clamp(t->spray, s[0] * 5, 0, 100);
        t->drops = (uint8_t)step_clamp(t->drops, s[1], 0, SPRAY_DROPS - 1);
        t->gap = (uint8_t)step_clamp(t->gap, s[2], 0, SPRAY_GAPS - 1);
        t->fade = pct(t->fade, s[3]);
        break;
    case P_FX:
        t->echo = pct(t->echo, s[0]);
        t->room = pct(t->room, s[1]);
        pat.echo_time = (uint8_t)step_clamp(pat.echo_time, s[2], 0, ECHOS - 1);
        pat.drive = pct(pat.drive, s[3]);
        break;
    default:
        if (s[0]) { set.tempo = (uint8_t)step_clamp(set.tempo, s[0], 40, 240); clk_tempo = set.tempo; }
        pat.loop = (uint8_t)step_clamp(pat.loop, s[1], 0, LOOPS - 1);
        if (s[2]) { set.sync_int = s[2] > 0; clock_set_sync(set.sync_int); }
        if (s[3]) { set.ch = (uint8_t)step_clamp(set.ch, s[3], 0, 16); midi_ch = set.ch; }
        break;
    }
}

static void update_fx(void)
{
    static uint32_t previous = ~0u;
    uint32_t bpm = (clock_bpm10() + 5u) / 10u;
    if (bpm < 30u) bpm = 30u;
    if (bpm > 300u) bpm = 300u;
    uint8_t any_echo = 0, any_room = 0;
    for (uint32_t k = 0; k < TAPS; k++) { any_echo |= pat.tap[k].echo != 0; any_room |= pat.tap[k].room != 0; }
    uint32_t state = bpm | (uint32_t)pat.echo_time << 9 | (uint32_t)pat.feedback << 13 | (uint32_t)any_echo << 20 | (uint32_t)any_room << 21;
    drive_q8 = 256 + (int32_t)pat.drive * 1792 / 100;
    if (state == previous) return;
    previous = state;
    delay_configure(any_echo, delay_tempo_samples(bpm, echo_clocks[pat.echo_time % ECHOS]), pat.feedback, 100);
    hall_configure(any_room, 80, 50, 100);
}

static uint8_t button_page(uint32_t button)
{
    switch (button) {
    case BTN_HOME: return P_HOME;
    case BTN_ARP: return P_ARP;
    case BTN_SEQ: return P_SEQ;
    case BTN_EDIT: return P_EDIT;
    case BTN_ENV: return P_ENV;
    case BTN_LFO: return P_LFO;
    case BTN_FX: return P_FX;
    case BTN_GLO: return P_GLO;
    default: return 0xFF;
    }
}

static const char *page_title(uint8_t page, char *b)
{
    switch (page) {
    case P_HOME: return tap_name(put_str(b, "HOME  "), picked), b;
    case P_SEQ: return tap_name(put_str(b, "SEQ  "), picked), b;
    case P_EDIT: return tap_name(put_str(b, "EDIT  "), picked), b;
    case P_ARP: return tap_name(put_str(b, "SPRAY  "), picked), b;
    case P_FX: return tap_name(put_str(b, "FX  "), picked), b;
    case P_ENV: return valve.state == VS_CLOSED ? "VALVE  SHUT" : valve.state == VS_WAITING ? "VALVE  NEXT BAR" : "VALVE  OPEN";
    case P_LFO: return tide_on ? "TIDE  ON" : "TIDE  OFF";
    default: return "GLO";
    }
}

static uint16_t title_colour(uint8_t page)
{
    switch (page) {
    case P_HOME: return C_KEY;
    case P_EDIT: case P_FX: return C_CLAY;
    default: return C_WATER;
    }
}

static const char *message;
static uint32_t message_at;
static int message_pending(void) { return message != 0; }
static void say(const char *text) { message = text; message_at = fm1_ms; }

static void draw_footer(uint8_t page)
{
    static char b[48];
    if (message_pending()) return;
    switch (page) {
    case P_HOME: ui_footer(dr_running ? "SEL: SHAKE   REC: FREEZE" : "PLAY: OPEN THE TAPS", dr_running ? C_OFF : C_WATER); break;
    case P_SEQ: {
        uint8_t f = eff_flow[picked];
        char *p = put_str(b, "NOW ");
        flow_text(p, f);
        ui_footer(b, C_OFF);
        break;
    }
    case P_EDIT: ui_footer("TURN ALGORITHM: ANOTHER DRUM", C_OFF); break;
    case P_ENV: ui_footer(valve.state == VS_CLOSED ? "ENV: OPEN THE VALVE" : "ENV: SHUT IT", C_OFF); break;
    case P_LFO: ui_footer("LFO: TIDE ON / OFF", C_OFF); break;
    case P_ARP: ui_footer(spray_on ? "ARP: SPRAY OFF (ALL TAPS)" : "ARP: SPRAY ON", C_OFF); break;
    case P_FX: ui_footer("ECHO, ROOM: THIS TAP'S OWN", C_OFF); break;
    default: ui_footer("REC FREEZES THE LAST LOOP BARS", C_OFF); break;
    }
}

#define MIX(v) (h = (h ^ (uint32_t)(v)) * 16777619u)
static uint32_t page_state(uint8_t page, uint32_t now)
{
    uint32_t h = 2166136261u;
    MIX(picked);
    switch (page) {
    case P_HOME:
        MIX(now / 30u);
        for (uint32_t k = 0; k < TAPS; k++) { MIX(tap_live[k]); MIX(pat.tap[k].model); MIX(pat.tap[k].mute); }
        break;
    case P_SEQ:
        MIX(pat.tap[picked].flow); MIX(eff_flow[picked]); MIX(dr_xhist[picked][0]); MIX(dr_count[picked]);
        break;
    case P_EDIT: MIX(preview_key); MIX(pat.tap[picked].decay); break;
    case P_ENV: MIX(valve.state); MIX(valve.level >> 10); MIX(pat.valve_rise); MIX(pat.valve_fall); MIX(pat.valve_depth); MIX(pat.valve_mode); MIX(bars_now_q16() >> 12); break;
    case P_LFO: MIX(pat.tide_depth); MIX(pat.tide_which); MIX(tide_on); MIX(tide_ph >> 25); break;
    case P_ARP: { tap_t *t = &pat.tap[picked]; MIX(t->spray); MIX(t->drops); MIX(t->gap); MIX(t->fade); MIX(spray_on); break; }
    case P_FX: { tap_t *t = &pat.tap[picked]; MIX(t->echo); MIX(t->room); MIX(pat.echo_time); MIX(pat.drive); break; }
    default: MIX(clock_bpm10()); MIX(pat.loop); MIX(dr_bar); MIX(dr_loop_bar); MIX(dr_frozen); MIX(dr_running); break;
    }
    return h;
}

static uint32_t row_state(uint8_t page)
{
    uint32_t h = 2166136261u;
    tap_t *t = &pat.tap[picked];
    MIX(picked); MIX(t->model);
    switch (page) {
    case P_HOME: MIX(t->flow); MIX(t->pulse); MIX(t->level); MIX(t->pan); break;
    case P_SEQ: MIX(t->flow); MIX(t->grid); MIX(t->offset); MIX(t->size); break;
    case P_EDIT: MIX(t->tune); MIX(t->decay); MIX(t->tone); MIX(t->chr); break;
    case P_ENV: MIX(pat.valve_rise); MIX(pat.valve_fall); MIX(pat.valve_depth); MIX(pat.valve_mode); break;
    case P_LFO: MIX(pat.tide_target); MIX(pat.tide_which); MIX(pat.tide_rate); MIX(pat.tide_depth); break;
    case P_ARP: MIX(t->spray); MIX(t->drops); MIX(t->gap); MIX(t->fade); break;
    case P_FX: MIX(t->echo); MIX(t->room); MIX(pat.echo_time); MIX(pat.drive); break;
    default: MIX(set.tempo); MIX(pat.loop); MIX(set.sync_int); MIX(set.ch); MIX(clock_bpm10()); MIX(clk_ext()); break;
    }
    return h;
}
#undef MIX

static void draw_page(uint8_t page, uint8_t whole, uint32_t now)
{
    switch (page) {
    case P_HOME: draw_taps_pic(now); if (whole) draw_home_rows(); break;
    case P_SEQ: draw_fig_pic(); if (whole) draw_seq_rows(); break;
    case P_EDIT: draw_edit_pic(); if (whole) draw_edit_rows(); break;
    case P_ENV: draw_valve_pic(); if (whole) draw_valve_rows(); break;
    case P_LFO: draw_tide_pic(); if (whole) draw_tide_rows(); break;
    case P_ARP: draw_spray_pic(); if (whole) draw_spray_rows(); break;
    case P_FX: draw_fx_pic(); if (whole) draw_fx_rows(); break;
    default: draw_glo_pic(); if (whole) draw_glo_rows(); break;
    }
}

static void preview_update(uint32_t now)        /* the EDIT picture: struck again when the sound changed */
{
    tap_t *t = &pat.tap[picked];
    uint32_t key = (uint32_t)t->model << 24 ^ (uint32_t)t->tune << 16 ^ (uint32_t)t->decay << 8 ^ t->tone ^ (uint32_t)t->chr << 4 ^ (uint32_t)t->chr << 20;
    if (key == preview_key || now - preview_at < 90u) return;
    preview_at = now;
    preview_key = key;
    uint32_t fpc = dec_ms[t->decay] * 3u * 441u / (2u * 100u * BOX_W);   /* 1.5 x DECAY across the picture */
    fpc = (fpc + 15u) / 16u * 16u;
    if (fpc < 32u) fpc = 32u;
    if (fpc > 432u) fpc = 432u;
    preview_ms = fpc * BOX_W * 10u / 441u;
    drum_preview(t, preview, BOX_W, fpc);
}

static void randomise_sound(uint32_t k)         /* hold EDIT: a new drum for the selected tap */
{
    static uint32_t s = 0x6d2b79f5u;
    tap_t *t = &pat.tap[k];
    t->model = (uint8_t)(rnd_next(&s) % MODELS);
    t->tune = (uint8_t)(rnd_next(&s) % 101u);
    t->decay = (uint8_t)(15u + rnd_next(&s) % 50u);
    t->tone = (uint8_t)(rnd_next(&s) % 101u);
    t->chr = (uint8_t)(rnd_next(&s) % 101u);
}

static uint32_t idle_ok;
static void app_idle(void) { if (idle_ok) midi_poll(1); }

/* ----------------------------------------------------------------------------------------------- the loop */
static void app_main(void)
{
    uint32_t held_since[14] = {0};
    uint16_t long_done = 0, was_on_page = 0;
    uint8_t page = P_HOME, drawn_page = 0xFF;
    uint32_t prev_keys = 0, drawn_state = 0, drawn_rows = 0, drawn_footer = ~0u, title_state = ~0u, drawn_line = ~0u;
    uint32_t flash_until[TAPS] = {0}, off_at[TAPS] = {0}, audition_at = 0;
    uint8_t off_note[TAPS] = {0};
    static char msg[40];
#if !BOARD_SMK37
    uint8_t battery_drawn = UINT8_MAX;
#endif

    if (settings_load(&set, sizeof set) || set.ver != SET_VER) { set.ver = SET_VER; set.ch = 0; set.sync_int = 0; set.tempo = 112; }
    if (set.ch > 16u) set.ch = 0;
    if (set.tempo < 40u || set.tempo > 240u) set.tempo = 112;
    set.sync_int &= 1u;
    midi_ch = set.ch;
    clk_tempo = set.tempo;
    clock_set_sync(set.sync_int);
    presets_init();
    preset_load(0);
#if !BOARD_SMK37 && !defined(DINGHY_HOST)
    fm1_led_bg_ns = 9000;                       /* the keys' brightest dim step (fm1_led_key_level 4) */
#endif
    water_publish();

    draw_boot_logo();
    uint32_t boot_started = fm1_ms;
    /* (nothing drips at power-on: PLAY opens the taps) */
    for (;;) {
        if (mirror_poll()) drawn_page = 0xFF;   /* FM-1 Mirror opened: everything again */
        if (backup_poll()) { platform_poll(); continue; }
        platform_poll();
        clock_poll();
        uint32_t now = fm1_ms, rel;
        uint32_t b = fm1_input_edges(&rel);
        uint32_t held_b = fm1_in.buttons;

        /* ---- buttons: pages on press; hold actions; taps on release */
        for (uint32_t i = 0; i < 14; i++) {
            uint32_t bit = 1u << i;
            if (b & bit) {
                held_since[i] = now;
                long_done &= (uint16_t)~bit;
                uint8_t to = button_page(i);
                if (to != 0xFF) {
                    if (page == to) was_on_page |= (uint16_t)bit; else was_on_page &= (uint16_t)~bit;
                    page = to;
                }
            }
            uint32_t hold_ms = i == BTN_EDIT ? EDIT_HOLD_MS : LONG_MS;
            if ((held_b & bit) && !(long_done & bit) && now - held_since[i] >= hold_ms && !(b & bit)) {
                if (i == BTN_EDIT && page == P_EDIT && (was_on_page & bit)) {   /* hold EDIT: a new drum */
                    long_done |= (uint16_t)bit;
                    randomise_sound(picked);
                    say("A NEW DRUM");
                    if (!dr_running) hand_seq[picked]++;
                }
                if (i == BTN_SEL) {             /* hold SEL: every tap shaken */
                    long_done |= (uint16_t)bit;
                    for (uint32_t k = 0; k < TAPS; k++) { pat.tap[k].seed++; }
                    water_publish();
                    for (uint32_t k = 0; k < TAPS; k++) shake_seq[k]++;
                    say("ALL SIX SHAKEN");
                }
                if (i == BTN_REC) {             /* hold REC: thaw, and every tap from its seed again */
                    long_done |= (uint16_t)bit;
                    ice_req = 2;
                    for (uint32_t k = 0; k < TAPS; k++) shake_seq[k]++;
                    say("THAWED, FROM THE SEEDS");
                }
            }
            if ((rel & bit) && !(long_done & bit)) {
                if (i == BTN_ARP && (was_on_page & bit)) {
                    spray_on = !spray_on;
                    say(spray_on ? "SPRAY ON" : "SPRAY OFF");
                }
                if (i == BTN_ENV && (was_on_page & bit)) {
                    valve_open();
                    say(valve.state == VS_WAITING ? "THE VALVE OPENS AT THE BAR" : valve.state == VS_FALLING ? "THE VALVE CLOSES" : "THE VALVE IS SHUT");
                }
                if (i == BTN_LFO && (was_on_page & bit)) {
                    tide_on = !tide_on;
                    say(tide_on ? "THE TIDE COMES IN" : "THE TIDE IS OUT");
                }
                if (i == BTN_PLAY) clock_toggle();
                if (i == BTN_REC) {             /* REC: freeze the water, or thaw it (at the next bar line) */
                    ice_req = dr_frozen ? 2u : 1u;
                    if (!dr_running) { say(dr_frozen ? "THAWS AT PLAY" : "FREEZES AT PLAY"); }
                    else say(dr_frozen ? "THAWS AT THE BAR" : "FREEZES AT THE BAR");
                }
                if (i == BTN_SEL) {             /* SEL: shake the selected tap: a new pattern */
                    pat.tap[picked].seed++;
                    water_publish();
                    shake_seq[picked]++;
                    char *p = tap_name(msg, picked);
                    put_str(p, " SHAKEN");
                    say(msg);
                }
            }
        }
        /* SAVE: the whole kit into a USER slot (and the settings) */
        if (b & (1u << BTN_SAVE)) {
            uint8_t slot = preset >= FACTORY ? preset : last_user;
            store.user[slot - FACTORY] = pat;
            store.magic = PRESET_MAGIC;
            int ok = blob_save(PRESET_BLOB, &store, sizeof store) >= 0;
            settings_save(&set, sizeof set);
            preset = last_user = slot;
            char *p = put_str(msg, ok ? "SAVED TO " : "COULD NOT SAVE ");
            preset_name(slot, p);
            say(msg);
        }
        /* OCT- OCT+: the selected tap a grid step earlier, later */
        if (b & (1u << BTN_OCT_DOWN) || b & (1u << BTN_OCT_UP)) {
            int32_t d = b & (1u << BTN_OCT_UP) ? 1 : -1;
            tap_t *t = &pat.tap[picked];
            int32_t g = grid_ticks[t->grid % GRIDS] / 3;   /* in 1/32 bars (FREE: 1/32) */
            if (g < 1) g = 1;
            set_offset(picked, (int32_t)t->offset + d * g);
            char *p = tap_name(msg, picked);
            p = put_str(p, " ");
            fmt_offset(p, t->offset);
            say(msg);
        }

        /* ---- encoders: SELECT a tap; ALGORITHM its drum; PRESETS a kit */
        int32_t e = fm1_enc_take(ENC_SELECT);
        if (e) picked = (uint8_t)step_clamp(picked, e, 0, TAPS - 1);
        e = fm1_enc_take(ENC_ALGORITHM);
        if (e) {
            tap_t *t = &pat.tap[picked];
            t->model = (uint8_t)step_clamp(t->model, e, 0, MODELS - 1);
            char *p = put_num(msg, picked + 1, 0);
            p = put_str(p, " IS A ");
            put_str(p, models[t->model].name);
            say(msg);
            if (!dr_running && now - audition_at > 120u) { hand_seq[picked]++; audition_at = now; }
        }
        e = fm1_enc_take(ENC_PRESETS);
        if (e) {
            preset_load((uint8_t)step_clamp(preset, e, 0, FACTORY + USERS - 1));
            char *p = put_str(msg, "KIT ");
            preset_name(preset, p);
            say(msg);
        }
        int32_t steps[4];
        for (uint32_t k = 0; k < 4; k++) steps[k] = fm1_enc_take(ENC_KNOB1 + k);
        if (steps[0] || steps[1] || steps[2] || steps[3]) {
            edit_page(page, steps);
            if (page == P_EDIT && !dr_running && now - audition_at > 150u) { hand_seq[picked]++; audition_at = now; }
        }

        /* ---- the keys: four a tap (STEADY SWING FOUR CHAOS; the lit one again: mute), then FLOOD, STILL, HUSH */
        uint32_t keys = fm1_in.notes, down = keys & ~prev_keys;
        prev_keys = keys;
        for (uint32_t k = 0; k < 24u; k++) {
            if (!(down & (1u << k))) continue;
            uint32_t tp = k / 4u, rg = k % 4u;
            tap_t *t = &pat.tap[tp];
            picked = (uint8_t)tp;
            char *p = tap_name(msg, tp);
            if (regime_of(t->flow) == rg && !t->mute) { t->mute = 1; put_str(p, " MUTED"); }
            else {
                if (t->mute && regime_of(t->flow) == rg) put_str(p, " BACK");
                else { t->flow = regime_flow[rg]; p = put_str(p, " "); put_str(p, regime_names[rg]); }
                t->mute = 0;
            }
            say(msg);
        }
        hold_flood = (uint8_t)(keys >> KEY_FLOOD & 1u);
        hold_still = (uint8_t)(keys >> KEY_STILL & 1u);
        hold_hush = (uint8_t)(keys >> KEY_HUSH & 1u);

        midi_poll(0);
        valve_poll();
        water_publish();
        update_fx();
        if (page == P_EDIT) preview_update(now);
        if (message && now - message_at > 1500u) message = 0;

        /* ---- what dripped: MIDI out, the key lights, the screen */
        while (drop_r != drop_w) {
            drop_ev_t s = dropq[drop_r % 32u];
            drop_r++;
            uint32_t k = s.tap, ch = midi_out_ch(), note = models[pat.tap[k].model % MODELS].gm;
            if (off_at[k]) midi_send(0x80u | ch, off_note[k], 0);
            midi_send(0x90u | ch, note, s.vel);
            off_at[k] = now + 60u;
            if (!off_at[k]) off_at[k] = 1;
            off_note[k] = (uint8_t)note;
            drop_at[k] = now ? now : 1u;
            drop_vel[k] = s.vel;
            flash_until[k] = now + 70u;
        }
        for (uint32_t k = 0; k < TAPS; k++)
            if (off_at[k] && (int32_t)(now - off_at[k]) >= 0) { midi_send(0x80u | midi_out_ch(), off_note[k], 0); off_at[k] = 0; }

        /* ---- LEDs: the keys of each tap fade from left to right (STEADY brightest .. CHAOS faintest), so every
         * tap's four keys are easy to find. The tap's own key lights up as it drips (stopped: it stays lit);
         * muted, that key goes dark, so you see which one it was. The three held keys glow; lit while held. */
        for (uint32_t k = 0; k < 24u; k++) {
            uint32_t tp = k / 4u, rg = k % 4u;
            tap_t *t = &pat.tap[tp];
            uint8_t mine = regime_of(t->flow) == rg;
            uint8_t lit = (keys >> k & 1u) ||
                          (mine && !t->mute && (!dr_running || ((int32_t)(flash_until[tp] - now) > 0 && tap_live[tp])));
            fm1_led_key(KEY_LED(k), lit);
            fm1_led_key_level(KEY_LED(k), mine && t->mute ? 0u : 4u - rg);
        }
        for (uint32_t k = 24u; k < 27u; k++) { fm1_led_key(KEY_LED(k), keys >> k & 1u); fm1_led_key_level(KEY_LED(k), 3u); }
        static uint32_t beat_seen, beat_t, shake_t, nudge_t;
        if (clk_ui_beat != beat_seen) { beat_seen = clk_ui_beat; beat_t = now; }
        if (b & (1u << BTN_SEL)) shake_t = now;
        if (b & (3u << BTN_OCT_DOWN)) nudge_t = now;
        fm1_led_key(BTN_OCT_DOWN, now - nudge_t < 150u && (held_b & (1u << BTN_OCT_DOWN)));
        fm1_led_key(BTN_OCT_UP, now - nudge_t < 150u && (held_b & (1u << BTN_OCT_UP)));
        fm1_led_key(BTN_PLAY, dr_running && now - beat_t > 90u);
        fm1_led_key(BTN_REC, ice_req ? (now / 150u) % 2u == 0 : dr_frozen);
        fm1_led_key(BTN_SEL, now - shake_t < 200u);
        fm1_led_key(BTN_HOME, page == P_HOME);
        fm1_led_key(BTN_SEQ, page == P_SEQ);
        fm1_led_key(BTN_EDIT, page == P_EDIT);
        fm1_led_key(BTN_ENV, page == P_ENV || (valve.state != VS_CLOSED && (now / 400u) % 2u == 0));
        fm1_led_key(BTN_LFO, page == P_LFO);
        fm1_led_key_glow(BTN_LFO, tide_on && pat.tide_depth);
        fm1_led_key(BTN_ARP, page == P_ARP);
        fm1_led_key_glow(BTN_ARP, spray_on);
        fm1_led_key(BTN_FX, page == P_FX);
        fm1_led_key(BTN_GLO, page == P_GLO);
        fm1_led_key(BTN_SAVE, message && message == msg && now - message_at < 1500u && preset >= FACTORY);

        /* ---- the screen */
        if (drawn_page == 0xFF && now - boot_started < BOOT_LOGO_MS && !b && !keys) continue;
        idle_ok = 1;
        uint8_t whole = page != drawn_page;
        if (whole) {
            lcd_fill(0, 0, 240, 240, C_BG);
            ui_divider(40, C_RULE);
            ui_divider(211, C_RULE);
            drawn_page = page;
            drawn_footer = drawn_line = title_state = ~0u;
#if !BOARD_SMK37
            battery_drawn = UINT8_MAX - 1u;
#endif
        }
        uint32_t ts = (uint32_t)page | (uint32_t)picked << 4 | (uint32_t)pat.tap[picked].model << 8 | (uint32_t)valve.state << 13 |
                      (uint32_t)tide_on << 16;
        if (ts != title_state) {
            char tb[28];
            lcd_fill(UI_LEFT, 10, UI_WIDTH - UI_BATTERY_WIDTH - 4u, 26, C_BG);
            ui_text(UI_LEFT, 13, UI_WIDTH - UI_BATTERY_WIDTH - 8u, &UI_LARGE, page_title(page, tb), title_colour(page), 0);
            title_state = ts;
        }
        uint32_t ls = (dr_pos >> 18) ^ dr_bar << 14 ^ dr_frozen << 22 ^ dr_running << 23 ^ (uint32_t)ice_req << 24 ^ (uint32_t)pat.loop << 27;
        if (ls != drawn_line) { draw_loop_line(); drawn_line = ls; }
        uint32_t ps = page_state(page, now), rs = row_state(page);
        if (whole || ps != drawn_state || rs != drawn_rows) {
            draw_page(page, whole || rs != drawn_rows, now);
            drawn_state = ps;
            drawn_rows = rs;
        }
        uint32_t fs = (uint32_t)(uintptr_t)message ^ message_at * 31u ^ (uint32_t)picked << 3 ^ dr_running << 8 ^
                      (uint32_t)valve.state << 9 ^ spray_on << 12 ^ (uint32_t)eff_flow[picked] << 16;
        if (fs != drawn_footer) {
            if (message) ui_footer(message, C_KEY); else draw_footer(page);
            drawn_footer = fs;
        }
#if !BOARD_SMK37
        uint8_t battery_level = read_battery_level(now);
        if (battery_drawn != battery_level) { draw_battery(battery_level); battery_drawn = battery_level; }
#endif
        idle_ok = 0;
    }
}
