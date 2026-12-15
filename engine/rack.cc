// SPDX-License-Identifier: GPL-3.0
// FM1 Phase 2: licensed GPL-3.0, see LICENSE; third-party code and its licences: NOTICE.md.
// FM1 Rack engine: Mutable Instruments modules (MIT, in a checkout beside this repo; this file is GPL-3.0, see NOTICE.md) slotted
// into one voice chain. Block = 24 frames @ 48 kHz.
//
// One source, two builds:
//   default    the browser build (rack.wasm): every buffer is a fixed array, 6 voices of anything.
//   RACK_FM1   the firmware-ready build: the big buffers come from one memory arena of RACK_ARENA_KB,
//              carved up for the modules actually loaded; voices are limited to what fits; the delay
//              (1 s) and chorus lines are 16-bit. Nothing here touches hardware: a platform layer
//              (firmware/hw) calls the functions declared in firmware/engine/rack.h.

#include <math.h>
#include <string.h>
#include <stdint.h>

#include "stmlib/dsp/dsp.h"
#include "stmlib/dsp/filter.h"
#include "stmlib/dsp/units.h"
#include "stmlib/utils/buffer_allocator.h"
#include "stmlib/utils/gate_flags.h"
#include "stmlib/utils/random.h"

#ifndef RACK_NO_PLAITS
#include "plaits/dsp/voice.h"
#endif
#include "braids/macro_oscillator.h"
#if defined(RACK_DRUMS) && defined(RACK_FM1)
#include "rack_drum_osc.h"   // FM1 Phase 2 step 1: Braids' drum models without the delay lines (make_drum_osc.py writes it)
#define HAVE_DRUMS 1
#endif
#if defined(RACK_WAVE) && defined(RACK_FM1)
#include "rack_wave_osc.h"   // FM1 Phase 2 2.48: Plaits' wavetable engine as the WAVE source (make_wave_osc.py writes it, and the wave data unit)
#define HAVE_WAVE 1
#endif
#ifdef RACK_WITH_GRAIN
#include "grain.h"   // GRAIN (FM1 Phase 2): the Bento-style granular source. SHELVED: only with -DRACK_WITH_GRAIN (off by default)
#endif
#include "rings/dsp/part.h"
#ifndef RACK_LITE
#include "elements/dsp/part.h"
#endif
#include "clouds/dsp/frame.h"   // the reverb's frame type (the reverb is Clouds' diffusion network, MIT; Clouds itself was removed in 2.48)
#include "clouds/dsp/fx/reverb.h"
#include "peaks/modulations/lfo.h"
#include "peaks/modulations/multistage_envelope.h"
#include "tides2/poly_slope_generator.h"
#ifndef RACK_LITE
#include "warps/dsp/modulator.h"
#include "marbles/random/t_generator.h"
#include "marbles/random/x_y_generator.h"
#include "marbles/random/random_generator.h"
#include "marbles/random/random_stream.h"
namespace marbles { extern const Scale preset_scales[6]; }
#endif
namespace grids_data {
extern const uint8_t node_0[], node_1[], node_2[], node_3[], node_4[], node_5[], node_6[], node_7[], node_8[], node_9[],
  node_10[], node_11[], node_12[], node_13[], node_14[], node_15[], node_16[], node_17[], node_18[], node_19[],
  node_20[], node_21[], node_22[], node_23[], node_24[];
}

#if defined(__wasm__)
#define EXPORT extern "C" __attribute__((visibility("default")))
#else
#define EXPORT extern "C"
#endif
#ifdef RACK_FM1
#include <new>
#define RINGS_SHARED 1   // one Rings for all the voices (render_voice, run_rings_shared)
#define RINGS_POLY 2     // the notes it rings at once
#ifndef RACK_ARENA_KB
#define RACK_ARENA_KB 340   // the 384K FREE RAM setting less the engine's 44 KB of fixed memory
#endif
#endif

using namespace stmlib;

static const float SR = 48000.0f;
#ifdef RACK_FM1
// the FM-1: blocks of 48 (1 ms). Each module's code is fetched from flash about once a block, and on the FM-1 that,
// not the samples, was most of Rings' and the reverb's time (bench 5-7, 12 Nov 2026: half the samples saved them
// nothing), so twice the samples a block halves it. Every time in the engine is written against BLOCK.
static const int BLOCK = 96;
#define B2(a, b) (BLOCK >= 96 ? (b) : (a))   // 2.51: a constant tied to the block's length: (a) for blocks of 48 and under, (b) for blocks of 96 (the same time, two steps in one)
#else
static const int BLOCK = 24;
#endif
static const int MAXV = 6;
// RAM code (16 Dec 2026, the sound quality plan's step 3): the busiest per-sample loops (the halfband filters, the
// reverb's input stage and tank, the master's EQ, compressor and limiter, the delay, the chorus) run from the FM-1's
// 32 KB RAM code region (fm1-base plat.h PLAT_RAM_CODE: section .app_ram), out of the way of the flash cache's misses.
// Each such loop is a function of its own (RAM_FN) that calls nothing: everything it uses is inlined into it (flatten),
// and fm1-base's build checks that none of them reaches back into the flash (tools/ramcode.py). The flash calls it
// through a pointer the compiler can't turn back into a direct call (RAM_CALL: plat.h PLAT_FAR), as RAM is out of a
// direct call's reach from the flash. -DRACK_NO_RAM (fm1.toml o2_cflags) leaves them in the flash, as before. The
// samples are the same either way. The host and the browser: plain functions, plain calls.
#if defined(RACK_FM1) && defined(FM1B_BUILD) && !defined(PLAT_HOST) && !defined(RACK_NO_RAM)
#define RAM_FN __attribute__((section(".app_ram"), noinline, flatten))
static inline __attribute__((always_inline)) void* ram_far_ptr(void* fn) { void* volatile held = fn; return held; }
#define RAM_CALL(...) ((__typeof__(&(__VA_ARGS__)))ram_far_ptr((void*)&(__VA_ARGS__)))   // (... : a template's name has a comma in it)
#else
#define RAM_FN
#define RAM_CALL(...) (&(__VA_ARGS__))
#endif
#ifdef RACK_WITH_GRAIN
// GRAIN's capture buffer: 8-bit mu-law at GRAIN_RATE (half the engine's rate), shared by every voice.
// 128 KB holds about 5.5 s. (The FM-1: carved from the arena when GRAIN is the source.)
#ifndef GRAIN_BUF_KB
#define GRAIN_BUF_KB 128
#endif
static const float GRAIN_RATE = 24000.0f;
static const int GRAIN_LEN = GRAIN_BUF_KB * 1024;
static bool grain_filled_ = false;
static void grain_fill_test();
#endif   // RACK_WITH_GRAIN

// FM1 Phase 2 update 26: the filter is always in each voice's chain; its 15 parameters and the SWEEP sit on GLO's spare
// parameters (GLO 0 is the tempo): FLT_P0 + 0..14 as the old FILTER module's, FLT_SWEEP the performance cutoff offset
#ifdef RACK_FM1
static const int FLT_SLOT = 7, FLT_P0 = 8, FLT_SWEEP = 23;   // (7 = S_GLO)
static const bool FLT_ALWAYS = true;
#else
static const int FLT_SLOT = 1, FLT_P0 = 0, FLT_SWEEP = 23;   // the browser's engine keeps the FILTER module in the shaper slot
static const bool FLT_ALWAYS = false;
#endif
static const float FLT_SWEEP_SEMIS = 60.0f, FLT_WET_STEP = 0.05f * (BLOCK / 48.0f), FLT_TOP_SEMIS = 78.0f;
enum Slot { S_SRC, S_SHP, S_MODA, S_MODB, S_FX1, S_FX2, S_AMP, S_GLO, S_LFO, NSLOT };
enum ModId { M_NONE = 0, M_PLAITS = 1, M_BRAIDS = 2, M_ELEMENTS = 3, M_GRAIN = 4, M_WAVE = 5 /* 2.48: Plaits' wavetable engine (Lite firmware only) */,
             M_RINGS = 10, M_WARPS = 11, M_FILTER = 12,
             M_PEAKS = 20, M_TIDES = 21, M_MARBLES = 22, M_GRIDS = 23, M_FUNC = 24,
             M_CLOUDS = 30 /* removed in 2.48: an old save that holds it loads that FX slot empty */, M_DELAY = 31, M_REVERB = 32, M_CHORUS = 33 };
#ifdef HAVE_WAVE
static const float WAVE_GAIN = 0.7f;   // the wavetable source's level against Braids' at the same LEVEL (measured: make_wave_osc.py / wave_level.py)
#endif
enum Src { SR_NONE, SR_M1, SR_M2, SR_M3, SR_M4, SR_VELO, SR_KEY, SR_RAND, SR_ENV,
           SR_MA0, SR_MA1, SR_MB0, SR_MB1, SR_LFO1, SR_LFO2, SR_LFO3, SR_MENV,
           SR_SEQ1, SR_SEQ2, SR_SEQ3, SR_SEQ4, SR_WHEEL, SR_PRESS, SR_GATE1, SR_GATE2, SR_PUMP, NSRC };
// external sources set from the page: 0-3 mod sequencer lanes, 4 mod wheel, 5 pressure (aftertouch), 6-7 the GATE
// PATTERN's lanes (FM-1 Phase 2, 21 Nov 2026: 1 for the length of a hit, else 0; they retrigger LFOs, PEAKS, TIDES, FUNC)
static const int NEXT = 8;
static float ext_tgt_[NEXT], ext_cur_[NEXT], ext_slew_[NEXT] = { 1, 1, 1, 1, 0.3f, 0.3f, 1, 1 };
static bool gate_prev_[2], gate_rise_[2];   // a gate lane's level last block, and a rising edge this block
// tuning: an offset in semitones per MIDI note; pitch bend in semitones; VINTAGE drift amount; MONO retrigger
static float tune_[128];
static float bend_ = 0.0f, vintage_ = 0.0f;
static bool legato_ = true;
static float card_[6], vdrift_[6];

static const int NP = 32;
static float base_[NSLOT][NP];
static void flt_defaults();
static void osc_defaults();   // OSC (below): its ranges and defaults, on AMP's spare parameters
static float lo_[NSLOT][NP], hi_[NSLOT][NP];
// A parameter's span (what a modulation of 1.0 moves it by): in all 184 of the modules' META entries it is hi - lo, so it is not stored
// (R2, 22 Nov 2026: 1,152 B of RAM). One bit per parameter says a range was set by set_meta (the span is hi - lo), another that its span is
// one of the few that differ (meta_ex_: a short list, below: the OSC's and the filter's SWEEP, as the engine sets them); a parameter with
// neither is open (-1e9..1e9) and its span 1, as at init. Only the modulation reads it, so it is out of line. Same values as before.
// (R3, the ranges as bytes, cost 10 KB of flash in the inlined P: not done.)
static uint32_t meta_set_[NSLOT], meta_ex_[NSLOT];
struct MetaEx { uint8_t slot, param; float span; };
static const int NMETAEX = 8;   // the engine's own: 6 (OSC's 5 and the filter's SWEEP)
static MetaEx metaex_[NMETAEX];
static int nmetaex_;
static float meta_ex_span(int slot, int param) __attribute__((noinline));
static float meta_ex_span(int slot, int param) {   // an engine-own span, or 1e30 when the list has none for it
  for (int i = 0; i < nmetaex_; ++i)
    if (metaex_[i].slot == slot && metaex_[i].param == param) return metaex_[i].span;
  return 1e30f;
}
// update 42: as before (the engine's own span, else the range's width when one is set, else 1), the common cases without a call: P asks hundreds of times a block
static float meta_span(int slot, int param) __attribute__((noinline));
static float meta_span(int slot, int param) {
  if (param >= NP || !(meta_set_[slot] >> param & 1u)) return 1.0f;
  if (meta_ex_[slot] >> param & 1u) { float e = meta_ex_span(slot, param); if (e != 1e30f) return e; }
  return hi_[slot][param] - lo_[slot][param];
}
static void meta_put(int slot, int param, float lo, float hi, float span) {
  if (slot < 0 || slot >= NSLOT || param < 0 || param >= NP) return;
  uint32_t bit = 1u << param;
  lo_[slot][param] = lo; hi_[slot][param] = hi;
  int i = 0;
  while (i < nmetaex_ && !(metaex_[i].slot == slot && metaex_[i].param == param)) ++i;
  if (span == hi - lo) {
    meta_set_[slot] |= bit; meta_ex_[slot] &= ~bit;
    if (i < nmetaex_) metaex_[i] = metaex_[--nmetaex_];
    return;
  }
  if (i == nmetaex_) { if (nmetaex_ >= NMETAEX) { meta_set_[slot] |= bit; return; } ++nmetaex_; }
  metaex_[i].slot = (uint8_t)slot; metaex_[i].param = (uint8_t)param; metaex_[i].span = span;
  meta_set_[slot] |= bit; meta_ex_[slot] |= bit;
}
static void meta_clear() {
  memset(meta_set_, 0, sizeof(meta_set_)); memset(meta_ex_, 0, sizeof(meta_ex_)); nmetaex_ = 0;
  for (int s = 0; s < NSLOT; ++s) for (int p = 0; p < NP; ++p) { lo_[s][p] = -1e9f; hi_[s][p] = 1e9f; }
}
static int mod_id_[NSLOT];
static float macros_[4];
static float mod_out_[4];       // MOD A out0/out1, MOD B out0/out1
struct FuncCh { float x; int stage; bool trig_prev, evt; float eoc; };   // FUNC (run_func): x 0..1 along the slope; stage 0 idle 1 rise 2 fall 3 hold
struct FuncState { FuncCh ch[2]; uint32_t ages; };
static FuncState func_[2];
static float pitch_mod_dummy;

struct Route { int src, slot, param, via; float amt; };
static const int NROUTE = 18;   // 12 matrix rows, then two direct targets per LFO
static Route routes_[NROUTE];
// the params some route reaches, per slot (slot -1, the voice's pitch and pan, at 0): mod_sum skips the 18 rows for
// the rest. Kept by set_route and init. Same result as scanning: an unrouted param sums nothing either way.
static uint32_t routed_[NSLOT + 1];
// The knob layer (17 Nov 2026): each of the 4 macros drives up to MK_N targets of its own, apart from the matrix rows.
// A target: a parameter (slot -1..8, param 0..31) or, with slot MT_ROW, the depth of row `param`; its depth (1/100,
// signed), the window start..end of the knob's travel (percent) and a curve. Computed when a knob moves (glide_step),
// never per sample; the offsets are added to the modulation sum.
static const int MK_N = 8, MT_ROW = 9;
struct MTgt { int8_t slot; uint8_t param; int8_t depth; uint8_t start, end, curve; };
static MTgt mt_[4 * MK_N];
static float mo_[4 * MK_N];          // each target's offset now (parameter span fractions; a row target: amount)
static float rowoff_[NROUTE];        // the sum of the row targets, per row
static uint8_t mdirty_;              // knobs whose offsets are out of date
static void jam_routed_bits();       // JAM mode's layer (below): its targets' bits
// The knob layer's and JAM's sums, per parameter, kept for mod_sum (23 Nov 2026: that call was about 15 % of a render): for a parameter no
// matrix row reaches (rr_: the rows' own bits), mod_sum is just the knob targets' offsets added in order, then JAM's added together; that
// is worked out here when a knob moves, a target or a row is set or JAM's offsets change (control rate), not for every voice and
// every call. The same float adds in the same order as the scan: the same bits. A parameter a row reaches still scans (the sources
// are live, and the offsets must come after the rows in that order). 1,320 B of RAM.
static uint32_t rr_[NSLOT + 1];
static float kn_[NSLOT + 1][32];
// 2.36: the rows that are in use (src set) and the knob targets that carry a depth, as short lists in their own order, for the calls that still scan (a parameter a row
// reaches): the same adds in the same order as the full scan, without visiting the empty ones. Rebuilt with rr_.
static uint8_t act_[NROUTE], mr_[4 * MK_N]; static uint8_t nact_ = 0, nmr_ = 0;
// and, for each parameter a row reaches, its own rows and knob targets (so a scan visits only those: 1 to 3, not 18 and 32)
struct RrEnt { int8_t slot; uint8_t param, r0, nr, k0, nk; };
static RrEnt rre_[NROUTE]; static uint8_t nrre_ = 0, rrl_[NROUTE], rkl_[4 * MK_N];
static void kn_rebuild();
#ifdef RACK_BENCH_AB
static bool kn_on_ = true;   // the benchmark only: the sums ahead on or off (off: every call scans, as 2.32 did), for an A/B on the device
EXPORT void set_modsum_precompute(int on) { kn_on_ = on != 0; }
#endif
static void routed_rebuild() {
  memset(routed_, 0, sizeof(routed_));
  for (int i = 0; i < NROUTE; ++i) {
    const Route& r = routes_[i];
    if (r.src != SR_NONE && r.slot >= -1 && r.slot < NSLOT && r.param >= 0 && r.param < 32) routed_[r.slot + 1] |= 1u << r.param;
  }
  for (int j = 0; j < 4 * MK_N; ++j) {
    const MTgt& t = mt_[j];
    if (t.depth && t.slot >= -1 && t.slot < NSLOT && t.param < 32) routed_[t.slot + 1] |= 1u << t.param;
  }
  jam_routed_bits();
  memset(rr_, 0, sizeof(rr_));
  nact_ = 0; nmr_ = 0;
  for (int i = 0; i < NROUTE; ++i) {
    const Route& r = routes_[i];
    if (r.src != SR_NONE) act_[nact_++] = (uint8_t)i;
    if (r.src != SR_NONE && r.slot >= -1 && r.slot < NSLOT && r.param >= 0 && r.param < 32) rr_[r.slot + 1] |= 1u << r.param;
  }
  for (int j = 0; j < 4 * MK_N; ++j) if (mt_[j].depth) mr_[nmr_++] = (uint8_t)j;
  nrre_ = 0; { int nr = 0, nk = 0;
    for (int a = 0; a < nact_; ++a) {   // one entry for each (slot, param) the rows reach, in order of the first row that does
      const Route& r0 = routes_[act_[a]];
      if (!(r0.slot >= -1 && r0.slot < NSLOT && r0.param >= 0 && r0.param < 32)) continue;
      int e = 0; while (e < nrre_ && !(rre_[e].slot == r0.slot && rre_[e].param == r0.param)) ++e;
      if (e < nrre_) continue;
      RrEnt& t = rre_[nrre_++]; t.slot = (int8_t)r0.slot; t.param = (uint8_t)r0.param; t.r0 = (uint8_t)nr; t.nr = 0; t.k0 = (uint8_t)nk; t.nk = 0;
      for (int b = 0; b < nact_; ++b) { const Route& r = routes_[act_[b]]; if (r.slot == t.slot && r.param == t.param) { rrl_[nr++] = act_[b]; ++t.nr; } }
      for (int c = 0; c < nmr_; ++c) { const MTgt& m = mt_[mr_[c]]; if (m.slot == t.slot && m.param == t.param) { rkl_[nk++] = mr_[c]; ++t.nk; } }
    } }
  kn_rebuild();
}
// the response of a target to the knob at k (0..1): 0 linear, 1 slow start, 2 fast start, 3 step (at start), 4 smooth
static float macro_curve_(float k, int start, int end, int curve) {
  float a = start * 0.01f, b = end * 0.01f, t;
  if (curve == 3 || b <= a) return k >= a ? 1.0f : 0.0f;
  t = (k - a) / (b - a);
  t = t < 0.0f ? 0.0f : t > 1.0f ? 1.0f : t;
  switch (curve) {
    case 1: return t * t;
    case 2: return t * (2.0f - t);
    case 4: return t * t * (3.0f - 2.0f * t);
    default: return t;
  }
}

// ------------------------------------------------------------------ voice
struct VoiceState {
  bool gate, retrig, active;
  float note, cur_note, vel, rnd;
  float env; int stage;          // 0 idle 1 att 2 dec 3 sus 4 rel
  uint32_t age;
  float drift;
  float pan;
  bool prev_gate_el;
  float menv; int mstage;        // mod env: 0 idle 1 att 2 dec 3 sus 4 rel
  float tm;                      // seconds spent in the AMP delay or hold stage
  float fenv; int fstage;        // the filter's own ADSR
  float benv; int bstage;        // Braids' internal AD
  float pend_vel;                // stage 7: a stolen voice fades for a block or two, then plays the new note at this velocity
  float gl0, gr0;                // the last block's gains: each block ramps from them, so the envelope has no steps
};

static VoiceState vs_[MAXV];
#ifdef RACK_FM1
// carved from arena_ by fm1_layout() for the modules loaded
#ifndef RACK_NO_PLAITS
static plaits::Voice* plaits_; static char (*plaits_buf_)[16384];
#endif
static braids::MacroOscillator* braids_;
#ifdef HAVE_WAVE
static rackwave::Osc* wave_;   // the WAVE source: one per voice, carved from the arena
#endif
static rings::Part* rings_; static uint16_t (*rings_rev_)[32768];
#ifdef RACK_WITH_GRAIN
static uint8_t* grain_buf_; static grain::Voice* grain_v_;
#endif
#ifndef RACK_LITE
static elements::Part* elements_; static uint16_t (*elements_rev_)[32768];
static warps::Modulator* warps_;
#endif
#else
static plaits::Voice plaits_[MAXV];
static char plaits_buf_[MAXV][16384];
static braids::MacroOscillator braids_[MAXV];
static rings::Part rings_[MAXV];
static uint16_t rings_rev_[MAXV][32768];
#ifdef RACK_WITH_GRAIN
static uint8_t grain_buf_[GRAIN_BUF_KB * 1024];
static grain::Voice grain_v_[MAXV];
#endif
#ifndef RACK_LITE
static elements::Part elements_[MAXV];
static uint16_t elements_rev_[MAXV][32768];
static warps::Modulator warps_[MAXV];
#endif
#endif
static Svf svf_[MAXV], svf2_[MAXV];
#ifdef HAVE_DRUMS
// ---- DRUMS (FM1 Phase 2 step 1). Four drum voices, each a trimmed Braids oscillator (braids_drum::DrumOscillator, about 0.5 KB: no delay
// lines) struck by rk_drum_hit with its model, pitch, two parameters, decay, level, pan and send. They are not the synth's voices: no
// envelope, filter or matrix, only the oscillator, an amplitude decay (a one-pole fall, T60 = the hit's DECAY: Braids' hat and cymbal do
// not decay by themselves) and the mix. Everything (voices, mix buffers) is in the arena, carved when the patch is laid out; nothing is
// static but a pointer and a few flags, and with no voice sounding the whole thing costs one comparison a block.
// The mix: each hit's level is split by SEND into a wet part, added to the signal before the effects, and a dry part, added after them.
// Rendered by whichever core has the job (the second core's: the voices' job; the first when it is not out) into
// out[w]; the first core adds out[r], the block before's, so the drums arrive one block (1 ms) after the hit whichever core renders them.
#define DR_N 4
enum { DM_KICK, DM_SNARE, DM_CYMBAL, DM_STRUCK_DRUM, DM_STRUCK_BELL, DM_FILTERED_NOISE, DM_CLOCKED_NOISE, DM_PARTICLE_NOISE, DM_TWIN_PEAKS, DM_N };
static const int DM_SHAPE[DM_N] = {
  braids::MACRO_OSC_SHAPE_KICK - braids::MACRO_OSC_SHAPE_TRIPLE_RING_MOD, braids::MACRO_OSC_SHAPE_SNARE - braids::MACRO_OSC_SHAPE_TRIPLE_RING_MOD,
  braids::MACRO_OSC_SHAPE_CYMBAL - braids::MACRO_OSC_SHAPE_TRIPLE_RING_MOD, braids::MACRO_OSC_SHAPE_STRUCK_DRUM - braids::MACRO_OSC_SHAPE_TRIPLE_RING_MOD,
  braids::MACRO_OSC_SHAPE_STRUCK_BELL - braids::MACRO_OSC_SHAPE_TRIPLE_RING_MOD, braids::MACRO_OSC_SHAPE_FILTERED_NOISE - braids::MACRO_OSC_SHAPE_TRIPLE_RING_MOD,
  braids::MACRO_OSC_SHAPE_CLOCKED_NOISE - braids::MACRO_OSC_SHAPE_TRIPLE_RING_MOD, braids::MACRO_OSC_SHAPE_PARTICLE_NOISE - braids::MACRO_OSC_SHAPE_TRIPLE_RING_MOD,
  braids::MACRO_OSC_SHAPE_TWIN_PEAKS_NOISE - braids::MACRO_OSC_SHAPE_TRIPLE_RING_MOD };
struct DrumVoice {
  braids_drum::DrumOscillator osc;
  float env, dec;               // the amplitude: 1 at the hit, times dec each frame
  float gl, gr, wl, wr;         // the hit's dry and wet gains, left and right
  int16_t pitch, p1, p2, pitch2;   // pitch2: the same note asked two octaves up (the oscillator is tuned for 96 kHz), for the 24 kHz render
  uint8_t shape, active, model, fading, hr;   // hr (2.51): rendered at 24 kHz (the tonal models: KICK, STRUCK DRUM, STRUCK BELL, and a note within the oscillator's range)   // fading: cut (a choke, or stolen): dying away in 8 ms, not counted as sounding
  float last, off;              // the last sample sent (pre-gain), and a step still being smoothed away: a hit on a sounding voice starts from where it was
  // update 41 step 2: the KICK's sine body (a pitch that falls to its note) and click; the hat voice's sizzle (noise and metallic partials). Both ride the hit's envelope.
  float bph, bf, bfx, bfd, bg;  // body: phase, final frequency (cycles a frame), the excess above it, its fall a frame, level
  float cph, cenv, cg;          // click: phase, envelope, level
  float sg, hp, r1, r2, olp, sph[4]; // sizzle: level, the noise's high-pass state, the ring's two states, the partials' phases
  uint32_t rng;
};
// a sine, sin(2 pi p) for p in [0, 1): the parabola with its correction (error under 0.1 %), no libm
static inline float drum_sin(float p) { float x = p < 0.5f ? p : p - 1.0f; float y = 16.0f * x * (0.5f - (x < 0.0f ? -x : x)); return 0.225f * (y * (y < 0.0f ? -y : y) - y) + y; }
struct DrumBus {
  DrumVoice v[DR_N];
  float out[2][4][BLOCK];       // [buffer][dry left, dry right, wet left, wet right]
};
static DrumBus* drum_ = nullptr;
static uint8_t drum_w_ = 0, drum_r_ = 1;            // the buffer this block's render writes; the one the block before wrote (read now)
static uint8_t drum_ok_[2] = {0, 0};                // out[i] holds a rendered block
static uint8_t drum_pending_ = 0, drum_in_job_ = 0; // a voice sounds this block; the job (not the first core) renders it
static uint8_t drum_run_ = 0, drum_busy_ = 1;       // the firmware's pattern is playing; IF BUSY: 0 NONE, 1 REVERB (the reverb eases to its leanest tank while the second core is slow: 2.48; was CLOUD, Clouds' density), 2 VOICES (a drum voice drops while it is slow, and the overload guard's synth voice shed)
static uint32_t drum_blk_job_ = 0, drum_blk_inl_ = 0;
// What each model costs the second core, in synth voices (the 13 Nov bench, points of a core over 5.8 a Braids voice: KICK 6.1, SNARE 7.8, CYMBAL 8.0, STRUCK
// DRUM 6.0, STRUCK BELL 6.5, FILTERED NOISE 4.9, CLOCKED NOISE 3.2, PARTICLE 4.0, TWIN PEAKS 3.6). The first core takes that many more voices while they sound
static const float DM_COST[DM_N] = {1.05f, 1.34f, 1.38f, 1.03f, 1.12f, 0.84f, 0.55f, 0.69f, 0.62f};
#define DRUM_MAX_SOUNDING 3     // voices sounding at once: a fourth hit takes the quietest one's place (it dies away in 8 ms)
#define DRUM_MAX_SLOW 2         // ... while the second core is the slow one (the first core waits for its job at the join)
#define DRUM_END 1.0e-3f        // a voice below this (-60 dB: its own T60) is done: it is not rendered any more
static uint32_t drum_wait_avg_ = 0, drum_blk_avg_ = 0, drum_wait_now_ = 0;   // ticks, smoothed over 16 blocks: the first core's wait at the join, and the block
static uint32_t drum_c1_avg_ = 0, drum_c2_avg_ = 0, drum_c1_now_ = 0, drum_job_now_ = 0;   // ticks: the first core's work before the join (voices, early work), the job's own time (second core), each smoothed over 16 blocks
// 2.47: the learner (split_learn, 2.46) and the reverb's job on the second core are OFF by default: the bench of 25 Nov 2026 (q46) measured 2.42's table alone as the best arrangement on the device
// (busier core mean 46.0 against 46.9 with the learner, 47.2 with 2.45's; the learner beat 2.42 in 3 of 77 cases and lost in 71). Build with -DRACK_LEARNER to have them on again (to bench them again).
#ifdef RACK_LEARNER
#define LEARN_DEFAULT 1
#else
#define LEARN_DEFAULT 0
#endif
static bool split_learn_ = LEARN_DEFAULT != 0;       // 2.43: the learnt split is on (set_split_learn); 2.47: off unless RACK_LEARNER
// 2.46 (the cores' balance, measured): the learner looks at what each core really did (ticks) and moves one voice, or the reverb's job, to the idler core
static uint8_t rv_want_ = 0;                        // the learner's choice: the reverb's wet job after its slot, on the second core (1), or early on the first (0, as 2.42)
static uint8_t arr_old_ = 0;                        // the benchmark's A/B (RACK_BENCH_AB): 1 = 2.45's learner and reverb job (arrangement 2)
static uint32_t lv_a1_t_ = 0, lv_a2_t_ = 0, lv_c1_ = 0, lv_c2_ = 0, lv_blk_ = 0; static float lv_prev_busy_ = 0.0f, lv_prev_blk_ = 0.0f; static int8_t lv_last_ = 0; static uint8_t lv_tabu_[5];
static uint32_t lv_u_ = 0, lv_rv_ = 0;   // smoothed over 16 blocks, ticks: one voice's cost on the first core, the reverb's
static uint32_t lv_u_now_ = 0, rv_t_now_ = 0, rv_wait_now_ = 0; static uint8_t lv_a1_ = 0, rv_t_core2_ = 0;
static int8_t drum_bias_ = 0;                       // voices the first core takes more (+) or fewer (-) than the table says, while drums sound: learnt from c1 against c2
static uint8_t bal_shared_ = 0;                      // 2.43: this block's job ran on the second core (with or without drums)
static uint8_t drum_shared_ = 0, drum_cnt_ = 0;     // this block's job ran on the second core with drums in it; blocks since the last look at the balance
static uint8_t drum_slow_ = 0;                      // the second core was the slow one while drums sounded (the wait over 1/16 of the block): fewer voices sound
#endif
static int nvoices_ = 2;
static int shrink_to_ = 0;   // fewer voices asked for while some still fade out (set_voices): the count they go to
static int last_voice_ = 0;
static uint32_t age_counter_ = 0;

// ------------------------------------------------------------------ shared
#ifdef RACK_FM1
// The second core's hooks (set_worker, set_worker_ex), declared here: the voices' job (render_voices) and the drums and the reverb's jobs use the worker
typedef int (*rack_run_fn)(void (*)(uint32_t), uint32_t);
typedef int (*rack_wait_fn)(void);
static rack_run_fn par_run_ = 0;
static rack_wait_fn par_wait_ = 0;
static void (*par_sync_)(void) = 0;      // plat_cpu2_sync: a barrier between the cores' reads and writes
static int (*par_on_)(void) = 0;         // plat_cpu2_on: 1 while the second core takes jobs
static uint32_t (*ticks_)(void) = 0;     // the benchmark's clock (plat_ticks24); the firmware leaves it out
static uint32_t st_job_ = 0, st_wait_ = 0;   // ticks: the jobs' own time (summed where they run), the time the first core spent waiting for one
static uint32_t par_blocks_ = 0;         // blocks in which the second core took a job
static float par_l_[BLOCK], par_r_[BLOCK];   // the second core's voice mix (render_voices)
#endif
static const int DLEN_MAX = 96000;
static const size_t COMB_LEN = 8192;   // SAW COMB's delay line, samples (Braids' kCombDelayLength)
#ifdef RACK_BRAIDS_TRIM
static_assert(braids::kCombDelayLength == COMB_LEN, "SAW COMB's delay line length");
#endif
// delay and chorus lines: floats in the browser, 16-bit on the FM-1
#ifdef RACK_FM1
typedef int16_t dsamp_t;
static const int DLEN = 48000;   // 1 s
// 16-bit lines keep 6 dB of headroom (full scale = 2.0): mixes of several voices go past 1.0 before the limiter
static inline float DG(int16_t v) { return v * (2.0f / 32767.0f); }
static inline int16_t DS(float x);   // (defined after the quality mask, below)
static uint16_t* reverb_buf_;
static dsamp_t *delay_l_, *delay_r_;
#else
typedef float dsamp_t;
static const int DLEN = DLEN_MAX;
static inline float DG(float v) { return v; }
static inline float DS(float x) { return x; }
static uint16_t reverb_buf_[16384];
static float delay_l_[DLEN_MAX], delay_r_[DLEN_MAX];
#endif
static clouds::Reverb reverb_;
// the longest delay; TAPE wow swings the read point up to ~100 samples further, so the FM-1's 1 s line keeps 128 spare
static const int DMAX_FM1 = 48000 - 128;
#ifdef RACK_FM1
static int delay_max_ = DMAX_FM1, delay_q16_ = 1;
#else
static int delay_max_ = DLEN - 1, delay_q16_ = 0;   // the browser's FM-1 preview (set_hw) switches to DMAX_FM1 and 16-bit values
#endif
static inline float q16(float x) { x *= 0.5f; x = x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x; return (float)(int)(x * 32767.0f + (x >= 0 ? 0.5f : -0.5f)) * (2.0f / 32767.0f); }   // as the FM-1 build's 16-bit lines
static int delay_w_ = 0;
static int dlen_ = DLEN;           // the delay line's length (fm1_fit: what the patch needs, on the FM-1)
static int pre_mask_ = 8191;       // the reverb's pre-delay lines: a power of two, less one (fm1_fit)
#ifdef RACK_FM1
static dsamp_t *chorus_l_, *chorus_r_;
#else
static float chorus_l_[4096], chorus_r_[4096];
#endif
static int chorus_w_ = 0;
static float chorus_phase_ = 0.0f;
static float delay_tone_l_ = 0.0f, delay_tone_r_ = 0.0f;
// shimmer: an octave-up pitch shifter (two crossfaded grains) feeding the reverb
#ifdef RACK_FM1
static int16_t *shim_buf_, *pre_buf_l_, *pre_buf_r_;
#else
static int16_t shim_buf_[4096], pre_buf_l_[8192], pre_buf_r_[8192];
#endif
static int shim_w_ = 0; static float shim_ph_ = 0.0f, shim_fb_ = 0.0f;
static int pre_w_ = 0;
static float tape_ph1_ = 0.0f, tape_ph2_ = 0.0f;
static float rv_lc_l_ = 0, rv_lc_r_ = 0, rv_duck_ = 0, dl_lc_l_ = 0, dl_lc_r_ = 0, dl_duck_ = 0, ch_fb_l_ = 0, ch_fb_r_ = 0;

static peaks::Lfo peaks_lfo_[2];
static peaks::MultistageEnvelope peaks_env_[2];
static tides::PolySlopeGenerator tides_[2];
static GateFlags mod_prev_gate_[2];
static float tap_last_[2], tap_period_[2];
static float tides_raw_ = 0.0f;
// marbles
#ifndef RACK_LITE
static marbles::RandomGenerator marbles_rng_;
static marbles::RandomStream marbles_stream_;
static marbles::TGenerator marbles_t_[2];
static marbles::XYGenerator marbles_xy_[2];
#endif
static float marbles_t_env_[2];
// grids
static int grids_step_ = -1;
static float grids_env_[2][2];   // [slot][trigger, accent]
static bool grids_gate_ = false;
// built-in lfos
static float lfo_phase_[3], lfo_val_[3], lfo_raw_[3], lfo_sh_[3], lfo_sh_prev_[3];
static bool lfo_done_[3];
static float lfo_since_gate_ = 0.0f;
static const uint8_t* const grids_map_[5][5] = {
  { grids_data::node_10, grids_data::node_8, grids_data::node_0, grids_data::node_9, grids_data::node_11 },
  { grids_data::node_15, grids_data::node_7, grids_data::node_13, grids_data::node_12, grids_data::node_6 },
  { grids_data::node_18, grids_data::node_14, grids_data::node_4, grids_data::node_5, grids_data::node_3 },
  { grids_data::node_23, grids_data::node_16, grids_data::node_21, grids_data::node_1, grids_data::node_2 },
  { grids_data::node_24, grids_data::node_19, grids_data::node_17, grids_data::node_20, grids_data::node_22 } };
static float P(int slot, int param, const VoiceState* v);
static int grids_level(int slot, int inst, int step) {
  uint8_t xx = (uint8_t)(P(slot, 0, 0) * 255.0f), yy = (uint8_t)(P(slot, 1, 0) * 255.0f);
  int i = xx >> 6, j = yy >> 6, off = inst * 32 + step;
  uint8_t a = grids_map_[i][j][off], b = grids_map_[i + 1][j][off], c = grids_map_[i][j + 1][off], d = grids_map_[i + 1][j + 1][off];
  uint8_t xb = xx << 2, yb = yy << 2;
  uint8_t ab = (a * (255 - xb) + b * xb) >> 8, cd = (c * (255 - xb) + d * xb) >> 8;
  return (ab * (255 - yb) + cd * yb) >> 8;
}
static bool lfo_any_gate_prev_ = false;
static float TIDES_AD_MAX = 8.0f;
EXPORT void set_tides_ad_max(float v) { TIDES_AD_MAX = v; }
EXPORT float tides_raw() { return tides_raw_; }

// clock / gate bus
#ifdef RACK_FM1
// the FM-1's FPU is single precision only: the clock is whole 16ths plus a fraction, exact however long it runs
static int clk_i_ = 0; static float clk_f_ = 0.0f;
#define CLK() ((float)clk_i_ + clk_f_)
#define CLK_I() clk_i_
static inline void clk_reset() { clk_i_ = 0; clk_f_ = 0.0f; }
static inline void clk_advance(float d) { clk_f_ += d; while (clk_f_ >= 1.0f) { clk_f_ -= 1.0f; ++clk_i_; } if (clk_i_ >= 4096) clk_i_ -= 4096; }
#else
static double clock_phase_ = 0.0;   // in 16ths
#define CLK() ((float)clock_phase_)
#define CLK_I() ((int)clock_phase_)
static inline void clk_reset() { clock_phase_ = 0.0; }
static inline void clk_advance(float d) { clock_phase_ += d; if (clock_phase_ > 4096.0) clock_phase_ -= 4096.0; }
#endif
static bool any_gate_ = false;
static float master_ = 0.7f;

// io
#ifdef RACK_OUTN
static const int OUTN = RACK_OUTN;   // the firmware: a block is 256 codec frames, at most 279 engine frames (fm1.toml; rack_core.c RC_BUFN is the same number)
#elif defined(RACK_FM1)
static const int OUTN = 512;   // the FM-1: ~280 frames a block, the bench 480 (update 44: 4 KB less RAM)
#else
static const int OUTN = 1024;
#endif
static float out_l_[OUTN], out_r_[OUTN];
static float peak_l_ = 0.0f, peak_r_ = 0.0f;
#ifndef RACK_FM1
static float scope_[256];   // the browser build's oscilloscope; the FM-1 has none (its screen reads rc_scope): 1 KB of RAM
#endif
static float blk_l_[BLOCK], blk_r_[BLOCK];
static int blk_pos_ = BLOCK;

static inline float clampf(float x, float a, float b) { return x < a ? a : x > b ? b : x; }
// floorf and fabsf inline (RAM code may call neither: floorf is a function in the flash), the same results exactly:
// a float of 2^23 or more is a whole number already, and floorf(-0) is -0
static inline __attribute__((always_inline)) float ram_floorf(float x) {
  if (!(x > -8388608.0f && x < 8388608.0f)) return x;
  float t = (float)(int)x;
  if (t > x) t -= 1.0f;
  return x == 0.0f ? x : t;
}
static inline __attribute__((always_inline)) float ram_absf(float x) {
  union { float f; uint32_t u; } v; v.f = x; v.u &= 0x7fffffffu; return v.f;
}
// fmaxf(fabsf(a), fabsf(b)) as fmaxf takes a NaN (the other one), with no call
static inline __attribute__((always_inline)) float ram_maxabs(float a, float b) {
  a = ram_absf(a); b = ram_absf(b);
  return a != a ? b : b != b ? a : a > b ? a : b;
}
#ifdef RACK_FM1
// the FM-1 has no fast libm: these stand in for tanhf and sinf in per-sample loops (10 Nov 2026)
// tanh: a [7/6] Pade fit, within 1e-6 of tanhf up to |x| 4.97, where tanh is 0.9999 and it is held at 1
static inline float fast_tanh(float x) {
  if (x > 4.97f) return 1.0f;
  if (x < -4.97f) return -1.0f;
  float x2 = x * x;
  return x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2))) / (135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f)));
}
// sin(2 pi p) for any p: a parabola, corrected (within 0.001 of sinf), for LFO-like uses (chorus, wow, windows)
static inline float fast_sin01(float p) {
  p -= ram_floorf(p);
  float x = (p < 0.5f ? p : p - 1.0f) * 6.2831853f;            // -pi..pi
  float y = 1.2732395f * x - 0.4052847f * x * ram_absf(x);      // a parabola through the sine's zeros and peaks
  return 0.225f * (y * ram_absf(y) - y) + y;
}
// the same for p already in [0, 1) (floorf(p) = 0 there: p - 0 = p, so the same samples without the call; 2.36, the chorus' phase)
static inline float fast_sin01_u(float p) {
  float x = (p < 0.5f ? p : p - 1.0f) * 6.2831853f;
  float y = 1.2732395f * x - 0.4052847f * x * ram_absf(x);
  return 0.225f * (y * ram_absf(y) - y) + y;
}
#define TANHF fast_tanh
#define SIN01(p) fast_sin01(p)
#define SIN01U(p) fast_sin01_u(p)
#define MAXABS(a, b) ram_maxabs(a, b)
// ---- 2.38 quality trims (24 Nov 2026, Josh: "reduce the sound quality by about another 10 %"). Each is a bit of Q_DEFAULT; -DRACK_Q_FULL builds the 2.37 sound again,
// -DRACK_Q_OFF=n takes bit n off. In the benchmark build (RACK_BENCH_AB) the mask is a variable (set_quality) so one binary plays both.
enum { QB_RVMONO = 1,   // the reverb tank takes one sum of its two inputs (one down-sampler less)
       QB_HB = 2,       // the 24 kHz halfband filters have 23 taps, not 39 (-45 dB from 14.4 kHz, not -75 dB)
       QB_RVAP = 4,     // the reverb tank: no smear of its first input allpass, three input allpasses, not four (engine/shim/clouds/dsp/fx/reverb.h set_lite)
       // update 42 (24 Nov 2026, Josh: "reduce all synth size by a further 10 %"):
       QB_RVAP2 = 8,    // the tank reads its second delay without the slow modulation and has two input allpasses, not three
       QB_RVAP3 = 16,   // the tank's loops have one allpass each, not two
       QB_HB2 = 32,     // the 24 kHz halfband filters have 15 taps, not 23 (flat within 0.4 dB to 9.6 kHz, -27 dB from 14.4 kHz)
       QB_RVPRE = 64,   // the reverb's input stage works on the sum: one pre-delay line, one LO CUT filter, one 16-bit round trip, not two (the tank only reads the sum)
       QB_RVAP4 = 128,  // the tank has one input allpass (a thinner start to the tail)
       QB_DSQ = 256,    // the delay's and the chorus's 16-bit lines are written cut, not rounded
       // 2.51 (4 Dec 2026, Josh: "cut the sound quality by 30%"):
       QB_VHALF = 512,  // the voices (Braids, WAVE, the OSC, the filter, AMP) are rendered at 24 kHz and the sum goes up through the halfband (only where the source's shape keeps its sound at half the rate)
       QB_ALL = 1023 };
#ifdef RACK_Q_FULL
#define Q_DEFAULT 0
#else
#ifdef RACK_Q_OFF
#define Q_DEFAULT (QB_ALL & ~(1 << (RACK_Q_OFF)))
#else
#define Q_DEFAULT QB_ALL
#endif
#endif
#ifdef RACK_BENCH_AB
static unsigned q_mask_ = Q_DEFAULT;
EXPORT void set_quality(unsigned m) { q_mask_ = m; }
EXPORT unsigned quality_default() { return Q_DEFAULT; }
#define Q_ON(b) ((q_mask_ & (b)) != 0)
#else
#define Q_ON(b) (((Q_DEFAULT) & (b)) != 0)
#endif
static inline int16_t DS(float x) {
  if (Q_ON(QB_DSQ)) { x = x > 2.0f ? 2.0f : x < -2.0f ? -2.0f : x; return (int16_t)(x * 16383.5f); }   // update 42: cut, not rounded (the error is one 16-bit step, either way round)
  x *= 0.5f; x = x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x; return (int16_t)(x * 32767.0f + (x >= 0 ? 0.5f : -0.5f));
}
// 48 kHz <-> 24 kHz for the modules the FM-1 runs at half rate (Rings, the reverb): a halfband filter, as its taps either side of the middle (0.5); the others are 0.
// 2.37 and before: 39 taps (10 either side; flat to 10 kHz, -75 dB from 16 kHz). 2.38 (QB_HB): 23 taps (6 either side; equiripple, flat within 0.3 dB to 9.6 kHz,
// -45 dB from 14.4 kHz), 8 samples (0.17 ms) less delay each way
static const float HB24[10] = {0.315457678f, -0.097823539f, 0.050681315f, -0.028869892f, 0.016396910f,
                               -0.008843422f, 0.004345613f, -0.001840541f, 0.000600712f, -0.000099368f};
static const float HB24T[4] = {0.329553306f, -0.098053318f, 0.046306201f, -0.027806190f};   // update 42 (QB_HB2): 15 taps, equiripple
static const float HB24S[6] = {0.315005296f, -0.096462581f, 0.048607596f, -0.026280664f, 0.013616926f, -0.007193324f};
#ifdef RACK_BENCH_AB
#define HB_N_MAX 10
#else
#define HB_N_MAX (Q_ON(QB_HB) ? 6 : 10)
#endif
// the halfbands' filter loops: RAM code (each quality setting's own; the copies in and out of the history stay in the
// flash: a copy loop may become a call to memcpy or memmove, which RAM code may not make)
RAM_FN static void hb_down0_k(const float* h, float* y) {
  for (int m = 0; m < BLOCK / 2; ++m) {
    const float* c = h + 7 + 2 * m;
    float v = 0.5f * c[0];
    v += HB24T[0] * (c[-1] + c[1]);   v += HB24T[1] * (c[-3] + c[3]);   v += HB24T[2] * (c[-5] + c[5]);   v += HB24T[3] * (c[-7] + c[7]);
    y[m] = v;
  }
}
RAM_FN static void hb_down1_k(const float* h, float* y) {
  for (int m = 0; m < BLOCK / 2; ++m) {
    const float* c = h + 11 + 2 * m;
    float v = 0.5f * c[0];
    v += HB24S[0] * (c[-1] + c[1]);   v += HB24S[1] * (c[-3] + c[3]);   v += HB24S[2] * (c[-5] + c[5]);
    v += HB24S[3] * (c[-7] + c[7]);   v += HB24S[4] * (c[-9] + c[9]);   v += HB24S[5] * (c[-11] + c[11]);
    y[m] = v;
  }
}
RAM_FN static void hb_down2_k(const float* h, float* y) {
  for (int m = 0; m < BLOCK / 2; ++m) {
    const float* c = h + 19 + 2 * m;
    float v = 0.5f * c[0];
    v += HB24[0] * (c[-1] + c[1]);   v += HB24[1] * (c[-3] + c[3]);   v += HB24[2] * (c[-5] + c[5]);   v += HB24[3] * (c[-7] + c[7]);
    v += HB24[4] * (c[-9] + c[9]);   v += HB24[5] * (c[-11] + c[11]); v += HB24[6] * (c[-13] + c[13]); v += HB24[7] * (c[-15] + c[15]);
    v += HB24[8] * (c[-17] + c[17]); v += HB24[9] * (c[-19] + c[19]);
    y[m] = v;
  }
}
RAM_FN static void hb_up0_k(const float* h, float* x) {
  for (int k = 0; k < BLOCK / 2; ++k) {
    const float* u = h + 3 + k;
    float v = 0.0f;
    v += HB24T[0] * (u[0] + u[1]);   v += HB24T[1] * (u[-1] + u[2]);  v += HB24T[2] * (u[-2] + u[3]);  v += HB24T[3] * (u[-3] + u[4]);
    x[2 * k] = u[0]; x[2 * k + 1] = 2.0f * v;
  }
}
RAM_FN static void hb_up1_k(const float* h, float* x) {
  for (int k = 0; k < BLOCK / 2; ++k) {
    const float* u = h + 5 + k;
    float v = 0.0f;
    v += HB24S[0] * (u[0] + u[1]);   v += HB24S[1] * (u[-1] + u[2]);  v += HB24S[2] * (u[-2] + u[3]);
    v += HB24S[3] * (u[-3] + u[4]);  v += HB24S[4] * (u[-4] + u[5]);  v += HB24S[5] * (u[-5] + u[6]);
    x[2 * k] = u[0]; x[2 * k + 1] = 2.0f * v;
  }
}
RAM_FN static void hb_up2_k(const float* h, float* x) {
  for (int k = 0; k < BLOCK / 2; ++k) {
    const float* u = h + 9 + k;
    float v = 0.0f;
    v += HB24[0] * (u[0] + u[1]);   v += HB24[1] * (u[-1] + u[2]);  v += HB24[2] * (u[-2] + u[3]);  v += HB24[3] * (u[-3] + u[4]);
    v += HB24[4] * (u[-4] + u[5]);  v += HB24[5] * (u[-5] + u[6]);  v += HB24[6] * (u[-6] + u[7]);  v += HB24[7] * (u[-7] + u[8]);
    v += HB24[8] * (u[-8] + u[9]);  v += HB24[9] * (u[-9] + u[10]);
    x[2 * k] = u[0]; x[2 * k + 1] = 2.0f * v;
  }
}
struct Half24Down {   // a block at 48 kHz in, half a block at 24 kHz out (19 samples late; 11 with QB_HB)
  float h[4 * HB_N_MAX - 2 + BLOCK];
  void run(const float* x, float* y) {
    if (Q_ON(QB_HB2)) {
      for (int n = 0; n < BLOCK; ++n) h[14 + n] = x[n];
      RAM_CALL(hb_down0_k)(h, y);
      for (int n = 0; n < 14; ++n) h[n] = h[n + BLOCK];
      return;
    }
    if (Q_ON(QB_HB)) {
      for (int n = 0; n < BLOCK; ++n) h[22 + n] = x[n];
      RAM_CALL(hb_down1_k)(h, y);
      for (int n = 0; n < 22; ++n) h[n] = h[n + BLOCK];
      return;
    }
#ifdef RACK_BENCH_AB
    for (int n = 0; n < BLOCK; ++n) h[38 + n] = x[n];
    RAM_CALL(hb_down2_k)(h, y);
    for (int n = 0; n < 38; ++n) h[n] = h[n + BLOCK];   // (the FM-1 has no memmove)
#else
    if (!Q_ON(QB_HB)) {
      for (int n = 0; n < BLOCK; ++n) h[38 + n] = x[n];
      RAM_CALL(hb_down2_k)(h, y);
      for (int n = 0; n < 38; ++n) h[n] = h[n + BLOCK];
    }
#endif
  }
};
struct Half24Up {     // half a block at 24 kHz in, a block at 48 kHz out: each sample, then the one halfway to the next
  float h[2 * HB_N_MAX + BLOCK / 2];
  void run(const float* y, float* x) {
    if (Q_ON(QB_HB2)) {
      for (int m = 0; m < BLOCK / 2; ++m) h[8 + m] = y[m];
      RAM_CALL(hb_up0_k)(h, x);
      for (int n = 0; n < 8; ++n) h[n] = h[n + BLOCK / 2];
      return;
    }
    if (Q_ON(QB_HB)) {
      for (int m = 0; m < BLOCK / 2; ++m) h[12 + m] = y[m];
      RAM_CALL(hb_up1_k)(h, x);
      for (int n = 0; n < 12; ++n) h[n] = h[n + BLOCK / 2];
      return;
    }
#ifdef RACK_BENCH_AB
    {
#else
    if (!Q_ON(QB_HB)) {
#endif
      for (int m = 0; m < BLOCK / 2; ++m) h[20 + m] = y[m];
      RAM_CALL(hb_up2_k)(h, x);
      for (int n = 0; n < 20; ++n) h[n] = h[n + BLOCK / 2];
    }
  }
};
// 2.51 (QB_VHALF): the voices at 24 kHz. A voice whose source is Braids (a shape that keeps its sound at half the rate, VH_SHAPES) or WAVE, with no Rings after it and a note
// that Braids can reach two octaves up (n + 24 <= 127), is rendered BLOCK / 2 samples a block into its core's 24 kHz sum (acc24_), the filter and AMP included (their
// frequencies are doubled: the same Hz); the core's sum goes up through Half24Up once (voices24_flush), not once a voice. Other voices (and all of them with QB_VHALF off) add into
// the 48 kHz sum as before. A voice may change sides from one block to the next (a note glides over the limit): the filter state is the same variables, a step at the change.
static float acc24_[2][2][BLOCK / 2];      // [core][left, right]
static uint8_t acc24_used_[2], acc24_live_[2];   // a voice wrote into it this block; the up-sampler's tail is still ringing (one more run, with zeros, then it is clear)
static Half24Up up24_[2][2];
// 2.51: the drum voices that keep their sound at half the rate (the tonal models) are rendered at 24 kHz into dacc_ (4 channels: the dry and wet sums) and go up through Half24Up once
static float dacc_[4][BLOCK / 2]; static Half24Up dup_[4]; static uint8_t dacc_live_ = 0;
// the Braids shapes (Mutable's numbers, after list_norm) that keep their sound when rendered at half the rate, and the highest note each one is rendered at 24 kHz (0: never). The ones whose
// frequencies all follow the note keep it; not these: VOWL (22) and VOFO (23) (fixed formants in Hz: an octave lower), the digital filters, VOSIM, TOY, GRANULAR, SAW SWARM and MORPH (level or
// spectrum off by 1 dB or more), HARMONICS above note 60, SINE TRIANGLE above 54 (aliasing). q30_shapes.py renders every shape at 48 and at 24 kHz at a ladder of notes and compares them
static const uint8_t VH_NOTE_MAX[47] = {76, 0, 76, 54, 0, 76, 76, 72, 72, 72, 72, 76, 76, 76, 0, 76, 0, 0, 0, 0, 0, 0, 0, 0, 60, 72, 0, 72, 0, 0, 0, 0, 0, 0, 0, 0, 0, 68, 76, 0, 70, 0, 0, 0, 0, 0, 76};   // per Braids shape: the highest note rendered at 24 kHz (0: never); where each shape's spectrum and level stay within 0.5 dB of 48 kHz
static inline bool vh_shape_ok(int shape, float note) { return shape >= 0 && shape < 47 && note <= (float)VH_NOTE_MAX[shape]; }
static void voices24_reset() { memset(acc24_, 0, sizeof(acc24_)); memset(acc24_used_, 0, sizeof(acc24_used_)); memset(acc24_live_, 0, sizeof(acc24_live_)); memset(up24_, 0, sizeof(up24_)); memset(dacc_, 0, sizeof(dacc_)); memset(dup_, 0, sizeof(dup_)); dacc_live_ = 0; }
static void voices24_flush(int core, float* ml, float* mr) {   // after a core's voices: its 24 kHz sum up to 48 kHz, into the 48 kHz sum
  if (!acc24_used_[core]) {
    if (!acc24_live_[core]) return;
    memset(acc24_[core], 0, sizeof(acc24_[core]));
  }
  float tl[BLOCK], tr[BLOCK];
  up24_[core][0].run(acc24_[core][0], tl); up24_[core][1].run(acc24_[core][1], tr);
  for (int n = 0; n < BLOCK; ++n) { ml[n] += tl[n]; mr[n] += tr[n]; }
  acc24_live_[core] = acc24_used_[core]; acc24_used_[core] = 0;
}
#else
#define Q_ON(b) 0
#define TANHF tanhf
#define SIN01(p) sinf((p) * 6.2831853f)
#define SIN01U(p) SIN01(p)
#define MAXABS(a, b) fmaxf(fabsf(a), fabsf(b))
#endif
static inline float randf() { return Random::GetFloat(); }

// ------------------------------------------------------------------ params
// update 41, step 5: PUMP. The drum track's KICK (voice 0: its lane, MIDI in's kick note, the pad) strikes a curve that is 1 for a moment and falls to 0 over RELEASE:
// SHAPE bends it ((1 - u)^k, k = 0.5 x 6^SHAPE: low holds the duck and lets go late, high recovers quickly and eases in). It is the source PUMP of the matrix
// (always, DEPTH or not), and with DEPTH over 0 a gain of 1 - DEPTH x curve on the synth: TARGET 0 before the effects (their tails ring on), 1 after them (the
// drums' own dry part is added after, untouched; their wet send goes through the effects and is ducked with the rest), 2 both, each taking half the
// decibels. The gain is worked out at each block's end and slid to sample by sample; the attack is that one block (1 ms). Nothing is done while the curve rests.
static float pump_depth_ = 0.0f, pump_rel_ = 0.2f, pump_shape_ = 0.5f, pump_c_ = 0.0f, pump_t_ = 1.0e9f, pump_g0_ = 1.0f, pump_g1_ = 1.0f;
static uint8_t pump_tgt_ = 0, pump_hit_ = 0;
static float source_value(int s, const VoiceState* v) {
  switch (s) {
    case SR_M1: case SR_M2: case SR_M3: case SR_M4: return macros_[s - SR_M1];
    case SR_VELO: return v ? v->vel : 0.0f;
    case SR_KEY: return v ? clampf((v->note - 60.0f) / 24.0f, -1.0f, 1.0f) : 0.0f;
    case SR_RAND: return v ? v->rnd : 0.0f;
    case SR_ENV: return v ? v->env : 0.0f;
    case SR_MA0: return mod_out_[0];
    case SR_MA1: return mod_out_[1];
    case SR_MB0: return mod_out_[2];
    case SR_MB1: return mod_out_[3];
    case SR_LFO1: case SR_LFO2: case SR_LFO3: return lfo_val_[s - SR_LFO1];
    case SR_MENV: return v ? v->menv : 0.0f;
    case SR_SEQ1: case SR_SEQ2: case SR_SEQ3: case SR_SEQ4: case SR_WHEEL: case SR_PRESS: return ext_cur_[s - SR_SEQ1];
    case SR_GATE1: case SR_GATE2: return ext_cur_[6 + s - SR_GATE1];
    case SR_PUMP: return pump_c_;
    default: return 0.0f;
  }
}

// JAM mode (FM1 Phase 2, 20 Nov 2026): a layer of offsets on top of the preset, like the knob layer's: the player's moves
// (jam.c) set one offset per target each block; never written into the preset's own values, so all zero is the preset
// exactly (jam_on_ false: nothing here runs). A target is a pair in the firmware's flash (jt_): a slot (255: the voice's
// pitch, -1) or, from 30 up, a module id (the FX slot that holds it), and a parameter. Offsets add to the modulation
// sum, in parameter span fractions (the pitch: octaves), before the parameter's own range clamps them.
static const int JN_MAX = 32;
static const uint8_t* jt_ = 0;
static int jn_ = 0;
static float jo_[JN_MAX];
static bool jam_on_ = false;
static inline bool jam_hit(int i, int slot, int param) {
  int s = jt_[2 * i];
  if (jt_[2 * i + 1] != param) return false;
  if (s == 255) return slot == -1;
  if (s >= 30) return (slot == S_FX1 || slot == S_FX2) && mod_id_[slot] == s;
  return s == slot;
}
static float jam_sum(int slot, int param) {
  float m = 0.0f;
  for (int i = 0; i < jn_; ++i) if (jo_[i] != 0.0f && jam_hit(i, slot, param)) m += jo_[i];
  return m;
}
static void kn_rebuild() {
  // the knob targets in order, per parameter (what mod_sum adds after the rows), then JAM's sum for that parameter added to it
  memset(kn_, 0, sizeof(kn_));
  for (int j = 0; j < 4 * MK_N; ++j) {
    const MTgt& t = mt_[j];
    if (t.depth && t.slot >= -1 && t.slot < NSLOT && t.param < 32) kn_[t.slot + 1][t.param] += mo_[j];
  }
  if (!jam_on_) return;
  for (int i = 0; i < jn_; ++i) {   // each parameter JAM reaches once (its first entry), with jam_sum's own order of adds
    if (jo_[i] == 0.0f) continue;
    int s = jt_[2 * i], p = jt_[2 * i + 1];
    if (p >= 32) continue;
    for (int f = -1; f < NSLOT; ++f) {
      if (!jam_hit(i, f, p)) continue;
      bool first = true;
      for (int k = 0; k < i && first; ++k) if (jo_[k] != 0.0f && jam_hit(k, f, p)) first = false;
      if (first) kn_[f + 1][p] += jam_sum(f, p);
    }
    (void)s;
  }
}
static void jam_routed_bits() {
  if (!jam_on_) return;
  for (int i = 0; i < jn_; ++i) {
    if (jo_[i] == 0.0f) continue;
    int s = jt_[2 * i], p = jt_[2 * i + 1];
    if (p >= 32) continue;
    if (s == 255) routed_[0] |= 1u << p;
    else if (s >= 30) { for (int f = S_FX1; f <= S_FX2; ++f) if (mod_id_[f] == s) routed_[f + 1] |= 1u << p; }
    else if (s < NSLOT) routed_[s + 1] |= 1u << p;
  }
}
EXPORT void set_jam_table(const uint8_t* pairs, int n) { jt_ = pairs; jn_ = n < 0 ? 0 : n > JN_MAX ? JN_MAX : n; memset(jo_, 0, sizeof(jo_)); jam_on_ = false; routed_rebuild(); }
// all the offsets at once (once a block while a move is on or has just ended); all zero: the layer is off again
EXPORT void set_jam_offsets(const float* o) {
  bool any = false;
  for (int i = 0; i < jn_; ++i) { jo_[i] = o[i]; if (o[i] != 0.0f) any = true; }
  if (any || jam_on_) { jam_on_ = any; routed_rebuild(); }
}
EXPORT void clear_jam() { memset(jo_, 0, sizeof(jo_)); if (jam_on_) { jam_on_ = false; routed_rebuild(); } }

static float mod_sum(int slot, int param, const VoiceState* v) {
  if (slot >= -1 && slot < NSLOT && param >= 0 && param < 32) {
    if (!(routed_[slot + 1] >> param & 1u)) return 0.0f;
#ifdef RACK_BENCH_AB
    if (kn_on_ && !(rr_[slot + 1] >> param & 1u)) return kn_[slot + 1][param];
#else
    if (!(rr_[slot + 1] >> param & 1u)) return kn_[slot + 1][param];   // no row reaches it: the knobs and JAM, summed ahead
#endif
  }
  float m = 0.0f;
  if (slot >= -1 && slot < NSLOT && param >= 0 && param < 32 && (rr_[slot + 1] >> param & 1u)) {   // a parameter a row reaches (the check above): its own rows, then its knob targets, as the scan would
    for (int e = 0; e < nrre_; ++e) {
      const RrEnt& t = rre_[e];
      if (t.slot != slot || t.param != param) continue;
      for (int a = 0; a < t.nr; ++a) {
        const int i = rrl_[t.r0 + a];
        const Route& r = routes_[i];
        float s = source_value(r.src, v) * (r.amt + rowoff_[i]);
        if (r.via != SR_NONE) s *= source_value(r.via, v);
        m += s;
      }
      for (int a = 0; a < t.nk; ++a) m += mo_[rkl_[t.k0 + a]];
      break;
    }
    if (jam_on_) m += jam_sum(slot, param);
    return m;
  }
  for (int a = 0; a < nact_; ++a) {
    const int i = act_[a];
    const Route& r = routes_[i];
    if (r.slot != slot || r.param != param) continue;
    float s = source_value(r.src, v) * (r.amt + rowoff_[i]);
    if (r.via != SR_NONE) s *= source_value(r.via, v);
    m += s;
  }
  for (int a = 0; a < nmr_; ++a) {
    const int j = mr_[a];
    if (mt_[j].slot == slot && mt_[j].param == param) m += mo_[j];
  }
  if (jam_on_) m += jam_sum(slot, param);
  return m;
}

static inline float P(int slot, int param, const VoiceState* v) {
  float x = base_[slot][param];
  // a parameter nothing routes to (most of them) skips the call: P runs hundreds of times a block (10 Nov 2026)
  if (param >= 32 || (routed_[slot + 1] >> param & 1u)) {
#ifdef RACK_BENCH_AB
    const bool kn = kn_on_;
#else
    const bool kn = true;
#endif
    // (update 42: what mod_sum answers for a parameter no row reaches, the knobs and JAM summed ahead, without the call)
    x += (param < 32 && kn && !(rr_[slot + 1] >> param & 1u) ? kn_[slot + 1][param] : mod_sum(slot, param, v)) * meta_span(slot, param);
  }
  return clampf(x, lo_[slot][param], hi_[slot][param]);
}
static int PI(int slot, int param, const VoiceState* v) {
  return (int)(P(slot, param, v) + 0.5f);
}

#ifdef RACK_FM1
// FM1 Phase 2 update 61: Braids shapes and Rings models the firmware no longer offers. The list keeps its numbers (saves, presets, the matrix and MIDI all name a
// shape by its place in Mutable's list); a number that is withdrawn plays, and reads back as, the nearest one kept. Braids: FBFM -> FM, PLUK -> CSAW, BOWD -> VOSM,
// BLOW -> ZLPF, FLUT -> VOWL (the five that had delay lines), the nine drum shapes (the drum track has its own trimmed voices): BELL -> RING, DRUM -> SIx3, KICK -> FOLD,
// CYMB -> ////, SNAR -> CLOU, NOIS -> TOY*, TWLN -> QPSK, CLKN -> TOY*, PRTC -> QPSK. Rings: MODAL, SYMPATH, SYM QNT -> STRING (as they already played).
static const uint8_t BR_KEPT[47] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25,
                                    25, 27, 0, 21, 17, 22, 13, 12, 3, 14, 44, 37, 38, 39, 40, 16, 46, 16, 44, 46, 46};
static int list_norm(int module, int i) {
  if (module == M_BRAIDS) return i < 0 ? 0 : i > 46 ? 46 : BR_KEPT[i];
  if (module == M_RINGS) return i == 0 || i == 1 || i == 4 ? 2 : i < 0 ? 0 : i;   // (rings_fm1_model)
  return i;
}
static float param_norm(int slot, int param, float v) {
  if (param != 0) return v;
  if (!((slot == S_SRC && mod_id_[slot] == M_BRAIDS) || mod_id_[slot] == M_RINGS)) return v;
  return (float)list_norm(mod_id_[slot], (int)(v + (v < 0.0f ? -0.5f : 0.5f)));
}
EXPORT int list_map(int module, int i) { return list_norm(module, i); }
#else
static float param_norm(int, int, float v) { return v; }
EXPORT int list_map(int, int i) { return i; }
#endif

// ------------------------------------------------------------------ exports
EXPORT float* out_l() { return out_l_; }
EXPORT float* out_r() { return out_r_; }
#ifndef RACK_FM1
EXPORT float* scope() { return scope_; }
#endif

// a knob's turn glides (set_param_glide, 11 Nov 2026): the parameter moves to its target over a few ms, a step of a
// block at a time, so a level, a cutoff or a delay time turned doesn't click or zipper. One bit per parameter says it
// glides; the main loop sets targets and bits, the render moves and clears them (a bit set again by a racing
// main-loop write only glides once more to where it already is).
static float tgt_[NSLOT][NP];
static uint32_t glide_[NSLOT];
EXPORT void set_param(int slot, int param, float value) {
  if (slot < 0 || slot >= NSLOT || param < 0 || param >= NP) return;
  glide_[slot] &= ~(1u << param);
  value = param_norm(slot, param, value);
  tgt_[slot][param] = value; base_[slot][param] = value;
}
EXPORT void set_param_glide(int slot, int param, float value) {
  if (slot < 0 || slot >= NSLOT || param < 0 || param >= NP) return;
  tgt_[slot][param] = param_norm(slot, param, value);
  glide_[slot] |= 1u << param;
}
EXPORT float get_param(int slot, int param) {
  if (slot < 0 || slot >= NSLOT || param < 0 || param >= NP) return 0.0f;
  return glide_[slot] >> param & 1u ? tgt_[slot][param] : base_[slot][param];
}
// a matrix row as set: out[0] source, [1] slot, [2] param, [3] via; returns its amount
EXPORT float get_route(int i, int* out) {
  if (i < 0 || i >= NROUTE) { out[0] = out[1] = out[2] = out[3] = 0; return 0.0f; }
  out[0] = routes_[i].src; out[1] = routes_[i].slot; out[2] = routes_[i].param; out[3] = routes_[i].via;
  return routes_[i].amt;
}
EXPORT void set_meta(int slot, int param, float lo, float hi, float span) {
  meta_put(slot, param, lo, hi, span);
}
static float macro_tgt_[4];
static uint8_t macro_gl_[4];
static void macro_update();
EXPORT void set_macro(int i, float v) { if (i >= 0 && i < 4) { macro_gl_[i] = 0; macro_tgt_[i] = v; macros_[i] = v; mdirty_ |= 1u << i; } }
EXPORT void set_macro_glide(int i, float v) { if (i >= 0 && i < 4) { macro_tgt_[i] = v; macro_gl_[i] = 1; } }
// the knob layer's targets: knob k (0-3), entry idx (0-7); depth 0 clears the entry
EXPORT void set_macro_target(int k, int idx, int slot, int param, int depth, int start, int end, int curve) {
  if (k < 0 || k >= 4 || idx < 0 || idx >= MK_N) return;
  MTgt& t = mt_[k * MK_N + idx];
  if (depth > 127) depth = 127;
  if (depth < -127) depth = -127;
  bool ok = (slot >= -1 && slot < NSLOT && param >= 0 && param < 32) || (slot == MT_ROW && param >= 0 && param < NROUTE);
  if (!ok) depth = 0;
  t.slot = (int8_t)slot; t.param = (uint8_t)param; t.depth = (int8_t)depth;
  t.start = (uint8_t)(start < 0 ? 0 : start > 100 ? 100 : start); t.end = (uint8_t)(end < 0 ? 0 : end > 100 ? 100 : end);
  t.curve = (uint8_t)(curve < 0 || curve > 4 ? 0 : curve);
  mdirty_ |= 1u << k;
  routed_rebuild();
}
EXPORT void clear_macro_targets() { memset(mt_, 0, sizeof(mt_)); memset(mo_, 0, sizeof(mo_)); memset(rowoff_, 0, sizeof(rowoff_)); mdirty_ = 0; routed_rebuild(); }
// a target as set: out[0] slot, [1] param, [2] start, [3] end, [4] curve; returns its depth (0: none)
EXPORT int get_macro_target(int k, int idx, int* out) {
  if (k < 0 || k >= 4 || idx < 0 || idx >= MK_N) { out[0] = out[1] = out[2] = out[3] = out[4] = 0; return 0; }
  const MTgt& t = mt_[k * MK_N + idx];
  out[0] = t.slot; out[1] = t.param; out[2] = t.start; out[3] = t.end; out[4] = t.curve;
  return t.depth;
}
EXPORT float macro_curve(float k, int start, int end, int curve) { return macro_curve_(k, start, end, curve); }
#ifdef TEST
EXPORT float eff_param(int slot, int param) { macro_update(); return P(slot, param, 0); }   // a parameter as the voices hear it (host checks)
EXPORT float eff_param_nojam(int slot, int param) { bool j = jam_on_; jam_on_ = false; macro_update(); kn_rebuild(); float v = P(slot, param, 0); jam_on_ = j; kn_rebuild(); return v; }   // the same without JAM's layer: what the preset alone gives at this moment
#endif
// the offsets of the knobs that moved: at most 32 evaluations, once per block, only while a knob is moving
static void macro_update() {
  uint8_t d = mdirty_;
  if (!d) return;
  mdirty_ = 0;
  for (int k = 0; k < 4; ++k)
    if (d >> k & 1u)
      for (int j = k * MK_N; j < (k + 1) * MK_N; ++j) {
        const MTgt& t = mt_[j];
        mo_[j] = t.depth ? t.depth * 0.01f * macro_curve_(macros_[k], t.start, t.end, t.curve) : 0.0f;
      }
  for (int i = 0; i < NROUTE; ++i) rowoff_[i] = 0.0f;
  for (int j = 0; j < 4 * MK_N; ++j)
    if (mt_[j].slot == MT_ROW && mt_[j].depth && mt_[j].param < NROUTE) rowoff_[mt_[j].param] += mo_[j];
  kn_rebuild();
}
// each block: the gliding parameters and macros a part of the way to their targets (about 5 ms to settle)
static void glide_step() {
  const float k = BLOCK >= 96 ? 0.36f : BLOCK >= 48 ? 0.2f : 0.1f;   // (2.51: 1 - 0.8^2 for blocks of 96: the same settling time)
  for (int s = 0; s < NSLOT; ++s) {
    uint32_t g = glide_[s];
    while (g) {
      int p = __builtin_ctz(g);
      g &= g - 1u;
      float d = tgt_[s][p] - base_[s][p];
      if (fabsf(d) <= 1e-4f * (1.0f + fabsf(tgt_[s][p]))) { base_[s][p] = tgt_[s][p]; glide_[s] &= ~(1u << p); }
      else base_[s][p] += d * k;
    }
  }
  for (int i = 0; i < 4; ++i)
    if (macro_gl_[i]) {
      float d = macro_tgt_[i] - macros_[i];
      if (fabsf(d) <= 1e-4f) { macros_[i] = macro_tgt_[i]; macro_gl_[i] = 0; }
      else macros_[i] += d * k;
      mdirty_ |= 1u << i;
    }
  macro_update();
}
EXPORT void set_master(float v) { master_ = v; }
EXPORT void pump_set(float depth, float release_s, float shape, int target) {
  pump_depth_ = clampf(depth, 0.0f, 1.0f); pump_rel_ = clampf(release_s, 0.02f, 4.0f); pump_shape_ = clampf(shape, 0.0f, 1.0f); pump_tgt_ = (uint8_t)(target < 0 ? 0 : target > 2 ? 2 : target);
}
EXPORT void set_ext(int i, float v) { if (i >= 0 && i < NEXT) ext_tgt_[i] = v; }
EXPORT void set_ext_slew(int i, float s) { if (i >= 0 && i < NEXT) ext_slew_[i] = clampf(s, 0.001f, 1.0f); }
EXPORT void set_tune(int note, float semis) { if (note >= 0 && note < 128) tune_[note] = semis; }
EXPORT void set_bend(float semis) { bend_ = semis; }
EXPORT void set_vintage(float a) { vintage_ = a; }
// An effect slot switched off from the panel (FM-1, 14 Nov 2026: hold FX, then one tap FX 1, two taps FX 2): skipped,
// so it costs nothing; its settings stay. Switched on again, its buffers are cleared first (at the next block), so no
// old echo comes back. A preset load (init) switches both on.
static volatile int fx_off_[2] = {0, 0}, fx_clear_[2] = {0, 0};
EXPORT void set_fx_bypass(int slot, int off) {
  if (slot < S_FX1 || slot > S_FX2) return;
  int k = slot - S_FX1;
  if (!off && fx_off_[k]) fx_clear_[k] = 1;
  fx_off_[k] = off ? 1 : 0;
}
EXPORT int fx_bypass(int slot) { return slot >= S_FX1 && slot <= S_FX2 ? fx_off_[slot - S_FX1] : 0; }
EXPORT void set_legato(int on) { legato_ = on != 0; }
EXPORT void set_route(int i, int src, int slot, int param, float amt, int via) {
  if (i < 0 || i >= NROUTE) return;
  routes_[i].src = src; routes_[i].slot = slot; routes_[i].param = param;
  routes_[i].amt = amt; routes_[i].via = via;
  routed_rebuild();
}

#ifdef RACK_FM1
static int nalloc_ = 0;   // voices the arena holds module state for
#define NALLOC nalloc_
#else
#define NALLOC MAXV
#endif
#ifdef RACK_FM1
static uint8_t rings_q_[8]; static int rings_qn_ = 0;   // shared Rings: notes waiting to strum (one per Rings call)
static uint8_t rings_nq_[2][8]; static int rings_nqn_[2], rings_nl_[2] = {-1, -1};   // the notes this block's voices struck, per core (merged after)
#endif
static void reset_voice_modules(int slot) {
  for (int i = 0; i < NALLOC; ++i) {
    if (slot == S_SRC) {
#ifndef RACK_NO_PLAITS
      BufferAllocator alloc(plaits_buf_[i], 16384);
      if (mod_id_[S_SRC] == M_PLAITS) plaits_[i].Init(&alloc);
#endif
      if (mod_id_[S_SRC] == M_BRAIDS) braids_[i].Init();
#ifdef HAVE_WAVE
      if (mod_id_[S_SRC] == M_WAVE) wave_[i].Init();
#endif
#ifdef RACK_WITH_GRAIN
      if (mod_id_[S_SRC] == M_GRAIN) memset(&grain_v_[i], 0, sizeof(grain::Voice));
#endif
#ifndef RACK_LITE
      if (mod_id_[S_SRC] == M_ELEMENTS) { elements_[i].Init(elements_rev_[i]); }
#endif
    } else if (slot == S_SHP) {
#ifdef RACK_FM1
      // no reverb buffer when the patch can't reach STR+VERB (fm1_fit): Rings' reverb is then never run (the shim's
      // fx_engine.h leaves a null buffer alone), and render_voice keeps the model off STR+VERB
      if (mod_id_[S_SHP] == M_RINGS && i == 0) { rings_[0].Init(rings_rev_ ? rings_rev_[0] : nullptr); rings_[0].set_polyphony(RINGS_POLY); rings_qn_ = 0; rings_nqn_[0] = rings_nqn_[1] = 0; }
#else
      if (mod_id_[S_SHP] == M_RINGS) { rings_[i].Init(rings_rev_[i]); rings_[i].set_polyphony(1); }
#endif
#ifndef RACK_LITE
      if (mod_id_[S_SHP] == M_WARPS) warps_[i].Init(96000.0f);
#endif
      svf_[i].Init(); svf2_[i].Init();
    }
  }
}

static void init_fx(int id) {
  if (id == M_REVERB) { reverb_.Init(reverb_buf_); if (shim_buf_) memset(shim_buf_, 0, 4096 * 2); memset(pre_buf_l_, 0, (pre_mask_ + 1) * 2); memset(pre_buf_r_, 0, (pre_mask_ + 1) * 2); shim_fb_ = 0; }
  if (id == M_DELAY) { memset(delay_l_, 0, dlen_ * sizeof(dsamp_t)); memset(delay_r_, 0, dlen_ * sizeof(dsamp_t)); }
  if (id == M_CHORUS) { memset(chorus_l_, 0, 4096 * sizeof(dsamp_t)); memset(chorus_r_, 0, 4096 * sizeof(dsamp_t)); }
}

#ifdef RACK_FM1
// ------------------------------------------------------------------ the FM-1 memory arena
// The sources, shapers and effects that need big buffers share one block of RAM. fm1_layout() lays it out
// for what is loaded: the effects first, then as many voices as fit (up to MAXV). If even the effects or one
// voice won't fit, it unloads modules (FX 2, FX 1, then the shaper, then the source) rather than overrun.
#if defined(RACK_ARENA_POOL)   // fm1-base and Felucca: big zero-initialised buffers go in the .pool section
#define RACK_ARENA_ATTR __attribute__((section(".pool")))
#elif !defined(RACK_ARENA_ATTR)
#define RACK_ARENA_ATTR
#endif
static uint8_t arena_[RACK_ARENA_KB * 1024] RACK_ARENA_ATTR __attribute__((aligned(16)));
static int req_[NSLOT];           // what the patch asks for
static int want_voices_ = 2, dropped_ = 0;
static size_t arena_used_ = 0;
// What the patch needs of the big buffers (fm1_fit; until then, the full sizes): the delay line's length, the reverb's
// pre-delay lines (a power of two), the shimmer's line, Rings' reverb (STR+VERB only). A parameter that a matrix row
// can move counts at its full range, so nothing a patch can do outgrows its buffer.
static int fit_dlen_ = DLEN, fit_pre_mask_ = 8191;
static bool fit_shim_ = true, fit_rings_rev_ = true, fit_comb_ = true;   // (2.43: fit_comb_: SAW COMB's delay line, 16 KB a voice, only for a patch that can reach that shape)
static uint8_t* comb_mem_ = nullptr;
static void fm1_layout();
static void fit_reset() { fit_dlen_ = DLEN; fit_pre_mask_ = 8191; fit_shim_ = true; fit_rings_rev_ = true; fit_comb_ = true; }
static size_t carve(const int* eff, int nv, bool commit) {
  size_t at = 0;
  auto take = [&](size_t n) -> uint8_t* { at = (at + 15) & ~(size_t)15; uint8_t* p = arena_ + at; at += n; return p; };
  for (int s = S_FX1; s <= S_FX2; ++s) {
    int id = eff[s];
    if (id == M_REVERB) { uint8_t* a = take(32768); uint8_t* b = fit_shim_ ? take(8192) : nullptr;
                          size_t pl = (size_t)(fit_pre_mask_ + 1) * 2; uint8_t* c = take(pl); uint8_t* d = take(pl);
                          if (commit) { reverb_buf_ = (uint16_t*)a; shim_buf_ = (int16_t*)b; pre_buf_l_ = (int16_t*)c; pre_buf_r_ = (int16_t*)d; pre_mask_ = fit_pre_mask_; } }
    if (id == M_DELAY) { uint8_t* a = take(fit_dlen_ * 2); uint8_t* b = take(fit_dlen_ * 2); if (commit) { delay_l_ = (int16_t*)a; delay_r_ = (int16_t*)b; dlen_ = fit_dlen_; delay_max_ = fit_dlen_ - 128; } }
    if (id == M_CHORUS) { uint8_t* a = take(8192); uint8_t* b = take(8192); if (commit) { chorus_l_ = (int16_t*)a; chorus_r_ = (int16_t*)b; } }
  }
#ifdef HAVE_DRUMS
  if (commit) drum_ = nullptr;
#endif
  if (nv > 0) {
#ifndef RACK_NO_PLAITS
    if (eff[S_SRC] == M_PLAITS) { uint8_t* a = take(nv * sizeof(plaits::Voice)); uint8_t* b = take(nv * 16384); if (commit) { plaits_ = (plaits::Voice*)a; plaits_buf_ = (char (*)[16384])b; } }
#endif
    if (eff[S_SRC] == M_BRAIDS) { uint8_t* a = take(nv * sizeof(braids::MacroOscillator));
#ifdef RACK_FM1
                                  uint8_t* cb = fit_comb_ ? take((size_t)nv * 2 * COMB_LEN) : nullptr;   // 2.43: SAW COMB's delay line, one per voice, when the patch can reach the shape
                                  if (commit) { braids_ = (braids::MacroOscillator*)a; comb_mem_ = cb; }
#else
                                  if (commit) braids_ = (braids::MacroOscillator*)a;
#endif
                                }
#ifdef HAVE_WAVE
    if (eff[S_SRC] == M_WAVE) { uint8_t* a = take(nv * sizeof(rackwave::Osc)); if (commit) wave_ = (rackwave::Osc*)a; }
#endif
#ifdef RACK_WITH_GRAIN
    if (eff[S_SRC] == M_GRAIN) { uint8_t* a = take(GRAIN_LEN); uint8_t* b = take(nv * sizeof(grain::Voice));
                                 if (commit) { grain_buf_ = a; grain_v_ = (grain::Voice*)b; } }
#endif
#ifndef RACK_LITE
    if (eff[S_SRC] == M_ELEMENTS) { uint8_t* a = take(nv * sizeof(elements::Part)); uint8_t* b = take(nv * 65536); if (commit) { elements_ = (elements::Part*)a; elements_rev_ = (uint16_t (*)[32768])b; } }
#endif
#ifdef HAVE_DRUMS
    { uint8_t* a = take(sizeof(DrumBus)); if (commit) drum_ = (DrumBus*)a; }   // (the drums' voices and buffers: always, so a preset's voices never depend on them)
#endif
    if (eff[S_SHP] == M_RINGS) { int nr = RINGS_SHARED ? 1 : nv;   // shared: one Rings for all the voices
                                 uint8_t* a = take(nr * sizeof(rings::Part)); uint8_t* b = fit_rings_rev_ ? take(nr * 65536) : nullptr; if (commit) { rings_ = (rings::Part*)a; rings_rev_ = (uint16_t (*)[32768])b; } }
#ifndef RACK_LITE
    if (eff[S_SHP] == M_WARPS) { uint8_t* a = take(nv * sizeof(warps::Modulator)); if (commit) warps_ = (warps::Modulator*)a; }
#endif
  }
  return at;
}
static void fm1_layout() {
  const size_t cap = sizeof(arena_);
  int eff[NSLOT]; for (int s = 0; s < NSLOT; ++s) eff[s] = req_[s];
  dropped_ = 0;
  if (carve(eff, 0, false) > cap && eff[S_FX2]) { eff[S_FX2] = 0; dropped_ |= 1 << S_FX2; }
  if (carve(eff, 0, false) > cap && eff[S_FX1]) { eff[S_FX1] = 0; dropped_ |= 1 << S_FX1; }
  int nv = MAXV;
  while (nv > 0 && carve(eff, nv, false) > cap) --nv;
  if (nv == 0 && eff[S_SHP]) { eff[S_SHP] = 0; dropped_ |= 1 << S_SHP; nv = MAXV; while (nv > 0 && carve(eff, nv, false) > cap) --nv; }
  if (nv == 0 && eff[S_SRC]) { eff[S_SRC] = 0; dropped_ |= 1 << S_SRC; nv = MAXV; }
  arena_used_ = carve(eff, nv, true);
  memset(arena_, 0, arena_used_);   // the modules expect zeroed memory, as static objects are
#ifdef RACK_WITH_GRAIN
  grain_filled_ = false;
#endif
  nalloc_ = nv;
#ifdef HAVE_DRUMS
  drum_ok_[0] = drum_ok_[1] = 0; drum_pending_ = drum_in_job_ = 0;
  drum_bias_ = 0; rv_want_ = arr_old_ ? 1 : 0; lv_a1_t_ = lv_a2_t_ = lv_c1_ = lv_c2_ = lv_u_ = lv_rv_ = lv_blk_ = 0; lv_prev_busy_ = lv_prev_blk_ = 0.0f; lv_last_ = 0; memset(lv_tabu_, 0, sizeof(lv_tabu_)); drum_slow_ = 0; drum_shared_ = 0; drum_cnt_ = 0; drum_c1_avg_ = drum_c2_avg_ = drum_wait_avg_ = drum_blk_avg_ = 0;
  if (drum_) { new (drum_) DrumBus(); for (int i = 0; i < DR_N; ++i) { drum_->v[i].osc.Init(); drum_->v[i].active = 0; } }
#endif
  for (int i = 0; i < nv; ++i) {   // construct the module objects in place
#ifndef RACK_NO_PLAITS
    if (eff[S_SRC] == M_PLAITS) new (&plaits_[i]) plaits::Voice();
#endif
    if (eff[S_SRC] == M_BRAIDS) { new (&braids_[i]) braids::MacroOscillator();
#ifdef RACK_FM1
      braids_[i].set_comb_buffer(comb_mem_ ? (int16_t*)(comb_mem_ + (size_t)i * 2 * COMB_LEN) : nullptr);
#endif
    }
#ifdef HAVE_WAVE
    if (eff[S_SRC] == M_WAVE) { new (&wave_[i]) rackwave::Osc(); wave_[i].Init(); }
#endif
#ifndef RACK_LITE
    if (eff[S_SRC] == M_ELEMENTS) new (&elements_[i]) elements::Part();
#endif
    if (eff[S_SHP] == M_RINGS && (!RINGS_SHARED || i == 0)) new (&rings_[i]) rings::Part();
#ifndef RACK_LITE
    if (eff[S_SHP] == M_WARPS) new (&warps_[i]) warps::Modulator();
#endif
  }
  mod_id_[S_SRC] = eff[S_SRC]; mod_id_[S_SHP] = eff[S_SHP]; mod_id_[S_FX1] = eff[S_FX1]; mod_id_[S_FX2] = eff[S_FX2];
#ifdef RACK_WITH_GRAIN
  if (eff[S_SRC] == M_GRAIN) grain_fill_test();
#endif
  reset_voice_modules(S_SRC); reset_voice_modules(S_SHP);
  init_fx(eff[S_FX1]); init_fx(eff[S_FX2]);
  int n = want_voices_ < nalloc_ ? want_voices_ : nalloc_; if (n < 1) n = 1;
  for (int i = n; i < MAXV; ++i) { vs_[i].gate = false; vs_[i].active = false; vs_[i].stage = 0; vs_[i].env = 0; }
  nvoices_ = n; shrink_to_ = 0;
}
// After a patch has loaded (its modules, parameters and routes): size the big buffers to what it can use and lay the
// arena out again, so the room left goes to voices. The sound is the same, sample for sample, as with the full sizes.
static bool routed(int slot, int param) { return (routed_[slot + 1] >> param & 1u) != 0; }
static void fm1_fit_calc() {
  static const float beats[] = { 0.25f, 0.5f, 0.75f, 1.0f, 2.0f, 1.0f / 3.0f, 2.0f / 3.0f, 1.5f, 3.0f };
  int dl = 0, pre = 0; bool shim = false, rrev = false;
  for (int s = S_FX1; s <= S_FX2; ++s) {
    if (req_[s] == M_DELAY) {
      int need;
      if (routed(s, 0) || routed(s, 9) || routed(s, 10) || routed(S_GLO, 0)) need = DLEN;   // its time can move
      else {
        float bpm = base_[S_GLO][0] > 1.0f ? base_[S_GLO][0] : 112.0f;
        int ti = PI(s, 0, 0); ti = ti < 0 ? 0 : ti > 8 ? 8 : ti;
        int samples = PI(s, 9, 0) == 1 ? (int)(0.01f * powf(200.0f, P(s, 10, 0)) * SR) : (int)(beats[ti] * 60.0f / bpm * SR);
        need = samples + 128 + 1;            // + TAPE's wow, as the 1 s line keeps
        if (need > DLEN) need = DLEN;
        if (need < 4096) need = 4096;
      }
      if (need > dl) dl = need;
    }
    if (req_[s] == M_REVERB) {
      int p = routed(s, 5) ? 8191 : (int)(P(s, 5, 0) * 0.15f * SR); if (p > 7999) p = 7999;
      if (p > pre) pre = p;
      if (routed(s, 4) || PI(s, 4, 0) == 2) shim = true;
    }
  }
  if (req_[S_SHP] == M_RINGS && (routed(S_SHP, 0) || PI(S_SHP, 0, 0) == 5)) rrev = true;
  bool comb = false;   // 2.43: SAW COMB reachable (the shape set to it, or a route, macro or knob that can move the shape)
  if (req_[S_SRC] == M_BRAIDS && (routed(S_SRC, 0) || list_norm(M_BRAIDS, PI(S_SRC, 0, 0)) == braids::MACRO_OSC_SHAPE_SAW_COMB)) comb = true;
  int mask = 63; while (mask < pre) mask = mask * 2 + 1;
  fit_dlen_ = dl ? dl : DLEN; fit_pre_mask_ = mask; fit_shim_ = shim; fit_rings_rev_ = rrev; fit_comb_ = comb;
}
EXPORT void fm1_fit() {
  fm1_fit_calc();
  if (delay_w_ >= fit_dlen_) delay_w_ = 0;
  pre_w_ &= fit_pre_mask_;
  fm1_layout();
}
// 1 when the parameters and routes now reach past what fm1_fit sized (a longer delay, more pre-delay, SHIMMER,
// STR+VERB): the platform then fits again, between renders
EXPORT int fm1_fit_needed() {
  int dl = fit_dlen_, mask = fit_pre_mask_; bool shim = fit_shim_, rrev = fit_rings_rev_, comb = fit_comb_;
  fm1_fit_calc();
  bool more = fit_dlen_ > dl || fit_pre_mask_ > mask || (fit_shim_ && !shim) || (fit_rings_rev_ && !rrev) || (fit_comb_ && !comb);
  fit_dlen_ = dl; fit_pre_mask_ = mask; fit_shim_ = shim; fit_rings_rev_ = rrev; fit_comb_ = comb;
  return more ? 1 : 0;
}
// what the platform layer shows: 0 arena bytes used, 1 arena size, 2 voices that fit, 3 voices playing,
// 4 unloaded slots (bit per slot: 0 SRC, 1 SHP, 4 FX1, 5 FX2), 8 voices not yet silent (sounding, fading or releasing), 9 voices whose key is
// still held (their gate on): rack_host's check 9 counts them after the keys are up
static int arr_info(int what);
EXPORT int fm1_status(int what) {
  switch (what) { case 0: return (int)arena_used_; case 1: return (int)sizeof(arena_); case 2: return nalloc_; case 3: return nvoices_; case 4: return dropped_;
    case 8: { int n = 0; for (int i = 0; i < MAXV; ++i) n += vs_[i].active ? 1 : 0; return n; }
    case 9: { int n = 0; for (int i = 0; i < MAXV; ++i) n += vs_[i].gate ? 1 : 0; return n; }
    case 10: case 11: case 12: case 13: return arr_info(what);   // the arrangement of the two cores, as the last block used it (the benchmark's --arr, the checks)
  }
  return 0;
}
#endif

EXPORT void set_module(int slot, int id) {
#ifdef RACK_FM1
  if (id == M_FILTER) id = M_NONE;   // the filter is no module any more (update 26): it is always in the chain, on GLO's parameters
#endif
#ifdef RACK_LITE
  // the Lite firmware ships without Elements, Warps and Marbles (and, since 2.48, without Clouds): they play as an empty slot
  if (id == M_ELEMENTS || id == M_WARPS || id == M_MARBLES) id = M_NONE;
#endif
  if (id == M_CLOUDS) id = M_NONE;   // 2.48: Clouds is gone; a save that holds it loads that slot empty
#ifndef RACK_WITH_GRAIN
  // GRAIN is shelved (FM1 Phase 2 step 4): without -DRACK_WITH_GRAIN a source that asks for it plays Braids
  if (slot == S_SRC && id == M_GRAIN) id = M_BRAIDS;
#endif
#ifndef HAVE_WAVE
  if (id == M_WAVE) id = slot == S_SRC ? M_BRAIDS : M_NONE;   // a build without the wavetable source: a patch that asks for it plays Braids
#endif
  if (id == M_WAVE && slot != S_SRC) id = M_NONE;   // the wavetable engine is a source only
#ifdef RACK_NO_PLAITS
  // FM1 Phase 2 has no Plaits (14 Nov 2026): a source that asks for it (a user preset saved before) plays Braids
  if (slot == S_SRC && id == M_PLAITS) id = M_BRAIDS;
#endif
#ifdef RACK_FM1
  if (slot == S_SRC || slot == S_SHP || slot == S_FX1 || slot == S_FX2) { if (req_[slot] == id) return; req_[slot] = id; fm1_layout(); return; }
#endif
  if (mod_id_[slot] == id) return;
  mod_id_[slot] = id;
  if (jam_on_) kn_rebuild();   // JAM's targets named by module id: which slot holds it has changed
#ifdef RACK_WITH_GRAIN
  if (slot == S_SRC && id == M_GRAIN && !grain_filled_) grain_fill_test();
#endif
  if (slot == S_SRC || slot == S_SHP) reset_voice_modules(slot);
  if (slot == S_MODA || slot == S_MODB) {
    int k = slot - S_MODA;
    peaks_lfo_[k].Init(); peaks_env_[k].Init(); tides_[k].Init(); mod_prev_gate_[k] = 0;
#ifndef RACK_LITE
    marbles_t_[k].Init(&marbles_stream_, SR); marbles_xy_[k].Init(&marbles_stream_, SR);
    for (int s = 0; s < 6; ++s) marbles_xy_[k].LoadScale(s, marbles::preset_scales[s]);
#endif
    marbles_t_env_[k] = 0.0f; grids_env_[k][0] = grids_env_[k][1] = 0.0f;
    memset(&func_[k], 0, sizeof(func_[k]));
    mod_out_[k * 2] = mod_out_[k * 2 + 1] = 0.0f;
  }
  if (slot == S_FX1 || slot == S_FX2) init_fx(id);
}

#ifdef RACK_FM1
EXPORT void set_hw(int) {}   // always on in this build
#else
EXPORT void set_hw(int on) { delay_max_ = on ? DMAX_FM1 : DLEN - 1; delay_q16_ = on ? 1 : 0; }
#endif
EXPORT void set_voices(int n) {
  n = n < 1 ? 1 : n > MAXV ? MAXV : n;
#ifdef RACK_FM1
  want_voices_ = n; if (n > nalloc_) n = nalloc_ < 1 ? 1 : nalloc_;
#endif
  if (n < nvoices_) {   // a voice still sounding fades out first (cutting it clicked: the FM-1 sheds voices on overload)
    bool fading = false;
    for (int i = n; i < MAXV; ++i) {
      if (i < nvoices_ && vs_[i].active && vs_[i].env > 0.01f) { vs_[i].gate = false; vs_[i].stage = 7; fading = true; }
      else { vs_[i].gate = false; vs_[i].active = false; vs_[i].stage = 0; vs_[i].env = 0; }
    }
    if (fading) { shrink_to_ = n; return; }
  }
  shrink_to_ = 0;
  nvoices_ = n;
}

// mono: the keys held, oldest first, so letting go of the newest goes back to the one held before it
#define MONO_STACK 16
static float mono_note_[MONO_STACK], mono_vel_[MONO_STACK]; static int mono_n_ = 0;
static void mono_drop(float note) {
  int j = 0;
  for (int i = 0; i < mono_n_; ++i) if (fabsf(mono_note_[i] - note) >= 0.01f) { mono_note_[j] = mono_note_[i]; mono_vel_[j] = mono_vel_[i]; ++j; }
  mono_n_ = j;
}
static void mono_push(float note, float vel) {
  mono_drop(note);
  if (mono_n_ == MONO_STACK) { for (int i = 1; i < MONO_STACK; ++i) { mono_note_[i - 1] = mono_note_[i]; mono_vel_[i - 1] = mono_vel_[i]; } --mono_n_; }
  mono_note_[mono_n_] = note; mono_vel_[mono_n_] = vel; ++mono_n_;
}

EXPORT void note_on(float note, float vel) {
  any_gate_ = true;
  int nv = shrink_to_ ? shrink_to_ : nvoices_;
  if (nv == 1) {
    VoiceState& v = vs_[0];
    mono_push(note, vel);
    bool legato = v.gate && legato_;
    v.note = note; v.vel = vel; v.gate = true; v.active = true;   // one voice: the attack goes on from where it is
    if (!legato) { v.retrig = true; v.stage = 1; v.rnd = randf() * 2.0f - 1.0f; }
    v.age = ++age_counter_; last_voice_ = 0;
    return;
  }
  // free voice, else oldest
  int pick = -1; uint32_t oldest = 0xffffffff;
  for (int i = 0; i < nv; ++i) if (!vs_[i].active) { pick = i; break; }
  if (pick < 0) for (int i = 0; i < nv; ++i) if (!vs_[i].gate && vs_[i].age < oldest) { oldest = vs_[i].age; pick = i; }
  if (pick < 0) { oldest = 0xffffffff; for (int i = 0; i < nv; ++i) if (vs_[i].age < oldest) { oldest = vs_[i].age; pick = i; } }
  VoiceState& v = vs_[pick];
  v.age = ++age_counter_;
  if (v.active && v.env > 0.01f) {   // a stolen voice still sounding: fade it out first (a restart at full level clicked)
    v.note = note; v.gate = true; v.stage = 7; v.pend_vel = vel;
  } else {
    v.note = note; v.cur_note = note; v.vel = vel; v.gate = true; v.active = true; v.retrig = true;
    v.stage = 1; v.rnd = randf() * 2.0f - 1.0f;
  }
  v.pan = (pick % 2 ? 1.0f : -1.0f) * (0.3f + 0.7f * (pick / 2) / 2.0f);
  last_voice_ = pick;
}
EXPORT void reset_clock() { clk_reset(); }

EXPORT void note_off(float note) {
  int nv = shrink_to_ ? shrink_to_ : nvoices_;
  if (nv == 1 && mono_n_ > 0) {   // mono: let go of the note playing and a key still held takes over (the last one pressed)
    bool was_top = fabsf(mono_note_[mono_n_ - 1] - note) < 0.01f;
    mono_drop(note);
    VoiceState& v = vs_[0];
    if (was_top && mono_n_ > 0 && v.gate && fabsf(v.note - note) < 0.01f) {
      v.note = mono_note_[mono_n_ - 1];
      if (!legato_) { v.vel = mono_vel_[mono_n_ - 1]; v.retrig = true; v.stage = 1; v.rnd = randf() * 2.0f - 1.0f; }
      v.age = ++age_counter_;
      return;   // the gate stays on: the held note plays (gliding there if GLIDE is up)
    }
    if (mono_n_ > 0 && !was_top) return;   // a held key underneath let go: the note playing goes on
  }
  for (int i = 0; i < MAXV; ++i) if (vs_[i].gate && fabsf(vs_[i].note - note) < 0.01f) { vs_[i].gate = false; if (vs_[i].stage != 7) vs_[i].stage = 4; }
  any_gate_ = false;
  for (int i = 0; i < nvoices_; ++i) if (vs_[i].gate) any_gate_ = true;
}
EXPORT void all_off() { mono_n_ = 0; for (int i = 0; i < MAXV; ++i) { vs_[i].gate = false; if (vs_[i].stage) vs_[i].stage = 4; } any_gate_ = false; }

static void master_reset();
EXPORT void init() {
#ifdef RACK_FM1
  fit_reset();
#endif
  mono_n_ = 0;   // a preset load forgets the keys held (a stale list kept a mono note on after its key went up)
  fx_off_[0] = fx_off_[1] = 0; fx_clear_[0] = fx_clear_[1] = 0;
  memset(base_, 0, sizeof(base_));
  memset(tgt_, 0, sizeof(tgt_)); memset(glide_, 0, sizeof(glide_)); memset(macro_gl_, 0, sizeof(macro_gl_));
  blk_pos_ = BLOCK; memset(blk_l_, 0, sizeof(blk_l_)); memset(blk_r_, 0, sizeof(blk_r_));
#ifdef RACK_FM1
  voices24_reset();
#endif
  master_reset();   // none of the old patch's block left to play
  meta_clear();
  osc_defaults();
  flt_defaults();
  for (int i = 0; i < MAXV; ++i) { memset(&vs_[i], 0, sizeof(VoiceState)); svf_[i].Init(); svf2_[i].Init(); card_[i] = randf() * 2.0f - 1.0f; vdrift_[i] = 0.0f; }
  memset(tune_, 0, sizeof(tune_)); bend_ = 0.0f; vintage_ = 0.0f; legato_ = true;
  for (int i = 0; i < NEXT; ++i) ext_tgt_[i] = ext_cur_[i] = 0.0f;
  gate_prev_[0] = gate_prev_[1] = gate_rise_[0] = gate_rise_[1] = false;
  for (int k = 0; k < 2; ++k) { peaks_lfo_[k].Init(); peaks_env_[k].Init(); tides_[k].Init(); tap_period_[k] = 0.5f; }
  for (int i = 0; i < NROUTE; ++i) routes_[i].src = SR_NONE;
  memset(mt_, 0, sizeof(mt_)); memset(mo_, 0, sizeof(mo_)); memset(rowoff_, 0, sizeof(rowoff_)); mdirty_ = 0;
  memset(jo_, 0, sizeof(jo_)); jam_on_ = false;   // (JAM's layer: the moves end with the preset)
  routed_rebuild();
#ifndef RACK_LITE
  marbles_rng_.Init(0x2357bd1);
  marbles_stream_.Init(&marbles_rng_);
#endif
#ifdef RACK_FM1
  fm1_layout();
#endif
}

// ------------------------------------------------------------------ envelopes
static inline float time_coef(float t01, float min_s, float max_s) {
  float secs = min_s * powf(max_s / min_s, t01);
  return 1.0f - expf(-1.0f / (secs * SR / BLOCK) * 4.0f);
}

// AMP params: 0-3 ADSR, 14 DELAY, 15 HOLD, 16 A CURVE, 17 D CURVE, 18 VEL>ATK, 19 KEY>TIME, 20 M SUST, 21 PITCH ENV.
// Every new control is neutral at 0, so older patches render exactly as before.
static inline float stage_secs(float x) { return x * x * 4.0f; }
static float attack_step(float env, float a, float curve) {
  // the attack aims past 1 and stops there: aiming far past is close to linear, aiming just past is punchy
  if (curve == 0.0f) return env + (1.15f - env) * time_coef(a, 0.001f, 6.0f);
  float T = curve > 0.0f ? 1.15f - curve * 0.13f : 1.15f - curve * 3.0f;
  float norm = logf(1.15f / 0.15f) / logf(T / (T - 1.0f));
  return env + (T - env) * fminf(1.0f, time_coef(a, 0.001f, 6.0f) * norm);
}
// one decay/release step toward `tgt` from `top`; returns true once there
static bool fall_step(float& env, float tgt, float c, float curve, float top, float done_at) {
  if (curve < -0.01f) {                       // aim below the target: straighter, nearer linear
    float k = -curve; c *= logf((1.0f + k) / k) / logf(1.0f / done_at);
    float aim = tgt - k * (top - tgt) - k * 0.05f;
    env += (aim - env) * fminf(1.0f, c);
    if (env <= tgt) { env = tgt; return true; }
    return false;
  }
  if (curve > 0.01f) c = fminf(1.0f, c * (1.0f + curve * 4.0f * clampf((env - tgt) / (top - tgt + 1e-4f), 0.0f, 1.0f)));
  env += (tgt - env) * c;
  return tgt <= 0.0f ? env < done_at : fabsf(env - tgt) < done_at;
}
static void run_env(VoiceState& v) {
  float a = P(S_AMP, 0, &v), d = P(S_AMP, 1, &v), s = P(S_AMP, 2, &v), r = P(S_AMP, 3, &v);
  float va = P(S_AMP, 18, &v), kt = P(S_AMP, 19, &v);
  if (va != 0.0f || kt != 0.0f) {
    float k = -kt * clampf((v.note - 60.0f) / 48.0f, -1.0f, 1.0f) * 0.4f;   // higher notes shorter when KEY>TIME is up
    a = clampf(a - va * v.vel * 0.5f + k, 0.0f, 1.0f); d = clampf(d + k, 0.0f, 1.0f); r = clampf(r + k, 0.0f, 1.0f);
  }
  if (v.stage == 7) {   // a stolen voice fading out (about 1.5 ms), then its new note starts from silence
    v.env *= B2(0.3f, 0.09f);
    if (v.env > 0.003f) return;
    v.env = 0.0f;
    if (!v.gate) { v.stage = 0; v.active = false; return; }   // the new note was already let go: drop it
    v.stage = 1; v.retrig = true; v.vel = v.pend_vel; if (nvoices_ > 1) v.cur_note = v.note; v.rnd = randf() * 2.0f - 1.0f;
  }
  float dly = P(S_AMP, 14, &v), hold = P(S_AMP, 15, &v), ac = P(S_AMP, 16, &v), dc = P(S_AMP, 17, &v);
  if (v.retrig && v.stage == 1 && dly > 0.0005f) { v.stage = 5; v.tm = 0.0f; }
  switch (v.stage) {
    case 5: v.env *= 0.9f; v.tm += BLOCK / SR; if (v.tm >= stage_secs(dly)) v.stage = 1; break;
    case 1: v.env = attack_step(v.env, a, ac); if (v.env >= 1.0f) { v.env = 1.0f; v.stage = hold > 0.0005f ? 6 : 2; v.tm = 0.0f; } break;
    case 6: v.env = 1.0f; v.tm += BLOCK / SR; if (v.tm >= stage_secs(hold)) v.stage = 2; break;
    case 2:
      if (dc == 0.0f) { v.env += (s - v.env) * time_coef(d, 0.005f, 8.0f); if (fabsf(v.env - s) < 0.001f) v.stage = 3; }
      else if (fall_step(v.env, s, time_coef(d, 0.005f, 8.0f), dc, 1.0f, 0.001f)) v.stage = 3;
      break;
    case 3: v.env = s; break;
    case 4:
      if (dc == 0.0f) { v.env += (0.0f - v.env) * time_coef(r, 0.005f, 10.0f); if (v.env < 0.0005f) { v.env = 0.0f; v.stage = 0; v.active = false; } }
      else if (fall_step(v.env, 0.0f, time_coef(r, 0.005f, 10.0f), dc, 1.0f, 0.0005f)) { v.env = 0.0f; v.stage = 0; v.active = false; }
      break;
    default: v.env = 0.0f;
  }
  // mod env (AD, optional loop; with M SUST up it holds while the key is down): AMP params 8 attack, 9 decay, 10 loop, 20 sustain
  float ma = P(S_AMP, 8, &v), md = P(S_AMP, 9, &v); bool loop = PI(S_AMP, 10, &v) == 1;
  float ms = loop ? 0.0f : P(S_AMP, 20, &v);
  if (v.retrig) v.mstage = 1;
  if (v.mstage == 1) { v.menv += (1.15f - v.menv) * time_coef(ma, 0.001f, 6.0f); if (v.menv >= 1.0f) { v.menv = 1.0f; v.mstage = 2; } }
  else if (v.mstage == 2 && ms <= 0.001f) { v.menv += (0.0f - v.menv) * time_coef(md, 0.005f, 8.0f); if (v.menv < 0.002f) { v.menv = 0.0f; v.mstage = loop && v.gate ? 1 : 0; } }
  else if (v.mstage == 2) { v.menv += (ms - v.menv) * time_coef(md, 0.005f, 8.0f); if (!v.gate) v.mstage = 4; else if (fabsf(v.menv - ms) < 0.002f) v.mstage = 3; }
  else if (v.mstage == 3) { v.menv = ms; if (!v.gate) v.mstage = 4; }
  else if (v.mstage == 4) { v.menv += (0.0f - v.menv) * time_coef(md, 0.005f, 8.0f); if (v.menv < 0.002f) { v.menv = 0.0f; v.mstage = 0; } }
}
// the filter's own ADSR (FILTER params 8-11), used when ENV SRC is OWN
static void run_fenv(VoiceState& v) {
  float a = P(FLT_SLOT, FLT_P0 + 8, &v), d = P(FLT_SLOT, FLT_P0 + 9, &v), s = P(FLT_SLOT, FLT_P0 + 10, &v), r = P(FLT_SLOT, FLT_P0 + 11, &v);
  if (v.retrig) v.fstage = 1;
  if (!v.gate && v.fstage >= 1 && v.fstage <= 3) v.fstage = 4;
  switch (v.fstage) {
    case 1: v.fenv += (1.15f - v.fenv) * time_coef(a, 0.001f, 6.0f); if (v.fenv >= 1.0f) { v.fenv = 1.0f; v.fstage = 2; } break;
    case 2: v.fenv += (s - v.fenv) * time_coef(d, 0.005f, 8.0f); if (fabsf(v.fenv - s) < 0.001f) v.fstage = 3; break;
    case 3: v.fenv = s; break;
    case 4: v.fenv += (0.0f - v.fenv) * time_coef(r, 0.005f, 10.0f); if (v.fenv < 0.0005f) { v.fenv = 0.0f; v.fstage = 0; } break;
    default: v.fenv = 0.0f;
  }
}
// Braids' internal AD (SRC params 10 attack, 11 decay), struck on each new note
static void run_benv(VoiceState& v) {
  if (v.retrig) v.bstage = 1;
  float a = P(S_SRC, 10, &v), d = P(S_SRC, 11, &v);
  if (v.bstage == 1) { v.benv += (1.15f - v.benv) * time_coef(a, 0.001f, 2.0f); if (v.benv >= 1.0f) { v.benv = 1.0f; v.bstage = 2; } }
  else if (v.bstage == 2) { v.benv += (0.0f - v.benv) * time_coef(d, 0.005f, 8.0f); if (v.benv < 0.001f) { v.benv = 0.0f; v.bstage = 0; } }
}

// ------------------------------------------------------------------ mod slots
static float division_gate(int which) {   // 0 NOTE 1 GRID 2 1/16 3 1/8 4 1/4 5 BAR 6 GATE 1 7 GATE 2
  static const float div[] = { 0, 0, 1, 2, 4, 16 };
  if (which == 0) return any_gate_ ? 1.0f : 0.0f;
  if (which >= 6) return ext_cur_[which] > 0.5f ? 1.0f : 0.0f;   // 6 GATE 1, 7 GATE 2 (the GATE PATTERN's lanes)
  if (which == 1) return grids_gate_ && fmodf(CLK(), 1.0f) < 0.5f ? 1.0f : 0.0f;
  float p = fmodf(CLK(), div[which]) / div[which];
  return p < 0.5f ? 1.0f : 0.0f;
}


// ------------------------------------------------------------------ FUNC (13 Nov 2026): a function generator after
// Make Noise's Maths, as a MOD module. Two function channels (1 and 4): a rise and a fall (1 ms to 20 s), a curve
// (log, linear, exp), triggered by a key, the keys held, the clock, the other channel's end of cycle or any matrix
// source crossing the middle; CYCLE makes one an LFO, HOLD (AR) keeps it up while its trigger is held. Two input
// channels (2 and 3) scale any matrix source (or, with none, give an offset). A mixer of the four: SUM, INV and OR.
// OUT 1 and OUT 2 each pick one of CH 1, CH 4, SUM, INV, OR, EOR (channel 1 falling) or EOC (channel 4 done).
// Parameters: 0-3 CH 1 RISE FALL CURVE CYCLE | 4-7 CH 4 the same | 8 TRIG 1, 9 TRIG 4, 10 TRIG SRC, 11 HOLD |
// 12 CH 2 SRC, 13 CH 2 AMT, 14 CH 3 SRC, 15 CH 3 AMT | 16-19 LVL 1-4 | 20 OUT 1, 21 OUT 2. Once a block, like Tides.
static float func_shape(float x, float curve) {   // the curve: -1 log (fast then slow), 0 linear, +1 exp (slow then fast)
  if (curve > 0.01f) return powf(x, 1.0f + curve * 3.0f);
  if (curve < -0.01f) return 1.0f - powf(1.0f - x, 1.0f - curve * 3.0f);
  return x;
}
static bool func_trigger(int k, int which, int c, bool* level) {   // a rising edge of channel c's trigger this block
  FuncState& f = func_[k];
  int slot = S_MODA + k;
  bool now = false;
  *level = false;
  switch (which) {
    case 1: now = age_counter_ != f.ages; *level = any_gate_; return now;           // NOTE: each key
    case 2: now = any_gate_; break;                                                   // GATE: keys held
    case 3: case 4: case 5: case 6: now = division_gate(which - 1) > 0.5f; break;    // 1/16 1/8 1/4 BAR
    case 7: return f.ch[1 - c].evt;                                                  // the other's end of cycle
    case 8: now = source_value(PI(slot, 10, 0), &vs_[last_voice_]) > 0.5f; break;    // a matrix source over the middle
    case 9: case 10: now = ext_cur_[which - 3] > 0.5f; break;                         // GATE 1 / GATE 2: a hit of the GATE PATTERN
    default: return false;
  }
  *level = now;
  bool rise = now && !f.ch[c].trig_prev;
  f.ch[c].trig_prev = now;
  return rise;
}
static void run_func(int k) {
  FuncState& f = func_[k];
  int slot = S_MODA + k;
  const VoiceState* v = &vs_[last_voice_];
  float dt = BLOCK / SR, chv[4];
  bool hold = PI(slot, 11, 0) == 1;
  for (int c = 0; c < 2; ++c) {
    FuncCh& h = f.ch[c];
    int b = c * 4;
    float rise = 0.001f * powf(20000.0f, P(slot, b + 0, 0)), fall = 0.001f * powf(20000.0f, P(slot, b + 1, 0));
    bool cyc = PI(slot, b + 3, 0) == 1, lvl;
    bool trg = func_trigger(k, PI(slot, 8 + c, 0), c, &lvl);
    h.evt = false;
    if (h.eoc > 0.0f) h.eoc -= dt / 0.01f;   // the end-of-cycle gate: 10 ms
    if (trg || (cyc && h.stage == 0)) h.stage = 1;   // a trigger restarts the rise from where it is (as Maths)
    if (h.stage == 1) { h.x += dt / rise; if (h.x >= 1.0f) { h.x = 1.0f; h.stage = hold && lvl ? 3 : 2; } }
    else if (h.stage == 3) { if (!lvl) h.stage = 2; }
    else if (h.stage == 2) { h.x -= dt / fall; if (h.x <= 0.0f) { h.x = 0.0f; h.stage = 0; h.eoc = 1.0f; h.evt = true; } }
    chv[c ? 3 : 0] = func_shape(h.x, P(slot, b + 2, 0));
  }
  f.ages = age_counter_;
  for (int c = 0; c < 2; ++c) {   // channels 2 and 3: a source scaled, or an offset with none
    int src = PI(slot, 12 + c * 2, 0);
    float amt = P(slot, 13 + c * 2, 0);
    chv[1 + c] = src ? source_value(src, v) * amt : amt;
  }
  float sum = 0.0f, orv = 0.0f;
  for (int i = 0; i < 4; ++i) {
    float x = chv[i] * P(slot, 16 + i, 0);
    sum += x;
    if (x > orv) orv = x;
  }
  sum = clampf(sum, -1.5f, 1.5f);
  float outs[7] = { chv[0], chv[3], sum, -sum, orv, f.ch[0].stage == 2 ? 1.0f : 0.0f, f.ch[1].eoc > 0.0f ? 1.0f : 0.0f };
  float* o = &mod_out_[k * 2];
  for (int j = 0; j < 2; ++j) { int w = PI(slot, 20 + j, 0); o[j] = outs[w < 0 ? 0 : w > 6 ? 6 : w]; }
}
// update 42: a block of gate flags: the first sample's from the last block's, the rest the steady state after it (what the sample-by-sample loop gives: one step from a flag lands on HIGH or LOW)
static inline void gate_run(GateFlags& prev, bool g, GateFlags* out) {
  GateFlags f0 = ExtractGateFlags(prev, g), f1 = ExtractGateFlags(f0, g);
  out[0] = f0; for (int i = 1; i < BLOCK; ++i) out[i] = f1;
  prev = f1;
}
static void run_mod(int k) {
  int slot = S_MODA + k;
  int id = mod_id_[slot];
  float* o = &mod_out_[k * 2];
  if (id == M_FUNC) {
    run_func(k);
  } else if (id == M_PEAKS) {
    int func = PI(slot, 0, 0);
    float k1 = P(slot, 1, 0), k2 = P(slot, 2, 0);
    bool g = division_gate(PI(slot, 3, 0)) > 0.5f;
    GateFlags flags[BLOCK]; int16_t out[BLOCK];
    gate_run(mod_prev_gate_[k], g, flags);
    if (func == 0) {
      peaks_env_[k].set_adsr((uint16_t)(k1 * 65535), (uint16_t)(k2 * 65535), (uint16_t)(P(slot, 4, 0) * 65535), (uint16_t)(k2 * 65535));
      peaks_env_[k].Process(flags, out, BLOCK);
      o[0] = out[BLOCK - 1] / 32767.0f; o[1] = o[0];
      if (PI(slot, 5, 0) == 1) { o[0] = 1.0f - o[0]; o[1] = o[0]; }
    } else {
      peaks_lfo_[k].set_sync(func == 2);
      peaks_lfo_[k].set_rate((uint16_t)(k1 * 65535));
      peaks_lfo_[k].set_shape_parameter_preset((uint16_t)(k2 * 65535));
      peaks_lfo_[k].Process(flags, out, BLOCK);
      o[0] = out[BLOCK - 1] / 32767.0f; o[1] = o[0] * 0.5f + 0.5f;
      if (PI(slot, 5, 0) == 1) { o[0] = -o[0]; o[1] = 1.0f - o[1]; }
    }
  } else if (id == M_TIDES) {
    int mode = PI(slot, 0, 0);                // AD LOOP AR
    float freq = P(slot, 1, 0), shape = P(slot, 2, 0), slope = P(slot, 3, 0);
    float smooth = P(slot, 4, 0); int range = PI(slot, 5, 0);
    bool g = division_gate(PI(slot, 6, 0)) > 0.5f;
    float hz = (range == 0 ? 0.02f : range == 1 ? 0.25f : 2.0f) * powf(2.0f, freq * 8.0f);
    GateFlags flags[BLOCK];
    gate_run(mod_prev_gate_[k], g, flags);
    tides::PolySlopeGenerator::OutputSample out[BLOCK];
    tides::RampMode rm = mode == 0 ? tides::RAMP_MODE_AD : mode == 1 ? tides::RAMP_MODE_LOOPING : tides::RAMP_MODE_AR;
#ifdef RACK_FM1
    // the FM-1: only the block's last value is used (a modulator), so Tides runs once a block, at the block rate
    // (2 kHz), not 24 times: 16 % of a core down to about 1 % (measured 8 Nov 2026). The gate's edge lands on the
    // block, as the gate itself is read once a block
    GateFlags f1[1] = { flags[0] };
    for (int i = 1; i < BLOCK; ++i) f1[0] |= flags[i] & (GATE_FLAG_RISING | GATE_FLAG_FALLING);
    f1[0] = (GateFlags)((f1[0] & ~GATE_FLAG_HIGH) | (flags[BLOCK - 1] & GATE_FLAG_HIGH));
    tides_[k].Render(rm, tides::OUTPUT_MODE_GATES, tides::RANGE_CONTROL,
        hz / SR * BLOCK, clampf(slope * 0.5f + 0.5f, 0.01f, 0.99f), shape, smooth * 0.5f + 0.5f, 1.0f,
        f1, NULL, out + BLOCK - 1, 1);
#else
    tides_[k].Render(rm, tides::OUTPUT_MODE_GATES, tides::RANGE_CONTROL,
        hz / SR, clampf(slope * 0.5f + 0.5f, 0.01f, 0.99f), shape, smooth * 0.5f + 0.5f, 1.0f,
        flags, NULL, out, BLOCK);
#endif
    tides_raw_ = out[BLOCK - 1].channel[0];
    float raw = out[BLOCK - 1].channel[0];
    float u = clampf(mode == 1 ? raw / 4.5f * 0.5f + 0.5f : raw / TIDES_AD_MAX, 0.0f, 1.0f);
    if (PI(slot, 7, 0) == 1) u = 1.0f - u;   // INVERT
    o[1] = u;                    // TIDE+ unipolar
    o[0] = u * 2.0f - 1.0f;      // TIDES bipolar
#ifndef RACK_LITE
  } else if (id == M_MARBLES) {
    // RATE SPREAD BIAS STEPS | DEJA VU LENGTH JITTER CLOCK
    static const int lengths[] = { 1, 2, 3, 4, 5, 6, 8, 16 };
    static const float divs[] = { 0, 1, 2, 4 };
    int clock = PI(slot, 7, 0);
    float dv = P(slot, 4, 0);
    marbles::TGenerator& t = marbles_t_[k];
    t.set_model((marbles::TGeneratorModel)PI(slot, 9, 0));
    t.set_range(marbles::T_GENERATOR_RANGE_1X);
    t.set_rate((P(slot, 0, 0) - 0.5f) * 72.0f);
    t.set_bias(P(slot, 2, 0)); t.set_jitter(P(slot, 6, 0));
    t.set_deja_vu(dv); t.set_length(lengths[PI(slot, 5, 0)]);
    t.set_pulse_width_mean(0.5f + P(slot, 11, 0) * 0.45f); t.set_pulse_width_std(0.0f);
    float rb[BLOCK * 4]; bool gates[BLOCK * 2]; float volts[BLOCK * 4];
    marbles::Ramps ramps; ramps.master = rb; ramps.external = rb + BLOCK; ramps.slave[0] = rb + BLOCK * 2; ramps.slave[1] = rb + BLOCK * 3;
    GateFlags ext[BLOCK];
    bool ext_gate = clock ? (fmodf(CLK(), divs[clock]) / divs[clock]) < 0.5f : false;
    gate_run(mod_prev_gate_[k], ext_gate, ext);
    t.Process(clock != 0, ext, ramps, gates, BLOCK);
    marbles::GroupSettings x, y;
    x.control_mode = marbles::CONTROL_MODE_IDENTICAL; x.voltage_range = (marbles::VoltageRange)PI(slot, 10, 0);
    x.register_mode = false; x.register_value = 0.0f;
    x.spread = P(slot, 1, 0); x.bias = P(slot, 2, 0); x.steps = P(slot, 3, 0); x.deja_vu = dv;
    x.scale_index = PI(slot, 8, 0); x.length = lengths[PI(slot, 5, 0)]; x.ratio.p = 1; x.ratio.q = 1;
    y = x; y.deja_vu = 0.0f; y.length = 1;
    marbles_xy_[k].Process(marbles::CLOCK_SOURCE_INTERNAL_T1_T2_T3, x, y, ext, ramps, volts, BLOCK);
    o[0] = volts[(BLOCK - 1) * 4 + 0];            // X1 in volts, 0..2 V: 1.0 = one octave on PITCH
    bool tg = gates[(BLOCK - 1) * 2];
    marbles_t_env_[k] = tg ? 1.0f : marbles_t_env_[k] * 0.9f;
    o[1] = marbles_t_env_[k];
#endif
  } else if (id == M_GRIDS) {
    // X Y FILL OUT | CHAOS

    int step = CLK_I() & 31;
    float* env = grids_env_[k];
    {
      static int last[2] = { -1, -1 };
      if (step != last[k]) {
        last[k] = step;
        uint8_t xx = (uint8_t)(P(slot, 0, 0) * 255.0f), yy = (uint8_t)(P(slot, 1, 0) * 255.0f);
        uint8_t density = (uint8_t)(P(slot, 2, 0) * 255.0f), chaos = (uint8_t)(P(slot, 4, 0) * 255.0f);
        int out = PI(slot, 3, 0);
        bool hit = false, accent = false;
        for (int inst = 0; inst < 3; ++inst) {
          if (out < 3 && inst != out) continue;
          int level = grids_level(slot, inst, step);
          level += (int)((randf() * 255.0f) * chaos / 255.0f / 4.0f);
          if (level > 255) level = 255;
          if (level > (255 - density)) { hit = true; if (level > 192) accent = true; }
        }
        if (hit) { env[0] = 1.0f; if (accent) env[1] = 1.0f; }
        grids_gate_ = hit;
      }
    }
    o[0] = env[0]; o[1] = env[1];
    float gd = P(slot, 5, 0), gk = gd == 0.0f ? 0.993f : 1.0f - 0.007f * powf(2.0f, -gd * 3.0f);   // DECAY: ~70 ms at 0
    env[0] *= gk; env[1] *= gk;
  } else {
    o[0] = o[1] = 0.0f;
  }
}

static void run_lfos() {
  static const float shapes_div[] = { 0, 1, 2, 4, 8, 16, 32 };   // OFF 1/16 1/8 1/4 1/2 1BAR 2BARS
  bool any = any_gate_;
  bool rising = any && !lfo_any_gate_prev_;
  for (int g = 0; g < 2; ++g) { bool hi = ext_cur_[6 + g] > 0.5f; gate_rise_[g] = hi && !gate_prev_[g]; gate_prev_[g] = hi; }
  lfo_any_gate_prev_ = any;
  if (rising) lfo_since_gate_ = 0.0f; else lfo_since_gate_ += BLOCK / SR;
  for (int l = 0; l < 3; ++l) {
    // LFO params 12 + l*4: FADE, PHASE, POLARITY (BI/UNI), ONE SHOT
    float fade = P(S_LFO, 12 + l * 4, 0), phase = P(S_LFO, 13 + l * 4, 0);
    bool uni = PI(S_LFO, 14 + l * 4, 0) == 1, one = PI(S_LFO, 15 + l * 4, 0) == 1;
    int shape = PI(S_LFO, l * 4 + 0, 0);
    float rate = P(S_LFO, l * 4 + 1, 0);
    int sync = PI(S_LFO, l * 4 + 2, 0);
    int rt = PI(S_LFO, l * 4 + 3, 0);           // 0 OFF, 1 KEY, 2 GATE 1, 3 GATE 2
    bool retrig = rt == 1, grt = rt >= 2 && rt <= 3 && gate_rise_[rt - 2];
    float ph;
    if (sync > 0) {
      ph = fmodf(CLK(), shapes_div[sync]) / shapes_div[sync];
    } else {
      float hz = 0.03f * powf(2.0f, rate * 10.0f);     // 0.03 .. 30 Hz
      if (one && (rising || grt)) { lfo_phase_[l] = 0.0f; lfo_done_[l] = false; }
      if (!(one && lfo_done_[l])) lfo_phase_[l] += hz * BLOCK / SR;
      if ((retrig && rising) || grt) lfo_phase_[l] = 0.0f;
      if (one && lfo_phase_[l] >= 1.0f) { lfo_done_[l] = true; lfo_phase_[l] = 0.9999f; }
      lfo_phase_[l] -= floorf(lfo_phase_[l]);
      ph = lfo_phase_[l];
    }
    if (phase != 0.0f) { ph += phase; ph -= floorf(ph); }
    bool wrapped = ph < lfo_sh_prev_[l];
    lfo_sh_prev_[l] = ph;
    if (wrapped) lfo_sh_[l] = randf() * 2.0f - 1.0f;
    float v;
    switch (shape) {
      case 0: v = sinf(ph * 6.2831853f); break;
      case 1: v = ph < 0.5f ? ph * 4.0f - 1.0f : 3.0f - ph * 4.0f; break;
      case 2: v = 1.0f - ph * 2.0f; break;
      case 3: v = ph < 0.5f ? 1.0f : -1.0f; break;
      case 4: v = lfo_sh_[l]; break;
      default: v = lfo_raw_[l] + (lfo_sh_[l] - lfo_raw_[l]) * B2(0.05f, 0.0975f); break;
    }
    lfo_raw_[l] = v;
    if (uni) v = v * 0.5f + 0.5f;
    if (fade > 0.001f) v *= fminf(1.0f, lfo_since_gate_ / stage_secs(fade) * 0.5f);
    lfo_val_[l] = v;
  }
}

// ------------------------------------------------------------------ OSC: a plain oscillator per voice, mixed with the source
// Its parameters ride on AMP's spare ones (24-30), so presets, the matrix and the monitor reach them as AMP's:
//   24 WAVE (SINE TRI SAW SQUARE PULSE NOISE)  25 OCTAVE (-3..2)  26 SEMI (-12..12)  27 FINE (-1..1 semitone)
//   28 PW (0.05-0.95)  29 OSC LVL (0: off, the default)  30 MAIN LVL (the source's level, 1 the default)
// With OSC LVL at 0 and MAIN LVL at 1 a preset sounds exactly as before.
enum { OSC_WAVE = 24, OSC_OCT, OSC_SEMI, OSC_FINE, OSC_PW, OSC_LVL, OSC_MAIN, OSC_AUX };   // OSC_AUX: Plaits' AUX into the mix (0 off)
static float osc_ph_[MAXV];
static uint32_t osc_rng_[MAXV];
static void flt_defaults() {
#ifdef RACK_FM1   // the always-on filter starts open (cutoff at the top: transparent) and its SWEEP centred, -1..+1
  base_[S_GLO][FLT_P0 + 1] = 1.0f;
  meta_put(S_GLO, FLT_SWEEP, -1.0f, 1.0f, 1.0f);
#endif
}
static void osc_defaults() {
  static const float LO[8] = {0, -3, -12, -1, 0.05f, 0, 0, 0}, HI[8] = {5, 2, 12, 1, 0.95f, 1, 1, 1};
  for (int k = 0; k < 8; ++k) meta_put(S_AMP, OSC_WAVE + k, LO[k], HI[k], 1.0f);
  base_[S_AMP][OSC_PW] = 0.5f; base_[S_AMP][OSC_MAIN] = 1.0f;
}
static inline float osc_blep(float t, float dt) {   // PolyBLEP: the step's corner rounded off over one sample
  if (t < dt) { t /= dt; return t + t - t * t - 1.0f; }
  if (t > 1.0f - dt) { t = (t - 1.0f) / dt; return t * t + t + t + 1.0f; }
  return 0.0f;
}
static void osc_mix(int i, const VoiceState& v, float note, float* buf, float* aux, bool stereo, const float* paux = nullptr, int nb = BLOCK) {   // (2.51: nb = BLOCK / 2 for a voice at 24 kHz)
  float lvl = P(S_AMP, OSC_LVL, &v), main = P(S_AMP, OSC_MAIN, &v);
  if (main < 0.9999f) for (int n = 0; n < nb; ++n) { buf[n] *= main; if (stereo) aux[n] *= main; }
  float al = paux ? P(S_AMP, OSC_AUX, &v) : 0.0f;   // Plaits' AUX output, mixed in on its own level
  if (al > 0.0001f) for (int n = 0; n < nb; ++n) { buf[n] += paux[n] * al; if (stereo) aux[n] += paux[n] * al; }
  if (lvl <= 0.0001f) return;
  int wave = PI(S_AMP, OSC_WAVE, &v);
  float on = note + floorf(P(S_AMP, OSC_OCT, &v) + 0.5f) * 12.0f + floorf(P(S_AMP, OSC_SEMI, &v) + 0.5f) + P(S_AMP, OSC_FINE, &v);
  float dt = clampf(440.0f * SemitonesToRatio(on - 69.0f) / (nb == BLOCK ? SR : SR * 0.5f), 0.00001f, 0.45f);
  float pw = wave == 3 ? 0.5f : P(S_AMP, OSC_PW, &v), ph = osc_ph_[i], g = lvl * 0.5f;
  uint32_t r = osc_rng_[i] ? osc_rng_[i] : 0x9E3779B9u + (uint32_t)i;
  for (int n = 0; n < nb; ++n) {
    float s;
    switch (wave) {
      case 0: { float y = ph < 0.5f ? 16.0f * ph * (0.5f - ph) : -16.0f * (ph - 0.5f) * (1.0f - ph);
                s = 0.225f * (y * fabsf(y) - y) + y; break; }                        // sine (Bhaskara, refined)
      case 1: s = ph < 0.5f ? 4.0f * ph - 1.0f : 3.0f - 4.0f * ph; break;              // triangle
      case 2: s = 2.0f * ph - 1.0f - osc_blep(ph, dt); break;                          // saw
      case 5: r ^= r << 13; r ^= r >> 17; r ^= r << 5; s = (float)(int32_t)r * (1.0f / 2147483648.0f); break;   // noise
      default: { float q = ph + 1.0f - pw; q -= floorf(q);                            // square, pulse
                 s = (ph < pw ? 1.0f : -1.0f) + osc_blep(ph, dt) - osc_blep(q, dt); }
    }
    ph += dt; if (ph >= 1.0f) ph -= 1.0f;
    buf[n] += s * g;
    if (stereo) aux[n] += s * g;
  }
  osc_ph_[i] = ph; osc_rng_[i] = r;
}

// ------------------------------------------------------------------ voice render
// each core's own scratch (RACK_FM1's second core renders some voices: render_voice(.., core 1))
static float vbuf_c_[2][BLOCK], vaux_c_[2][BLOCK];
static float paux_c_[2][BLOCK];   // Plaits' AUX output, for OSC's mixer (AUX LVL)

#ifdef RACK_FM1
// One shared Rings (the FM-1, 8 Nov 2026), as on the hardware module: every voice feeds its source, enveloped by AMP,
// into one Rings, which plays RINGS_POLY notes itself (each note strums its next resonator). Rings costs about one
// voice's worth whatever the number of voices, and its memory is taken once. The heavy models (MODAL, SYMPATH,
// SYM QNT: 55-58 % of a core for one voice, measured) play as STRING here; the menus only offer STRING, FM VOICE and
// STR+VERB. Rings' parameters follow the last note struck (their per-voice modulation becomes that voice's).
static float rings_in_[2][BLOCK];          // each core's voices' excitation
// Rings and the reverb run a block (0.5 ms) behind on the FM-1, on the first core while the second renders the voices
// (12 Nov 2026: with them after the voices, the second core saved Rings presets almost nothing, bench 6): Rings rings
// last block's excitation, the reverb last block's input
static float rings_ex_[BLOCK];             // last block's excitation (both cores)
static float rv_in_l_[BLOCK], rv_in_r_[BLOCK], rv_wet_l_[BLOCK], rv_wet_r_[BLOCK];
static int rv_early_ = -1;                 // the slot whose reverb runs a block behind (-1: none)
// 2.43 (core split): the reverb's wet job (the block behind's input -> the next block's wet signal) goes to the second core at the reverb's slot and is joined at the
// block's end, beside the first core's rest of the chain and the master (it was the first core's early work, in the second core's idle time before). The same samples.
static uint8_t rv_post_ = 0;               // this block: the job goes out at the slot
static uint8_t rv_out_ = 0;                // a reverb job is out on the second core
static uint8_t rv_out_was_ = 0;            // 2.46: this block's reverb job went to the second core (rv_out_ is cleared at the join)
static uint8_t rv_post_opt_ = LEARN_DEFAULT;   // 2.47: off unless RACK_LEARNER; run-time switch (the benchmark's A/B: 0 = the first core's early work, as 2.42)
static float rings_dry_g_ = 1.0f;          // what the voices keep of their dry signal (1 - MIX)
static int rings_last_ = 0;                // the voice struck last: Rings' parameters are read with it
static float rings_note_ = 60.0f;
static int rings_fm1_model(int m) { return m == 0 || m == 1 || m == 4 ? 2 : m; }   // MODAL SYMPATH SYM QNT: STRING
#endif

#ifdef RACK_WITH_GRAIN
// ------------------------------------------------------------------ GRAIN
// SRC parameters (all 0..1 here; the menus' ranges come later):
//   0 SIZE     grain length, 10 ms .. 1 s
//   1 DENSITY  grains a second, 0.25 .. 1000 (as many play as GRAINS allows)
//   2 POSITION where in the buffer, 0 .. 1
//   3 SPEED    how POSITION travels: 0.5 still, 0 back and 1 forward at twice real time
//   4 JITTER   randomness of each grain's start time and place
//   5 DETUNE   each grain off pitch by up to a semitone
//   6 PAN RND  each grain's random place in the stereo field
//   7 LEVEL
//   8 OCTAVE   -2 .. +2 octaves (0.5: none)    9 FINE  -1 .. +1 semitone (0.5: none)
//  10 GRAINS   the most a voice plays, 1 .. grain::kMaxGrains
//  11 SHAPE    window: 0 smooth (parabolic), 1 flat-topped
//  12 REVERSE  the share of grains played backwards
// The buffer's root is C4 (note 60): the key sets each grain's playback rate from it.
static void grain_fill_test() {
  // until capture exists: a deterministic test recording, so the grains have something to play (a slow sequence of
  // saw chords with decays, and a little noise), the buffer's length. Cheap enough for a module load on the FM-1:
  // the pitches are worked out once a chord, the decay is a multiply
  uint32_t r = 0x9E3779B9u;
  static const float roots[8] = { 48, 55, 51, 58, 53, 60, 50, 57 };
  float ph[3] = { 0, 0, 0 }, inc[3] = { 0, 0, 0 }, env = 0.0f;
  const float decay = expf(-1.6f / GRAIN_RATE);
  const int seg = GRAIN_LEN / 8;
  for (int n = 0; n < GRAIN_LEN; ++n) {
    if (n % seg == 0) {
      int k = n / seg; env = 1.0f;
      for (int j = 0; j < 3; ++j)
        inc[j] = 440.0f * exp2f((roots[k] + (j == 1 ? 7.02f : j == 2 ? 12.05f : 0.0f) - 69.0f) / 12.0f) / GRAIN_RATE;
    }
    float x = 0.0f;
    for (int j = 0; j < 3; ++j) { ph[j] += inc[j]; if (ph[j] >= 1.0f) ph[j] -= 1.0f; x += ph[j] * 2.0f - 1.0f; }
    r = r * 1664525u + 1013904223u;
    x = x * 0.25f * env + ((float)(r >> 9) / 8388608.0f - 1.0f) * 0.03f;
    env *= decay;
    grain_buf_[n] = grain::mulaw_encode(x);
  }
  grain_filled_ = true;
}

// not inlined: in render_voice, -O2 unrolled it to 8 KB of code (FM-1 build, 14 Nov 2026)
__attribute__((noinline)) static void render_grain(int i, VoiceState& v, float note, float* out_l, float* out_r) {
  grain::Voice& gv = grain_v_[i];
  const float* const ml = grain::kMuLaw;
  const uint8_t* const buf = grain_buf_;
  const float len = (float)GRAIN_LEN;
  float size_s = 0.01f * powf(100.0f, P(S_SRC, 0, &v));
  float rate = 0.25f * powf(4000.0f, P(S_SRC, 1, &v));
  float pos = P(S_SRC, 2, &v), speed = (P(S_SRC, 3, &v) - 0.5f) * 4.0f;
  float jit = P(S_SRC, 4, &v), det = P(S_SRC, 5, &v), pan = P(S_SRC, 6, &v), lvl = P(S_SRC, 7, &v);
  float oct = floorf((P(S_SRC, 8, &v) - 0.5f) * 4.0f + 0.5f), fine = (P(S_SRC, 9, &v) - 0.5f) * 2.0f;
  int maxg = 1 + (int)(P(S_SRC, 10, &v) * (grain::kMaxGrains - 1) + 0.5f);
  float shape = P(S_SRC, 11, &v), rev = P(S_SRC, 12, &v);
  if (v.retrig) { gv.n = 0; gv.wait = 0.0f; gv.scan = 0.0f; gv.rng = 0x2545F491u ^ ((uint32_t)i * 0x9E3779B9u) ^ (uint32_t)(note * 256.0f); }
  // POSITION travels with SPEED (1.0: real time), wrapping round the buffer
  gv.scan += speed * (float)BLOCK * (GRAIN_RATE / SR) / len;
  gv.scan -= floorf(gv.scan);
  float overlap = rate * size_s; if (overlap > (float)maxg) overlap = (float)maxg; if (overlap < 1.0f) overlap = 1.0f;
  float norm = lvl / sqrtf(overlap);
  float base_inc = exp2f((note + oct * 12.0f + fine - 60.0f) / 12.0f) * (GRAIN_RATE / SR);
  float frames = size_s * SR;
  // new grains due this block (at its start: a grain's start is quantised to the block, 1 ms)
  gv.wait -= (float)BLOCK;
  while (gv.wait <= 0.0f) {
    gv.wait += SR / rate * (1.0f + (grain::rnd(gv.rng) * 2.0f - 1.0f) * jit);
    if (gv.wait < 1.0f) gv.wait = 1.0f;
    if (gv.n >= maxg) continue;
    grain::Grain& g = gv.g[gv.n++];
    float p = pos + gv.scan + (grain::rnd(gv.rng) * 2.0f - 1.0f) * jit * 0.1f;   // JITTER also spreads the start: up to 10 %
    p -= floorf(p);
    g.pos = p * len;
    float d = det > 0.0f ? (grain::rnd(gv.rng) * 2.0f - 1.0f) * det : 0.0f;
    g.inc = base_inc * (d != 0.0f ? exp2f(d / 12.0f) : 1.0f);
    if (rev > 0.0f && grain::rnd(gv.rng) < rev) g.inc = -g.inc;
    g.w = 0.0f; g.winc = 1.0f / frames;
    float pp = 0.5f + (grain::rnd(gv.rng) - 0.5f) * pan;          // 0 left .. 1 right
    g.gl = norm * (1.0f - pp) * 1.4142f; g.gr = norm * pp * 1.4142f;
  }
  for (int n = 0; n < BLOCK; ++n) { out_l[n] = 0.0f; out_r[n] = 0.0f; }
  // play every grain over the block; a finished one is replaced by the last
  for (int k = 0; k < gv.n; ) {
    grain::Grain& g = gv.g[k];
    float gp = g.pos, w = g.w;
    const float inc = g.inc, winc = g.winc, gl = g.gl, gr = g.gr;
    int m = BLOCK; bool done = false;
    float left = (1.0f - w) / winc; if (left < (float)m) { m = (int)left; done = true; if (m < 0) m = 0; }
    for (int n = 0; n < m; ++n) {
      int ip = (int)gp; float fr = gp - (float)ip;
      int ip1 = ip + 1; if (ip1 >= GRAIN_LEN) ip1 = 0;
      float s = ml[buf[ip]]; s += (ml[buf[ip1]] - s) * fr;
      float e = 4.0f * w * (1.0f - w);                  // smooth
      float t = (w < 0.5f ? w : 1.0f - w) * 8.0f; if (t > 1.0f) t = 1.0f;   // flat-topped
      e += (t - e) * shape;
      s *= e;
      out_l[n] += s * gl; out_r[n] += s * gr;
      w += winc; gp += inc;
      if (gp >= len) gp -= len; else if (gp < 0.0f) gp += len;
    }
    if (done) { gv.g[k] = gv.g[--gv.n]; continue; }
    g.pos = gp; g.w = w; ++k;
  }
}
#endif   // RACK_WITH_GRAIN

static void render_voice(int i, float* mix_l, float* mix_r, int core = 0) {
  float* const vbuf_ = vbuf_c_[core];
  float* const vaux_ = vaux_c_[core];
  VoiceState& v = vs_[i];
  if (!v.active && v.stage == 0) { v.gl0 = v.gr0 = 0.0f; return; }
  run_env(v);

  // glide (mono only)
  float glide = P(S_AMP, 5, &v);
  if (nvoices_ == 1 && glide > 0.001f) v.cur_note += (v.note - v.cur_note) * (1.0f - powf(glide, 0.08f) * 0.995f);
  else if (v.stage != 7) v.cur_note = v.note;   // a fading stolen voice keeps its old pitch
  int ti = (int)(v.cur_note + 0.5f); ti = ti < 0 ? 0 : ti > 127 ? 127 : ti;
  float vint = 0.0f;
  if (vintage_ > 0.0f) {   // each voice its own small tuning error, a slow drift, and each note a little of its own
    vdrift_[i] += (randf() * 2.0f - 1.0f) * B2(0.01f, 0.014137f); vdrift_[i] *= B2(0.999f, 0.998001f);   // (2.51: two blocks of 48 in one: the same spread, the same time)
    vint = vintage_ * (card_[i] * 0.06f + clampf(vdrift_[i], -1.0f, 1.0f) * 0.05f + v.rnd * 0.02f);
  }
  float note = v.cur_note + tune_[ti] + bend_ + vint + mod_sum(-1, 0, &v) * 12.0f;
  float penv = P(S_AMP, 21, &v); if (penv != 0.0f) note += v.menv * penv * 24.0f;   // PITCH ENV: the mod env bends the pitch

  // ---- SRC
  int src = mod_id_[S_SRC];
  const float* paux = nullptr;
  bool hr = false;   // 2.51 (QB_VHALF): this voice is rendered at 24 kHz (decided in its source's branch, where its pitch and its rate and bit settings are known)
  int NB = BLOCK;    // the samples of this voice's block: BLOCK, or BLOCK / 2 at 24 kHz
#ifndef RACK_NO_PLAITS
  if (src == M_PLAITS) {
    plaits::Patch p; plaits::Modulations m;
    memset(&p, 0, sizeof(p)); memset(&m, 0, sizeof(m));
    p.engine = PI(S_SRC, 0, &v);
    p.note = note; p.harmonics = P(S_SRC, 1, &v); p.timbre = P(S_SRC, 2, &v); p.morph = P(S_SRC, 3, &v);
    // page 3-4: OCTAVE, FINE, and how far the internal decay envelope moves TIMBRE, MORPH and pitch (as Plaits' attenuverters do with TRIG patched)
    float oct = P(S_SRC, 8, &v), fine = P(S_SRC, 9, &v); if (oct != 0.0f || fine != 0.0f) p.note += floorf(oct + 0.5f) * 12.0f + fine;
    p.timbre_modulation_amount = P(S_SRC, 10, &v); p.morph_modulation_amount = P(S_SRC, 11, &v);
    p.frequency_modulation_amount = P(S_SRC, 12, &v);
    float aux = P(S_SRC, 13, &v);
    bool lpg = PI(S_SRC, 4, &v) == 1;
    p.decay = P(S_SRC, 5, &v); p.lpg_colour = P(S_SRC, 6, &v);
    m.trigger_patched = true;
    m.level_patched = !lpg; m.level = 0.4f + 0.6f * v.vel;
    plaits::Voice::Frame fr[BLOCK];
    // two calls of 12 (Plaits' kBlockSize): its envelopes, LPG and trigger delay step once a call and are timed for
    // 12 frames (one call of 24, tried on the FM-1 in update 18, halved them and wasn't faster: benchmark 5)
    for (int h = 0; h < BLOCK / 12; ++h) {
      m.trigger = (v.retrig && h == 0) || !v.gate ? 0.0f : 1.0f;   // gate level; a retrigger drops it for 12 frames
      plaits_[i].Render(p, m, fr + h * 12, 12);
    }
    float lvl = P(S_SRC, 7, &v);
    if (aux > 0.0f) for (int n = 0; n < BLOCK; ++n) vbuf_[n] = (fr[n].out * (1.0f - aux) + fr[n].aux * aux) / 32768.0f * lvl;
    else for (int n = 0; n < BLOCK; ++n) vbuf_[n] = fr[n].out / 32768.0f * lvl;
    if (P(S_AMP, OSC_AUX, &v) > 0.0001f) { for (int n = 0; n < BLOCK; ++n) paux_c_[core][n] = fr[n].aux / 32768.0f * lvl; paux = paux_c_[core]; }
  } else
#endif
  if (src == M_BRAIDS) {
    braids::MacroOscillator& b = braids_[i];
    b.set_shape((braids::MacroOscillatorShape)list_norm(M_BRAIDS, PI(S_SRC, 0, &v)));
    v.drift += (randf() * 2.0f - 1.0f) * B2(0.02f, 0.02821f); v.drift *= B2(0.995f, 0.990025f);
    float n2 = note + v.drift * P(S_SRC, 3, &v) * 0.6f;
    // page 3-4: OCTAVE, FINE, and the internal AD envelope (as Braids' |\ settings) on TIMBRE, COLOR, pitch and level
    run_benv(v);
    float oct = P(S_SRC, 8, &v), fine = P(S_SRC, 9, &v), et = P(S_SRC, 12, &v), ec = P(S_SRC, 13, &v), ep = P(S_SRC, 14, &v);
    if (oct != 0.0f || fine != 0.0f || ep != 0.0f) n2 += floorf(oct + 0.5f) * 12.0f + fine + v.benv * ep * 24.0f;
    static const int bits_tab[] = { 2, 3, 4, 6, 8, 12, 16 };
    static const int rate_div[] = { 12, 6, 3, 2, 1, 1 };
    int bits = bits_tab[PI(S_SRC, 4, &v)], div = rate_div[PI(S_SRC, 5, &v)];
#ifdef RACK_FM1
    // 2.51 QB_VHALF: at 24 kHz when the shape keeps its sound, nothing follows that needs 48 kHz (Rings), the note is within Braids' range two octaves up, and the sample-rate
    // reducer's hold is a whole number of 24 kHz samples (not 3)
    if (Q_ON(QB_VHALF) && mod_id_[S_SHP] != M_RINGS && div != 3 && n2 + 24.0f <= 100.0f && vh_shape_ok(list_norm(M_BRAIDS, PI(S_SRC, 0, &v)), n2)) { hr = true; NB = BLOCK / 2; div = div > 1 ? div / 2 : 1; }
#endif
    b.set_pitch((int16_t)clampf((n2 + (hr ? 24.0f : 12.0f)) * 128.0f, 0, 16383));   // Braids is tuned for 96 kHz: run at 48 kHz it sounds an octave low, so it is asked for an octave up (two at 24 kHz)
    float tb = P(S_SRC, 1, &v), cl = P(S_SRC, 2, &v);
    if (et != 0.0f) tb = clampf(tb + v.benv * et, 0.0f, 1.0f);
    if (ec != 0.0f) cl = clampf(cl + v.benv * ec, 0.0f, 1.0f);
    b.set_parameters((int16_t)(tb * 32767), (int16_t)(cl * 32767));
    bool vca = PI(S_SRC, 15, &v) == 1;
    if (v.retrig) b.Strike();
    int16_t buf[BLOCK]; uint8_t sync[BLOCK]; memset(sync, 0, sizeof(sync));
    for (int h = 0; h < NB; h += 24) b.Render(sync + h, buf + h, NB - h < 24 ? NB - h : 24);   // Braids' largest call: 24
    float sign = P(S_SRC, 6, &v);
    int16_t held = buf[0];
    const float slvl = P(S_SRC, 7, &v);   // (2.38: once a block, not once a sample: the same value)
    if (bits == 16 && div == 1 && !(sign > 0.01f)) {   // the usual case (2.38): the samples as they are
      for (int n = 0; n < NB; ++n) vbuf_[n] = (buf[n] / 32768.0f) * slvl;
    } else
    for (int n = 0; n < NB; ++n) {
      if (n % div == 0) held = buf[n];
      int32_t s = held;
      if (bits < 16) { int sh = 16 - bits; s = (s >> sh) << sh; }
      float f = s / 32768.0f;
      if (sign > 0.01f) f = f * (1.0f - sign) + sign * f * fabsf(f) * 1.6f;
      vbuf_[n] = f * slvl;
    }
    if (vca) for (int n = 0; n < NB; ++n) vbuf_[n] *= v.benv;
#ifdef HAVE_WAVE
  } else if (src == M_WAVE) {   // 2.48: BANK SCAN X MORPH Y DRIFT | BITS RATE SIGN LEVEL | OCTAVE FINE AD ATK AD DEC | AD>X AD>Y AD>PTCH AD VCA | LOWPASS QUANT
    rackwave::Osc& w = wave_[i];
    v.drift += (randf() * 2.0f - 1.0f) * B2(0.02f, 0.02821f); v.drift *= B2(0.995f, 0.990025f);
    float n2 = note + v.drift * P(S_SRC, 3, &v) * 0.6f;
    run_benv(v);
    float oct = P(S_SRC, 8, &v), fine = P(S_SRC, 9, &v), ex = P(S_SRC, 12, &v), ey = P(S_SRC, 13, &v), ep = P(S_SRC, 14, &v);
    if (oct != 0.0f || fine != 0.0f || ep != 0.0f) n2 += floorf(oct + 0.5f) * 12.0f + fine + v.benv * ep * 24.0f;
    float sx = P(S_SRC, 1, &v), sy = P(S_SRC, 2, &v), bank = P(S_SRC, 0, &v);
    if (ex != 0.0f) sx += v.benv * ex;
    if (ey != 0.0f) sy += v.benv * ey;
    sx = clampf(sx, 0.0f, 1.0f); sy = clampf(sy, 0.0f, 1.0f); bank = clampf(bank, 0.0f, 1.0f);
    if (v.retrig) w.Strike();
    static const int bits_tab[] = { 2, 3, 4, 6, 8, 12, 16 };
    static const int rate_div[] = { 12, 6, 3, 2, 1, 1 };
    int bits = bits_tab[PI(S_SRC, 4, &v)], div = rate_div[PI(S_SRC, 5, &v)];
#ifdef RACK_FM1
    if (Q_ON(QB_VHALF) && mod_id_[S_SHP] != M_RINGS && div != 3 && n2 + 24.0f <= 100.0f) { hr = true; NB = BLOCK / 2; div = div > 1 ? div / 2 : 1; }   // 2.51: at 24 kHz (the note, 2 x f0, still within the table's range)
#endif
    float f0 = 0.0091666667f * exp2f((clampf(n2, -20.0f, 130.0f) - 69.0f) * (1.0f / 12.0f));
    f0 = clampf(f0, 0.00002f, 0.45f);
    float wb[BLOCK];
    w.Render(hr ? f0 * 2.0f : f0, sx, sy, bank, PI(S_SRC, 17, &v) == 1, P(S_SRC, 16, &v), wb, NB);
    float sign = P(S_SRC, 6, &v);
    const float slvl = P(S_SRC, 7, &v) * WAVE_GAIN;
    if (bits == 16 && div == 1 && !(sign > 0.01f)) {
      for (int n = 0; n < NB; ++n) vbuf_[n] = wb[n] * slvl;
    } else {
      int16_t held = 0;
      for (int n = 0; n < NB; ++n) {
        if (n % div == 0) { float c = clampf(wb[n] * WAVE_GAIN, -1.0f, 1.0f); held = (int16_t)(c * 32767.0f); }
        int32_t sm = held;
        if (bits < 16) { int sh = 16 - bits; sm = (sm >> sh) << sh; }
        float f = sm / 32768.0f;
        if (sign > 0.01f) f = f * (1.0f - sign) + sign * f * fabsf(f) * 1.6f;
        vbuf_[n] = f * P(S_SRC, 7, &v);
      }
    }
    if (PI(S_SRC, 15, &v) == 1) for (int n = 0; n < NB; ++n) vbuf_[n] *= v.benv;
#endif
#ifdef RACK_WITH_GRAIN
  } else if (src == M_GRAIN) {
    render_grain(i, v, note, vbuf_, vaux_);
#endif
#ifndef RACK_LITE
  } else if (src == M_ELEMENTS) {
    elements::Patch* ep = elements_[i].mutable_patch();
    ep->exciter_bow_level = P(S_SRC, 0, &v); ep->exciter_blow_level = P(S_SRC, 1, &v);
    ep->exciter_strike_level = P(S_SRC, 2, &v); ep->exciter_envelope_shape = P(S_SRC, 3, &v);
    ep->resonator_geometry = P(S_SRC, 4, &v); ep->resonator_brightness = P(S_SRC, 5, &v);
    ep->resonator_damping = P(S_SRC, 6, &v); ep->resonator_position = P(S_SRC, 7, &v);
    ep->exciter_blow_meta = P(S_SRC, 8, &v); ep->exciter_strike_meta = P(S_SRC, 9, &v);
    ep->exciter_bow_timbre = P(S_SRC, 10, &v); ep->space = P(S_SRC, 11, &v) * 2.0f;
    ep->exciter_blow_timbre = 0.5f + P(S_SRC, 14, &v) * 0.5f;
    ep->exciter_strike_timbre = clampf(ep->resonator_brightness + P(S_SRC, 15, &v), 0.0f, 1.0f);
    ep->exciter_signature = 0.0f; ep->resonator_modulation_frequency = 0.0f; ep->resonator_modulation_offset = 0.0f;
    ep->reverb_diffusion = 0.625f; ep->reverb_lp = 0.7f; ep->modulation_frequency = 0.0f;
    elements::PerformanceState ps;
    float eoct = P(S_SRC, 12, &v), efine = P(S_SRC, 13, &v);
    ps.gate = v.gate; ps.note = (eoct != 0.0f || efine != 0.0f ? note + floorf(eoct + 0.5f) * 12.0f + efine : note) - 7.02f;   // Elements runs at 32 kHz natively
    ps.modulation = 0.0f; ps.strength = 0.4f + 0.6f * v.vel;
    float zero[12] = { 0 }, a[12], b2[12];
    for (int h = 0; h < BLOCK / 12; ++h) {
      elements_[i].Process(ps, zero, zero, a, b2, 12);
      for (int n = 0; n < 12; ++n) { vbuf_[h * 12 + n] = a[n] * 2.4f; vaux_[h * 12 + n] = b2[n] * 2.4f; }
    }
#endif
  } else {
    memset(vbuf_, 0, BLOCK * sizeof(float));
  }
#ifdef RACK_WITH_GRAIN
  bool stereo = src == M_ELEMENTS || src == M_GRAIN;
#else
  bool stereo = src == M_ELEMENTS;
#endif
  osc_mix(i, v, note, vbuf_, vaux_, stereo, paux, NB);   // OSC, the source's MAIN LVL and Plaits' AUX LVL
  if (!stereo) memcpy(vaux_, vbuf_, NB * sizeof(float));

  // ---- SHP
  int shp = mod_id_[S_SHP];
#ifdef RACK_FM1
  if (shp == M_RINGS) {   // shared Rings: this voice's excitation goes to it (after AMP's envelope), its dry part on
    float vel_amt = P(S_AMP, 4, &v), g = v.env * (1.0f - vel_amt + vel_amt * v.vel) * P(S_SHP, 5, &v) * 2.0f;
    if (v.retrig) { if (rings_nqn_[core] < 8) rings_nq_[core][rings_nqn_[core]++] = (uint8_t)clampf(note + 0.5f, 0.0f, 127.0f); rings_nl_[core] = i; }
    for (int n = 0; n < BLOCK; ++n) { rings_in_[core][n] += vbuf_[n] * g; vbuf_[n] *= rings_dry_g_; vaux_[n] *= rings_dry_g_; }
  } else
#endif
  if (shp == M_RINGS) {
    rings::Part& r = rings_[i];
    int rmodel = PI(S_SHP, 0, &v);
#ifdef RACK_FM1
    if (rmodel == 5 && !rings_rev_) rmodel = 2;   // STR+VERB without its buffer (fm1_fit found it unreachable): STRING
#endif
    r.set_model((rings::ResonatorModel)rmodel);
    rings::Patch rp; rp.structure = P(S_SHP, 1, &v); rp.brightness = P(S_SHP, 2, &v);
    rp.damping = P(S_SHP, 3, &v); rp.position = P(S_SHP, 4, &v);
    rings::PerformanceState ps;
    // page 3: TUNE, FINE, INT EXC (Rings' own pluck, so it rings with no source) and CHORD (the SYM QNT chord table)
    float rt = P(S_SHP, 8, &v), rf = P(S_SHP, 9, &v);
    ps.strum = v.retrig; ps.internal_exciter = PI(S_SHP, 10, &v) == 1; ps.internal_strum = false; ps.internal_note = false;
    ps.tonic = 0.0f; ps.note = rt != 0.0f || rf != 0.0f ? note + floorf(rt + 0.5f) + rf : note; ps.fm = 0.0f; ps.chord = PI(S_SHP, 11, &v);
    float excite = P(S_SHP, 5, &v) * 2.0f, mix = P(S_SHP, 6, &v), spread = P(S_SHP, 7, &v);
    float in[BLOCK], o1[BLOCK], o2[BLOCK];
    for (int n = 0; n < BLOCK; ++n) in[n] = vbuf_[n] * excite;
    r.Process(ps, rp, in, o1, o2, BLOCK);
    for (int n = 0; n < BLOCK; ++n) {
      float c = (o1[n] + o2[n]) * 0.5f;
      float l = c + (o1[n] - c) * spread, rr = c + (o2[n] - c) * spread;
      vbuf_[n] = vbuf_[n] * (1.0f - mix) + l * mix;
      vaux_[n] = vaux_[n] * (1.0f - mix) + rr * mix;
    }
#ifndef RACK_LITE
  } else if (shp == M_WARPS) {
    // ALGO TIMBRE CARRIER MOD IN | CAR LVL MOD LVL MIX
    warps::Modulator& w = warps_[i];
    warps::Parameters* wp = w.mutable_parameters();
    int mod_in = PI(S_SHP, 3, &v);                 // 0 OSC, 1 USB IN, 2 NOISE
    wp->modulation_algorithm = P(S_SHP, 0, &v);
    wp->modulation_parameter = P(S_SHP, 1, &v);
    wp->carrier_shape = mod_in == 0 ? 1 + PI(S_SHP, 2, &v) : 0;
    float ct = P(S_SHP, 7, &v);
    wp->note = (ct != 0.0f ? note + floorf(ct + 0.5f) : note) - 12.0f;   // Warps runs at 96 kHz natively; CAR TUNE
    wp->channel_drive[0] = P(S_SHP, 4, &v); wp->channel_drive[1] = P(S_SHP, 5, &v);
    wp->frequency_shift_pot = 0.5f; wp->frequency_shift_cv = 0.0f; wp->phase_shift = 0.0f;
    float mix = mod_in == 1 ? 0.0f : P(S_SHP, 6, &v);   // USB IN: no audio input in the browser, pass the source through
    warps::ShortFrame in[BLOCK], out[BLOCK];
    for (int n = 0; n < BLOCK; ++n) {
      float srcs = clampf(vbuf_[n], -1.0f, 1.0f);
      float other = mod_in == 2 ? (randf() * 2.0f - 1.0f) * 0.5f : 0.0f;   // USB IN is silent in the browser
      if (mod_in == 0) { in[n].l = 0; in[n].r = (int16_t)(srcs * 32767.0f); }
      else { in[n].l = (int16_t)(srcs * 32767.0f); in[n].r = (int16_t)(other * 32767.0f); }
    }
    w.Process(in, out, BLOCK);
    for (int n = 0; n < BLOCK; ++n) {
      float a = out[n].l / 32768.0f, b = out[n].r / 32768.0f;
      vbuf_[n] = vbuf_[n] * (1.0f - mix) + a * mix;
      vaux_[n] = vaux_[n] * (1.0f - mix) + b * mix;
    }
#endif
  }
  // ---- FILTER: always in the voice's chain (FM1 Phase 2 update 26). Its parameters sit on GLO's 8-23 (FLT_P0; the UI's FILTER
  // page), after the shaper and before AMP. "Open" (LP or LP24, the cutoff at the top, nothing else on) is transparent: the
  // filter is then skipped, and a wet level that moves a block at a time crossfades it in and out, so a sweep or a modulation
  // that takes it out of the open state does not click. A patch that leaves the filter open (the default) sounds as it did without one.
  if (FLT_ALWAYS || shp == M_FILTER) {
    // TYPE CUTOFF RESO DRIVE | ENV AMT KEY TRK VEL AMT ENV SRC | F ATK F DEC F SUS F REL | SAT AUDIO FM GAIN | SWEEP
    int type = PI(FLT_SLOT, FLT_P0 + 0, &v);
    float cutoff = P(FLT_SLOT, FLT_P0 + 1, &v);
    float env_amt = P(FLT_SLOT, FLT_P0 + 4, &v), ktrk = P(FLT_SLOT, FLT_P0 + 5, &v), velamt = P(FLT_SLOT, FLT_P0 + 6, &v);
    int esrc = PI(FLT_SLOT, FLT_P0 + 7, &v);
    float e = v.env;
    if (esrc == 1) { run_fenv(v); e = v.fenv; } else if (esrc == 2) e = v.menv;
    float semis = cutoff * 120.0f - 30.0f + env_amt * e * 60.0f + ktrk * (note - 60.0f);
    if (velamt != 0.0f) semis += velamt * v.vel * 48.0f;
    float reso = P(FLT_SLOT, FLT_P0 + 2, &v), drive = P(FLT_SLOT, FLT_P0 + 3, &v);
    int sat = PI(FLT_SLOT, FLT_P0 + 12, &v); float fm = P(FLT_SLOT, FLT_P0 + 13, &v), gdb = P(FLT_SLOT, FLT_P0 + 14, &v);
    // a "plain" filter (a low-pass with no resonance, drive, saturation, audio FM or gain) is transparent when its cutoff is above
    // the audio band: a low-pass at its highest is not (the SVF droops near Nyquist), so the filter fades out in step with the
    // cutoff over 14 semitones (9.6 to 21.6 kHz), and is skipped above that. The cutoff counts from 78 semitones (the top of that
    // range) at most, so a sweep down from an open filter starts to close it at once, not after the 13 semitones to the top
    // of the knob's travel. Any other filter (every factory preset's own) is filtered as it always was
    const bool plain = FLT_ALWAYS && (type == 0 || type == 3) && reso == 0.0f && drive == 0.0f && sat == 0 && fm == 0.0f && gdb == 0.0f;
    if (plain && semis > FLT_TOP_SEMIS) semis = FLT_TOP_SEMIS;
    // the player's SWEEP: octaves on top of everything above (the preset's cutoff, the envelope, the matrix and the knob layer),
    // a pitch-like (exponential) scale: -1 is FLT_SWEEP_SEMIS down, +1 that far up, 0 adds nothing
    float sweep = P(FLT_SLOT, FLT_SWEEP, &v);
    if (sweep != 0.0f) semis += sweep * FLT_SWEEP_SEMIS;
    float fraw = 440.0f * SemitonesToRatio(semis - 69.0f + 60.0f) / SR;
    float f = clampf(hr ? fraw * 2.0f : fraw, 0.0001f, 0.45f);   // (2.51: the same Hz at half the rate: twice the fraction of it)
    float q = 0.5f + reso * reso * 25.0f;
    float post = gdb != 0.0f ? powf(10.0f, gdb * 12.0f / 20.0f) : 1.0f;
    bool four = type == 3;
    float want = 1.0f;
    if (plain && fraw > 0.2f)
      want = fmaxf(0.0f, 1.0f - 12.0f * log2f(fraw * 5.0f) / 14.0f);
    float g1 = 1.0f + drive * 6.0f, norm1 = drive > 0.0f ? sqrtf(g1) : 1.0f;
    // DRIVE and GAIN ramp across the block from the last block's (a knob turned stepped the level, 11 Nov 2026)
    static float flt_g_[MAXV], flt_norm_[MAXV], flt_post_[MAXV], flt_wet_[MAXV];
    bool fresh = flt_g_[i] <= 0.0f || v.retrig;
    if (fresh) flt_wet_[i] = want;
    float wet0 = flt_wet_[i], wet1 = wet0 < want ? fminf(wet0 + FLT_WET_STEP, want) : fmaxf(wet0 - FLT_WET_STEP, want);
    flt_wet_[i] = wet1;
    if (fresh) { flt_g_[i] = g1; flt_norm_[i] = norm1; flt_post_[i] = post; }
    if (wet0 > 0.0f || wet1 > 0.0f) {
      if (wet0 <= 0.0f) { svf_[i].Init(); svf2_[i].Init(); }   // coming in from open: no old state
      svf_[i].set_f_q<FREQUENCY_FAST>(f, four ? 0.5f + reso * reso * 4.0f : q);
      if (four) svf2_[i].set_f_q<FREQUENCY_FAST>(f, 0.6f + reso * reso * 20.0f);
      float g = flt_g_[i], norm = flt_norm_[i], post1 = post;
      const float dgr = (g1 - g) * (1.0f / NB), dnr = (norm1 - norm) * (1.0f / NB), dpo = (post1 - flt_post_[i]) * (1.0f / NB);
      post = flt_post_[i];
      flt_g_[i] = g1; flt_norm_[i] = norm1; flt_post_[i] = post1;
      const bool xf = wet0 < 1.0f || wet1 < 1.0f;
      float w = wet0; const float dw = (wet1 - wet0) * (1.0f / NB);
      for (int n = 0; n < NB; ++n) {
        g += dgr; norm += dnr; post += dpo; w += dw;
        float in = (vbuf_[n] + vaux_[n]) * 0.5f, xg = in * g, x;
        switch (sat) {
          case 1: x = clampf(xg, -1.0f, 1.0f) / norm; break;                        // HARD
          case 2: x = sinf(clampf(xg, -4.0f, 4.0f) * 1.5707963f) / norm; break;      // FOLD
          case 3: x = (xg >= 0.0f ? TANHF(xg) : TANHF(xg * 0.6f) / 0.6f) / norm; break;   // ASYM
          default: x = TANHF(xg) / norm;                                             // SOFT (as before)
        }
        if (fm > 0.0f) {      // AUDIO FM: the source moves the cutoff at audio rate
          float ff = clampf(f * SemitonesToRatio(in * fm * 48.0f), 0.0001f, 0.45f);
          svf_[i].set_f_q<FREQUENCY_FAST>(ff, four ? 0.5f + reso * reso * 4.0f : q);
          if (four) svf2_[i].set_f_q<FREQUENCY_FAST>(ff, 0.6f + reso * reso * 20.0f);
        }
        float y;
        if (type == 0) y = svf_[i].Process<FILTER_MODE_LOW_PASS>(x);
        else if (type == 1) y = svf_[i].Process<FILTER_MODE_BAND_PASS>(x);
        else if (type == 2) y = svf_[i].Process<FILTER_MODE_HIGH_PASS>(x);
        else if (four) y = svf2_[i].Process<FILTER_MODE_LOW_PASS>(svf_[i].Process<FILTER_MODE_LOW_PASS>(x));
        else { float lp, hp; svf_[i].Process<FILTER_MODE_LOW_PASS, FILTER_MODE_HIGH_PASS>(x, &lp, &hp); y = type == 4 ? lp + hp : lp - hp; }   // NOTCH, PEAK
        y *= post;
        if (xf) { vbuf_[n] += (y - vbuf_[n]) * w; vaux_[n] += (y - vaux_[n]) * w; }
        else vbuf_[n] = vaux_[n] = y;
      }
    } else {
      flt_g_[i] = g1; flt_norm_[i] = norm1; flt_post_[i] = post;
    }
  }
  v.retrig = false;

  // ---- AMP
  float level = P(S_AMP, 7, &v);
  float vel_amt = P(S_AMP, 4, &v);
  float gain = v.env * 4.0f * level * level * (1.0f - vel_amt + vel_amt * v.vel);   // LEVEL 0.5 = unity, 1.0 = +12 dB
  float spread = P(S_AMP, 6, &v);
  float pan = clampf(v.pan * spread + mod_sum(-1, 1, &v), -1.0f, 1.0f);
  float gl = gain * sqrtf(0.5f * (1.0f - pan)), gr = gain * sqrtf(0.5f * (1.0f + pan));
  // the gain ramps across the block from the last block's: a step every 24 samples clicked on fast attacks,
  // releases and plucks (10 Nov 2026)
  float l0 = v.gl0 * 1.41f, r0 = v.gr0 * 1.41f, dl = (gl - v.gl0) * (1.41f / NB), dr = (gr - v.gr0) * (1.41f / NB);
  {   // (update 42: the same sums; the gain that stands still (a held note, nothing moving it) without its two ramp additions, and the buffers said apart so no sample is read again)
    float* ml = mix_l; float* mr = mix_r;
#ifdef RACK_FM1
    if (hr) {   // 2.51: into the core's 24 kHz sum, cleared by its first voice of the block
      if (!acc24_used_[core]) { memset(acc24_[core], 0, sizeof(acc24_[core])); acc24_used_[core] = 1; }
      ml = acc24_[core][0]; mr = acc24_[core][1];
    }
#endif
    float* __restrict mlr = ml; float* __restrict mrr = mr; const float* __restrict vb = vbuf_; const float* __restrict va = vaux_;
    if (dl == 0.0f && dr == 0.0f) { for (int n = 0; n < NB; ++n) { mlr[n] += vb[n] * l0; mrr[n] += va[n] * r0; } }
    else for (int n = 0; n < NB; ++n) { l0 += dl; r0 += dr; mlr[n] += vb[n] * l0; mrr[n] += va[n] * r0; }
  }
  v.gl0 = gl; v.gr0 = gr;
}

// ------------------------------------------------------------------ master: 3-band EQ, glue compressor, look-ahead limiter
struct Biquad {
  float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
  void set(int type, float f, float gain_db, float q) {   // RBJ cookbook: 0 low shelf, 1 peak, 2 high shelf
    float A = powf(10.0f, gain_db / 40.0f), w = 2.0f * 3.14159265f * f / SR, cw = cosf(w), sw = sinf(w);
    float a0, alpha = sw / (2.0f * q);
    if (type == 1) { b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A; a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A; }
    else {
      float sa = 2.0f * sqrtf(A) * alpha, s = type == 0 ? -1.0f : 1.0f;
      b0 = A * ((A + 1) - s * (A - 1) * cw + sa); b1 = 2 * s * A * ((A - 1) - s * (A + 1) * cw); b2 = A * ((A + 1) - s * (A - 1) * cw - sa);
      a0 = (A + 1) + s * (A - 1) * cw + sa; a1 = -2 * s * ((A - 1) + s * (A + 1) * cw); a2 = (A + 1) + s * (A - 1) * cw - sa;
    }
    b0 /= a0; b1 /= a0; b2 /= a0; a1 /= a0; a2 /= a0;
  }
  inline float run(float x) { float y = b0 * x + z1; z1 = b1 * x - a1 * y + z2; z2 = b2 * x - a2 * y; return y; }
};
static Biquad eq_[2][3];
static float eq_db_[3] = { 0, 0, 0 }, eq_cur_[3] = { 0, 0, 0 }, comp_amt_ = 0.0f;
static float comp_g_ = 0.0f;   // the FM-1's compressor gain at the end of the last block (0: none yet)
static float comp_env_ = 0.0f, comp_gr_db_ = 0.0f, lim_gain_ = 1.0f, lim_gr_db_ = 0.0f;
static float lim_buf_l_[64], lim_buf_r_[64]; static int lim_w_ = 0;
// the limiter's look-ahead peak: the largest |sample| of the last 48, kept as a falling queue (each sample goes in
// once and out once) instead of reading all 48 for every sample. The same peak exactly; NaN counts as 0, as fmaxf
// skipped it.
// 2.36: the same peak from the block's own structure (run_master is called with exactly BLOCK samples, and the window is BLOCK long): the largest of the
// previous block's last (BLOCK - 1 - n) samples and this block's first n + 1 is the window's largest, the same value as the queue's. lim_sfx_[k] = the
// largest |sample| of the previous block from k to its end (lim_sfx_[BLOCK] = 0: nothing there, after a reset or before the first block).
static const int LW = 48;   // the limiter's window (1 ms); a block of 96 (2.51) is two of them
static float lim_sfx_[LW + 1];
#ifdef RACK_BENCH_AB
// the benchmark's A/B (set_lim_fast(0)): the falling queue of 2.35 again
static float lim_qv_[64]; static uint32_t lim_qi_[64], lim_qh_ = 0, lim_qt_ = 0, lim_n_ = 0;
static bool lim_fast_ = true;
EXPORT void set_lim_fast(int on) { lim_fast_ = on != 0; lim_qh_ = lim_qt_ = 0; memset(lim_sfx_, 0, sizeof(lim_sfx_)); }
#endif
static_assert(BLOCK % LW == 0, "the limiter's look-ahead window divides the block");
// a new patch (init): nothing of the old one's sound left in the master's filters, compressor and limiter
static void master_reset() {
  for (int c = 0; c < 2; ++c) for (int b = 0; b < 3; ++b) eq_[c][b].z1 = eq_[c][b].z2 = 0.0f;
  memset(lim_buf_l_, 0, sizeof(lim_buf_l_)); memset(lim_buf_r_, 0, sizeof(lim_buf_r_));
  memset(lim_sfx_, 0, sizeof(lim_sfx_)); lim_gain_ = 1.0f;
#ifdef RACK_BENCH_AB
  lim_qh_ = lim_qt_ = 0;
#endif
  comp_env_ = 0.0f; comp_g_ = 0.0f;
}
EXPORT void set_master_fx(float low, float mid, float high, float comp) { eq_db_[0] = low; eq_db_[1] = mid; eq_db_[2] = high; comp_amt_ = comp; }
// the master's per-sample loops: RAM code
RAM_FN static void gain_k(float* l, float* r, float mg) { for (int n = 0; n < BLOCK; ++n) { l[n] *= mg; r[n] *= mg; } }
RAM_FN static void eq_k(float* l, float* r) {
  for (int n = 0; n < BLOCK; ++n) for (int b = 0; b < 3; ++b) { l[n] = eq_[0][b].run(l[n]); r[n] = eq_[1][b].run(r[n]); }
}
#ifdef RACK_FM1
RAM_FN static void comp_env_k(const float* l, const float* r) {
  for (int n = 0; n < BLOCK; ++n) {
    float x = MAXABS(l[n], r[n]);
    comp_env_ += (x - comp_env_) * (x > comp_env_ ? 0.02f : 0.0004f);
  }
}
RAM_FN static void comp_gain_k(float* l, float* r, float g, float dg) {
  for (int n = 0; n < BLOCK; ++n) { g += dg; l[n] *= g; r[n] *= g; }
}
#endif
// (2.36's limiter: the window's peak from the block's own structure)
RAM_FN static void lim_k(float* l0, float* r0, float gm) {
  for (int o = 0; o < BLOCK; o += LW) {
    float* l = l0 + o; float* r = r0 + o;
    float cur[LW], pre = 0.0f;
    for (int n = 0; n < LW; ++n) {
      const float xl = l[n] * gm, xr = r[n] * gm;
      lim_buf_l_[lim_w_] = xl; lim_buf_r_[lim_w_] = xr;
      const float ax = ram_absf(xl), ay = ram_absf(xr); float a = ax > ay ? ax : ay; if (!(a == a)) a = 0.0f;   // (update 42: no libm call; a NaN on one side gives 0, as a NaN on both did)
      cur[n] = a; if (a > pre) pre = a;
      float sf = lim_sfx_[n + 1];
      float peak = pre > sf ? pre : sf;
      float target = peak > 0.89f ? 0.89f / peak : 1.0f;
      lim_gain_ += (target - lim_gain_) * (target < lim_gain_ ? 0.3f : 0.0005f);
      int rd = (lim_w_ - 47) & 63;
      l[n] = SoftClip(lim_buf_l_[rd] * lim_gain_); r[n] = SoftClip(lim_buf_r_[rd] * lim_gain_);
      lim_w_ = (lim_w_ + 1) & 63;
    }
    float m = 0.0f;
    lim_sfx_[LW] = 0.0f;
    for (int n = LW - 1; n >= 0; --n) { if (cur[n] > m) m = cur[n]; lim_sfx_[n] = m; }
  }
}
// 2.36: the master gain (mg), the limiter and the soft clip in one pass when the EQ is flat and the compressor off (the usual case): the same multiplications in the same order
static void run_master(float* l0, float* r0, float mg) {
  float* const l = l0; float* const r = r0;
  // EQ: the gains glide, the filters are re-designed only when they move
  bool flat = true;
  for (int b = 0; b < 3; ++b) {
    if (fabsf(eq_cur_[b] - eq_db_[b]) > 0.01f) { eq_cur_[b] += (eq_db_[b] - eq_cur_[b]) * B2(0.2f, 0.36f);
      static const float f[3] = { 150.0f, 1000.0f, 5000.0f }, q[3] = { 0.707f, 0.9f, 0.707f };
      for (int c = 0; c < 2; ++c) eq_[c][b].set(b == 0 ? 0 : b == 1 ? 1 : 2, f[b], eq_cur_[b], q[b]); }
    if (fabsf(eq_cur_[b]) > 0.01f) flat = false;
  }
  const bool fuse = flat && !(comp_amt_ > 0.001f);
  if (!fuse) RAM_CALL(gain_k)(l, r, mg);
  const float gm = fuse ? mg : 1.0f;   // (x * 1 = x)
  if (!flat) RAM_CALL(eq_k)(l, r);
  // glue compressor: one knob lowers the threshold from -6 to -30 dB and raises the ratio from 2:1 to 4:1, with make-up
  if (comp_amt_ > 0.001f) {
    float thr = -6.0f - 24.0f * comp_amt_, ratio = 2.0f + 2.0f * comp_amt_, makeup = -thr * (1.0f - 1.0f / ratio) * 0.5f;
#ifdef RACK_FM1
    // the FM-1: the gain worked out once a block (log10f and powf per sample were most of the compressor's time) and
    // ramped across it; the envelope still follows every sample, and the limiter after catches what the ramp lags
    RAM_CALL(comp_env_k)(l, r);
    float lvl = 20.0f * log10f(comp_env_ + 1e-6f), over = lvl - thr;
    float gr = over > 0 ? over * (1.0f - 1.0f / ratio) : 0.0f;
    comp_gr_db_ = gr;
    float g1 = powf(10.0f, (makeup - gr) / 20.0f), g = comp_g_, dg = (g1 - comp_g_) / BLOCK;
    if (g <= 0.0f) { g = g1; dg = 0.0f; }
    RAM_CALL(comp_gain_k)(l, r, g, dg);
    comp_g_ = g1;
#else
    for (int n = 0; n < BLOCK; ++n) {
      float x = fmaxf(fabsf(l[n]), fabsf(r[n]));
      comp_env_ += (x - comp_env_) * (x > comp_env_ ? 0.02f : 0.0004f);
      float lvl = 20.0f * log10f(comp_env_ + 1e-6f), over = lvl - thr;
      float gr = over > 0 ? over * (1.0f - 1.0f / ratio) : 0.0f;
      comp_gr_db_ = gr;
      float g = powf(10.0f, (makeup - gr) / 20.0f);
      l[n] *= g; r[n] *= g;
    }
#endif
  } else comp_gr_db_ = 0.0f;
  // limiter: looks 48 samples (1 ms) ahead, so a loud attack is already turned down when it arrives
#ifdef RACK_BENCH_AB
  if (!lim_fast_) {
    for (int n = 0; n < BLOCK; ++n) {
      const float xl = l[n] * gm, xr = r[n] * gm;
      lim_buf_l_[lim_w_] = xl; lim_buf_r_[lim_w_] = xr;
      float a = fmaxf(fabsf(xl), fabsf(xr)); if (!(a == a)) a = 0.0f;
      while (lim_qt_ != lim_qh_ && lim_qv_[(lim_qt_ - 1u) & 63u] <= a) --lim_qt_;
      lim_qv_[lim_qt_ & 63u] = a; lim_qi_[lim_qt_ & 63u] = lim_n_; ++lim_qt_;
      while (lim_n_ - lim_qi_[lim_qh_ & 63u] >= 48u) ++lim_qh_;
      float peak = lim_qv_[lim_qh_ & 63u]; ++lim_n_;
      float target = peak > 0.89f ? 0.89f / peak : 1.0f;
      lim_gain_ += (target - lim_gain_) * (target < lim_gain_ ? 0.3f : 0.0005f);
      int rd = (lim_w_ - 47) & 63;
      l[n] = SoftClip(lim_buf_l_[rd] * lim_gain_); r[n] = SoftClip(lim_buf_r_[rd] * lim_gain_);
      lim_w_ = (lim_w_ + 1) & 63;
    }
  } else
#endif
  RAM_CALL(lim_k)(l0, r0, gm);
  lim_gr_db_ = -20.0f * log10f(lim_gain_ + 1e-6f);
}

// ------------------------------------------------------------------ FX
// 2.36: the reverb tank takes the sum of its two inputs: one down-sampler, not two. RACK_RV_STEREO (host checks) or, in the benchmark build (RACK_BENCH_AB), set_rv_mono(0): the two-sided path of 2.35
#ifdef RACK_BENCH_AB
EXPORT void set_rv_mono(int on) { q_mask_ = on ? (q_mask_ | QB_RVMONO) : (q_mask_ & ~(unsigned)QB_RVMONO); }
#endif
#define RV_MONO Q_ON(QB_RVMONO)   // 2.38: the summed tank is the default (differences from the two-sided path: -62 to -140 dB RMS); QB_RVMONO off = 2.35-2.37
// 2.36: the reverb's input stage (16-bit pre-delay line, LO CUT) with the PRE and LO CUT tests outside the loop: four copies of it, one for each case; the shimmer has its own loop in reverb_wet.
// The same operations in the same order as the general loop below it. (RACK_FM1: the sum or the two sides, as RV_MONO says.)
template <bool PRE, bool LC>
RAM_FN static void rv_front(const float* l, const float* r, int pre, float lcc, float* xl, float* xr) {
  if (RV_MONO && Q_ON(QB_RVPRE)) {   // update 42: the sum only (the tank reads nothing else): one line, one filter, one 16-bit round trip
    for (int n = 0; n < BLOCK; ++n) {
      int16_t q = (int16_t)(clampf((l[n] + r[n]) * 0.5f, -1.0f, 1.0f) * 32767.0f);
      pre_buf_l_[pre_w_] = q;
      float in;
      if (!PRE) { in = q * (1.0f / 16384.0f); pre_w_ = (pre_w_ + 1) & pre_mask_; }
      else { int rd = (pre_w_ - pre) & pre_mask_; pre_w_ = (pre_w_ + 1) & pre_mask_; in = pre_buf_l_[rd] * (1.0f / 16384.0f); }
      if (LC) { rv_lc_l_ += (in - rv_lc_l_) * lcc; in -= rv_lc_l_; }
      xl[n] = in;
    }
    return;
  }
  for (int n = 0; n < BLOCK; ++n) {
    int16_t ql = (int16_t)(clampf(l[n], -1.0f, 1.0f) * 32767.0f), qr = (int16_t)(clampf(r[n], -1.0f, 1.0f) * 32767.0f);
    pre_buf_l_[pre_w_] = ql; pre_buf_r_[pre_w_] = qr;
    float in_l, in_r;
    if (!PRE) { in_l = ql / 32768.0f; in_r = qr / 32768.0f; pre_w_ = (pre_w_ + 1) & pre_mask_; }
    else { int rd = (pre_w_ - pre) & pre_mask_; pre_w_ = (pre_w_ + 1) & pre_mask_; in_l = pre_buf_l_[rd] / 32768.0f; in_r = pre_buf_r_[rd] / 32768.0f; }
    if (LC) { rv_lc_l_ += (in_l - rv_lc_l_) * lcc; rv_lc_r_ += (in_r - rv_lc_r_) * lcc; in_l -= rv_lc_l_; in_r -= rv_lc_r_; }
#ifdef RACK_FM1
    if (RV_MONO) xl[n] = in_l + in_r;
    else { xl[n] = in_l; xr[n] = in_r; }
#else
    xl[n] = in_l; xr[n] = in_r;
#endif
  }
}
#ifdef HAVE_DRUMS
static inline bool reverb_eased() { return drum_run_ && drum_busy_ == 1 && drum_slow_; }   // 2.48 IF BUSY = REVERB: the drums run and the second core is slow
#else
static inline bool reverb_eased() { return false; }
#endif
// the reverb's input stage with the shimmer, and its tank: RAM code. fmodf(x, 1) for x in [0.5, 1.5) is x or x - 1, exactly (no call)
static inline __attribute__((always_inline)) float wrap1(float x) { return x >= 1.0f ? x - 1.0f : x; }
RAM_FN static void rv_shim_k(const float* l, const float* r, int pre, float lc, float lcc, float shim, float* xl, float* xr) {
  for (int n = 0; n < BLOCK; ++n) {
    float in_l, in_r;
    if (RV_MONO && Q_ON(QB_RVPRE)) {   // update 42: the mean of the two sides, one line and one filter (the sum goes to the tank, as in rv_front)
      int16_t q = (int16_t)(clampf((l[n] + r[n]) * 0.5f, -1.0f, 1.0f) * 32767.0f);
      pre_buf_l_[pre_w_] = q;
      if (pre == 0) { in_l = q / 32768.0f; pre_w_ = (pre_w_ + 1) & pre_mask_; }
      else { int rd = (pre_w_ - pre) & pre_mask_; pre_w_ = (pre_w_ + 1) & pre_mask_; in_l = pre_buf_l_[rd] / 32768.0f; }
      if (lc > 0.0f) { rv_lc_l_ += (in_l - rv_lc_l_) * lcc; in_l -= rv_lc_l_; }
      in_r = in_l;
    } else {
    int16_t ql = (int16_t)(clampf(l[n], -1.0f, 1.0f) * 32767.0f), qr = (int16_t)(clampf(r[n], -1.0f, 1.0f) * 32767.0f);
    pre_buf_l_[pre_w_] = ql; pre_buf_r_[pre_w_] = qr;
    if (pre == 0) { in_l = ql / 32768.0f; in_r = qr / 32768.0f; pre_w_ = (pre_w_ + 1) & pre_mask_; }
    else { int rd = (pre_w_ - pre) & pre_mask_; pre_w_ = (pre_w_ + 1) & pre_mask_; in_l = pre_buf_l_[rd] / 32768.0f; in_r = pre_buf_r_[rd] / 32768.0f; }
    if (lc > 0.0f) { rv_lc_l_ += (in_l - rv_lc_l_) * lcc; rv_lc_r_ += (in_r - rv_lc_r_) * lcc; in_l -= rv_lc_l_; in_r -= rv_lc_r_; }   // LO CUT: thin the tail
    }
    if (shim > 0.0f) {         // the tail, an octave up, back into the tank
      shim_buf_[shim_w_] = (int16_t)(clampf(shim_fb_, -1.0f, 1.0f) * 32767.0f);
      shim_ph_ += 1.0f / 2048.0f; if (shim_ph_ >= 1.0f) shim_ph_ -= 1.0f;
      float d1 = (1.0f - shim_ph_) * 2048.0f, d2 = (1.0f - wrap1(shim_ph_ + 0.5f)) * 2048.0f;
      auto rdbuf = [](float d) { float pos = shim_w_ - d; while (pos < 0) pos += 4096.0f; int i0 = (int)pos; float f = pos - i0; return (shim_buf_[i0 & 4095] * (1 - f) + shim_buf_[(i0 + 1) & 4095] * f) / 32768.0f; };
      float w1 = SIN01(shim_ph_ * 0.5f), w2 = SIN01(wrap1(shim_ph_ + 0.5f) * 0.5f);
      float up = rdbuf(d1) * w1 + rdbuf(d2) * w2;
      shim_w_ = (shim_w_ + 1) & 4095;
      in_l += up * shim * 0.35f; in_r += up * shim * 0.35f;   // 1.9.2: 0.7 let long shimmer tails grow after release
    }
#ifdef RACK_FM1
    if (RV_MONO) xl[n] = in_l + in_r;   // (2.36: the tank reads only the sum of its two inputs (Mutable's Reverb: in_out->l + in_out->r): the sum goes down to 24 kHz once, not each side)
    else { xl[n] = in_l; xr[n] = in_r; }
#else
    xl[n] = in_l; xr[n] = in_r;
#endif
  }
}
#ifdef RACK_FM1
RAM_FN static void rv_tank_k(clouds::FloatFrame* h) { reverb_.Process(h, BLOCK / 2); }
#endif
// the reverb's wet signal from in_l/in_r (its pre-delay, LO CUT, shimmer and tank), into wl/wr
static void reverb_wet(int slot, const float* l, const float* r, float* wl_out, float* wr_out) {
    int type = PI(slot, 4, 0);                     // 0 PLATE, 1 HALL, 2 SHIMMER
    float size = P(slot, 0, 0), mix = P(slot, 3, 0);
    float time = type == 0 ? 0.35f + size * 0.63f : 0.6f + size * 0.39f;
    float rlp = (type == 1 ? 0.8f : 0.95f) - P(slot, 1, 0) * 0.6f;
#ifdef RACK_FM1
    // the FM-1 runs the reverb at 24 kHz (12 Nov 2026: 21 % of a core at 48): its loops take twice as long, so each
    // pass loses what two did (time squared), and its damping is per sample, so twice as much a sample
    time *= time; rlp = 1.0f - (1.0f - rlp) * (1.0f - rlp);
#endif
    if (Q_ON(QB_RVAP3)) {   // update 42: a trip round the loops is 11657 samples with one allpass in each, not 15358: the same T60 and damping a second, so the gain and the damping of a trip are scaled to its length
      const float lr = 11657.0f / 15358.0f;
      time = powf(time, lr); rlp = 1.0f - powf(1.0f - rlp, lr);
    }
    reverb_.set_lite((Q_ON(QB_RVAP) ? 1 : 0) | (Q_ON(QB_RVAP2) ? 2 : 0) | (Q_ON(QB_RVAP3) ? 4 : 0) | (Q_ON(QB_RVAP4) ? 8 : 0) | (reverb_eased() ? 15 : 0));   // 2.38, update 42; 2.48: IF BUSY = REVERB
    reverb_.set_amount(1.0f);
    reverb_.set_time(time);
    reverb_.set_diffusion(0.3f + 0.6f * P(slot, 2, 0));
    reverb_.set_lp(rlp);
    reverb_.set_input_gain(type == 0 ? 0.25f : 0.2f);
    int pre = (int)(P(slot, 5, 0) * 0.15f * SR); if (pre > 7999) pre = 7999;
    float lc = P(slot, 7, 0), width = P(slot, 8, 0), duck = P(slot, 9, 0);
    float lcc = lc > 0.0f ? 1.0f - expf(-6.2831853f * (20.0f + lc * lc * 980.0f) / SR) : 0.0f;
    float shim = type == 2 && shim_buf_ ? P(slot, 6, 0) : 0.0f;
    float xl[BLOCK], xr[BLOCK];   // 2.36: the signal into the tank is built in these (no FloatFrame copy), the pre-delay read skipped when PRE is 0 (the slot just written)
    if (!(shim > 0.0f)) {
      if (pre == 0) { if (lc > 0.0f) RAM_CALL(rv_front<false, true>)(l, r, pre, lcc, xl, xr); else RAM_CALL(rv_front<false, false>)(l, r, pre, lcc, xl, xr); }
      else { if (lc > 0.0f) RAM_CALL(rv_front<true, true>)(l, r, pre, lcc, xl, xr); else RAM_CALL(rv_front<true, false>)(l, r, pre, lcc, xl, xr); }
    } else
    RAM_CALL(rv_shim_k)(l, r, pre, lc, lcc, shim, xl, xr);
#ifdef RACK_FM1
    {
      static Half24Down dl; static Half24Up ul, ur;
#if defined(RACK_BENCH_AB) || !(Q_DEFAULT & 1)
      static Half24Down dr;   // (only the RACK_RV_MONO build (one sum) needs no second down-sampler: it leaves it out, 344 B)
#endif
      float yl[BLOCK / 2], yr[BLOCK / 2];
      clouds::FloatFrame h[BLOCK / 2];
      dl.run(xl, yl);
#if defined(RACK_BENCH_AB) || !(Q_DEFAULT & 1)
      if (!RV_MONO) { dr.run(xr, yr); for (int m = 0; m < BLOCK / 2; ++m) { h[m].l = yl[m]; h[m].r = yr[m]; } }
      else
#endif
      for (int m = 0; m < BLOCK / 2; ++m) { h[m].l = yl[m]; h[m].r = 0.0f; }
      RAM_CALL(rv_tank_k)(h);
      for (int m = 0; m < BLOCK / 2; ++m) { yl[m] = h[m].l; yr[m] = h[m].r; }
      ul.run(yl, wl_out); ur.run(yr, wr_out);   // (update 42: straight into the outputs, no copy after)
    }
#else
    {
      clouds::FloatFrame fr[BLOCK];
      for (int n = 0; n < BLOCK; ++n) { fr[n].l = xl[n]; fr[n].r = xr[n]; }
      reverb_.Process(fr, BLOCK);
      for (int n = 0; n < BLOCK; ++n) { xl[n] = fr[n].l; xr[n] = fr[n].r; }
    }
#endif
#ifdef RACK_FM1
    shim_fb_ = (wl_out[BLOCK - 1] + wr_out[BLOCK - 1]) * 0.5f;
#else
    for (int n = 0; n < BLOCK; ++n) { wl_out[n] = xl[n]; wr_out[n] = xr[n]; }
    shim_fb_ = (xl[BLOCK - 1] + xr[BLOCK - 1]) * 0.5f;
#endif   // (read at the next block's start only: the last sample's)
}
#ifdef HAVE_DRUMS
// render this block's drums into out[drum_w_] (the job's, or the first core's when no job is out). Idle voices (below -80 dB) are skipped.
static void drums_render() {
  DrumBus& d = *drum_;
  float (*o)[BLOCK] = d.out[drum_w_];
  memset(o, 0, sizeof(d.out[0]));
#ifdef RACK_FM1
  bool dused = false;
#endif
  for (int i = 0; i < DR_N; ++i) {
    DrumVoice& v = d.v[i];
    if (!v.active) continue;
    int16_t buf[BLOCK]; uint8_t sync[BLOCK]; memset(sync, 0, sizeof(sync));
#ifdef RACK_FM1
    const bool hr = v.hr != 0;
    if (hr && !dused) { memset(dacc_, 0, sizeof(dacc_)); dused = true; }
#else
    const bool hr = false;
#endif
    const int NBd = hr ? BLOCK / 2 : BLOCK;
    const float stp = hr ? 2.0f : 1.0f;                      // a 24 kHz sample is two 48 kHz ones: the per-sample rates are doubled, the per-sample factors squared
    const float decv = hr ? v.dec * v.dec : v.dec, offd = hr ? 0.985f * 0.985f : 0.985f, cdec = hr ? 0.9794f * 0.9794f : 0.9794f, bfdv = hr ? v.bfd * v.bfd : v.bfd;
    float* oc0 = hr ? dacc_[0] : o[0]; float* oc1 = hr ? dacc_[1] : o[1]; float* oc2 = hr ? dacc_[2] : o[2]; float* oc3 = hr ? dacc_[3] : o[3];
    // as MacroOscillator::RenderDigital drives the digital oscillator: its parameters, pitch and shape each call, 24 frames at most
    for (int h = 0; h < NBd; h += 24) {
      v.osc.set_parameters(v.p1, v.p2);
      v.osc.set_pitch(hr ? v.pitch2 : v.pitch);
      v.osc.set_shape((braids::DigitalOscillatorShape)v.shape);
      v.osc.Render(sync + h, buf + h, NBd - h < 24 ? NBd - h : 24);
    }
    float e = v.env, off = v.off, x = v.last;
    float bph = v.bph, bfx = v.bfx, cph = v.cph, cenv = v.cenv, hp = v.hp, r1 = v.r1, r2 = v.r2, olp = v.olp;
    uint32_t rng = v.rng;
    for (int n = 0; n < NBd; ++n) {
      float ex = 0.0f, os = buf[n] * (1.0f / 32768.0f);
      if (v.bg > 0.0f) {      // KICK: the sine body (pitch falling to its note) and the click
        bph += (v.bf + bfx) * stp; bfx *= bfdv; if (bph >= 1.0f) bph -= 1.0f;
        ex = drum_sin(bph) * v.bg;
        if (cenv > 1.0e-3f) { cph += 0.0458f * stp; if (cph >= 1.0f) cph -= 1.0f; ex += drum_sin(cph) * cenv * v.cg; cenv *= cdec; }
        ex *= e;
      } else if (v.sg > 0.0f) {   // HATS: noise high-passed at about 6 kHz, a short ring at 9.4 kHz, four metallic partials (5.3 7.1 8.6 10.9 kHz)
        rng = rng * 1664525u + 1013904223u;
        float nz = (float)(int32_t)rng * (1.0f / 2147483648.0f);
        hp += 0.45f * (nz - hp);
        float h = nz - hp;
        float ring = 1.5f * nz + 0.64f * r1 - 0.9216f * r2;   // a 2-pole resonator (r 0.96, 9.4 kHz)
        r2 = r1; r1 = ring;
        float m = 0.0f;
        for (int k = 0; k < 4; ++k) { v.sph[k] += (k == 0 ? 0.1104f : k == 1 ? 0.1479f : k == 2 ? 0.1792f : 0.2271f); if (v.sph[k] >= 1.0f) v.sph[k] -= 1.0f; m += drum_sin(v.sph[k]); }
        olp += 0.3f * (os - olp); os -= 0.85f * olp;   // the oscillator's own low half is taken out: the hat is its top
        ex = (0.55f * h + 0.02f * ring + 0.10f * m) * v.sg * e;
      }
      x = os * e + off + ex;   // (off: the step a hit on a sounding voice left, falling away in about 1.5 ms: no click)
      e *= decv; off *= offd;
      oc0[n] += x * v.gl; oc1[n] += x * v.gr; oc2[n] += x * v.wl; oc3[n] += x * v.wr;
    }
    if (off > -1.0e-6f && off < 1.0e-6f) off = 0.0f;
    v.env = e; v.off = off; v.last = x; v.bph = bph; v.bfx = bfx; v.cph = cph; v.cenv = cenv; v.hp = hp; v.r1 = r1; v.r2 = r2; v.olp = olp; v.rng = rng;
    if (e < DRUM_END && off == 0.0f) v.active = 0;
  }
#ifdef RACK_FM1
  if (dused || dacc_live_) {   // the 24 kHz voices up to 48 kHz, into the buses (a last run with zeros while the up-sampler's tail rings)
    if (!dused) memset(dacc_, 0, sizeof(dacc_));
    for (int c = 0; c < 4; ++c) { float tt[BLOCK]; dup_[c].run(dacc_[c], tt); for (int n = 0; n < BLOCK; ++n) o[c][n] += tt[n]; }
    dacc_live_ = dused;
  }
#endif
  // the drum bus' ceiling: transparent to 0.6 of full scale, then a soft knee that never reaches 1 (the master's own limiter comes after the effects)
  for (int c = 0; c < 4; ++c)
    for (int n = 0; n < BLOCK; ++n) {
      float a = o[c][n] < 0.0f ? -o[c][n] : o[c][n];
      if (a > 0.6f) { float t = (a - 0.6f) * 2.5f; a = 0.6f + 0.4f * t / (1.0f + t); o[c][n] = o[c][n] < 0.0f ? -a : a; }
    }
  drum_ok_[drum_w_] = 1;
}
static bool drums_any() {
  if (!drum_) return false;
  for (int i = 0; i < DR_N; ++i) if (drum_->v[i].active) return true;
  return false;
}
// the second core's drum work this block, in synth voices (the sum of the sounding voices' models): what the voices' split gives the first core more of
static float drums_load() {
  float w = 0.0f;
  for (int i = 0; i < DR_N; ++i) if (drum_->v[i].active) w += DM_COST[drum_->v[i].model];
  return w;
}
#endif
#ifdef RACK_FM1
static int rv_job_slot_ = -1;
static void rv_job(uint32_t) {
  uint32_t t0 = ticks_ ? ticks_() : 0;
  reverb_wet(rv_job_slot_, rv_in_l_, rv_in_r_, rv_wet_l_, rv_wet_r_);
  if (ticks_) { rv_t_now_ = ticks_() - t0; if (rv_t_core2_) st_job_ += rv_t_now_; }   // 2.46: the reverb's own time (the benchmark's C2 has it)
}
static void rv_fork() {
  rv_job_slot_ = rv_early_;
  rv_out_ = 0; rv_t_core2_ = 1;
  if (par_run_) {
    if (par_sync_) par_sync_();                 // rv_in_ written, before the second core reads it
    rv_out_ = par_run_(rv_job, 1) ? 1 : 0;   // (arg 1: the benchmark tells this job from the voices')
  }
  if (!rv_out_) { rv_t_core2_ = 0; rv_job(0); }   // not taken: done here (the first core's early work, as before)
}
// the block's end: wait for the job (given up: done here); rv_wet_ is then the next block's
static void rv_join() {
  if (!rv_out_) return;
  rv_out_ = 0; rv_out_was_ = 1;
  uint32_t t0 = ticks_ ? ticks_() : 0;
  int rc = par_wait_();
  if (ticks_) { rv_wait_now_ = ticks_() - t0; st_wait_ += rv_wait_now_; }
  if (par_sync_) par_sync_();                   // the job's output written, before this core reads it
  if (rc != 0) rv_job(0);
}
#endif
// the delay's and the chorus's per-sample loops: RAM code
RAM_FN static void delay_k(float* l, float* r, int samples, int mode, float wow, float lp, float lc, float lcc, float fb,
                           float width, float duck, float mix, int rdi) {
  for (int n = 0; n < BLOCK; ++n) {
    float dl, dr;
    if (mode != 2) { dl = DG(delay_l_[rdi]); dr = DG(delay_r_[rdi]); rdi = rdi + 1 < dlen_ ? rdi + 1 : 0; }
    else {
    float dsamp = (float)samples;
    {           // wow and flutter swing the read point; the repeats saturate as they pile up
      tape_ph1_ += 0.45f / SR; if (tape_ph1_ >= 1.0f) tape_ph1_ -= 1.0f;
      tape_ph2_ += 6.3f / SR; if (tape_ph2_ >= 1.0f) tape_ph2_ -= 1.0f;
      dsamp += wow * (SIN01U(tape_ph1_) * 90.0f + SIN01U(tape_ph2_) * 6.0f);
    }
    float pos = delay_w_ - dsamp; while (pos < 0) pos += (float)dlen_;
    int i0 = (int)pos; float fr2 = pos - i0;
    // (2.36: i0 and i1 wrapped by a subtraction, as % gives for 0 <= i < 2 dlen_; % only where that does not hold)
    int i1 = i0 + 1;
    i0 = i0 < dlen_ ? i0 : i0 < 2 * dlen_ ? i0 - dlen_ : i0 % dlen_;
    i1 = i1 < dlen_ ? i1 : i1 < 2 * dlen_ ? i1 - dlen_ : i1 % dlen_;
    dl = DG(delay_l_[i0]) * (1 - fr2) + DG(delay_l_[i1]) * fr2; dr = DG(delay_r_[i0]) * (1 - fr2) + DG(delay_r_[i1]) * fr2;
    }
    delay_tone_l_ += (dl - delay_tone_l_) * lp; delay_tone_r_ += (dr - delay_tone_r_) * lp;
    if (lc > 0.0f) { dl_lc_l_ += (delay_tone_l_ - dl_lc_l_) * lcc; dl_lc_r_ += (delay_tone_r_ - dl_lc_r_) * lcc; delay_tone_l_ -= dl_lc_l_; delay_tone_r_ -= dl_lc_r_; }
    if (mode == 0) {           // ping-pong
      delay_l_[delay_w_] = DS(l[n] + delay_tone_r_ * fb);
      delay_r_[delay_w_] = DS(r[n] * 0.5f + delay_tone_l_ * fb);
    } else if (mode == 1) {
      float m = (l[n] + r[n]) * 0.5f;
      delay_l_[delay_w_] = DS(m + delay_tone_l_ * fb); delay_r_[delay_w_] = DS(m + delay_tone_r_ * fb);
    } else {
      delay_l_[delay_w_] = DS(SoftClip(l[n] + delay_tone_l_ * fb * 1.05f)); delay_r_[delay_w_] = DS(SoftClip(r[n] + delay_tone_r_ * fb * 1.05f));
    }
#ifndef RACK_FM1
    if (delay_q16_) { delay_l_[delay_w_] = q16(delay_l_[delay_w_]); delay_r_[delay_w_] = q16(delay_r_[delay_w_]); }
#endif
    delay_w_ = delay_w_ + 1 < dlen_ ? delay_w_ + 1 : (delay_w_ + 1) % dlen_;
    float wl = delay_tone_l_, wr = delay_tone_r_, wm = mix;
    if (width != 0.0f) { float m = (wl + wr) * 0.5f, sd = (wl - wr) * 0.5f * (1.0f + width); wl = m + sd; wr = m - sd; }
    if (duck > 0.0f) { float x = MAXABS(l[n], r[n]); dl_duck_ += (x - dl_duck_) * (x > dl_duck_ ? 0.01f : 0.0002f); wm *= 1.0f - duck * clampf(dl_duck_ * 3.0f, 0.0f, 1.0f); }
    l[n] += wl * wm; r[n] += wr * wm;
  }
}
RAM_FN static void chorus_k(float* l, float* r, float base, float dbs, float depth, float ddp, float mix, float dmx,
                            float dph, float swing, float width, float cfb, int cmode) {
  for (int n = 0; n < BLOCK; ++n) {
    base += dbs; depth += ddp; mix += dmx;
    chorus_phase_ += dph; if (chorus_phase_ >= 1.0f) chorus_phase_ -= 1.0f;
    float s = SIN01U(chorus_phase_);
    chorus_l_[chorus_w_] = DS(cfb > 0.0f ? l[n] + ch_fb_l_ * cfb : l[n]); chorus_r_[chorus_w_] = DS(cfb > 0.0f ? r[n] + ch_fb_r_ * cfb : r[n]);
#ifndef RACK_FM1
    if (delay_q16_) { chorus_l_[chorus_w_] = q16(chorus_l_[chorus_w_]); chorus_r_[chorus_w_] = q16(chorus_r_[chorus_w_]); }   // the FM-1 preview: 16-bit
#endif
    float dl = base + (1.0f + s) * depth * swing, dr = base + (1.0f - s * width) * depth * swing;
    auto tap = [](dsamp_t* buf, int w, float d) {
      float pos = w - d; while (pos < 0) pos += 4096.0f;
      int i0 = (int)pos; float fr = pos - i0;
      return DG(buf[i0 & 4095]) * (1.0f - fr) + DG(buf[(i0 + 1) & 4095]) * fr;
    };
    float wl = tap(chorus_l_, chorus_w_, dl), wr = tap(chorus_r_, chorus_w_, dr);
    chorus_w_ = (chorus_w_ + 1) & 4095;
    ch_fb_l_ = wl; ch_fb_r_ = wr;
    if (cmode == 2) { l[n] = wl; r[n] = wr; }
    else { l[n] = l[n] * (1.0f - mix * 0.5f) + wl * mix; r[n] = r[n] * (1.0f - mix * 0.5f) + wr * mix; }
  }
}
static void run_fx(int slot, float* l, float* r) {
  int id = mod_id_[slot];
  if (fx_off_[slot - S_FX1]) return;   // switched off from the panel (set_fx_bypass)
  if (id == M_REVERB) {
    int type = PI(slot, 4, 0);                     // 0 PLATE, 1 HALL, 2 SHIMMER
    float mix = P(slot, 3, 0), width = P(slot, 8, 0), duck = P(slot, 9, 0);
    float wet_l[BLOCK], wet_r[BLOCK];   // (2.36: no copy of the dry signal: l[n] and r[n] are read before they are written, at the same n)
#ifdef RACK_FM1
    if (slot == rv_early_) {   // its wet signal was made a block behind (early_work): keep this input for the next
      for (int n = 0; n < BLOCK; ++n) { rv_in_l_[n] = l[n]; rv_in_r_[n] = r[n]; wet_l[n] = rv_wet_l_[n]; wet_r[n] = rv_wet_r_[n]; }
      if (rv_post_) rv_fork();   // 2.43: the next block's wet signal is made on the second core while this core runs the rest of the chain and the master
    } else
#endif
    reverb_wet(slot, l, r, wet_l, wet_r);
    const float wet0 = mix * (type == 1 ? 0.75f : 0.6f), dry_g = 1.0f - mix * 0.4f;   // (2.36: these two are the same every sample; the plain case, no WIDTH and no DUCK, in a loop of its own)
    if (width == 0.0f && !(duck > 0.0f)) {
      for (int n = 0; n < BLOCK; ++n) { l[n] = l[n] * dry_g + wet_l[n] * wet0; r[n] = r[n] * dry_g + wet_r[n] * wet0; }
    } else
    for (int n = 0; n < BLOCK; ++n) {
      float wet = wet0;
      float wl = wet_l[n], wr = wet_r[n], dry_l = l[n], dry_r = r[n];
      if (width != 0.0f) { float m = (wl + wr) * 0.5f, sd = (wl - wr) * 0.5f * (1.0f + width); wl = m + sd; wr = m - sd; }
      if (duck > 0.0f) { float x = fmaxf(fabsf(dry_l), fabsf(dry_r)); rv_duck_ += (x - rv_duck_) * (x > rv_duck_ ? 0.01f : 0.0002f); wet *= 1.0f - duck * clampf(rv_duck_ * 3.0f, 0.0f, 1.0f); }
      l[n] = dry_l * dry_g + wl * wet; r[n] = dry_r * dry_g + wr * wet;
    }
  } else if (id == M_DELAY) {
    static const float beats[] = { 0.25f, 0.5f, 0.75f, 1.0f, 2.0f, 1.0f / 3.0f, 2.0f / 3.0f, 1.5f, 3.0f };   // .. 1/2, then 1/8T 1/4T 1/4D 1/2D
    float bpm = base_[S_GLO][0] > 1.0f ? base_[S_GLO][0] : 112.0f;
    int ti = PI(slot, 0, 0); ti = ti < 0 ? 0 : ti > 8 ? 8 : ti;
    int samples = PI(slot, 9, 0) == 1 ? (int)(0.01f * powf(200.0f, P(slot, 10, 0)) * SR)   // SYNC FREE: 10 ms to 2 s
                                      : (int)(beats[ti] * 60.0f / bpm * SR);
    float width = P(slot, 6, 0), duck = P(slot, 7, 0), lc = P(slot, 8, 0);
    float lcc = lc > 0.0f ? 1.0f - expf(-6.2831853f * (20.0f + lc * lc * 980.0f) / SR) : 0.0f;
    if (samples > delay_max_) samples = delay_max_;
    float fb = P(slot, 1, 0) * 0.92f, tone = P(slot, 2, 0), mix = P(slot, 3, 0);
    int mode = PI(slot, 4, 0); float wow = P(slot, 5, 0);      // 0 PING, 1 MONO, 2 TAPE
    float lp = 0.05f + tone * 0.9f;
    int rdi = 0;   // update 42: without wow (PING, MONO) the read point is a whole number of samples behind the write point: the one sample it names is read, not two weighted 1 and 0 (the same values)
    if (mode != 2) { rdi = delay_w_ - samples; while (rdi < 0) rdi += dlen_; }
    RAM_CALL(delay_k)(l, r, samples, mode, wow, lp, lc, lcc, fb, width, duck, mix, rdi);
  } else if (id == M_CHORUS) {
    float rate = 0.05f + P(slot, 0, 0) * 4.0f, depth = P(slot, 1, 0), width = P(slot, 2, 0), mix = P(slot, 3, 0);
    int cmode = PI(slot, 4, 0); float cfb = P(slot, 5, 0) * 0.9f, cdl = P(slot, 6, 0);   // MODE CHORUS/FLANGER/VIBRATO, FEEDBACK, DELAY
    float base = cmode == 1 ? 24.0f + cdl * 20.0f : 240.0f + cdl * 200.0f, swing = cmode == 1 ? 200.0f : 600.0f;
    if (cmode == 2) mix = 1.0f;
    // the delay's centre, its depth and the mix ramp across the block from the last block's: a knob turned moved
    // the taps in jumps (11 Nov 2026)
    static float ch_base0 = -1.0f, ch_dep0, ch_mix0;
    if (ch_base0 < 0.0f) { ch_base0 = base; ch_dep0 = depth; ch_mix0 = mix; }
    const float dbs = (base - ch_base0) * (1.0f / BLOCK), ddp = (depth - ch_dep0) * (1.0f / BLOCK), dmx = (mix - ch_mix0) * (1.0f / BLOCK);
    { float tb = base, td = depth, tm = mix; base = ch_base0; depth = ch_dep0; mix = ch_mix0; ch_base0 = tb; ch_dep0 = td; ch_mix0 = tm; }
    const float dph = rate / SR;
    RAM_CALL(chorus_k)(l, r, base, dbs, depth, ddp, mix, dmx, dph, swing, width, cfb, cmode);
  }
}

// ------------------------------------------------------------------ block + render
#ifdef RACK_FM1
// The FM-1's second core (the platform's worker, given by set_worker): with 2 or more voices it renders the upper
// half (the larger half: the first core also runs the modulators, effects and master) into its own mix while the
// first core renders the rest; then the two mixes are added. Without a worker, or when it can't take the job or
// drops it, the first core renders every voice. The voices share nothing they write (each its own state and
// scratch; stmlib's Random is shared, so its numbers may repeat across cores); the parameters, routes and
// modulators they read only change between blocks.
static int par_from_ = 0;
static int arr_info(int what) { return what == 10 ? par_from_ : what == 11 ? (int)rv_post_ : rv_early_; }   // 10: the second core's first voice, 11: the reverb's job after its slot (1) or early on the first core (0), 12: the slot of the reverb run a block behind (-1: none), 13: the reverb's job rides in Clouds' (1)
EXPORT void set_worker(rack_run_fn run, rack_wait_fn wait) {
  par_run_ = run; par_wait_ = wait;
}
// update 9: the barrier and the "is it taking jobs" call of the platform, and (the benchmark only) a clock for the cores' own times
EXPORT void set_worker_ex(void (*sync)(void), int (*on)(void)) {
  par_sync_ = sync; par_on_ = on;
}
EXPORT void set_ticks(uint32_t (*ticks)(void)) { ticks_ = ticks; }
// the overload guard's question: would one voice fewer relieve the core that is overloaded? (Always yes: the voices are the only thing that shifts.)
EXPORT int shed_helps() { return 1; }
EXPORT uint32_t worker_blocks() { return par_blocks_; }
// 2.43 run-time switches (the benchmark's A/B; the firmware never calls them): the reverb's job after its slot on the second core (1, the default) or the first core's early work (0, 2.42);
// the voices' learnt split on (1, the default) or the table's alone (0: the host's instruction counts need a split that does not follow a clock)
EXPORT void set_rv_post(int on) { rv_post_opt_ = on != 0; if (!on) rv_want_ = 0; }
EXPORT void set_split_learn(int on) { split_learn_ = on != 0; if (!on) drum_bias_ = 0; }
// 2.46 (the benchmark's A/B; the firmware never calls it): the arrangement of the two cores. 0 = the engine's (since 2.47 the table alone, as 1; with RACK_LEARNER the table, then the measured balance), 1 = 2.42's (the table alone, the reverb early on the first core),
// 2 = 2.45's (the table with the reverb's job after its slot, and 2.43's learner; only in a build with RACK_BENCH_AB)
EXPORT void set_arrangement(int m) {
  split_learn_ = m == 0 ? LEARN_DEFAULT != 0 : m != 1; rv_post_opt_ = m == 0 ? LEARN_DEFAULT : (m != 1); drum_bias_ = 0; drum_cnt_ = 0; lv_a1_t_ = lv_a2_t_ = lv_c1_ = lv_c2_ = lv_u_ = lv_rv_ = lv_blk_ = 0; lv_prev_busy_ = lv_prev_blk_ = 0.0f; lv_last_ = 0; memset(lv_tabu_, 0, sizeof(lv_tabu_));
#ifdef RACK_BENCH_AB
  arr_old_ = m == 2;
#endif
  rv_want_ = m == 2 ? 1 : 0;
}
// what the cores did since the last reset: ticks the jobs took (summed where they ran), ticks the first core waited for one, blocks
// (*inl: always 0 since 2.48)
EXPORT void core_stats(uint32_t* job, uint32_t* wait, uint32_t* inl) {
  *job = st_job_; *wait = st_wait_;
  *inl = 0;
}
EXPORT void core_stats_reset() {
  st_job_ = 0; st_wait_ = 0;
}
static void par_job(uint32_t) {
  uint32_t t0 = ticks_ ? ticks_() : 0;
  memset(par_l_, 0, sizeof(par_l_)); memset(par_r_, 0, sizeof(par_r_));
  for (int i = par_from_; i < nvoices_; ++i) render_voice(i, par_l_, par_r_, 1);
  voices24_flush(1, par_l_, par_r_);   // 2.51: the voices rendered at 24 kHz, up to 48 kHz and into this core's sum
#ifdef HAVE_DRUMS
  if (drum_in_job_) { drums_render(); ++drum_blk_job_; }   // FM1 Phase 2 step 1
#endif
  if (ticks_) { drum_job_now_ = ticks_() - t0; st_job_ += drum_job_now_; }
}
static void early_work();
static void render_voices() {
#ifdef HAVE_DRUMS
  bal_shared_ = 0;
#endif
  // the second core takes voices par_from_ up; the first runs Rings and the reverb a block behind (early_work), then
  // its own voices. With one core the same work runs in the same order (the modules share one random number
  // generator, so one order keeps one sound)
  // The first core's share evens the two out: its early work counts as so many voices (Rings about 1.85, with
  // STR+VERB 2.2, the reverb 1.4; from the 13 Nov 2026 run, against a Plaits voice), and each core takes half of
  // what is left (14 Nov: was a third with Rings, half without, which left the reverb's 28 % on top of the first
  // core's half: six 2OP FM voices with a reverb were 3 + reverb against 3; now 2 + reverb against 4)
  float early = 0.0f;
  if (mod_id_[S_SHP] == M_RINGS) early += PI(S_SHP, 0, 0) == 5 ? 2.2f : 1.85f;
  // 2.46: the table counts the reverb as the first core's early work wherever it runs (2.42's split, and the one core's sum order of 2.45): where the reverb really runs
  // is the learner's (rv_want_), and so is the rest: a voice's worth up or down from this table, from what each core measured
  if (rv_early_ >= 0 && (!rv_post_ || !arr_old_)) early += 1.4f;
#ifdef HAVE_DRUMS
  if (drum_pending_) early -= drums_load();   // the drums are the second core's: each sounding one counts as the voices its model costs (DM_COST), so the first core takes that many more
#endif
  int first = (int)floorf((nvoices_ - early) * 0.5f + 0.5f);
#ifdef HAVE_DRUMS
  first += drum_bias_;   // 2.43: always (the learnt split), not only with drums
  if (!drum_pending_ && nvoices_ >= 2 && first >= nvoices_) first = nvoices_ - 1;   // the second core keeps a voice: it is what the split learns from
#endif
  par_from_ = first < 0 ? 0 : first > nvoices_ ? nvoices_ : first;
#ifdef HAVE_DRUMS
  drum_in_job_ = drum_pending_;
  uint32_t t_fork = ticks_ ? ticks_() : 0;
  bool shared = par_run_ && (par_from_ < nvoices_ || drum_pending_) && par_run_(par_job, 0);
  drum_shared_ = shared && drum_pending_ ? 1 : 0;
  bal_shared_ = shared ? 1 : 0;
#else
  bool shared = par_run_ && par_from_ < nvoices_ && par_run_(par_job, 0);
#endif
  early_work();
  uint32_t tv0 = ticks_ ? ticks_() : 0;
  for (int i = 0; i < par_from_; ++i) render_voice(i, blk_l_, blk_r_);
  voices24_flush(0, blk_l_, blk_r_);
  if (ticks_) { lv_u_now_ = ticks_() - tv0; int a = 0; for (int i = 0; i < par_from_; ++i) a += (vs_[i].active || vs_[i].stage) ? 1 : 0; lv_a1_ = (uint8_t)a; }   // 2.46: what the first core's own voices took
  if (shared) {
    uint32_t t0 = ticks_ ? ticks_() : 0;
#ifdef HAVE_DRUMS
    drum_c1_now_ = t0 - t_fork;
#endif
    int rc = par_wait_();
    if (ticks_) { drum_wait_now_ = ticks_() - t0; st_wait_ += drum_wait_now_; }
    if (rc == 0) ++par_blocks_; else par_job(0);
  } else par_job(0);   // one core, or the second dropped it: the first does the second's share last
  for (int n = 0; n < BLOCK; ++n) { blk_l_[n] += par_l_[n]; blk_r_[n] += par_r_[n]; }
}
#endif
#ifdef RACK_FM1
static void run_rings_shared() {
  rings::Part& r = rings_[0];
  const VoiceState* v = &vs_[rings_last_];
  int rmodel = rings_fm1_model(PI(S_SHP, 0, v));
  if (rmodel == 5 && !rings_rev_) rmodel = 2;
  r.set_model((rings::ResonatorModel)rmodel);
  rings::Patch rp; rp.structure = P(S_SHP, 1, v); rp.brightness = P(S_SHP, 2, v);
  rp.damping = P(S_SHP, 3, v); rp.position = P(S_SHP, 4, v);
  float rt = P(S_SHP, 8, v), rf = P(S_SHP, 9, v), mix = P(S_SHP, 6, v), spread = P(S_SHP, 7, v);
  float level = P(S_AMP, 7, v), wet = 4.0f * level * level * mix;   // as a voice's AMP gain, without its envelope
  static float wet_last = -1.0f;
  float wet0 = wet_last < 0.0f ? wet : wet_last;
  wet_last = wet;
  // Rings runs at 24 kHz on the FM-1 (engine/shim/rings/dsp/dsp.h): its excitation down and its output back up
  // through the halfband filter (Half24Down/Up; a mean of each pair and a straight line between let the source's top
  // fold into the strings' middle, 11 Nov 2026)
  static Half24Down rdown; static Half24Up rup1, rup2;
  float x48[BLOCK], in[BLOCK / 2], o1[BLOCK / 2], o2[BLOCK / 2], w1[BLOCK], w2[BLOCK];
  for (int n = 0; n < BLOCK; ++n) x48[n] = rings_ex_[n];
  rdown.run(x48, in);
  rings::PerformanceState ps;
  ps.internal_exciter = PI(S_SHP, 10, v) == 1; ps.internal_strum = false; ps.internal_note = false;
  ps.tonic = 0.0f; ps.fm = 0.0f; ps.chord = PI(S_SHP, 11, v);
  // Rings takes at most 24 samples (1 ms at its 24 kHz) a call: a block of 96 is two calls, each with its own strum (one a millisecond: a chord's notes follow each other that far apart, as with blocks of 48)
  for (int c = 0; c < BLOCK / 2; c += 24) {
    ps.strum = rings_qn_ > 0;
    if (ps.strum) { rings_note_ = rings_q_[0]; for (int k = 1; k < rings_qn_; ++k) rings_q_[k - 1] = rings_q_[k]; --rings_qn_; }
    ps.note = rt != 0.0f || rf != 0.0f ? rings_note_ + floorf(rt + 0.5f) + rf : rings_note_;
    r.Process(ps, rp, in + c, o1 + c, o2 + c, 24);
  }
  rup1.run(o1, w1); rup2.run(o2, w2);
  for (int n = 0; n < BLOCK; ++n) {
    float c = (w1[n] + w2[n]) * 0.5f;
    float wn = wet0 + (wet - wet0) * (float)(n + 1) * (1.0f / BLOCK);   // ramped from the last block's (a knob, a macro)
    blk_l_[n] += (c + (w1[n] - c) * spread) * wn;
    blk_r_[n] += (c + (w2[n] - c) * spread) * wn;
  }
}
#endif
#ifdef RACK_FM1
static void early_work() {
  if (mod_id_[S_SHP] == M_RINGS) run_rings_shared();
  if (rv_early_ >= 0 && !rv_post_) {
    uint32_t t0 = ticks_ ? ticks_() : 0;
    reverb_wet(rv_early_, rv_in_l_, rv_in_r_, rv_wet_l_, rv_wet_r_);
    if (ticks_) rv_t_now_ = ticks_() - t0;
    rv_t_core2_ = 0;
  }
}
#endif
static void process_block_();
#ifdef HAVE_DRUMS
// the drums' guard: with drums sounding, the first core's wait at the join (smoothed over 16 blocks) over 1/16 of the block (smoothed likewise) says the second
// core, which carries them, is the slow one: the drums then sound 2 voices at most (DRUM_MAX_SLOW) until the wait is under 1/32. It never waits longer than it has to:
// the extra work is shed at the hits, 8 ms fades, and the first core is not asked to wait for what it can do without.
// 2.43: the split of the voices, learnt with or without drums (it was only with drums sounding): the second core's job against the first core's own work before the join; a voice's
// worth apart or more moves one voice. A voice's worth is the two cores' work over the voices sounding (a sparse chord is not spread over the idle ones).
#ifdef RACK_BENCH_AB
static void split_learn_old() {
  if (!split_learn_ || !bal_shared_ || !ticks_) return;
  drum_c1_avg_ = (uint32_t)((int32_t)drum_c1_avg_ + ((int32_t)drum_c1_now_ - (int32_t)drum_c1_avg_) / 16);
  drum_c2_avg_ = (uint32_t)((int32_t)drum_c2_avg_ + ((int32_t)drum_job_now_ - (int32_t)drum_c2_avg_) / 16);
  if (++drum_cnt_ >= 32) {
    drum_cnt_ = 0;
    int act = 0; for (int i = 0; i < nvoices_; ++i) act += (vs_[i].active || vs_[i].stage) ? 1 : 0;
    const float unit = (float)(drum_c1_avg_ + drum_c2_avg_) / (float)(act > 0 ? act : 1);
    const float d = (float)drum_c2_avg_ - (float)drum_c1_avg_;
    if (d > unit && drum_bias_ < 6) ++drum_bias_;
    else if (d < -unit && drum_bias_ > -6) --drum_bias_;
  }
}
#endif
// 2.46: the balance of the two cores from what each really did. The busier core's load is what is to come down, and the block's length (the CPU figure, the deadline) is not to go up: the block is
// the first core's work before the join (the early work, its voices), or the second core's job where that is longer, then the effects chain and the master after it (they cannot start before
// the voices are summed). Every 32 blocks the one move is made that most lowers the busier core's load (a voice, by its measured cost on the first core, to the other core or back; the reverb's
// job out to the second core, where the chain after its slot hides it, or back) among those that leave the block no more than 2 % longer, and when it gains at least a quarter of its size.
// The next round looks at what it did, smoothed: a move that did not lower the busier core by 1.5 %, or lengthened the block by more than 2 %, is undone and not tried again for eight rounds.
// (2.43's learner weighed the job against the first core's work before the join, moved a voice only past the average cost of one with a job's fixed cost in it, and counted the reverb on neither core.)
static void split_learn(uint32_t blk_ticks) {
  if (!split_learn_ || !ticks_ || !par_run_ || (par_on_ && !par_on_())) return;
  const bool rvc2 = rv_out_was_ != 0;
  const uint32_t w = (bal_shared_ ? drum_wait_now_ : 0u) + rv_wait_now_;
  const uint32_t c1 = blk_ticks > w ? blk_ticks - w : 0u;
  const uint32_t a2 = bal_shared_ ? drum_job_now_ : 0u;
  const uint32_t c2 = a2 + (rvc2 ? rv_t_now_ : 0u);
  lv_a1_t_ = (uint32_t)((int32_t)lv_a1_t_ + ((int32_t)drum_c1_now_ - (int32_t)lv_a1_t_) / 16);
  lv_a2_t_ = (uint32_t)((int32_t)lv_a2_t_ + ((int32_t)a2 - (int32_t)lv_a2_t_) / 16);
  lv_c1_ = (uint32_t)((int32_t)lv_c1_ + ((int32_t)c1 - (int32_t)lv_c1_) / 16);
  lv_c2_ = (uint32_t)((int32_t)lv_c2_ + ((int32_t)c2 - (int32_t)lv_c2_) / 16);
  lv_blk_ = (uint32_t)((int32_t)lv_blk_ + ((int32_t)blk_ticks - (int32_t)lv_blk_) / 16);
  if (lv_a1_ > 0) { uint32_t u = lv_u_now_ / lv_a1_; lv_u_ = (uint32_t)((int32_t)lv_u_ + ((int32_t)u - (int32_t)lv_u_) / 16); }
  if (rv_early_ >= 0 && rv_t_now_ && !rv_t_core2_) lv_rv_ = (uint32_t)((int32_t)lv_rv_ + ((int32_t)rv_t_now_ - (int32_t)lv_rv_) / 16);
  if (++drum_cnt_ < 32) return;
  drum_cnt_ = 0;
  for (int i = 1; i < 5; ++i) if (lv_tabu_[i]) --lv_tabu_[i];
  const float busy = (float)(lv_c1_ > lv_c2_ ? lv_c1_ : lv_c2_), blk = (float)lv_blk_;
  if (lv_last_) {                                          // look at the last move
    const int m = lv_last_; lv_last_ = 0;
    if (busy > lv_prev_busy_ * 0.985f || blk > lv_prev_blk_ * 1.02f) {
      if (m == 1) ++drum_bias_; else if (m == 2) --drum_bias_; else if (m == 3) rv_want_ = 0; else rv_want_ = 1;
      lv_tabu_[m] = 8;
      return;
    }
  }
  const float a1 = (float)lv_a1_t_, a2f = (float)lv_a2_t_, c1f = (float)lv_c1_, c2f = (float)lv_c2_, u = (float)lv_u_, r = (float)lv_rv_;
  const float post = blk - (a1 > a2f ? a1 : a2f);          // what the first core does after the join
  float best = busy; int act = 0;
  for (int m = 1; m <= 4; ++m) {
    float s, d1, d2;                                       // the move's size, and what it adds to the first core's work before the join (d1) and the second's (d2)
    if (m == 1) { if (!(par_from_ > 0 && drum_bias_ > -6 && u > 0.0f)) continue; s = u; d1 = -u; d2 = u; }
    else if (m == 2) { if (!(par_from_ < nvoices_ && drum_bias_ < 6 && u > 0.0f)) continue; s = u; d1 = u; d2 = -u; }
    else if (m == 3) { if (!(!rv_want_ && rv_early_ >= 0 && rv_post_opt_ && r > 0.0f)) continue; s = r; d1 = -r; d2 = 0.0f; }
    else { if (!(rv_want_ && rv_early_ >= 0 && r > 0.0f)) continue; s = r; d1 = r; d2 = 0.0f; }
    if (lv_tabu_[m]) continue;
    const float n1 = a1 + d1, n2 = a2f + d2, nT = (n1 > n2 ? n1 : n2) + post;
    const float nc1 = c1f + d1, nc2 = c2f + (m == 3 ? r : m == 4 ? -r : d2), nb = nc1 > nc2 ? nc1 : nc2;
    if (nT > blk * 1.02f || nb > busy - 0.25f * s || nb >= best) continue;
    best = nb; act = m;
  }
  if (act == 1) --drum_bias_; else if (act == 2) ++drum_bias_; else if (act == 3) rv_want_ = 1; else if (act == 4) rv_want_ = 0;
  if (act) { lv_last_ = (int8_t)act; lv_prev_busy_ = busy; lv_prev_blk_ = blk; }
}
static void drum_account(uint32_t blk_ticks, bool had_drums) {
  drum_shared_ = drum_shared_ && had_drums;
  if (!had_drums) { drum_slow_ = 0; drum_wait_avg_ = drum_blk_avg_ = 0; return; }
  uint32_t w = drum_wait_now_;
  drum_wait_avg_ = (uint32_t)((int32_t)drum_wait_avg_ + ((int32_t)w - (int32_t)drum_wait_avg_) / 16);
  drum_blk_avg_ = (uint32_t)((int32_t)drum_blk_avg_ + ((int32_t)blk_ticks - (int32_t)drum_blk_avg_) / 16);
  if (drum_busy_ == 0) { drum_slow_ = 0; return; }
  if (!drum_slow_ && drum_wait_avg_ * 16u > drum_blk_avg_) drum_slow_ = 1;
  else if (drum_slow_ && drum_wait_avg_ * 32u < drum_blk_avg_) drum_slow_ = 0;
  if (drum_slow_ && drum_busy_ == 2)   // the third voice goes at once, not at the next hit
    for (int k = 0, n = 0; k < DR_N; ++k) {
      DrumVoice& u = drum_->v[k];
      if (!u.active || u.fading) continue;
      if (++n > DRUM_MAX_SLOW) { u.dec = expf(-6.9077553f / (0.008f * SR)); u.fading = 1; }
    }
}
#endif
static void pump_step() {
  if (pump_hit_) { pump_hit_ = 0; pump_t_ = 0.0f; }
  pump_g0_ = pump_g1_;
  if (pump_t_ < pump_rel_) {
    pump_t_ += BLOCK / SR;
    float u = pump_t_ / pump_rel_;
    if (u >= 1.0f) { pump_c_ = 0.0f; pump_t_ = 1.0e9f; }
    else pump_c_ = powf(1.0f - u, 0.5f * powf(6.0f, pump_shape_));
  } else { pump_c_ = 0.0f; pump_t_ = 1.0e9f; }   // (a RELEASE shortened past the curve's place ends it: lengthening it again does not bring it back)
  pump_g1_ = 1.0f - pump_depth_ * pump_c_;
}
static inline void pump_apply(bool post) {
  if (pump_depth_ <= 0.0f || (pump_g0_ == 1.0f && pump_g1_ == 1.0f)) return;
  if (pump_tgt_ == (post ? 0 : 1)) return;   // 0: before the effects only, 1: after only, 2: both (each the square root)
  float a = pump_g0_, b = pump_g1_;
  if (pump_tgt_ == 2) { a = sqrtf(a); b = sqrtf(b); }
  float g = a, d = (b - a) * (1.0f / BLOCK);
  for (int n = 0; n < BLOCK; ++n) { blk_l_[n] *= g; blk_r_[n] *= g; g += d; }
}
static void process_block() {
#ifdef HAVE_DRUMS
  drum_wait_now_ = 0;
#endif
  rv_wait_now_ = 0; rv_t_now_ = 0; rv_out_was_ = 0;
  process_block_();
}
static void process_block_() {
  glide_step();
  float bpm = base_[S_GLO][0] > 1.0f ? base_[S_GLO][0] : 112.0f;
  clk_advance(BLOCK / SR * bpm / 60.0f * 4.0f);
  for (int i = 0; i < NEXT; ++i) ext_cur_[i] += (ext_tgt_[i] - ext_cur_[i]) * (BLOCK >= 96 ? ext_slew_[i] * (2.0f - ext_slew_[i]) : ext_slew_[i]);   // (2.51: two blocks of 48 in one)
  run_lfos();
  run_mod(0); run_mod(1);
  if (shrink_to_) {   // fewer voices: once the ones going have faded out
    bool done = true;
    for (int i = shrink_to_; i < nvoices_; ++i) if (vs_[i].active) done = false;
    if (done) { nvoices_ = shrink_to_; shrink_to_ = 0; }
  }
  memset(blk_l_, 0, sizeof(blk_l_)); memset(blk_r_, 0, sizeof(blk_r_));
  pump_step();
#ifdef RACK_FM1
  if (mod_id_[S_SHP] == M_RINGS) { memset(rings_in_, 0, sizeof(rings_in_)); rings_dry_g_ = 1.0f - P(S_SHP, 6, 0); }
  for (int k = 0; k < 2; ++k)   // an effect switched on again: its buffers cleared (set_fx_bypass)
    if (fx_clear_[k]) {
      fx_clear_[k] = 0; init_fx(mod_id_[S_FX1 + k]);
      if (mod_id_[S_FX1 + k] == M_REVERB) { memset(rv_wet_l_, 0, sizeof(rv_wet_l_)); memset(rv_wet_r_, 0, sizeof(rv_wet_r_)); }
    }
  rv_early_ = (mod_id_[S_FX1] == M_REVERB) != (mod_id_[S_FX2] == M_REVERB) ? (mod_id_[S_FX1] == M_REVERB ? S_FX1 : S_FX2) : -1;
  if (rv_early_ >= 0 && fx_off_[rv_early_ - S_FX1]) rv_early_ = -1;   // switched off: not run a block behind either
#ifdef HAVE_DRUMS
  drum_r_ = drum_w_; drum_w_ ^= 1; drum_ok_[drum_w_] = 0;       // the block before's drums are read now, this block's are written (by a job, or the first core)
  drum_pending_ = drum_ && drums_any() ? 1 : 0; drum_in_job_ = 0;
#endif
  rv_post_ = 0;
  render_voices();
  pump_apply(false);
#ifdef HAVE_DRUMS
  if (drum_ok_[drum_r_]) { const float* wl = drum_->out[drum_r_][2]; const float* wr = drum_->out[drum_r_][3]; for (int n = 0; n < BLOCK; ++n) { blk_l_[n] += wl[n]; blk_r_[n] += wr[n]; } }   // the drums' wet part, into the effects
#endif
  if (mod_id_[S_SHP] == M_RINGS) {   // this block's excitation and strums, for Rings next block
    for (int n = 0; n < BLOCK; ++n) rings_ex_[n] = rings_in_[0][n] + rings_in_[1][n];
    for (int c = 0; c < 2; ++c) { for (int k = 0; k < rings_nqn_[c] && rings_qn_ < 8; ++k) rings_q_[rings_qn_++] = rings_nq_[c][k]; rings_nqn_[c] = 0; }
    if (rings_nl_[1] >= 0) rings_last_ = rings_nl_[1]; else if (rings_nl_[0] >= 0) rings_last_ = rings_nl_[0];   // the highest voice struck
    rings_nl_[0] = rings_nl_[1] = -1;
  }
#else
  for (int i = 0; i < nvoices_; ++i) render_voice(i, blk_l_, blk_r_);
  pump_apply(false);
#endif
  run_fx(S_FX1, blk_l_, blk_r_);
  run_fx(S_FX2, blk_l_, blk_r_);
  pump_apply(true);
#ifdef HAVE_DRUMS
  if (drum_ok_[drum_r_]) { const float* dl = drum_->out[drum_r_][0]; const float* dr = drum_->out[drum_r_][1]; for (int n = 0; n < BLOCK; ++n) { blk_l_[n] += dl[n]; blk_r_[n] += dr[n]; } }   // ... and the dry part, after them
#endif
  run_master(blk_l_, blk_r_, master_ * 0.9f);   // (the master gain and the soft clip are inside it, 2.36)
#ifdef RACK_FM1
  rv_join();
#endif
}

EXPORT void render(int n) {
  if (n > OUTN) n = OUTN;
  float pkl = peak_l_, pkr = peak_r_;   // 2.36: the block's samples copied a run at a time, the peak taken in the same pass (the same values as before)
  for (int i = 0; i < n;) {
    if (blk_pos_ >= BLOCK) { process_block(); blk_pos_ = 0; }
    int k = n - i < BLOCK - blk_pos_ ? n - i : BLOCK - blk_pos_;
    const float* sl = blk_l_ + blk_pos_; const float* sr = blk_r_ + blk_pos_;
    float* dl = out_l_ + i; float* dr = out_r_ + i;
    memcpy(dl, sl, (size_t)k * sizeof(float)); memcpy(dr, sr, (size_t)k * sizeof(float));
    for (int j = 0; j < k; j += 2) {   // (update 42: the peak meter looks at every second sample)
      float a = fabsf(sl[j]), b = fabsf(sr[j]); if (a > pkl) pkl = a; if (b > pkr) pkr = b;
    }
    blk_pos_ += k; i += k;
  }
  peak_l_ = pkl; peak_r_ = pkr;
#ifndef RACK_FM1
  for (int i = 0; i < 128 && i < n; ++i) scope_[i] = (out_l_[i] + out_r_[i]) * 0.5f;
#endif
}

// monitor: what the screen draws. 0-15 modulated params of `slot` (as the most recent voice hears them),
// 16 envs, 22 mod envs, 28 gates, 34 notes, 40 mod outs, 44 lfos, 47 clock (16ths), 48 peaks, 50 route values,
// 62 last voice, 63 voices; 64-159 Grids levels (3 x 32) when `slot` holds Grids; 160-161 master gain reduction; 168-183 params 16-31; 200-263 the WAVE source's wave.
static float mon_[264];   // 200-263: the wavetable source's wave (64 points)
EXPORT float* monitor(int slot) {
  const VoiceState* v = &vs_[last_voice_];
  if (slot >= 0 && slot < NSLOT) { for (int p = 0; p < 16; ++p) mon_[p] = P(slot, p, v); for (int p = 16; p < 32; ++p) mon_[168 + p - 16] = P(slot, p, v); }
  for (int i = 0; i < MAXV; ++i) {
    mon_[16 + i] = vs_[i].env; mon_[22 + i] = vs_[i].menv;
    mon_[28 + i] = i < nvoices_ ? (vs_[i].gate ? 1.0f : vs_[i].stage ? 0.5f : 0.0f) : -1.0f;
    mon_[34 + i] = vs_[i].cur_note;
  }
  for (int i = 0; i < 4; ++i) mon_[40 + i] = mod_out_[i];
  for (int i = 0; i < 3; ++i) mon_[44 + i] = lfo_val_[i];
  mon_[47] = CLK();
  mon_[48] = peak_l_; mon_[49] = peak_r_; peak_l_ *= 0.5f; peak_r_ *= 0.5f;
  for (int i = 0; i < 12; ++i) {
    const Route& r = routes_[i];
    float x = 0.0f;
    if (r.src != SR_NONE) { x = source_value(r.src, v) * (r.amt + rowoff_[i]); if (r.via != SR_NONE) x *= source_value(r.via, v); }
    mon_[50 + i] = x;
  }
  mon_[62] = (float)last_voice_; mon_[63] = (float)nvoices_;
  mon_[160] = comp_gr_db_; mon_[161] = lim_gr_db_;
#ifdef HAVE_WAVE
  if (mod_id_[S_SRC] == M_WAVE) rackwave::Osc::View(clampf(P(S_SRC, 1, v), 0.0f, 1.0f), clampf(P(S_SRC, 2, v), 0.0f, 1.0f), clampf(P(S_SRC, 0, v), 0.0f, 1.0f), mon_ + 200);   // the wave at the scan position (the most recent voice's)
#endif
  if ((slot == S_MODA || slot == S_MODB) && mod_id_[slot] == M_GRIDS)
    for (int inst = 0; inst < 3; ++inst) for (int st = 0; st < 32; ++st) mon_[64 + inst * 32 + st] = grids_level(slot, inst, st) / 255.0f;
  return mon_;
}
EXPORT float voice_env(int i) { return vs_[i].env; }

// ------------------------------------------------------------------ drums: the C interface (rack.h)
// A hit: voice 0-3, model (DM_*: KICK, SNARE, CYMBAL, STRUCK DRUM, STRUCK BELL, FILTERED NOISE, CLOCKED NOISE, PARTICLE NOISE, TWIN PEAKS), the
// note (MIDI number, as a synth voice's), the model's two parameters (0..1), DECAY (seconds to fall 60 dB), LEVEL (the velocity in it), PAN
// (-1..1) and SEND (0..1: how much goes through the effects). A hit on a sounding voice cuts its tail (the voice is mono). Without drums in the build
// (or with no room in the arena) these do nothing.
EXPORT void drum_hit(int voice, int model, float note, float p1, float p2, float decay, float level, float pan, float send) {
#ifdef HAVE_DRUMS
  if (!drum_ || voice < 0 || voice >= DR_N || model < 0 || model >= DM_N) return;
  DrumVoice& v = drum_->v[voice];
  {   // at most DRUM_MAX_SOUNDING voices at once (2 while the second core is slow): a hit on a voice not sounding, with the limit reached, takes the quietest one's place
    int n = 0, q = -1; float qe = 1.0e9f;
    for (int i = 0; i < DR_N; ++i) {
      const DrumVoice& u = drum_->v[i];
      if (i == voice || !u.active || u.fading) continue;
      ++n;
      if (u.env < qe) { qe = u.env; q = i; }
    }
    if (n >= (drum_slow_ && drum_busy_ == 2 ? DRUM_MAX_SLOW : DRUM_MAX_SOUNDING) && q >= 0) { drum_->v[q].dec = expf(-6.9077553f / (0.008f * SR)); drum_->v[q].fading = 1; }
  }
  if (voice == 0) pump_hit_ = 1;                    // the kick: the pump's curve (update 41 step 5)
  if (v.active) v.off = v.last;                     // a hit on a sounding voice (the voice is mono): its last sample carries on and falls away, not a step
  else v.off = 0.0f;
  v.model = (uint8_t)model; v.fading = 0;
  v.shape = (uint8_t)DM_SHAPE[model];
  v.pitch = (int16_t)clampf((note + 12.0f) * 128.0f, 0.0f, 16383.0f);   // as the synth's Braids voice: tuned for 96 kHz, asked an octave up
  v.pitch2 = (int16_t)clampf((note + 24.0f) * 128.0f, 0.0f, 16383.0f);
  v.hr = 0;
  v.p1 = (int16_t)(clampf(p1, 0.0f, 1.0f) * 32767.0f); v.p2 = (int16_t)(clampf(p2, 0.0f, 1.0f) * 32767.0f);
  decay = clampf(decay, 0.02f, 4.0f);
  v.bg = v.cg = v.sg = 0.0f;
  if (model == DM_KICK) {   // the body: sine from 3x its note down to the note in 18 + 40 x DECAY ms (20-75), a 2.2 kHz click of 1 ms
    const float fe = 440.0f * exp2f((clampf(note, 12.0f, 96.0f) - 69.0f) * (1.0f / 12.0f)) * (1.0f / SR);
    const float tau = clampf(0.018f + 0.040f * decay, 0.020f, 0.075f);
    v.bph = v.cph = 0.0f; v.bf = fe; v.bfx = 2.0f * fe; v.bfd = expf(-1.0f / (tau * SR));
    v.bg = 0.25f + 0.6f * clampf(p1, 0.0f, 1.0f); v.cenv = 1.0f; v.cg = 0.10f + 0.20f * clampf(p2, 0.0f, 1.0f);
  } else if (voice == 2) {  // the hat voice: its second knob is also the sizzle
    v.sg = 0.15f + 0.85f * clampf(p2, 0.0f, 1.0f); v.hp = v.r1 = v.r2 = v.olp = 0.0f; v.rng = 0x2545F491u;
    for (int k = 0; k < 4; ++k) v.sph[k] = 0.25f * (float)k;
  }
  v.dec = expf(-6.9077553f / (decay * SR));
  v.env = 1.0f;
#ifdef RACK_FM1
  // the tonal models only: a noise at half the rate puts the same power in half the band (+3 dB below 12 kHz), so SNARE, the noises and the CYMBAL stay at 48 kHz
  v.hr = (Q_ON(QB_VHALF) && v.sg == 0.0f && (model == DM_KICK || model == DM_STRUCK_DRUM || model == DM_STRUCK_BELL) && note + 24.0f <= 100.0f) ? 1 : 0;
#endif
  level = clampf(level, 0.0f, 2.0f); send = clampf(send, 0.0f, 1.0f); pan = clampf(pan, -1.0f, 1.0f);
  const float pl = pan > 0.0f ? 1.0f - pan : 1.0f, pr = pan < 0.0f ? 1.0f + pan : 1.0f;
  v.gl = level * (1.0f - send) * pl; v.gr = level * (1.0f - send) * pr; v.wl = level * send * pl; v.wr = level * send * pr;
  v.osc.set_shape((braids::DigitalOscillatorShape)v.shape);
  v.osc.Strike();
  v.active = 1;
#else
  (void)voice; (void)model; (void)note; (void)p1; (void)p2; (void)decay; (void)level; (void)pan; (void)send;
#endif
}
// the firmware's pattern is playing (1) or not (0)
EXPORT void drum_run(int on) {
#ifdef HAVE_DRUMS
  drum_run_ = on != 0;
#else
  (void)on;
#endif
}
// IF BUSY: 0 NONE, 1 REVERB (the reverb's tank at its leanest while the drums run and the second core is slow: reverb_wet), 2 VOICES (a drum voice drops while it is slow: drum_account; and the overload guard's own shedding)
EXPORT void drum_busy(int mode) {
#ifdef HAVE_DRUMS
  drum_busy_ = (uint8_t)(mode < 0 ? 0 : mode > 2 ? 2 : mode);
#else
  (void)mode;
#endif
}
// a CHOKE: the voice dies away in about 8 ms (not cut dead: that clicks); the next hit on it starts afresh. A voice not sounding is left alone.
EXPORT void drum_cut(int voice) {
#ifdef HAVE_DRUMS
  if (!drum_ || voice < 0 || voice >= DR_N) return;
  drum_->v[voice].dec = expf(-6.9077553f / (0.008f * SR));
  drum_->v[voice].fading = 1;
#else
  (void)voice;
#endif
}
// all the drum voices silent at once
EXPORT void drum_off() {
#ifdef HAVE_DRUMS
  if (drum_) for (int i = 0; i < DR_N; ++i) drum_->v[i].active = 0;
#endif
}
// 0 voices sounding, 1 bytes the drums take of the arena (0: not built in), 2 1 while IF BUSY has a drum voice dropped (VOICES) or the reverb eased (REVERB), 3 blocks rendered in a job, 4 blocks rendered
// by the first core, 5 1 when the drums have room in the arena
EXPORT int drum_status(int what) {
#ifdef HAVE_DRUMS
  switch (what) {
    case 0: { int n = 0; if (drum_) for (int i = 0; i < DR_N; ++i) n += drum_->v[i].active ? 1 : 0; return n; }
    case 1: return (int)sizeof(DrumBus);
    case 2: return drum_run_ && drum_busy_ != 0 && drum_slow_ ? 1 : 0;
    case 3: return (int)drum_blk_job_;
    case 4: return (int)drum_blk_inl_;
    case 5: return drum_ ? 1 : 0;
  }
#else
  (void)what;
#endif
  return 0;
}
#if defined(HAVE_DRUMS) && defined(RACK_HOST_CHECKS)
// rack_host's check 12: the same inputs through the stock braids::MacroOscillator and through the drum copy, sample for sample. Per model, `blocks` engine
// blocks: pitch and the two parameters change every five blocks (from a fixed generator), a strike every 37. Returns the number of samples that differ
// (0 = bit-identical); drum_sizes(3) is the loudest sample of the stock output (so that silence cannot pass).
static int drum_id_peak_ = 0;
EXPORT int drum_identity(int model, int blocks, uint32_t seed) {
  static braids::MacroOscillator stock; static braids_drum::DrumOscillator drum;
  static int16_t A[800 * 48], B[800 * 48];
  if (model < 0 || model >= DM_N || blocks > 800) return -1;
  const int macro = DM_SHAPE[model] + braids::MACRO_OSC_SHAPE_TRIPLE_RING_MOD;
  for (int pass = 0; pass < 2; ++pass) {
    Random::Seed(seed);
    memset((void*)&stock, 0, sizeof(stock)); memset((void*)&drum, 0, sizeof(drum));
    uint32_t g = seed * 2654435761u + 12345u; int16_t pitch = 60 * 128, p1 = 16000, p2 = 16000;
    if (pass == 0) stock.Init(); else drum.Init();
    int16_t* out = pass == 0 ? A : B;
    for (int b = 0; b < blocks; ++b) {
      if (b % 5 == 0) {
        g = g * 1664525u + 1013904223u; pitch = (int16_t)((24 + (g >> 24) % 60 + 12) * 128);
        g = g * 1664525u + 1013904223u; p1 = (int16_t)((g >> 8) & 0x7FFF);
        g = g * 1664525u + 1013904223u; p2 = (int16_t)((g >> 8) & 0x7FFF);
      }
      uint8_t sync[24]; memset(sync, 0, sizeof(sync));
      for (int h = 0; h < 48; h += 24) {
        if (pass == 0) {
          stock.set_shape((braids::MacroOscillatorShape)macro); stock.set_pitch(pitch); stock.set_parameters(p1, p2);
          if (b % 37 == 0 && h == 0) stock.Strike();
          stock.Render(sync, out + b * 48 + h, 24);
        } else {
          drum.set_parameters(p1, p2); drum.set_pitch(pitch); drum.set_shape((braids::DigitalOscillatorShape)DM_SHAPE[model]);
          if (b % 37 == 0 && h == 0) drum.Strike();
          drum.Render(sync, out + b * 48 + h, 24);
        }
      }
    }
  }
  int bad = 0, pk = 0;
  for (int i = 0; i < blocks * 48; ++i) { bad += A[i] != B[i]; int a = A[i] < 0 ? -A[i] : A[i]; if (a > pk) pk = a; }
  drum_id_peak_ = pk;
  return bad;
}
EXPORT int drum_sizes(int what) {
  switch (what) { case 0: return (int)sizeof(braids_drum::DrumOscillator); case 1: return (int)sizeof(braids::MacroOscillator); case 2: return (int)sizeof(DrumBus); case 3: return drum_id_peak_; }
  return 0;
}
#endif
EXPORT float mod_value(int i) { return mod_out_[i]; }
