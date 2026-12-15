// SPDX-License-Identifier: GPL-3.0
// FM1 Phase 2: licensed GPL-3.0, see LICENSE; third-party code and its licences: NOTICE.md.
/* FM1 Rack firmware: the sound side, shared by the firmware (app.c includes it) and the computer's check
 * (rack_host.c). Plain C over the engine (engine/rack.cc built -DRACK_FM1 -DRACK_LITE, through common/rk.cc).
 *
 *   - presets: loaded from presets.h (INIT, then the preset's differences, then each module's parameter ranges);
 *   - notes: a queue from the main loop to the audio interrupt, which applies it before rendering (the engine is
 *     never changed while it renders); the voice modes MONO, LEGATO, UNI 2 and UNI 4 as the page plays them;
 *   - audio: the engine renders 48 kHz and the codec plays 44.1 kHz, so the output is resampled (linear) to the
 *     codec's rate, then scaled to the platform's 24-bit samples;
 *   - a preset load: the main loop asks the audio interrupt to stand aside (it plays silence), loads, then lets it
 *     go on: loading lays out the arena and must not overlap a render. */
#include <stdint.h>
#ifndef RC_IN_UNITY   /* in fm1-base's unity build, felucca-bsp's chip/libc.c already has memset and memcpy */
#include <string.h>
uint32_t plat_ms(void);
#endif

void rk_init(void);
void rk_seed(uint32_t s);
void rk_set_module(int slot, int id);
void rk_set_param(int slot, int param, float v);
void rk_set_param_glide(int slot, int param, float v);
void rk_set_meta(int slot, int param, float lo, float hi, float span);
void rk_set_route(int i, int src, int slot, int param, float amt, int via);
void rk_set_macro(int i, float v);
void rk_set_macro_glide(int i, float v);
void rk_set_macro_target(int k, int idx, int slot, int param, int depth, int start, int end, int curve);
void rk_clear_macro_targets(void);
int rk_get_macro_target(int k, int idx, int *out);
float rk_macro_curve(float k, int start, int end, int curve);
void rk_set_master(float v);
void rk_set_master_fx(float lo, float mid, float hi, float comp);
void rk_set_legato(int on);
void rk_set_vintage(float v);
void rk_set_fx_bypass(int slot, int off);
int rk_fx_bypass(int slot);
void rk_set_ext_slew(int i, float s);
void rk_set_ext(int i, float v);
void rk_pump_set(float depth, float release_s, float shape, int target);   /* update 41 step 5 */
void rk_set_tune(int note, float semis);
void rk_set_voices(int n);
void rk_set_bend(float semis);
void rk_note_on(float note, float vel);
void rk_note_off(float note);
void rk_all_off(void);
void rk_render(int n);
float *rk_out_l(void);
float *rk_out_r(void);
int rk_fm1_status(int what);
void rk_fm1_fit(void);
float rk_voice_env(int i);
int rk_fm1_fit_needed(void);
int rk_list_map(int module, int i);          /* update 61: a Braids shape (module 2) or Rings model (10) as it plays: a withdrawn one gives the nearest kept */
float rk_get_param(int slot, int param);
float rk_get_route(int i, int *out);
float *rk_monitor(int slot);
void rk_set_worker(int (*run)(void (*)(uint32_t), uint32_t), int (*wait)(void));
uint32_t rk_worker_blocks(void);
void rk_set_worker_ex(void (*sync)(void), int (*on)(void));   /* update 9: the platform's barrier and "taking jobs" calls */
void rk_set_ticks(uint32_t (*ticks)(void));
int rk_shed_helps(void);                   /* update 10: 1 when one voice fewer relieves the core that is overloaded (rack.cc shed_helps) */              /* 1: Clouds runs on the second core in this patch */
void rk_core_stats(uint32_t *job, uint32_t *wait, uint32_t *inl);
void rk_core_stats_reset(void);

typedef struct { const char *name, *cat; uint16_t at, len; uint8_t voices, mode; } rk_preset_t;
typedef struct { uint8_t param; int8_t lo, hi; } rk_meta_t;   /* (2.42: bytes; every range is a whole number and its span is hi - lo) */
#include "presets.h"

enum { RS_SRC, RS_SHP, RS_MODA, RS_MODB, RS_FX1, RS_FX2, RS_AMP, RS_GLO, RS_LFO, RS_N };
/* The filter is always in each voice's chain (update 26): its parameters sit on GLO's 8-22 (engine/rack.cc FLT_P0), the player's
 * SWEEP (a cutoff offset, -1..+1 = 5 octaves down / up, 0 = the preset's own) on GLO 23. CC 74 sets it from outside. */
#define FLT_P0 8
#define FLT_SWEEP 23
#define SWEEP_CC 74
enum { RVM_POLY, RVM_MONO, RVM_LEGATO, RVM_UNI2, RVM_UNI4 };
#define RC_MAXV 6

/* ------------------------------------------------------------------ presets --- */
static struct {
    int8_t mod[RS_N];       /* the module in each slot, as the preset loaded it */
    float detune;            /* AMP DETUNE (unison spread) */
    float macro[4];          /* the macros' values (the knobs move them from here) */
    int voices_now;          /* voices the render plays: voices, less any shed on overload */
    int mode, voices;        /* voice mode, voices asked for */
    int index;               /* the preset loaded, -1 none */
} rc_patch = {{0}, 0.0f, {0.5f, 0.5f, 0.5f, 0.5f}, 1, 0, 1, -1};

static float rd_f(const uint8_t *p)
{
    float f;
    memcpy(&f, p, 4);
    return f;
}

/* the packed calls of make_presets.py: an op, its small numbers (signed bytes), its values (floats) */
static void rc_run(const uint8_t *p, uint32_t n)
{
#define PF(k) PRESET_F[p[k]]                  /* (update 44: a float is a byte, its place in PRESET_F) */
    const uint8_t *end = p + n;
    while (p < end) {
        int op = *p++;
        int8_t a = (int8_t)p[0], b = (int8_t)p[1], c = (int8_t)p[2], d = (int8_t)p[3];
        switch (op) {
        case 1: rk_set_module(a, b); if (a >= 0 && a < RS_N) rc_patch.mod[a] = b; p += 2; break;
        case 2: rk_set_param(a, b, PF(2)); if (a == RS_AMP && b == 12) rc_patch.detune = PF(2); p += 3; break;
        case 3: rk_set_meta(a, b, PF(2), PF(3), PF(4)); p += 5; break;
        case 4: rk_set_route(a, b, c, d, PF(4), (int)PF(5)); p += 6; break;
        case 5: rk_set_macro(a, PF(1)); if (a >= 0 && a < 4) rc_patch.macro[a] = PF(1); p += 2; break;
        case 6: rk_set_master(PF(0)); p += 1; break;
        case 7: rk_set_master_fx(PF(0), PF(1), PF(2), PF(3)); p += 4; break;
        case 8: rk_set_legato((int)PF(0)); p += 1; break;
        case 9: rk_set_vintage(PF(0)); p += 1; break;
        case 10: rk_set_ext_slew(a, PF(1)); p += 2; break;
        case 11: rk_set_tune(a, PF(1)); p += 2; break;
        case 12: rk_set_macro_target(a, b, c, d, (int8_t)p[4], p[5], p[6], p[7]); p += 8; break;   /* (the knob layer: k, entry, slot, param, depth %, start %, end %, curve) */
        default: return;    /* (never: make_presets.py writes only these) */
        }
    }
}

static void rc_meta(int slot, int key)
{
    int i, j;
    for (i = 0; i < NMETA_OF; i++)
        if (META_OF[i].key == key)
            for (j = 0; j < META_OF[i].n; j++) {
                const rk_meta_t *m = &META[META_OF[i].at + j];
                rk_set_meta(slot, m->param, (float)m->lo, (float)m->hi, (float)(m->hi - m->lo));
            }
}

/* Rings on the FM-1 offers only its light models (8 Nov 2026: MODAL, SYMPATH and SYM QNT took 55-58 % of a core for
 * one voice): a patch asking for one of those gets STRING, so the screen shows what plays (the engine maps them too) */
static void rc_rings_fix(void)
{
    if (rc_patch.mod[RS_SHP] == 10) {
        int m = (int)(rk_get_param(RS_SHP, 0) + 0.5f);
        if (m == 0 || m == 1 || m == 4)
            rk_set_param(RS_SHP, 0, 2.0f);
    }
}

/* the engine only: call with the audio interrupt standing aside (rc_pause), or before the audio starts */
static uint32_t rc_gen;                       /* +1 at each preset load and module swap: older UNDO entries lapse */
static void rc_load(int k)
{
    rc_gen++;
    const rk_preset_t *p = &PRESETS[k];
    int s;
    memset(rc_patch.mod, 0, sizeof rc_patch.mod);
    rk_init();
    rc_run(PRESET_OPS + PRESETS[0].at, PRESETS[0].len);
    if (k > 0)
        rc_run(PRESET_OPS + p->at, p->len);
    for (s = 0; s < RS_N; s++)               /* each module's ranges (slots 6-8: the slot's own) */
        rc_meta(s, s >= RS_AMP ? 100 + s : rc_patch.mod[s]);
    rc_rings_fix();
    rk_fm1_fit();                            /* the big buffers sized to this preset: the room left goes to voices */
    rc_patch.mode = p->mode;
    rc_patch.voices = p->mode == RVM_MONO || p->mode == RVM_LEGATO ? 1 : p->voices < 1 ? 1 : p->voices > RC_MAXV ? RC_MAXV : p->voices;
    rk_set_voices(rc_patch.voices);
    rc_patch.voices_now = rc_patch.voices;
    rc_patch.index = k;
}

/* ------------------------------------------------------------------ editing (the menus) --- */
/* A parameter from the main loop: one float the render reads (a word written whole: no tear); the voice mode and the
 * unison detune also set what the voice side keeps of them. */
static void rc_set(int slot, int param, float v)
{
    rk_set_param(slot, param, v);
    if (slot == RS_AMP && param == 12)
        rc_patch.detune = v;
}
/* a knob turned: a continuous parameter glides to its new value over a few ms (no click, no zipper) */
static void rc_set_glide(int slot, int param, float v)
{
    rk_set_param_glide(slot, param, v);
    if (slot == RS_AMP && param == 12)
        rc_patch.detune = v;
}
/* the main loop, with the audio interrupt standing aside (rc_pause): a module into a slot (0: empty), its ranges, its
 * parameters at their defaults (vals: one per parameter, n of them), then the buffers fitted again */
static void rc_swap(int slot, int id, const float *vals, int n)
{
    rc_gen++;
    int i;
    rk_set_module(slot, id);
    rc_patch.mod[slot] = (int8_t)id;
    for (i = 0; i < n; i++)
        rk_set_param(slot, i, vals[i]);
    rc_rings_fix();
    rc_meta(slot, id);
    rk_fm1_fit();
    rc_patch.voices_now = rk_fm1_status(3);
}
/* the main loop, audio standing aside: the buffers sized again for what the patch now reaches (a longer delay, ...) */
static void rc_refit(void)
{
    rk_fm1_fit();
    rc_patch.voices_now = rk_fm1_status(3);
}

/* ------------------------------------------------------------------ notes --- */
enum { RCE_ON, RCE_OFF, RCE_ALL_OFF, RCE_MACRO, RCE_VOICES, RCE_BEND, RCE_SWEEP };
typedef struct { uint8_t type, a; float x, y; } rc_ev_t;
#define RC_QN 64u                                /* a power of two */
static rc_ev_t rc_q[RC_QN];
static volatile uint32_t rc_qhead, rc_qtail;  /* head: the main loop's; tail: the audio interrupt's */

static int rc_push(int type, int a, float x, float y)
{
    uint32_t h = rc_qhead;
    if (h - rc_qtail >= RC_QN)
        return 0;                             /* full: dropped (a key held through it plays on) */
    rc_q[h & (RC_QN - 1u)].type = (uint8_t)type;
    rc_q[h & (RC_QN - 1u)].a = (uint8_t)a;
    rc_q[h & (RC_QN - 1u)].x = x;
    rc_q[h & (RC_QN - 1u)].y = y;
    rc_qhead = h + 1u;                        /* (one core, interrupts: the entry is written before the index) */
    return 1;
}

/* unison: the page's expandUni (5c-tools.js): offsets of DETUNE x 0.3 semitones */
static int rc_unison(float note, float *out)
{
    float d = rc_patch.detune * 0.3f;
    if (rc_patch.mode == RVM_UNI2) {
        out[0] = note - d;
        out[1] = note + d;
        return 2;
    }
    if (rc_patch.mode == RVM_UNI4) {
        out[0] = note - d;
        out[1] = note - d / 3.0f;
        out[2] = note + d / 3.0f;
        out[3] = note + d;
        return 4;
    }
    out[0] = note;
    return 1;
}

/* other events (the firmware's play layer, app.c's play.c: keys, chords, the arpeggiator), and all notes off too */
static void (*rc_ext)(int type, int a, float x, float y);

/* (update 59) A note can start at its own frame in the coming block, not only at the block's start: the play layer
 * sets rc_at (codec frames into the block) while it hands over a note that falls due inside the block, and rc_do
 * keeps the note until rc_render reaches that frame (it renders the block in pieces, between the notes; the engine
 * works in 1 ms blocks, so a note starts within 1 ms of its time). 0: at once */
static int32_t rc_at;
#define RC_TQN 48
static struct { uint16_t off; uint8_t type; float x, y; } rc_tq[RC_TQN];
static int rc_ntq;

/* one event, in the audio interrupt (from the queue, or MIDI in, which the interrupt reads itself) */
static void rc_do(int type, int a, float x, float y)
{
    float n[4];
    int i, k;
    if ((type == RCE_ON || type == RCE_OFF) && rc_at > 0 && rc_ntq < RC_TQN) {
        int j = rc_ntq++;
        while (j > 0 && rc_tq[j - 1].off > (uint16_t)rc_at) {   /* (kept in time order) */
            rc_tq[j] = rc_tq[j - 1];
            j--;
        }
        rc_tq[j].off = (uint16_t)rc_at;
        rc_tq[j].type = (uint8_t)type;
        rc_tq[j].x = x;
        rc_tq[j].y = y;
        return;
    }
    switch (type) {
    case RCE_ON: k = rc_unison(x, n); for (i = 0; i < k; i++) rk_note_on(n[i], y); break;
    case RCE_OFF: k = rc_unison(x, n); for (i = 0; i < k; i++) rk_note_off(n[i]); break;
    case RCE_ALL_OFF: rk_all_off(); if (rc_ext) rc_ext(type, a, x, y); break;
    case RCE_MACRO: rk_set_macro_glide(a, x); break;   /* a knob or a CC: glides (a preset's macros: rc_run) */
    case RCE_VOICES: rk_set_voices(a); rc_patch.voices_now = a; break;
    case RCE_BEND: rk_set_bend(x); break;
    case RCE_SWEEP: rk_set_param_glide(RS_GLO, FLT_SWEEP, x); break;   /* the filter's SWEEP from CC 74: glides */
    default: if (rc_ext) rc_ext(type, a, x, y);
    }
}

/* the audio interrupt, before it renders */
static void rc_apply(void)
{
    uint32_t t = rc_qtail, h = rc_qhead;
    for (; t != h; t++) {
        const rc_ev_t *e = &rc_q[t & (RC_QN - 1u)];
        rc_do(e->type, e->a, e->x, e->y);
    }
    rc_qtail = t;
}

/* the audio interrupt, when a block took over 90 % of its time: one voice fewer (not below one), at most every
 * 20 blocks; a preset load or the voices setting gives them back.
 * Too heavy even with one voice (the benchmark measured Rings' MODAL at 102 % of a core with one voice): after
 * RC_HEAVY_N overloads at one voice, each within RC_HEAVY_GAP blocks of the last, the render plays silence until the
 * next preset load, so the interrupt no longer takes the whole core and the screen and controls keep working. */
#define RC_HEAVY_N 16u
#define RC_HEAVY_GAP 4u
static uint32_t rc_shed_wait;
static uint32_t rc_shed_count;
static uint32_t rc_shed_skipped;              /* overloads where shedding a voice would not have helped (update 10) */
static uint32_t rc_blocks, rc_heavy_last, rc_heavy_streak;
static volatile int rc_heavy;                 /* 1: muted, too heavy for one core (shown on the screen) */
/* update 63 (24 Nov 2026, Josh): the VOICE GUARD (GLOBAL > CPU + MEMORY, K4): OFF (the default) = an overload sheds no voice, every preset keeps its full voice
 * count and the block may overrun (a glitch); ON = the shedding above, as before 2.38. Saved (settings record rsv bit 1). A one-voice patch's mute stays either way. */
static volatile int rc_guard;
static void rc_set_guard(int on) { rc_guard = on ? 1 : 0; }
static void rc_overload(void)
{
    if (rc_patch.voices_now <= 1) {
        rc_heavy_streak = rc_blocks - rc_heavy_last <= RC_HEAVY_GAP ? rc_heavy_streak + 1u : 1u;
        rc_heavy_last = rc_blocks;
        if (rc_heavy_streak >= RC_HEAVY_N)
            rc_heavy = 1;
        return;
    }
    if (!rc_guard || rc_shed_wait)
        return;
    /* update 10: (since 2.48 shed_helps is always 1: Clouds' job on the second core, which could make a shed useless, is gone) */
    if (!rk_shed_helps()) {
        rc_shed_skipped++;
        return;
    }
    rc_do(RCE_VOICES, rc_patch.voices_now - 1, 0.0f, 0.0f);
    rc_shed_wait = 8u;                        /* (update 44: 46 ms, was 116: an overload heard as crackle ends sooner) */
    rc_shed_count++;
}

/* update 47: gentler touch: the softest note now plays at 30%, so velocity moves level and tone less */
static void rc_note_on(int note, float vel) { rc_push(RCE_ON, 0, (float)note, 0.3f + 0.7f * vel); }
static void rc_note_off(int note) { rc_push(RCE_OFF, 0, (float)note, 0.0f); }
static void rc_all_off(void) { rc_push(RCE_ALL_OFF, 0, 0.0f, 0.0f); }
static void rc_macro(int i, float v)
{
    rc_patch.macro[i & 3] = v;
    rc_push(RCE_MACRO, i, v, 0.0f);
}
static void rc_voices(int n) { rc_push(RCE_VOICES, n, 0.0f, 0.0f); }
static void rc_bend(float semis) { rc_push(RCE_BEND, 0, semis, 0.0f); }

/* ------------------------------------------------------------------ audio --- */
/* (sound-quality branch, 15 Dec 2026) The engine runs at 48 kHz; the FM-1's codec runs at 24 MHz / 544 =
 * 44,117.647 Hz (felucca-bsp BOARD_IO.md; FM-1-RE: the stock firmware's 44118 Hz), not 44,100: exactly 125 output frames
 * for every 136 engine frames. The output was a straight line between engine frames at 48000/44100 (aliases at -42 dB
 * under a 5 kHz tone, -27 dB under 10 kHz, -1.3 dB at 10 kHz, and 0.7 cent flat); now each output frame is a 16-tap
 * windowed-sinc filter over the engine frames around it (Kaiser, beta 9, cut 21 kHz), one of 125 phases, worked out
 * once at start (rc_fir_init): aliases under -95 dB up to 15 kHz, flat to 15 kHz (-0.7 dB at 17 kHz), 7 engine frames
 * (0.15 ms) later. About 32 multiply-adds a frame (on the computer about 110 instructions a frame more than the
 * straight line; on the FM-1 an estimated 1 to 2 % of one core, to be measured). The table: 4 KB of RAM. */
#define ENGINE_HZ 48000.0f
#define CODEC_HZ 44117.647f
#define RC_P 125u                             /* output frames ... */
#define RC_Q 136u                             /* ... for this many engine frames */
#define RC_STEP (136.0f / 125.0f)             /* engine frames per output frame (1.088) */
#define RC_TAPS 16u
#define RC_H (RC_TAPS - 1u)                   /* engine frames kept from the last block (positions -14..0) */
#define RC_ROWS (RC_P / 2u + 1u)              /* phases 0..62 stored; phase p > 62 is row 125 - p backwards */
static float rc_fir[RC_ROWS][RC_TAPS];

static float rc_sinpi(float x)                /* sin(pi x), for the table at start only (no C library on the FM-1) */
{
    float y, y2, r;
    int k;
    k = (int)(x >= 0.0f ? x + 0.5f : x - 0.5f);  /* nearest whole number: x = k + y, |y| <= 0.5 */
    y = (x - (float)k) * 3.14159265f;
    y2 = y * y;
    r = y * (1.0f - y2 / 6.0f * (1.0f - y2 / 20.0f * (1.0f - y2 / 42.0f * (1.0f - y2 / 72.0f * (1.0f - y2 / 110.0f * (1.0f - y2 / 156.0f))))));
    return (k & 1) ? -r : r;
}
static float rc_i0_sq(float z2)               /* the Bessel function I0 of z, from z squared */
{
    float t = 1.0f, s = 1.0f;
    int k;
    for (k = 1; k < 40; k++) {
        t *= z2 * 0.25f / (float)(k * k);
        s += t;
        if (t < s * 1e-9f)
            break;
    }
    return s;
}
static void rc_fir_init(void)
{
    const float beta = 9.0f, cut = 2.0f * 21000.0f / 48000.0f, half = (float)(RC_TAPS / 2u);
    float ib = 1.0f / rc_i0_sq(beta * beta), sum, *c;
    uint32_t p, j;
    for (p = 0; p < RC_ROWS; p++) {
        c = rc_fir[p];
        for (j = 0, sum = 0.0f; j < RC_TAPS; j++) {
            float t = half - 1.0f - (float)j + (float)p / (float)RC_P, u = t / half, x = cut * t;
            float w = u > -1.0f && u < 1.0f ? rc_i0_sq(beta * beta * (1.0f - u * u)) * ib : 0.0f;
            c[j] = (x == 0.0f ? 1.0f : rc_sinpi(x) / (3.14159265f * x)) * w;
            sum += c[j];
        }
        for (j = 0; j < RC_TAPS; j++)        /* each phase passes DC at exactly 1 */
            c[j] /= sum;
    }
}

static struct {
    uint32_t ph;                              /* where the next output frame falls after position 0, in 125ths of an engine frame */
    float peak;                               /* the loudest output since the screen last read it */
    volatile int pause_req, paused;           /* paused: the interrupt saw the request (shown, not needed) */
    volatile int fade_req, faded;             /* rc_fade_out: the next block fades to silence, then silence */
    float tail_l, tail_r;                     /* the last frame sent (-1..1): silence starts from it, not with a step */
    uint32_t fin;                             /* frames since the sound came back: the fade in (RC_FIN) */
} rc_audio;
#define RC_FIN 441u                           /* 10 ms */
#ifdef APP_BLOCK                              /* the firmware: a block is APP_BLOCK codec frames, always (fm1-base's REND_FRAMES), which is at most 279 engine frames */
#define RC_BUFN 288u                          /* engine frames a block at most (2.42: was 512; the engine's OUTN is the same, fm1.toml RACK_OUTN) */
typedef char rc_bufn_check[RC_BUFN >= APP_BLOCK * 48000u / 44100u + 2u ? 1 : -1];
#else
#define RC_BUFN 512u                          /* the host tools (rack_host, render_preset ...): any block up to 512 engine frames (update 44: was 1024) */
#endif
static float rc_buf_l[RC_H + RC_BUFN], rc_buf_r[RC_H + RC_BUFN];  /* RC_H frames from the last block (index RC_H - 1: position 0), then this block's */
/* the screen's scope: the last 1024 output frames (mono, 16-bit), written by the audio interrupt, read by the main
 * loop (a frame torn between the two only draws one wrong pixel) */
#define RC_SCOPE_N 1024u
static int16_t rc_scope[RC_SCOPE_N];
static volatile uint32_t rc_scope_w;

/* n output frames at the codec's rate into lr (stereo, interleaved), gain: full scale (24-bit) times MASTER */
/* silence, from the last frame sent down to nothing over a few ms: a stop without a step (no click) */
static void rc_tail(int32_t *lr, uint32_t n, float gain)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        rc_audio.tail_l *= 0.993f;
        rc_audio.tail_r *= 0.993f;
        lr[2u * i] = (int32_t)(rc_audio.tail_l * gain);
        lr[2u * i + 1u] = (int32_t)(rc_audio.tail_r * gain);
    }
}
static void rc_tq_flush(void)                 /* the timed notes, at once (no render: silence, a load) */
{
    int i, k = rc_ntq;
    rc_ntq = 0;
    for (i = 0; i < k; i++)
        rc_do(rc_tq[i].type, 0, rc_tq[i].x, rc_tq[i].y);
}
/* (sound quality plan step 3, 16 Dec 2026) the resampler's loop, one output frame at a time: RAM code (fm1-base plat.h
 * PLAT_RAM_CODE, section .app_ram), out of the way of the flash cache's misses. It calls nothing (everything in it is
 * inlined: flatten), and fm1-base's build checks that it doesn't reach back into the flash (tools/ramcode.py); the
 * flash calls it through a pointer (plat.h PLAT_FAR: RAM is out of a direct call's reach). -DRACK_NO_RAM leaves it in
 * the flash. The computer's check (rack_host.c) and the host simulator: a plain function. */
#if defined(RC_IN_UNITY) && defined(FM1B_BUILD) && !defined(PLAT_HOST) && !defined(RACK_NO_RAM)
#define RC_RAM_FN __attribute__((section(".app_ram"), noinline, flatten))
static inline __attribute__((always_inline)) void *rc_far_ptr(void *fn)
{
    void *volatile held = fn;                 /* read back from memory: the compiler no longer knows the target */
    return held;
}
#define RC_RAM_CALL(fn) ((__typeof__(&(fn)))rc_far_ptr((void *)&(fn)))
#else
#define RC_RAM_FN
#define RC_RAM_CALL(fn) (&(fn))
#endif
RC_RAM_FN static void rc_out_k(int32_t *lr, uint32_t n, uint32_t m, float gain, float g, float dg)
{
    float a, b;
    uint32_t i, k, ph;
    for (i = 0, k = 0, ph = rc_audio.ph; i < n; i++) {
        /* output frame i falls ph/125 after position k: the 16 engine frames at positions k-14..k+1 (index k..k+15) */
        const float *xl = rc_buf_l + (k < m ? k : m - 1u), *xr = rc_buf_r + (k < m ? k : m - 1u), *c;
        uint32_t j;
        a = b = 0.0f;
        if (ph < RC_ROWS) {
            c = rc_fir[ph];
            for (j = 0; j < RC_TAPS; j++) { a += c[j] * xl[j]; b += c[j] * xr[j]; }
        } else {
            c = rc_fir[RC_P - ph] + RC_TAPS - 1u;
            for (j = 0; j < RC_TAPS; j++) { a += c[-(int)j] * xl[j]; b += c[-(int)j] * xr[j]; }
        }
        ph += RC_Q - RC_P;                    /* the next output frame: 1 + 11/125 engine frames on */
        k++;
        if (ph >= RC_P) { ph -= RC_P; k++; }
        if (a > rc_audio.peak) rc_audio.peak = a;
        if (-a > rc_audio.peak) rc_audio.peak = -a;
        a = a > 1.0f ? 1.0f : a < -1.0f ? -1.0f : a;
        b = b > 1.0f ? 1.0f : b < -1.0f ? -1.0f : b;
        if (dg != 0.0f) {
            float gg = g < 0.0f ? 0.0f : g > 1.0f ? 1.0f : g;
            a *= gg;
            b *= gg;
            g += dg;
        }
        lr[2u * i] = (int32_t)(a * gain);
        lr[2u * i + 1u] = (int32_t)(b * gain);
        rc_scope[(rc_scope_w + i) & (RC_SCOPE_N - 1u)] = (int16_t)((a + b) * 16383.0f);
    }
}
static void rc_render(int32_t *lr, uint32_t n, float gain)
{
    float g = 1.0f, dg = 0.0f;
    uint32_t i, m, pos_end;
    if (rc_audio.pause_req || rc_audio.faded) {   /* a preset is loading: stand aside (silence) */
        rc_tq_flush();
        rc_audio.paused = rc_audio.pause_req;
        rc_tail(lr, n, gain);
        return;
    }
    rc_audio.paused = 0;
    rc_blocks++;
    if (rc_shed_wait)
        rc_shed_wait--;
    rc_apply();
    if (rc_heavy) {                           /* too heavy for one core: silence until another preset loads */
        rc_tq_flush();
        rc_tail(lr, n, gain);
        if (rc_audio.fade_req)
            rc_audio.faded = 1;
        return;
    }
    if (!rc_fir[0][RC_TAPS / 2u - 1u])        /* (normally done before: rc_resume) */
        rc_fir_init();
    pos_end = rc_audio.ph + n * RC_Q;
    m = pos_end / RC_P;                       /* engine frames this block: positions 1..m */
    if (m > RC_BUFN)
        m = RC_BUFN;
    {                                         /* (update 59) the block in pieces, each timed note at its frame */
        uint32_t done = 0;
        int q = 0, nq = rc_ntq;
        rc_ntq = 0;
        while (q < nq) {
            uint32_t eo = (rc_audio.ph + (uint32_t)rc_tq[q].off * RC_Q) / RC_P;   /* its engine frame */
            if (eo > m) eo = m;
            if (eo > done) {
                rk_render((int)(eo - done));
                memcpy(rc_buf_l + RC_H + done, rk_out_l(), (eo - done) * sizeof(float));
                memcpy(rc_buf_r + RC_H + done, rk_out_r(), (eo - done) * sizeof(float));
                done = eo;
            }
            rc_do(rc_tq[q].type, 0, rc_tq[q].x, rc_tq[q].y);   /* (rc_at is 0 here: at once) */
            q++;
        }
        if (m > done) {
            rk_render((int)(m - done));
            memcpy(rc_buf_l + RC_H + done, rk_out_l(), (m - done) * sizeof(float));
            memcpy(rc_buf_r + RC_H + done, rk_out_r(), (m - done) * sizeof(float));
        }
    }
    if (rc_audio.fade_req) {                  /* fading out: 1 to 0 over this block */
        g = 1.0f;
        dg = -1.0f / (float)n;
    } else if (rc_audio.fin < RC_FIN) {       /* coming back: 0 to 1 over RC_FIN frames */
        g = (float)rc_audio.fin / (float)RC_FIN;
        dg = 1.0f / (float)RC_FIN;
    }
    RC_RAM_CALL(rc_out_k)(lr, n, m, gain, g, dg);
    rc_scope_w += n;
    if (n) {
        rc_audio.tail_l = (float)lr[2u * n - 2u] / gain;
        rc_audio.tail_r = (float)lr[2u * n - 1u] / gain;
    }
    if (rc_audio.fin < RC_FIN)
        rc_audio.fin += n;
    if (rc_audio.fade_req)
        rc_audio.faded = 1;
    for (i = 0; i < RC_H; i++) {              /* the last RC_H frames (positions m-14..m) to the front for the next block */
        rc_buf_l[i] = rc_buf_l[m + i];
        rc_buf_r[i] = rc_buf_r[m + i];
    }
    rc_audio.ph = pos_end - m * RC_P;
}

/* the main loop: the audio interrupt stands aside from its next block on. It interrupts the main loop and runs to
 * the end, so a render is never in progress while the main loop runs: once this flag is set, no render touches the
 * engine until rc_resume (volatile: the compiler keeps the store before the load's first engine call) */
static void rc_pause(void)
{
    rc_audio.pause_req = 1;
}
/* the main loop, before a preset load, a module swap or a refit: the sound fades out over the next block (about 6
 * ms) before the audio stands aside, so a change doesn't click. It waits for that block at most 30 ms (no audio
 * running: the wait runs out, and the silence starts from the last frame sent instead) */
static void rc_fade_pause(void)
{
    uint32_t t0 = plat_ms(), i;
    if (!rc_audio.pause_req) {
        rc_audio.faded = 0;
        rc_audio.fade_req = 1;
        for (i = 0; !rc_audio.faded && i < 2000000u; i++)
            if (plat_ms() - t0 > 30u)
                break;
    }
    rc_audio.pause_req = 1;
}
static void rc_resume(void)
{
    rc_qtail = rc_qhead;                      /* notes queued for the old preset are dropped */
    memset(rc_buf_l, 0, RC_H * sizeof(float));   /* the filter's history: silence */
    memset(rc_buf_r, 0, RC_H * sizeof(float));
    rc_audio.ph = 0u;
    if (!rc_fir[0][RC_TAPS / 2u - 1u])        /* the filter's table, once (the main loop, before the sound starts) */
        rc_fir_init();
    rc_heavy = 0;
    rc_heavy_streak = 0;
    rc_audio.fin = 0;                         /* the new sound fades in */
    rc_audio.fade_req = 0;
    rc_audio.faded = 0;
    rc_audio.pause_req = 0;
}
