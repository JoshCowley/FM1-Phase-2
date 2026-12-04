// SPDX-License-Identifier: GPL-3.0
// FM1 Phase 2: licensed GPL-3.0, see LICENSE; third-party code and its licences: NOTICE.md.
/* q30_cost (2.51): the engine's cost per block on a computer, for the quality cut of 2.51. One case: a factory preset, N voices held as a chord
 * (a mono or legato preset one note), the drum track playing or not, rendered as the firmware renders it (rc_render, 256 codec frames a block,
 * the drum sequencer called each block as drumrun.c does), the second core's job run when the first waits for it (as bench_host does).
 * Under valgrind --tool=callgrind --instr-atstart=no the measured blocks' instructions are counted (CALLGRIND_TOGGLE_COLLECT): mode 0 both cores,
 * 1 the first core, 2 the second core's job; run without valgrind it times the same blocks instead.
 *   q30_cost PRESET NOTES DRUMS MODE [BLOCKS]       PRESET its name (underscores for spaces) or number; NOTES 1-6; DRUMS 0/1; MODE 0/1/2
 *   q30_cost --names                                the preset names, one a line
 *   q30_cost --wav PRESET NOTES DRUMS OUT.wav [secs]   the same render as a 16-bit stereo 44.1 kHz WAV (for the A/B listening and the measurements)
 * Env: Q30_Q = quality mask (needs a build with -DRACK_BENCH_AB: set_quality). Built by q30_build.sh. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <valgrind/callgrind.h>
#include "rack_core.c"
#include "drumseq.c"

void rk_drum_cut(int voice);
void rk_drum_hit(int voice, int model, float note, float p1, float p2, float decay, float level, float pan, float send);
void rk_drum_run(int on);
#ifdef RACK_BENCH_AB
void set_quality(unsigned m);               /* engine/rack.cc (RACK_BENCH_AB): the quality mask as a variable */
#endif

static int q_mode, q_collect;
static void (*q_job)(uint32_t);
static uint32_t q_arg;
static int q_run(void (*fn)(uint32_t), uint32_t arg) { q_job = fn; q_arg = arg; return 1; }
static void q_sync(void) { __sync_synchronize(); }
static int q_on(void) { return 1; }
static int q_wait(void)
{
    if (q_job) {
        int sel = q_collect && q_mode == 2;
        if (q_collect && q_mode == 1) CALLGRIND_TOGGLE_COLLECT;   /* the first core waits: off */
        if (sel) CALLGRIND_TOGGLE_COLLECT;
        q_job(q_arg);
        if (sel) CALLGRIND_TOGGLE_COLLECT;
        if (q_collect && q_mode == 1) CALLGRIND_TOGGLE_COLLECT;
        q_job = 0;
    }
    return 0;
}

static const int CH[6] = {48, 60, 64, 67, 71, 55};   /* C3 C4 E4 G4 B4 G3: a Cmaj7 */

static void setup(int k, int notes, int drums)
{
    int i;
    rk_seed(0x21u);
    rk_set_worker(q_run, q_wait);
    rk_set_worker_ex(q_sync, q_on);
    rc_pause();
    rc_load(k);
    rc_resume();
    if (rc_patch.mode != RVM_MONO && rc_patch.mode != RVM_LEGATO) rc_voices(notes);
    if (drums) {
        dr_hook_hit = rk_drum_hit; dr_hook_cut = rk_drum_cut; dr_hook_midi = 0; dr_hook_run = rk_drum_run;
        dr_hz = 44100.0f;
        dr_reset_state();
        dr.run = 0;
        dr_load_beat();
        dr_load_kit(0);
    }
    (void)i;
}
static uint32_t now_;
static void block(int32_t *lr, int drums, int started_notes, int notes)
{
    (void)started_notes; (void)notes;
    if (drums) {
        const float d = 44100.0f * 60.0f / 120.0f / 4.0f;
        if (!dr.run) dr_start(now_);
        dr_block(now_, 256, d);
    }
    rc_render(lr, 256, 8388607.0f * 0.7f);
    now_ += 256;
}

int main(int argc, char **argv)
{
    int k = -1, notes, drums, mode, blocks = 0, i, wav = 0;
    char nm[64];
    const char *pn, *out = 0;
    static int32_t lr[512];
    if (argc == 2 && !strcmp(argv[1], "--names")) { for (i = 0; i < NPRESETS; i++) puts(PRESETS[i].name); return 0; }
    if (argc >= 2 && !strcmp(argv[1], "--wav")) { wav = 1; argv++; argc--; }
    if (argc < 5) { fprintf(stderr, "q30_cost PRESET NOTES DRUMS MODE [BLOCKS] | --wav PRESET NOTES DRUMS OUT.wav [secs]\n"); return 1; }
    pn = argv[1];
    for (i = 0; pn[i] && i < 63; i++) nm[i] = pn[i] == '_' ? ' ' : pn[i];
    nm[i] = 0;
    for (i = 0; i < NPRESETS; i++) if (!strcmp(PRESETS[i].name, nm)) k = i;
    if (k < 0 && pn[0] >= '0' && pn[0] <= '9') k = atoi(pn);
    if (k < 0 || k >= NPRESETS) { fprintf(stderr, "no preset %s\n", pn); return 1; }
    notes = atoi(argv[2]); drums = atoi(argv[3]);
#ifdef RACK_BENCH_AB
    if (getenv("Q30_Q")) set_quality((unsigned)atoi(getenv("Q30_Q")));
#endif
    if (wav) {
        int secs = argc > 5 ? atoi(argv[5]) : 6, nb, b, j;
        FILE *f;
        int16_t *pcm;
        out = argv[4];
        nb = secs * 44100 / 256;
        pcm = (int16_t *)malloc((size_t)nb * 256 * 4);
        setup(k, notes, drums);
        {
            int nn = (rc_patch.mode == RVM_MONO || rc_patch.mode == RVM_LEGATO) ? 1 : notes;
            for (b = 0; b < nb; b++) {
                if (b == 4) for (j = 0; j < nn; j++) rc_note_on(CH[j], 0.8f);
                if (b == nb - 100) for (j = 0; j < nn; j++) rc_note_off(CH[j]);
                block(lr, drums, 0, nn);
                for (j = 0; j < 512; j++) { int v = lr[j] / 256; pcm[b * 512 + j] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
            }
        }
        f = fopen(out, "wb");
        { uint32_t n = (uint32_t)nb * 256u * 4u, v; uint16_t h;
          fwrite("RIFF", 1, 4, f); v = 36u + n; fwrite(&v, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); v = 16; fwrite(&v, 4, 1, f);
          h = 1; fwrite(&h, 2, 1, f); h = 2; fwrite(&h, 2, 1, f); v = 44100; fwrite(&v, 4, 1, f); v = 44100u * 4u; fwrite(&v, 4, 1, f);
          h = 4; fwrite(&h, 2, 1, f); h = 16; fwrite(&h, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&n, 4, 1, f); fwrite(pcm, 4, (size_t)nb * 256, f); }
        fclose(f);
        return 0;
    }
    mode = atoi(argv[4]);
    blocks = argc > 5 ? atoi(argv[5]) : (drums ? 344 : 60);
    q_mode = mode;
    setup(k, notes, drums);
    {
        int nn = (rc_patch.mode == RVM_MONO || rc_patch.mode == RVM_LEGATO) ? 1 : notes, j;
        for (j = 0; j < nn; j++) rc_note_on(CH[j], 0.8f);
        for (i = 0; i < 90; i++) block(lr, drums, 1, nn);      /* warm-up: the notes settle, the drums start; the measured bar then begins on the beat */
        if (drums) {                                           /* align the measured window to a bar line: run to the step clock's step 0 */
            while (dr.lstep[0] != 15 && i < 5000) { block(lr, drums, 1, nn); i++; }
        }
        if (getenv("Q30_TIME")) {
            struct timespec a, b;
            double best = 1e30;
            int rep;
            for (rep = 0; rep < 5; rep++) {
                int jj;
                clock_gettime(CLOCK_MONOTONIC, &a);
                for (jj = 0; jj < blocks; jj++) block(lr, drums, 1, nn);
                clock_gettime(CLOCK_MONOTONIC, &b);
                { double t = ((b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec)) / blocks; if (t < best) best = t; }
            }
            printf("%.0f ns/block\n", best);
            return 0;
        }
        CALLGRIND_START_INSTRUMENTATION;
        if (mode == 0 || mode == 1) CALLGRIND_TOGGLE_COLLECT;
        q_collect = 1;
        for (i = 0; i < blocks; i++) block(lr, drums, 1, nn);
        q_collect = 0;
        if (mode == 0 || mode == 1) CALLGRIND_TOGGLE_COLLECT;
        CALLGRIND_STOP_INSTRUMENTATION;
        fprintf(stderr, "%s voices %d blocks %d\n", PRESETS[k].name, rc_patch.voices_now, blocks);
    }
    return 0;
}
