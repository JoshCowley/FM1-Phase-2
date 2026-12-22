/* SPDX-License-Identifier: MPL-2.0 */
/* FM1 Rack firmware: the sound-editing menus, ported from the page (web/src/4-pages.js, 5-controls.js), part of
 * app.c (included after the screen's helpers). The page's buttons, as printed on the FM-1:
 *
 *   EDIT   the source (SRC), then OSC     ENV   AMP, FILTER, then the shaper (SHP)
 *   LFO    LFO, GATE PATTERN, MOD A, MOD B, MSEQ, MATRIX    FX    FX 1 (CHORUS), FX 2 (DELAY), FX 3 (REVERB), JAM
 *   ARP    the arp                        HOME  home; on home, the rack and back
 *   SEL    scale + chord, then the keys   GLO   GLOBAL: tempo, touch, tuning, MIDI, EQ, CPU, click, display
 *   (2.34: tap a button again = its next GROUP of pages, as above; SELECT = the pages inside the group)
 *
 * On a module's page: SELECT turns its pages, K1-K4 its four parameters, ALGORITHM opens the picker (press the
 * slot's button again to load the module shown; HOME closes it). On AMP and the LFOs the same; the LFOs' last three
 * pages are each LFO's two direct targets (K1 / K3 a destination, K2 / K4 its amount). On the matrix: SELECT the
 * row, K1 source, K2 destination, K3 amount, K4 via. Parameters and modules come from ui_defs.h (make_ui.py, from
 * the page's own definitions). SEL, GLO and ARP are settings, not the patch's: their values live in set (play.c plays
 * them) and are saved by themselves a few seconds after they change. SAVE and the library: save.c; the wells: vis.c,
 * vis3.c. Still to come from the page: the sequencer, MSEQ and TOOLS.
 *
 * OSC (the firmware's own, not on the page): a plain oscillator in each voice, mixed with the source before the
 * shaper: WAVE OCTAVE SEMI FINE, then PW, OSC LVL and MAIN LVL (the mixer). Its parameters are AMP's 24-30 in the
 * engine, so the matrix, the monitor and SAVE reach them as AMP's (shown as OSC.).
 *
 * LEARN (as the page): hold HOME half a second; the macro to link is the last one turned on home (SELECT or K1-K4 on
 * home pick it while learning). On a module, AMP, LFO or OSC page, turning a parameter's knob links that macro to it
 * in the matrix (the first free row, or the row it already has) and the turn sets the amount. Tap HOME to finish. */
#include "ui_defs.h"
#include "jampage.c"
static void entry_name(int e, char *t);

enum { PG_HOME, PG_RACK, PG_SRC, PG_SHP, PG_MODA, PG_MODB, PG_FX1, PG_FX2, PG_AMP, PG_LFO, PG_MATRIX, PG_SEL, PG_GLO,
       PG_ARP, PG_OSC, PG_SEQ, PG_MSEQ, PG_FLT, PG_JAM, PG_FX3 };   /* PG_FX3 (round 3): the rack's reverb */
static int is_seq_page(int pg);               /* the sequencer's pages (seqpages.c) */
static void seq_encoders(void);
static void seq_delete(void);
static int sp_lasso_off(void);
static int32_t cv_text_acc(int32_t x, int32_t y, const felucca_font_t *f, const char *s, uint16_t c);
#define OSC_P0 24                             /* OSC's first parameter on AMP (engine/rack.cc OSC_WAVE) */

static struct {
    int page, sub, row;                       /* the page, its page within (SELECT), the matrix row */
    int pick, pick_ix;                        /* the picker: open (1), the choice shown */
    uint32_t edited_at;                       /* the last edit: the buffers are checked when the knobs rest */
    int edited;
    int learn, learn_m, learn_src;            /* learn_src: the source LEARN links (0: the macro learn_m) */
    int lfo_down, lfo_used, lfo_dbl, lfo_hint; /* (round 2, B) LFO held: a knob turned links hold_src to its parameter (lfo_used: no page on letting go) */
    int zero_k;                               /* (round 2) the knob whose link a turn just took to 0 (-1 none): it rests there while it keeps turning */
    uint32_t zero_at;
    int hold_src;                             /* the source a held LFO links (0: LFO 1); SELECT, while LFO is held, picks it */
    uint16_t hold_d;                          /* the parameter the held LFO linked last (EDIT, while LFO is held, takes that link away) */
    uint32_t env_at;                          /* ENV went down (let go: its page, unless it was held for the SWEEP), 0 up */
    int env_used;
    uint32_t edit_at;                         /* EDIT went down (a hold is UNDO), 0 up */
    int edit_long;
    uint32_t sel_at;                          /* SEL went down, 0 up */
    int sel_long;
    uint32_t combo_at;                        /* SEL + EDIT both went down (held: LEARN on or off), 0 both up */
    int combo_done;
    uint32_t lfo_at;                          /* LFO tapped, waiting for a second tap (two taps: the MATRIX) */
    int lfo_pend;                             /* (2.34) that tap was on an LFO page: its group step waits for the 0.3 s */
    uint32_t sel_tap, arp_tap, arp_at;        /* SEL / ARP let go, waiting for another tap; ARP went down */
    int sel_n, arp_n, arp_long;               /* taps so far: 1 the page, 2 and 3 their toggles */
    int tap_pg, tap_sub;                      /* the page before a first tap opened SEL / ARP (two or three: back to it) */
    float chord_mem;                          /* the chord type two taps on SEL turned off (what they turn back on) */
    uint32_t fx_at, fx_arm, fx_tap;           /* FX down (held: FX on/off armed), armed since, the last tap */
    uint8_t fx_ntap;                          /* (round 3) taps after the first, while armed */
    int fx_long;
    uint32_t fx_dt;                           /* (update 28) FX tapped (a page), let go: a second tap within 0.3 s is JAM on / off */
    int fx_pg, fx_sub, fx_second;             /* the page before that tap; this press came within 0.3 s of it */
    uint32_t glo_at, glo_tap;                 /* GLO down (held: DAYLIGHT on or off, update 55); let go, a 2nd tap may come */
    int glo_long, glo_n, glo_pg, glo_sub;     /* (update 56) its taps; the page before the first (two taps: back to it) */
    int mtab, hrow[4];                        /* the matrix hub's table (ALGORITHM): ROUTES ENV EDIT OSC; each one's row */                       /* LEARN on; the macro it links (0-3: M1-M4) */
    uint32_t home_at;                         /* HOME went down (a hold starts LEARN), 0 up */
    int home_long;
} mn;

static const uint8_t SRC_CH[] = {2, 5};   /* BRAIDS, WAVETABLE (Plaits' wavetable engine, 2.48) */
static const uint8_t SHP_CH[] = {10, 0};   /* (update 26: the filter is no choice here: it is always in the chain, its own page) */
static const uint8_t MOD_CH[] = {20, 21, 23, 24, 0};
static const uint8_t FX_CH[] = {31, 32, 33, 0};
static const char *const SRC_NAMES[] = {"-", "M1", "M2", "M3", "M4", "VELO", "KEY TRK", "RANDOM", "AMP ENV", "A OUT 1",
                                        "A OUT 2", "B OUT 1", "B OUT 2", "LFO 1", "LFO 2", "LFO 3", "MOD ENV", "SEQ 1",
                                        "SEQ 2", "SEQ 3", "SEQ 4", "WHEEL", "PRESS", "GATE 1", "GATE 2", "PUMP"};
#define NSRC_UI 25                            /* (21 Nov 2026: + GATE 1 and GATE 2, the GATE PATTERN's lanes; WHEEL and PRESS are not offered; 2.53: PUMP, the drum kick's curve, gone with the drums) */

static const ui_mod_t *ui_mod(int id)
{
    int i;
    for (i = 0; i < UI_NMODS; i++)
        if (UI_MODS[i].id == id)
            return &UI_MODS[i];
    return 0;
}

/* Round 3 (22 Dec 2026): the FIXED RACK. FX 1 is always CHORUS, FX 2 DELAY and FX 3 REVERB (engine slot 9, RS_FX3); a preset
 * sets how much of each is heard (each one's MIX: 0 is unused, and costs no time and no memory) */
static int is_slot_pg(int pg) { return (pg >= PG_SRC && pg <= PG_FX2) || pg == PG_FX3; }
static int is_fx_slot(int s) { return s == RS_FX1 || s == RS_FX2 || s == RS_FX3; }
static int page_slot(int pg) { return pg >= PG_SRC && pg <= PG_FX2 ? pg - PG_SRC : pg == PG_FX3 ? RS_FX3 : pg == PG_AMP || pg == PG_OSC ? RS_AMP : pg == PG_LFO ? RS_LFO : pg == PG_FLT ? RS_GLO : -1; }
static int pofs(int pg) { return pg == PG_OSC ? OSC_P0 : pg == PG_FLT ? FLT_P0 : 0; }   /* the page's first parameter in its slot */
static int is_fixed(int pg) { return (pg >= PG_SEL && pg <= PG_ARP) || pg == PG_JAM; }
/* Where the values of SEL's, GLOBAL's and ARP's pages sit (Nov 2026, after Josh: LAYER MIDI CH and CHORD + ARP in GLOBAL,
 * the rhythm in ARP): a page past the menu's own pages shows ARP's table (set.arp: the values and what is saved are
 * unchanged); data_sub() is the page of that table. */
#define SEL_OWN 2                             /* SEL's own pages (SCALE + CHORD, KEYS + STRUM) */
#define GLO_OWN 8                             /* GLOBAL's own pages; LAYER MIDI CH and CHORD + ARP follow */
#define ARP_OWN 2                             /* ARP's own pages; RHYTHM and CHANCE follow */
#define RHY_PG 6                              /* ARP's table pages 6-7: the rhythm rings' */
static const uint8_t SEL_PG_MAP[] = {2, 5};   /* SEL's pages past its own: STYLE, FEEL */
static int data_sub(int pg, int sub)
{
    if (pg == PG_SEL && sub >= SEL_OWN) return SEL_PG_MAP[sub - SEL_OWN];
    if (pg == PG_GLO && sub >= GLO_OWN) return sub - GLO_OWN + 3;
    if (pg == PG_ARP && sub >= ARP_OWN) return sub - ARP_OWN + RHY_PG;
    return sub;
}
static int data_pg(int pg) { return (pg == PG_SEL && mn.sub >= SEL_OWN) || (pg == PG_GLO && mn.sub >= GLO_OWN) ? PG_ARP : pg; }
/* RHYTHM: K1 the generator shown (GEN), K2-K4 its values (the CHORD's and the ARP's sit on ARP table pages 8-11, never
 * shown): the parameter knob k sets there, or -1 */
static void fixed_controls(int pg);
static int rhy_pi(int pg, int sub, int k)
{
    int g = (int)(set.arp[A_RGEN] + 0.5f);
    if ((pg != PG_SEL && pg != PG_ARP) || data_sub(pg, sub) < RHY_PG)
        return -2;                            /* not a RHYTHM page */
    if (k == 0)
        return A_RGEN;
    if (k > 3)
        return -1;
    {   /* page 1: HITS, STEPS, TURN (the values' places in a generator: 0 HITS, 1 TURN, 2 STEPS); page 2: PATTERN, CHANCE, MUTATE */
        static const uint8_t RK[2][3] = {{RF_HIT, RF_LEN, RF_ROT}, {RF_MODE, RF_CH, RF_MUT}};
        return A_R0 + g * 6 + RK[data_sub(pg, sub) - RHY_PG][k - 1];
    }
}
static float *page_vals(int pg) { return pg == PG_GLO ? set.glo : pg == PG_SEL ? set.sel : pg == PG_ARP ? set.arp : pg == PG_JAM ? jam_v : 0; }
static uint16_t fixed_colour(int pg) { return pg == PG_GLO ? K_GLO : pg == PG_SEL ? K_CHD : pg == PG_JAM ? K_FX : K_ARP; }
static const ui_mod_t *page_mod(int pg)
{
    if (pg == PG_GLO)
        return &UI_GLO;
    if (pg == PG_SEL)
        return &UI_SEL;
    if (pg == PG_ARP)
        return &UI_ARP;
    if (pg == PG_JAM)
        return &UI_JAM;
    if (pg == PG_OSC)
        return &UI_OSC;
    if (pg == PG_AMP)
        return &UI_AMP;
    if (pg == PG_LFO)
        return &UI_LFO;
    if (pg == PG_FLT)
        return &UI_FLT;
    return is_slot_pg(pg) ? ui_mod(rc_patch.mod[page_slot(pg)]) : 0;
}
static uint16_t slot_colour(int slot)
{
    const uint16_t C[] = {K_SRC, K_SHP, K_MOD, K_MOD, K_FX, K_FX, K_AMP, K_FG, K_LFO, K_FX};
    return slot >= 0 && slot < 10 ? C[slot] : K_FG;
}
static const char *const SLOT_TAG[] = {"SRC", "SHP", "MOD A", "MOD B", "FX 1", "FX 2", "AMP", "GLO", "LFO", "FX 3"};
/* the colour of a module (update 40: HOME's icon and its page agree) */
static uint16_t id_colour(int id)
{
    switch (id) {
    case 2: return K_C_BRAIDS;
    case 5: return K_C_WAVE;
    case 10: return K_C_RINGS;
    case 12: return K_C_FILTER;
    case 20: return K_C_PEAKS;
    case 21: return K_C_TIDES;
    case 23: return K_C_GRIDS;
    case 24: return K_C_FUNC;
    case 31: return K_C_DELAY;
    case 32: return K_C_REVERB;
    case 33: return K_C_CHORUS;
    default: return 0;
    }
}
static uint16_t page_colour(int pg)
{
    uint16_t c = 0;
    if (pg == PG_JAM) return K_C_JAM;
    if (is_fixed(pg)) return fixed_colour(pg);
    if (pg == PG_OSC) return K_OSC;
    if (pg == PG_SEQ) return K_SEQC;
    if (pg == PG_MSEQ) return K_C_MSEQ;
    if (pg == PG_FLT) return K_C_FILTER;
    if (pg == PG_MATRIX) return K_C_KNOB;
    if (pg == PG_LFO) return mn.sub >= UI_LFO.npages + 3 ? K_C_GATE : K_C_LFO;
    if (is_slot_pg(pg) && page_mod(pg))
        c = id_colour(page_mod(pg)->id);
    return c ? c : slot_colour(page_slot(pg));
}
static void choices(int slot, const uint8_t **ch, int *n)
{
    if (slot == RS_SRC) { *ch = SRC_CH; *n = 2; }
    else if (slot == RS_SHP) { *ch = SHP_CH; *n = 2; }
    else if (slot == RS_MODA || slot == RS_MODB) { *ch = MOD_CH; *n = 5; }
    else { *ch = FX_CH; *n = 4; }
}
static int page_first(const ui_mod_t *m, int sub)
{
    int i, o = 0;
    for (i = 0; i < sub && i < m->npages; i++)
        o += m->pages[i];
    return o;
}
/* update 27: the parameter on knob k of page `sub`: the page's place in the parameters, or (a module with a page table: ui_mod_t.pm; none since 2.48)
 * the parameter that page's table names. k is the knob (0-3), and k < m->pages[sub] */
static int page_ix(const ui_mod_t *m, int sub, int k)
{
    int o = page_first(m, sub) + k;
    return m->pm ? m->pm[o] : o;
}
/* the knob a parameter is on in page `sub`, or -1 */
static int page_knob(const ui_mod_t *m, int sub, int pi)
{
    int k;
    for (k = 0; k < m->pages[sub]; k++)
        if (page_ix(m, sub, k) == pi)
            return k;
    return -1;
}
/* a module, AMP or OSC page ends in its MOD page (12 Nov 2026, after the Dirtywave M8's mod slots): the matrix rows
 * into that module, four at a time. SELECT steps through its four rows as it steps through pages (MOD_ROWS subs).
 * Round 2 (C): the CONNECTIONS page: every link in (the matrix, the LFO's own rows, the knob layer) and out (MOD A and B's
 * outputs), twelve places, four shown at a time */
#define MOD_ROWS 12
#define CONN_VIS 4
static int has_mod_page(int pg) { return pg == PG_AMP || pg == PG_OSC || pg == PG_FLT || (is_slot_pg(pg) && page_mod(pg)); }
/* the knobs' colours (12 Nov 2026, after Teenage Engineering's colour-linked encoders): K1 blue, K2 green, K3 white,
 * K4 orange, on a page's gauges and on the part of its picture each one moves, so the knob and what it changes on the
 * screen read as one */
#define KNOB_C (fm1_pal + P_KN1)                  /* K1-K4's colours (theme.h; update 55: the palette in use) */
static int vk_on, vk_sub, vk_n;               /* the picture being drawn: its page (of vk_m) with vk_n parameters on K1.. */
static const ui_mod_t *vk_m;
static uint16_t kc(int pi, uint16_t c)        /* parameter pi's knob's colour when it is on the page, else c */
{
    int k = vk_on ? page_knob(vk_m, vk_sub, pi) : -1;
    return k >= 0 && k < vk_n ? KNOB_C[k] : c;
}
#define GATE_PAGES 2                          /* the LFO menu's GATE PATTERN pages, after the LFOs' three TARGET pages */
static int is_gate_sub(int pg) { return pg == PG_LFO && mn.sub >= UI_LFO.npages + 3; }
static int npages(int pg)
{
    const ui_mod_t *m = page_mod(pg);
    if (pg == PG_SEL) return SEL_OWN + (int)sizeof SEL_PG_MAP;
    if (pg == PG_GLO) return GLO_OWN + 2;
    if (pg == PG_ARP) return ARP_OWN + 2;
    return m ? m->npages + (pg == PG_LFO ? 3 + GATE_PAGES : 0) + (has_mod_page(pg) ? MOD_ROWS : 0) : 1;
}
/* (2.34) the FILTER's ADSR page (F ATK-F REL) is only there while ENV SRC is OWN (the other sources have none of their own) */
static int sub_hidden(int pg, int sub) { return pg == PG_FLT && sub == 2 && (int)(rk_get_param(RS_GLO, FLT_P0 + 7) + 0.5f) != 1; }
static int is_mod_sub(int pg) { const ui_mod_t *m = page_mod(pg); return m && has_mod_page(pg) && mn.sub >= m->npages; }

/* ---------------------------------------------------------- values as the page shows them */
static void fmt(const ui_param_t *p, float v, char *t)
{
    int32_t i = (int32_t)(v < 0.0f ? v - 0.5f : v + 0.5f);
    t[0] = 0;
    if (p->t == UT_LIST) {
        if (i < p->lo) i = p->lo;
        if (i > p->hi) i = p->hi;
        if (p == &UP_BRAIDS[0]) i = rk_list_map(2, i);        /* (update 61) a withdrawn shape or model reads as the one that plays */
        else if (p == &UP_RINGS[0]) i = rk_list_map(10, i);
        cat(t, p->opt >= JAM_OPT_BASE ? JAM_OPT[p->opt - JAM_OPT_BASE + i] : UI_OPT[p->opt + i]);
    } else if (p->t == UT_INT) {
        int_text(i, t);
    } else if (p->t == UT_BIP) {
        i = (int32_t)(v * 100.0f + (v < 0.0f ? -0.5f : 0.5f));
        if (i >= 0)
            cat(t, "+");
        int_text(i, t + (i >= 0 ? 1 : 0));
    } else {
        int_text((int32_t)(v * 100.0f + 0.5f), t);
    }
}
static float step(const ui_param_t *p, float v, int32_t k)
{
    if (p == &UP_BRAIDS[0] || p == &UP_RINGS[0]) {            /* (update 61) the withdrawn shapes and models are stepped over */
        int mod = p == &UP_BRAIDS[0] ? 2 : 10, d = k < 0 ? -1 : 1, n = k < 0 ? -k : k;
        int j = rk_list_map(mod, (int)(v < 0.0f ? v - 0.5f : v + 0.5f)), q;
        if (j < p->lo) j = p->lo;
        while (n-- > 0) {
            q = j;
            do q += d; while (q >= p->lo && q <= p->hi && rk_list_map(mod, q) != q);
            if (q < p->lo || q > p->hi) break;
            j = q;
        }
        return (float)j;
    }
    if (p->t == UT_LIST || p->t == UT_INT) {
        int32_t i = (int32_t)(v < 0.0f ? v - 0.5f : v + 0.5f) + k;
        return (float)(i < p->lo ? p->lo : i > p->hi ? p->hi : i);
    }
    v += (float)k * (p->t == UT_BIP ? 0.02f : 0.01f) * (k > 1 || k < -1 ? 2.0f : 1.0f);
    return v < (float)p->lo ? (float)p->lo : v > (float)p->hi ? (float)p->hi : v;
}
static float frac(const ui_param_t *p, float v)
{
    if (p->t == UT_BIP)
        return (v + 1.0f) * 0.5f;
    if (p->hi == p->lo)
        return 0.0f;
    return (v - (float)p->lo) / (float)(p->hi - p->lo);
}

/* ---------------------------------------------------------- the matrix's destinations */
/* a destination: (slot + 1) << 8 | param; 0 none. PITCH and PAN (slot -1), AMP, the LFOs, then each loaded module */
static int dst_list(uint16_t *out)
{
    int n = 0, s, i;
    out[n++] = 0;
    out[n++] = 0 << 8 | 0;
    out[n++] = 0 << 8 | 1;
    for (s = 0; s < 9; s++) {
        int slot = s < 6 ? s : s == 6 ? RS_FX3 : s == 7 ? RS_AMP : RS_LFO;
        const ui_mod_t *m = slot == RS_AMP ? &UI_AMP : slot == RS_LFO ? &UI_LFO : slot >= 0 ? ui_mod(rc_patch.mod[slot]) : 0;
        if (!m)
            continue;
        for (i = 0; i < m->nparams; i++)
            if (m->p[i].mod && n < 160)
                out[n++] = (uint16_t)((slot + 1) << 8 | i);
        if (slot == RS_AMP)                   /* OSC, after AMP */
            for (i = 0; i < UI_OSC.nparams; i++)
                if (UI_OSC.p[i].mod && n < 160)
                    out[n++] = (uint16_t)((slot + 1) << 8 | (OSC_P0 + i));
    }
    for (i = 0; i < UI_FLT.nparams; i++)        /* the filter (always in the chain; on GLO's 8-23), after the rest */
        if (UI_FLT.p[i].mod && n < 160)
            out[n++] = (uint16_t)((RS_GLO + 1) << 8 | (FLT_P0 + i));
    out[1] |= 0x8000u;                          /* PITCH, PAN: marked apart from "none" (both slot -1) */
    out[2] |= 0x8000u;
    return n;
}
static void dst_name(uint16_t d, char *t)
{
    int slot = (int)((d >> 8) & 0x7F) - 1, i = d & 0xFF;
    const ui_mod_t *m;
    t[0] = 0;
    if (!d) { cat(t, "-"); return; }
    if (slot < 0) { cat(t, i ? "PAN" : "PITCH"); return; }
    if (slot == RS_AMP && i >= OSC_P0) {
        cat(t, "OSC.");
        cat(t, i - OSC_P0 < UI_OSC.nparams ? UI_OSC.p[i - OSC_P0].l : "?");
        return;
    }
    if (slot == RS_GLO) {
        cat(t, "FLT.");
        cat(t, i >= FLT_P0 && i - FLT_P0 < UI_FLT.nparams ? UI_FLT.p[i - FLT_P0].l : "?");
        return;
    }
    m = slot == RS_AMP ? &UI_AMP : slot == RS_LFO ? &UI_LFO : ui_mod(rc_patch.mod[slot]);
    cat(t, SLOT_TAG[slot]);
    cat(t, ".");
    cat(t, m && i < m->nparams ? m->p[i].l : "?");
}

/* ---------------------------------------------------------- UNDO (12 Nov 2026): hold EDIT to undo the last change.
 * A journal of the values edits replaced: a parameter, a matrix row, a GLOBAL/SEL/ARP setting. Turning one knob
 * keeps adding to one entry until another is touched or a second passes; a preset load or a module swap lapses
 * everything before it */
#define UNDO_N 16
enum { UN_PARAM = 1, UN_ROUTE, UN_FIXED };
typedef struct { uint8_t kind; int8_t a; uint8_t b; uint8_t src, via; uint16_t dst; float v; uint32_t gen, at; } undo_t;
static undo_t undo_j[UNDO_N];
static int undo_n;
static int undo_replay;                       /* 1 while undoing: the journal isn't written */
static void undo_note(int kind, int a, int b, float v, int src, uint16_t dst, int via)
{
    undo_t *u = undo_n ? &undo_j[undo_n - 1] : 0;
    uint32_t now = plat_ms();
    if (undo_replay)
        return;
    if (u && u->kind == kind && u->a == a && u->b == b && u->gen == rc_gen && now - u->at < 1000u) {
        u->at = now;                          /* the same gesture: keep the first value */
        return;
    }
    if (undo_n == UNDO_N) {
        int k;
        for (k = 0; k < UNDO_N - 1; k++)      /* (the FM-1 has no memmove) */
            undo_j[k] = undo_j[k + 1];
        undo_n--;
    }
    u = &undo_j[undo_n++];
    u->kind = (uint8_t)kind; u->a = (int8_t)a; u->b = (uint8_t)b; u->v = v;
    u->src = (uint8_t)src; u->dst = dst; u->via = (uint8_t)via; u->gen = rc_gen; u->at = now;
}
static uint16_t route_dst(int i, int *src, int *via, float *amt)
{
    int r[4];
    *amt = rk_get_route(i, r);
    *src = r[0];
    *via = r[3];
    if (!r[0])
        return 0;
    return (uint16_t)(((r[1] + 1) << 8 | r[2]) | (r[1] < 0 ? 0x8000u : 0u));
}
static void route_set(int i, int src, uint16_t dst, float amt, int via)
{
    {
        int os, ov;
        float oa;
        uint16_t od = route_dst(i, &os, &ov, &oa);
        undo_note(UN_ROUTE, i, 0, oa, os, od, ov);
    }
    int slot = dst ? (int)((dst >> 8) & 0x7F) - 1 : 0, param = dst & 0xFF;
    rk_set_route(i, dst ? src : 0, slot, param, amt, via);
}
static int src_ok(int s)                      /* a source the patch has: a modulator's outputs only when loaded */
{
    const ui_mod_t *m;
    if (s == 21 || s == 22)
        return 0;                             /* (the engine's WHEEL and PRESS: nothing on the FM-1 feeds them) */
    if (s < 9 || s > 12)
        return 1;
    m = ui_mod(rc_patch.mod[s < 11 ? RS_MODA : RS_MODB]);
    return m && (s - 9) % 2 < m->nouts;
}
static const char *src_name(int s)
{
    static char t[12];
    const ui_mod_t *m;
    if (s >= 9 && s <= 12 && (m = ui_mod(rc_patch.mod[s < 11 ? RS_MODA : RS_MODB])) && (s - 9) % 2 < m->nouts) {
        t[0] = s < 11 ? 'A' : 'B';
        t[1] = ' ';
        t[2] = 0;
        cat(t, m->outs[(s - 9) % 2]);
        return t;
    }
    return s >= 0 && s < NSRC_UI ? SRC_NAMES[s] : "?";
}
static uint16_t src_colour(int s)             /* the colour a modulation source is drawn in, everywhere */
{
    /* each kind of modulation its own colour, the same on every page (the sliders' halos, the matrix) */
    if (s >= 1 && s <= 4) return MC_MACRO;      /* the macros: gold */
    if (s == 5) return MC_VEL;                 /* velocity: green */
    if (s == 6) return MC_KEY;                 /* key tracking: sky blue */
    if (s == 7) return MC_RAND;                /* random: white */
    if (s == 8 || s == 16) return MC_ENV;     /* the envelopes: coral */
    if (s >= 9 && s <= 12) return MC_MOD;      /* MOD A and B's outputs: orange */
    if (s >= 13 && s <= 15) return MC_LFO;    /* the LFOs: violet */
    if (s >= 17 && s <= 20) return MC_MSEQ;    /* MSEQ's lanes: pink */
    if (s >= 23) return K_GOLD;                /* the GATE PATTERN's lanes: gold */
    return K_DIM;
}
/* the colour of the first route into (slot, param), 0 none: a dial shows its modulation in it */
static uint16_t mod_colour(int slot, int param)
{
    int r, src, via;
    float amt;
    uint16_t want = (uint16_t)((slot + 1) << 8 | param);
    for (r = 0; r < 18; r++)
        if (route_dst(r, &src, &via, &amt) == want && src && fm_fabsf(amt) > 0.001f)
            return src_colour(src);
    return 0;
}

/* (round 2, A: modulation rings) every connection into (slot, param), at most RING_N: its source's colour and how far it can move
 * the value, as fractions of the parameter's range (the engine adds amount x source x the range, rack.cc P). The matrix rows and
 * the LFO's own rows first, then the knob layer (depth %). A source that swings both ways (the LFOs, MOD A and B, RANDOM, MSEQ)
 * reaches either side of the value; the others (macros, velocity, key, the envelope) one side */
#define RING_N 2
static int src_bip(int s) { return (s >= 9 && s <= 15) || s == 7 || (s >= 17 && s <= 20); }
static int mod_rings(int slot, int param, uint16_t *col, float *lo, float *hi)
{
    int r, n = 0, src, via, k, i;
    float amt;
    uint16_t want = (uint16_t)((slot + 1) << 8 | param);
    for (r = 0; r < 18 && n < RING_N; r++)
        if (route_dst(r, &src, &via, &amt) == want && src && fm_fabsf(amt) > 0.001f) {
            float a = fm_fabsf(amt);
            col[n] = src_colour(src);
            lo[n] = src_bip(src) ? -a : amt < 0.0f ? amt : 0.0f;
            hi[n] = src_bip(src) ? a : amt > 0.0f ? amt : 0.0f;
            n++;
        }
    for (k = 0; k < 4 && n < RING_N; k++)
        for (i = 0; i < 8 && n < RING_N; i++) {
            int o[5], d = rk_get_macro_target(k, i, o);
            if (d && o[0] == slot && o[1] == param) {
                float a = (float)d * 0.01f;
                col[n] = MC_MACRO;
                lo[n] = a < 0.0f ? a : 0.0f;
                hi[n] = a > 0.0f ? a : 0.0f;
                n++;
            }
        }
    return n;
}

static int src_step(int s, int k)
{
    int n;
    for (n = 0; n < NSRC_UI; n++) {
        s = (s + (k > 0 ? 1 : -1) + NSRC_UI) % NSRC_UI;
        if (src_ok(s))
            break;
    }
    return s;
}
static int learn_source(void) { return mn.learn_src ? mn.learn_src : 1 + mn.learn_m; }
static uint16_t dst_step(uint16_t d, int k)
{
    static uint16_t list[160];
    int n = dst_list(list), i, at = 0;
    for (i = 0; i < n; i++)
        if (list[i] == d)
            at = i;
    at = (at + (k > 0 ? 1 : -1) + n) % n;
    return list[at];
}

/* ---------------------------------------------------------- drawing */
static void header(const char *tag, uint16_t c, const char *title, int ic, int pages, int sub)
{
    int32_t w, i;
    cv_begin(240, 22, K_BAR);                 /* (stage 4: under the status strip, 22 rows) */
    icon(ic, 6, 5, c);
    w = text_w(&FONT_T, tag) + 8;
#if FM1_HEAD == 1
    rrect(22, 4, w, 14, mix565(c, K_BAR, 90), 3);   /* (update 51) the tag outlined, not a pill of colour */
    rrect(23, 5, w - 2, 12, K_BAR, 2);
    cv_text(26, 4, &FONT_T, tag, c);
#elif FM1_HEAD == 3
    cv_text(24, 4, &FONT_T, tag, c);          /* the tag as coloured words */
    w -= 2;
#else
    w = -4;                                   /* no tag: the icon, then the name */
#endif
    cv_text_acc(28 + w, 3, &FONT_B, title, K_FG);
    if (pal_day) cv_text_acc(29 + w, 3, &FONT_B, title, K_FG);
    for (i = 0; i < pages && pages > 1; i++) {
        int32_t x = 232 - (pages - 1 - i) * 9, r = i == sub ? 3 : 2;
        rrect(x - r, 11 - r, 2 * r + 1, 2 * r + 1, i == sub ? K_FG : K_DIM, r);
    }
    cv_blit(0, 10);
}

/* the AMP envelope's shape, from ATTACK DECAY SUSTAIN RELEASE */
static void adsr(int32_t w, int32_t h, uint16_t c)
{
    float a = rk_get_param(RS_AMP, 0), d = rk_get_param(RS_AMP, 1), s = rk_get_param(RS_AMP, 2), r = rk_get_param(RS_AMP, 3);
    int32_t x0 = 6, top = 5, bot = h - 5, ax = x0 + (int32_t)(a * 50.0f) + 1, dx = ax + (int32_t)(d * 50.0f) + 1;
    int32_t sy = bot - (int32_t)(s * (float)(bot - top)), sx = dx + 40, rx = sx + (int32_t)(r * 60.0f) + 1;
    uint16_t ca = kc(0, c), cd = kc(1, c), cs = kc(2, c), cr = kc(3, c);
    int i;
    if (w > 228) w = 228;
    if (h > 60) {                             /* the big picture: the envelope across the width */
        float k = (float)(w - 12) / 150.0f;
        ax = x0 + (int32_t)(a * 50.0f * k) + 1; dx = ax + (int32_t)(d * 50.0f * k) + 1;
        sx = dx + (int32_t)(40.0f * k); rx = sx + (int32_t)(r * 60.0f * k) + 1;
        if (vk_on && vk_n) {                  /* the segments' floor, shaded in their knobs' colours */
            cv_rect(x0, bot + 3, ax - x0, 2, ca); cv_rect(ax, bot + 3, dx - ax, 2, cd);
            cv_rect(dx, bot + 3, sx - dx, 2, cs); cv_rect(sx, bot + 3, rx - sx, 2, cr);
        }
    }
    for (i = -1; i <= 1; i += 2) {
        cv_line(x0, bot + i, ax, top + i, mix565(ca, K_WELL, 46));
        cv_line(ax, top + i, dx, sy + i, mix565(cd, K_WELL, 46));
        cv_line(dx, sy + i, sx, sy + i, mix565(cs, K_WELL, 46));
        cv_line(sx, sy + i, rx, bot + i, mix565(cr, K_WELL, 46));
    }
    cv_line(x0, bot, ax, top, ca);
    cv_line(ax, top, dx, sy, cd);
    cv_line(dx, sy, sx, sy, cs);
    cv_line(sx, sy, rx, bot, cr);
}

#include "vis.c"
#include "vis3.c"
#undef cv_text                                /* (vis.c and vis3.c draw through vm_*: scalable) */
#undef cv_line
#undef cv_pset
#undef cv_rect
#undef rrect
#include "vis_kit.c"

static void well(int pg, const ui_mod_t *m, uint16_t c)
{
    int32_t x, i, slot = page_slot(pg);
    cv_begin(228, 42, K_BG);
    rrect(0, 0, 228, 42, K_WELL, 4);
    for (x = 12; x < 228; x += 12)
        for (i = 6; i < 42; i += 6)
            cv_pset(x, i, K_GRID);
    if (is_fixed(pg))
        vis_fixed(pg, mn.sub, c);
    else if (pg == PG_OSC)
        vis_osc(c);
    else if (pg == PG_FLT)
        vis_filter(rk_monitor(RS_GLO), c);
    else
        vis_draw(slot, (slot >= 0 && slot < 6) || slot == RS_FX3 ? rc_patch.mod[slot] : 0, mn.sub, c);
    if (m && !is_fixed(pg) && pg != PG_OSC)
        cv_text(220 - text_w(&FONT_T, m->blurb), 2, &FONT_T, m->blurb, K_DIM);
    cv_blit(6, 34);
}

/* a page's cells (after stage 4): four parameters, each with its number, label, value and a slider; a parameter
 * the matrix moves glows in its source's colour (the halo: the range it has swept lately round the track, the live
 * value, a glow round the thumb and the cell's edge that brightens as the modulation moves; mc: the colour, 0 none) */
static float cl_lo[4], cl_hi[4], cl_prev[4], cl_e[4];
static int cl_page = -1;
static void cell(int i, const ui_param_t *p, float v, float live, uint16_t mc, uint16_t c)
{
    char t[24];
    int32_t x = i & 1 ? 122 : 6, y = CELL_Y(i);
    float f, lf;
    int key = mn.page << 4 | mn.sub;
    if (key != cl_page) {                     /* a new page: the swept ranges start again */
        int k;
        cl_page = key;
        for (k = 0; k < 4; k++)
            cl_lo[k] = 2.0f, cl_hi[k] = -2.0f, cl_prev[k] = -1.0f, cl_e[k] = 0.0f;
    }
    cv_begin(112, CELL_H, K_BG);
    rrect(0, 0, 112, CELL_H, p ? K_CELL : GREY(9), 4);
    t[0] = (char)('1' + i);
    t[1] = 0;
    cv_text(6, 2, &FONT_T, t, p ? KNOB_C[i] : K_FAINT);
    if (!p) {
        rrect(8, 52, 96, 4, GREY(19), 2);
        cv_blit((uint32_t)x, (uint32_t)y);
        return;
    }
    cv_text(16, 2, &FONT_T, p->l, K_DIM);
    f = frac(p, v);
    lf = frac(p, live);
    if (mc) {
        float d;
        if (cl_lo[i] > 1.5f) cl_lo[i] = cl_hi[i] = lf;
        if (lf < cl_lo[i]) cl_lo[i] = lf; else cl_lo[i] += (lf - cl_lo[i]) * 0.01f;
        if (lf > cl_hi[i]) cl_hi[i] = lf; else cl_hi[i] += (lf - cl_hi[i]) * 0.01f;
        d = cl_prev[i] < 0.0f ? 0.0f : fm_fabsf(lf - cl_prev[i]) * 25.0f;
        cl_prev[i] = lf;
        cl_e[i] += ((d > 1.0f ? 1.0f : d) - cl_e[i]) * 0.3f;
        {                                     /* the cell's edge glows */
            uint16_t g = mix565(mc, K_CELL, 110u + (uint32_t)(cl_e[i] * 146.0f));
            cv_rect(2, 0, 108, 1, g);
            cv_rect(2, CELL_H - 1, 108, 1, g);
            cv_rect(0, 2, 1, CELL_H - 4, g);
            cv_rect(111, 2, 1, CELL_H - 4, g);
        }
    }
    fmt(p, v, t);
    cv_text(6, 16, text_w(&FONT_B, t) > 100 ? (text_w(&FONT_XS, t) > 100 ? &FONT_T : &FONT_XS) : &FONT_B, t, K_FG);
    if (mc) {
        char u[24] = "> ";
        fmt(p, live, u + 2);
        cv_text(106 - text_w(&FONT_T, u), 34, &FONT_T, u, mc);
    }
    slider(8, 52, 96, f, c, mc, cl_lo[i], cl_hi[i], lf, cl_e[i], K_CELL);
    cv_blit((uint32_t)x, (uint32_t)y);
}


/* ---------------------------------------------------------- picture-first pages (12 Nov 2026, after Teenage
 * Engineering's screens: the moving picture explains the module, four colour-linked gauges set it) */
#define BW_Y 34                               /* the big picture: 136 rows from here, drawn in bands of 30 */
#define BW_H 136                              /* (update 50: the sliders give the picture 48 rows more) */
#define G4_Y 176                              /* the four controls: a column each, a slider in each */
#define G4_H 46
static int picture_first(int pg)              /* (13 Nov 2026: every page with a picture, but GLOBAL's SYSTEM) */
{
    if (is_mod_sub(pg))
        return 0;
    if (pg == PG_LFO)
        return mn.sub < UI_LFO.npages || is_gate_sub(pg);
    if (is_fixed(pg))
        return !(pg == PG_GLO && mn.sub == 5);
    return pg == PG_AMP || pg == PG_OSC || pg == PG_FLT || (is_slot_pg(pg) && page_mod(pg));
}
static void big_well_h(int pg, const ui_mod_t *m, uint16_t c, int32_t wh)
{
    int slot = page_slot(pg), bnd, id = (slot >= 0 && slot < 6) || slot == RS_FX3 ? rc_patch.mod[slot] : 0, nb = (wh + 29) / 30;
    int32_t x, i;
    vk_on = !is_fixed(pg) && m && mn.sub < m->npages;
    vk_m = m; vk_sub = mn.sub;
    vk_n = vk_on ? m->pages[mn.sub] : 0;
    for (bnd = 0; bnd < nb; bnd++) {
        int32_t y0 = bnd * 30, hb = wh - y0 < 30 ? wh - y0 : 30;
        cv_begin(228, (uint32_t)hb, K_BG);
        cv_band(-y0, hb);
        cv_y0 = 0;
        cv_y1 = hb;
#if FM1_WELL == 1                             /* (theme.h FM1_WELL) a dark well and its dot grid */
        rrect(0, 0, 228, wh, K_WELL, 4);
        for (x = 12; x < 228; x += 12)
            for (i = 8; i < wh; i += 8)
                cv_pset(x, i, K_GRID);
#elif FM1_WELL == 3                           /* a hairline edge, no grid */
        rrect(0, 0, 228, wh, K_GRID, 4);
        rrect(1, 1, 226, wh - 2, K_WELL, 3);
        (void)x; (void)i;
#elif FM1_WELL >= 4                           /* a card or an inset: its edge, a quiet grid inside */
        rrect(0, 0, 228, wh, K_EDGE, 4);
        rrect(1, 1, 226, wh - 2, K_WELL, 3);
#if FM1_WELL == 6                             /* (update 53: Josh picked the bevelled card, and no panel grid) */
        cv_rect(3, 0, 222, 1, K_EDGE_HI);
        cv_rect(3, wh - 1, 222, 1, K_EDGE_LO);
        (void)x; (void)i;
#else
        for (x = 16; x < 228; x += 16)
            for (i = 12; i < wh - 4; i += 12)
                cv_pset(x, i, mix565(K_FG, K_WELL, 22));
#endif
#else                                         /* the picture straight on the page */
        (void)x; (void)i;
#endif
        if (slot == RS_AMP && pg != PG_OSC) {
            adsr(228, wh, c);
        } else {
            vm_on = 1;
            vm_lab = 1;
            vm_ox = 0;
            vm_oy = 0;
            vm_sx = 1.0f;
            vm_sy = (float)wh / (float)VH;
            if (is_fixed(pg)) vis_fixed(pg, mn.sub, c);
            else if (is_gate_sub(pg)) vis_gate(c);
            else if (pg == PG_OSC) vis_osc(c);
            else if (pg == PG_FLT) vis_filter(rk_monitor(RS_GLO), c);
            else vis_draw(slot, id, mn.sub, c);
            vm_on = 0;
            vm_lab = 0;
        }
        if (m && pg != PG_AMP && pg != PG_LFO && pg != PG_OSC && !is_fixed(pg) && m->id != 24)   /* (FUNC labels its own) */
            cv_text(220 - text_w(&FONT_T, m->blurb), 2, &FONT_T, m->blurb, K_DIM);
        cv_blit(6, (uint32_t)(BW_Y + y0));
    }
    vk_on = 0;
}
static void big_well(int pg, const ui_mod_t *m, uint16_t c) { big_well_h(pg, m, c, BW_H); }
/* the page's picture, as big as the page leaves room for: 88 rows on picture-first pages, 60 on a MOD page, else
 * the band of 42 */
static void page_well(int pg)
{
    const ui_mod_t *m = page_mod(pg);
    uint16_t c = page_colour(pg);
    if (picture_first(pg))
        big_well(pg, m, c);
    else if (is_mod_sub(pg))
        big_well_h(pg, m, c, 60);
    else
        well(pg, pg == PG_AMP || pg == PG_LFO || pg == PG_OSC ? 0 : m, c);
}
/* one of the four controls (update 50: sliders, not dials, after Josh: a dial spends a square on one number). A
 * column each, in its knob's colour: the number and name, the value large, and under it the slider. An amount
 * fills the slider; a choice is not an amount (after Polyend's and Elektron's users): a list of two is a switch,
 * a short list or whole-number range shows its stops, a long one its place in the count. A modulated parameter
 * shows the range it has swept lately round the slider in its source's colour, its live value as the thumb */
/* a gauge's colour: the knob's own, but on the pages with a colour of their own (GATE PATTERN, the drum pages) that one */
static uint16_t gauge_col(int i)
{
    if (is_gate_sub(mn.page)) return K_C_GATE;
    return KNOB_C[i];
}
static void gauge(int i, const ui_param_t *p, float v, float live, uint16_t mc)
{
    char t[24];
    int32_t w, sx = 3, sy = 38, sw = 50;
    float f, lf;
    int key = mn.page << 4 | mn.sub, nst;
    uint16_t kcol = gauge_col(i);
    if (key != cl_page) {
        int k;
        cl_page = key;
        for (k = 0; k < 4; k++)
            cl_lo[k] = 2.0f, cl_hi[k] = -2.0f, cl_prev[k] = -1.0f, cl_e[k] = 0.0f;
    }
    cv_begin(57, G4_H, K_BG);
    t[0] = (char)('1' + i);                   /* the knob's number in its colour (update 51: no disc), then its name */
    t[1] = 0;
    cv_text(2, 0, &FONT_T, t, p ? kcol : K_FAINT);
    if (!p) {
        rrect(sx, sy + 1, sw, 2, GREY(23), 1);
        cv_blit(3u + (uint32_t)i * 59u, G4_Y);
        return;
    }
    {
        char l[16];
        int k = 0;
        while (p->l[k] && k < 15) { l[k] = p->l[k]; k++; }
        l[k] = 0;
        while (text_w(&FONT_T, l) > 45 && k > 1) l[--k] = 0;
        cv_text(10, 0, &FONT_T, l, K_DIM);
    }
    f = fm_clampf(frac(p, v), 0.0f, 1.0f);
    lf = fm_clampf(frac(p, live), 0.0f, 1.0f);
    nst = p->t == UT_LIST || p->t == UT_INT ? p->hi - p->lo + 1 : 0;
    fmt(p, v, t);                             /* the value, large; too wide: the small face, then cut */
    if ((w = text_w(&FONT_B, t)) <= 54) {
        cv_text(2, 14, &FONT_B, t, K_FG);
        if (pal_day) cv_text(3, 14, &FONT_B, t, K_FG);   /* (DAYLIGHT: bold) */
    } else {
        while (text_w(&FONT_T, t) > 54 && t[0] && t[1]) { int k = 0; while (t[k]) k++; t[k - 1] = 0; }
        w = text_w(&FONT_T, t);
        cv_text(2, 17, &FONT_T, t, K_FG);
    }
    w += 2;                                   /* (where the value ends: a note beside it must start after) */
    if (p->t == UT_LIST && nst == 2) {        /* the switch */
        int on = f > 0.5f;
        rrect(sx, sy - 3, 20, 10, on ? kcol : K_FAINT, 5);
        if (!on) rrect(sx + 1, sy - 2, 18, 8, K_BG, 4);
        rrect(on ? sx + 11 : sx + 2, sy - 1, 7, 6, on ? K_FG : K_DIM, 3);
        cv_blit(3u + (uint32_t)i * 59u, G4_Y);
        return;
    }
    if (mc) {                                 /* modulated: the range it sweeps, the live value as the thumb */
        float d;
        if (cl_lo[i] > 1.5f) cl_lo[i] = cl_hi[i] = lf;
        if (lf < cl_lo[i]) cl_lo[i] = lf; else cl_lo[i] += (lf - cl_lo[i]) * 0.01f;
        if (lf > cl_hi[i]) cl_hi[i] = lf; else cl_hi[i] += (lf - cl_hi[i]) * 0.01f;
        d = cl_prev[i] < 0.0f ? 0.0f : fm_fabsf(lf - cl_prev[i]) * 25.0f;
        cl_prev[i] = lf;
        cl_e[i] += ((d > 1.0f ? 1.0f : d) - cl_e[i]) * 0.3f;
        wv_idx = i;
        slider(sx, sy, sw, f, kcol, mc, cl_lo[i], cl_hi[i], lf, cl_e[i], K_BG);
        {
            char u[24] = "> ";
            fmt(p, live, u + 2);
            if (text_w(&FONT_T, u) + w + 3 <= 55)   /* the live value beside it, in the source's colour */
                cv_text(55 - text_w(&FONT_T, u), 17, &FONT_T, u, mc);
        }
        cv_blit(3u + (uint32_t)i * 59u, G4_Y);
        return;
    }
    if (FM1_SLIDER != 1 && p->t != UT_LIST && p->t != UT_BIP && !(nst >= 3 && nst <= 17)) {
        wv_idx = i;                           /* (theme.h FM1_SLIDER: an amount drawn in the style chosen) */
        sl_line(sx, sy, sw, f, kcol);
        cv_blit(3u + (uint32_t)i * 59u, G4_Y);
        return;
    }
#if FM1_SLIDER == 4
    cv_rect(sx, sy + (pal_day ? 0 : 1), sw, pal_day ? 3 : 1, K_FAINT);   /* the hairline style (update 53): a hairline, its stops, a dot (DAYLIGHT: 3 px) */
#else
    rrect(sx, sy + 1, sw, 2, K_FAINT, 1);     /* the track (update 51: 2 px, not 4) */
#endif
    if (nst >= 3 && nst <= 17) {              /* its stops */
        int k2;
        for (k2 = 0; k2 < nst; k2++)
            cv_rect(sx + (int32_t)((float)k2 / (float)(nst - 1) * (float)(sw - 1)), sy + 6, 1, 2, K_DIM);
    }
#if FM1_SLIDER == 4
    {
        int32_t tx = sx + (int32_t)(f * (float)sw);
        wv_idx = i;
        if (p->t == UT_BIP) {                 /* bipolar: a hairline from the middle, its centre marked */
            int32_t m0 = sx + sw / 2;
            uint16_t hc = mix565(kcol, K_BG, 150);
            if (pal_day) hc = kcol;
            if (tx > m0) cv_rect(m0, sy + (pal_day ? 0 : 1), tx - m0, pal_day ? 3 : 1, hc);
            else if (tx < m0) cv_rect(tx, sy + (pal_day ? 0 : 1), m0 - tx, pal_day ? 3 : 1, hc);
            cv_rect(m0, sy - 1, 1, 5, K_DIM);
        } else if (p->t != UT_LIST && tx > sx) {
            cv_rect(sx, sy + (pal_day ? 0 : 1), tx - sx, pal_day ? 3 : 1, pal_day ? kcol : mix565(kcol, K_BG, 150));
        }
        sl_dot(tx, sy, kcol);
    }
    if (0)                                    /* (the other styles' track, fill and thumb) */
#endif
    {
        int32_t tx = sx + (int32_t)(f * (float)sw);
        if (p->t != UT_LIST) {                /* an amount fills; a bipolar one from the middle */
            if (p->t == UT_BIP) {
                int32_t m0 = sx + sw / 2;
                wv_idx = i;
                if (tx > m0) wv_fill(m0, sy, tx - m0, kcol);
                else if (tx < m0) wv_fill(tx, sy, m0 - tx, kcol);
                cv_rect(m0, sy - 1, 1, 6, K_DIM);
            } else if (tx > sx) {
                wv_idx = i;
                wv_fill(sx, sy, tx - sx, kcol);
            }
        } else {
            rrect(tx - 3, sy - 1, 7, 6, kcol, 2);   /* the choice: a block at its place */
        }
        rrect(tx - 1, sy - 3, 3, 10, K_FG, 1);
    }
    if (p->t == UT_LIST && nst > 2) {         /* which of how many */
        char u[12], u2[6];
        int_text((int32_t)(v + 0.5f) - p->lo + 1, u);
        cat(u, "/");
        int_text(nst, u2);
        cat(u, u2);
        if (text_w(&FONT_T, u) + w + 3 <= 55)
            cv_text(55 - text_w(&FONT_T, u), 17, &FONT_T, u, K_DIM);
    }
    cv_blit(3u + (uint32_t)i * 59u, G4_Y);
}

static void help(const char *s)
{
    cv_begin(240, 16, K_BG);
    if (mn.learn) {                           /* LEARN: a gold band in its place */
        char t[48] = "LEARN ";
        cat(t, src_name(learn_source()));
        cat(t, ": ALGO SRC  SEL+EDIT: DONE");
        rrect(2, 0, 236, 15, K_GOLD, 4);
        icon(IC_KNOB, 6, 2, K_BG);
        cv_text(22, 1, &FONT_T, t, K_BG);
    } else {
        cv_text(6, 1, &FONT_T, s, K_DIM);
    }
    cv_blit(0, HELP_Y);
}

/* the LFO's TARGET pages: two direct targets (routes 12-17) */
static void draw_lfo_targets(int l)
{
    int k, src, via;
    float amt;
    char t[32];
    for (k = 0; k < 4; k++) {
        int32_t x = k & 1 ? 122 : 6, y = CELL_Y(k);
        uint16_t d = route_dst(12 + l * 2 + (k >> 1), &src, &via, &amt);
        cv_begin(112, CELL_H, K_BG);
        rrect(0, 0, 112, CELL_H, K_CELL, 4);
        t[0] = (char)('1' + k);
        t[1] = 0;
        cv_text(6, 3, &FONT_T, t, K_DIM);
        cv_text(16, 3, &FONT_T, k & 1 ? "AMT" : k ? "DEST B" : "DEST A", K_DIM);
        if (k & 1) {
            int32_t a = (int32_t)(amt * 100.0f + (amt < 0 ? -0.5f : 0.5f));
            t[0] = 0;
            if (a >= 0)
                cat(t, "+");
            int_text(a, t + (a >= 0));
            cv_text(6, 17, &FONT_B, t, amt != 0.0f ? K_LFO : K_DIM);
            {
                int32_t e = 56 + (int32_t)(amt * 48.0f);
                rrect(8, 52, 96, 4, K_FAINT, 2);
                cv_rect(e < 56 ? e : 56, 52, e < 56 ? 56 - e : e - 56, 4, src_colour(13 + l));
                rrect(e - 2, 48, 5, 12, K_FG, 2);
            }
        } else {
            dst_name(d, t);
            cv_text(6, 17, text_w(&FONT_B, t) > 100 ? &FONT_XS : &FONT_B, t, d ? K_FG : K_DIM);
        }
        cv_blit((uint32_t)x, (uint32_t)y);
    }
}

/* a module, AMP, LFO or OSC page's four dials (also ~30 times a second with the well: modulation moves them) */
static void param_cells(int pg)
{
    const ui_mod_t *m = page_mod(pg);
    int slot = page_slot(pg), i;
    uint16_t c = page_colour(pg);
    float *live = 0;
    if (!m)
        return;
    if (slot >= 0 && slot != RS_LFO)
        live = rk_monitor(slot);
    for (i = 0; i < 4; i++) {
        int pi = i < m->pages[mn.sub] ? page_ix(m, mn.sub, i) : 0, ei = pofs(pg) + pi;   /* (OSC: AMP's 24-30) */
        const ui_param_t *p = i < m->pages[mn.sub] ? &m->p[pi] : 0;
        float v = p ? rk_get_param(slot, ei) : 0.0f, lv = v;
        uint16_t mc = 0;
        if (p && live && p->mod) {
            lv = ei < 16 ? live[ei] : live[168 + ei - 16];
            mc = mod_colour(slot, ei);
        }
        if (picture_first(pg))
            gauge(i, p, v, lv, mc);
        else
            cell(i, p, v, lv, mc, c);
    }
}


static void edited(void);
/* ---------------------------------------------------------- a module's MOD page (12 Nov 2026) */
/* (round 2, C) one place on a module's CONNECTIONS page */
enum { CN_IN, CN_LFO, CN_KNOB, CN_OUT, CN_FREE };
typedef struct { uint8_t kind, row, k, idx; } conn_t;
static int conn_mine(int pg, uint16_t d)      /* a target on this page's module: AMP's page AMP's own parameters, OSC's the oscillator's */
{
    int ds = d ? (int)((d >> 8) & 0x7F) - 1 : -2, pi = d & 0xFF;
    if (!d || (d & 0x8000u) || ds != page_slot(pg))
        return 0;
    return !(pg == PG_OSC ? pi < OSC_P0 : pg == PG_FLT ? pi < FLT_P0 : pg == PG_AMP ? pi >= OSC_P0 : 0);
}
static int conn_out_src(int pg, int s)        /* a source this page's module gives out (MOD A's and MOD B's outputs) */
{
    return (pg == PG_MODA && (s == 9 || s == 10)) || (pg == PG_MODB && (s == 11 || s == 12));
}
/* the page's places in order: in from the matrix, in from the LFO's rows, in from the knob layer, out, then one free place
 * (a new link in) while the matrix has a row free; n the count, at most MOD_ROWS */
static int conn_list(int pg, conn_t *c)
{
    int r, n = 0, src, via, k, i, nfree = 0;
    float amt;
    for (r = 0; r < 12; r++) {
        uint16_t d = route_dst(r, &src, &via, &amt);
        if (!d) nfree++;
        else if (src && conn_mine(pg, d) && n < 32) { c[n].kind = CN_IN; c[n].row = (uint8_t)r; n++; }
    }
    for (r = 12; r < 18; r++) {
        uint16_t d = route_dst(r, &src, &via, &amt);
        if (src && conn_mine(pg, d) && fm_fabsf(amt) > 0.001f && n < 32) { c[n].kind = CN_LFO; c[n].row = (uint8_t)r; n++; }
    }
    for (k = 0; k < 4; k++)
        for (i = 0; i < 8; i++) {
            int o[5], dp = rk_get_macro_target(k, i, o);
            if (dp && o[0] >= -1 && o[0] < RS_N && conn_mine(pg, (uint16_t)((o[0] + 1) << 8 | (o[1] & 0xFF))) && n < 32) {
                c[n].kind = CN_KNOB; c[n].k = (uint8_t)k; c[n].idx = (uint8_t)i; n++;
            }
        }
    for (r = 0; r < 12; r++) {
        uint16_t d = route_dst(r, &src, &via, &amt);
        if (d && conn_out_src(pg, src) && n < 32) { c[n].kind = CN_OUT; c[n].row = (uint8_t)r; n++; }
    }
    if (nfree && n < 32) { c[n].kind = CN_FREE; n++; }
    return n;
}
/* the matrix rows (of the 12) that move this page's module, in row order (the CONNECTIONS page's IN rows) */
static int mod_rows(int pg, int *rows)
{
    int r, n = 0, src, via;
    float amt;
    for (r = 0; r < 12; r++) {
        uint16_t d = route_dst(r, &src, &via, &amt);
        if (src && conn_mine(pg, d))
            rows[n++] = r;
    }
    return n;
}
/* the next of this page's parameters the matrix can move (K2 on the MOD page: only its own module's) */
static uint16_t mod_dst_step(int pg, uint16_t d, int k)
{
    const ui_mod_t *m = page_mod(pg);
    int slot = page_slot(pg), i, n = 0, at = -1;
    uint16_t list[32];
    for (i = 0; m && i < m->nparams && n < 32; i++)
        if (m->p[i].mod) {
            list[n] = (uint16_t)((slot + 1) << 8 | (pofs(pg) + i));
            if (list[n] == d) at = n;
            n++;
        }
    if (!n)
        return d;
    if (at < 0)
        return list[k > 0 ? 0 : n - 1];
    return list[(at + (k > 0 ? 1 : -1) + n) % n];
}
static void cat_int(char *d, int v);
/* K1 source, K2 target, K3 amount, K4 via, on the place SELECT is on. A link in from the matrix: all four (K2 among this module's
 * parameters); a link out: all four (K2 anywhere); the LFO's own rows: K3 (their targets are the LFO page's); the knob layer is
 * the preset's (its own page sets it). The free place takes the matrix's first free row */
static void mod_knob(int pg, int k, int32_t e)
{
    const ui_mod_t *m = page_mod(pg);
    conn_t c[32];
    int n = conn_list(pg, c), sel = mn.sub - m->npages, r, src, via, i, kind;
    float amt;
    uint16_t d;
    if (sel >= n) sel = n - 1;
    if (sel < 0) return;
    kind = c[sel].kind;
    if (kind == CN_KNOB) {
        app_say("KNOB LAYER", "SET BY THE PRESET");
        return;
    }
    if (kind == CN_LFO && k != 2) {
        app_say("LFO TARGETS", "SET ON THE LFO PAGE");
        return;
    }
    if (kind != CN_FREE) {
        r = c[sel].row;
        d = route_dst(r, &src, &via, &amt);
    } else {
        for (r = 0; r < 12; r++)
            if (!route_dst(r, &src, &via, &amt))
                break;
        if (r == 12) {
            app_say("MATRIX FULL", "FREE A ROW");
            return;
        }
        src = learn_source();
        via = 0;
        amt = 0.0f;
        d = mod_dst_step(pg, 0, 1);
        if (!d) {
            app_say(m->name, "NOTHING TO MODULATE");
            return;
        }
    }
    if (k == 0) { src = src_step(src, (int)e); if (!src) src = src_step(src, (int)e); }
    if (k == 1) d = kind == CN_OUT ? dst_step(d, (int)e) : mod_dst_step(pg, d, (int)e);
    if (k == 2) amt = fm_clampf(amt + (float)e * 0.01f, -1.0f, 1.0f);
    if (k == 3) via = src_step(via, (int)e);
    route_set(r, src, d, amt, via);
    n = conn_list(pg, c);                     /* the place may move (a new row sorts in, an out becomes an in): SELECT follows it */
    for (i = 0; i < n && i < MOD_ROWS; i++)
        if (c[i].kind != CN_KNOB && c[i].kind != CN_FREE && c[i].row == r)
            mn.sub = m->npages + i;
    edited();
}
static void draw_mod_page(int pg)
{
    const ui_mod_t *m = page_mod(pg);
    conn_t c[32];
    int n = conn_list(pg, c), sel = mn.sub - m->npages, k, top, nin = 0, nout = 0;
    uint16_t pc = page_colour(pg);
    char t[32];
    for (k = 0; k < n; k++) { if (c[k].kind == CN_OUT) nout++; else if (c[k].kind != CN_FREE) nin++; }
    top = sel - (CONN_VIS - 1);
    if (top < 0) top = 0;
    cv_begin(240, 16, K_BG);
    t[0] = 0;
    int_text(nin, t);
    cat(t, " IN");
    if (conn_out_src(pg, 9) || conn_out_src(pg, 11)) {
        cat(t, "  ");
        cat_int(t, nout);
        cat(t, " OUT");
    }
    cv_text(8, 2, &FONT_T, t, pc);
    cv_text(96, 2, &FONT_T, "TARGET", K_DIM);
    cv_text(158, 2, &FONT_T, "AMOUNT", K_DIM);
    cv_text(206, 2, &FONT_T, "VIA", K_DIM);
    cv_blit(0, 96);
    for (k = 0; k < CONN_VIS; k++) {
        int i = top + k, on = i < n && i < MOD_ROWS, src = 0, via = 0, isel = i == sel, kind = on ? c[i].kind : CN_FREE, a100 = 0;
        float amt = 0.0f;
        uint16_t d = 0, sc;
        const char *vt = "-";
        cv_begin(232, 25, K_BG);
        rrect(0, 0, 232, 25, isel ? K_SEL : K_CELL, 4);
        if (isel)
            cv_rect(0, 0, 2, 25, pc);
        if (on && kind == CN_KNOB) {
            int o[5], dp = rk_get_macro_target(c[i].k, c[i].idx, o);
            src = 1 + c[i].k;
            amt = (float)dp * 0.01f;
            d = (uint16_t)((o[0] + 1) << 8 | (o[1] & 0xFF));
            vt = "KNOB";
        } else if (on && kind != CN_FREE) {
            d = route_dst(c[i].row, &src, &via, &amt);
            vt = kind == CN_LFO ? "LFO" : via ? src_name(via) : "-";
        }
        if (on && kind != CN_FREE) {
            int32_t z = 182, ex;
            sc = src_colour(src);
            a100 = (int)(amt * 100.0f + (amt < 0 ? -0.5f : 0.5f));
            ex = z + (int32_t)(amt * 22.0f);
            /* IN: the source flows into the module (the arrow points at the target); OUT: the module's output flows away */
            cv_text(5, 7, &FONT_T, kind == CN_OUT ? "OUT" : "IN", kind == CN_OUT ? pc : K_DIM);
            rrect(26, 11, 5, 5, sc, 2);
            cv_text(34, 7, &FONT_T, src_name(src), sc);
            cv_text(88, 7, &FONT_T, ">", K_DIM);
            dst_name(d, t);
            if (kind != CN_OUT) {                 /* the parameter alone: the slot is this page's */
                const char *p = t;
                while (*p && *p != '.') p++;
                cv_text(96, 7, &FONT_T, *p ? p + 1 : t, K_FG);
            } else
                cv_text(96, 7, &FONT_T, t, K_FG);
            rrect(160, 15, 44, 3, K_FAINT, 1);
            if (ex != z) cv_rect(ex < z ? ex : z, 15, ex < z ? z - ex : ex - z, 3, sc);
            t[0] = 0;
            if (a100 >= 0) cat(t, "+");
            int_text(a100, t + (a100 >= 0));
            cv_text(182 - text_w(&FONT_T, t) / 2, 2, &FONT_T, t, kind == CN_KNOB || kind == CN_LFO ? K_DIM : K_FG);
            cv_text(206, 7, &FONT_T, vt, K_DIM);
        } else if (on) {
            cv_text(14, 7, &FONT_T, isel ? "FREE: TURN K1-K4 TO ADD A LINK IN" : "+ ADD A LINK IN", isel ? K_DIM : K_FAINT);
        } else {
            cv_text(14, 7, &FONT_T, "-", K_FAINT);
        }
        cv_blit(4, 112 + (uint32_t)k * 27);
    }
    for (k = MOD_ROWS, nin = 0; k < n; k++)    /* (the places past the twelve; the free place is no link) */
        nin += c[k].kind != CN_FREE;
    if (nin) {
        int_text(nin, t);
        cat(t, " MORE NOT SHOWN: SEE THE MATRIX");
        help(t);
    } else if (sel < n && c[sel].kind == CN_KNOB)
        help("THE KNOB LAYER: SET BY THE PRESET");
    else if (sel < n && c[sel].kind == CN_LFO)
        help("K3 AMOUNT  (TARGETS: THE LFO PAGE)");
    else
        help("SELECT: ROW  K1 SRC K2 TARGET K3 AMT K4 VIA");
}

static void gate_controls(void);
/* a fixed page's one-line help (the line under the controls) */
static const char *fixed_help(int pg)
{
    if (pg == PG_GLO && mn.sub == 5) return "K4: VOICE GUARD   SELECT: PAGE";
    if (rhy_pi(pg, mn.sub, 0) >= 0)
        return data_sub(pg, mn.sub) == RHY_PG ? "HITS SPREAD EVENLY; TURN MOVES THEM" : "PATTERN: WHAT PLAYS  CHANCE: PER HIT";
    if (pg == PG_GLO && mn.sub == 8) return "EACH LAYER'S MIDI CHANNEL: OFF OR 1-16";
    if (pg == PG_GLO && mn.sub == 9) return "WHERE CHORDS AND ARP SOUND: FM-1, MIDI";
    if (pg == PG_JAM) return "SELECT: PAGE   K1-K4: VALUES   FX FX: ON/OFF";
    return "SELECT: PAGE   K1-K4: VALUES";
}
static void draw_param_page(int pg)
{
    const ui_mod_t *m = page_mod(pg);
    int slot = page_slot(pg), i;
    uint16_t c = page_colour(pg);
    char title[24];
    if (!m) {                                 /* an empty slot */
        header(SLOT_TAG[slot], c, "EMPTY", IC_EMPTY, 1, 0);
        well(pg, 0, c);
        for (i = 0; i < 4; i++)
            cell(i, 0, 0.0f, 0.0f, 0, c);
        help("ALGORITHM: PICK A MODULE");
        return;
    }
    if (mn.sub >= npages(pg))
        mn.sub = npages(pg) - 1;
    if (pic_scene(pg) >= 0) {                 /* every module's page (update 13): the picture to the read-outs, no header, no help line */
        pic_screen(pg, m, 0);
        return;
    }
    title[0] = 0;
    if (is_fixed(pg)) {
        static const char *const GT[] = {"TEMPO + VOICES", "TOUCH + LEDS", "TUNING + BEND", "MIDI", "EQ + COMP", "CPU + MEMORY", "CLICK + COUNT IN", "DISPLAY", "LAYER MIDI CH", "CHORD + ARP"};
        static const char *const ST[] = {"SCALE + CHORD", "KEYS + STRUM", "BASS STYLE", "HUMANISE"},
                          *const AT[] = {"ARPEGGIATOR", "HOLD + TURING", "RHYTHM: WHICH STEPS", "CHANCE: HOW OFTEN"};
        int ic = pg == PG_GLO ? (mn.sub == 3 || mn.sub == 8 ? IC_MIDI : mn.sub == 4 ? IC_OUT : IC_GLOBAL) : pg == PG_SEL ? (mn.sub ? IC_SCALE : IC_CHORD) : IC_ARP;
        header(pg == PG_JAM ? "JAM" : pg == PG_GLO ? "GLO" : pg == PG_SEL ? "SEL" : "ARP", c, pg == PG_JAM ? JAM_PAGE[mn.sub % 7] : pg == PG_GLO ? GT[mn.sub % 10] : pg == PG_SEL ? ST[mn.sub % 4] : AT[mn.sub & 3],
               pg == PG_JAM ? IC_KNOB : ic, npages(pg), mn.sub);
        page_well(pg);
        if (pg == PG_GLO && mn.sub == 5)
            system_cells(c);
        else
            fixed_controls(pg);
        help(fixed_help(pg));
        return;
    }
    if (is_gate_sub(pg)) {                    /* GATE PATTERN (21 Nov 2026): the rhythm rings as two gates */
        header("LFO", c, mn.sub == m->npages + 3 ? "GATE PATTERN" : "GATE: CHANCE", IC_LFO, GATE_PAGES, mn.sub - m->npages - 3);
        page_well(pg);
        gate_controls();
        help(mn.sub == m->npages + 3 ? "HITS FIRE A GATE: RETRIG LFO, ENV, MATRIX" : "TURN MOVES HITS  CHANCE: ODDS OF EACH HIT");
        return;
    }
    if (pg == PG_LFO && mn.sub >= m->npages) {
        cat(title, "LFO ");
        title[4] = (char)('1' + mn.sub - m->npages);
        title[5] = 0;
        cat(title, " TARGET");
    } else {
        cat(title, m->name);
    }
    if (is_mod_sub(pg)) {
        title[0] = 0;
        cat(title, pg == PG_OSC ? "OSC" : m->name);
        cat(title, " LINKS");
    }
    {
        int np = npages(pg), sb = mn.sub;
        if (has_mod_page(pg)) { np -= MOD_ROWS - 1; if (sb > m->npages) sb = m->npages; }   /* the MOD page: one dot */
        if (pg == PG_LFO) np = m->npages + 3;     /* (2.34) the LFO group; GATE PATTERN has its own dots */
        if (pg == PG_FLT && sub_hidden(pg, 2)) { np--; if (sb > 2) sb--; }
        header(pg == PG_OSC ? "OSC" : pg == PG_FLT ? "FLT" : SLOT_TAG[slot], c, is_mod_sub(pg) ? title : pg == PG_OSC ? (mn.sub ? "MIXER" : "OSCILLATOR") : title,
               pg == PG_AMP ? IC_AMP : pg == PG_LFO ? IC_LFO : pg == PG_OSC ? IC_KNOB : module_icon(m->id), np, sb);
    }
    page_well(pg);
    if (pg == PG_LFO && mn.sub >= m->npages) {
        draw_lfo_targets(mn.sub - m->npages);
        help("K1 K3: DESTINATION   K2 K4: AMOUNT");
        return;
    }
    if (is_mod_sub(pg)) {
        draw_mod_page(pg);
        return;
    }
    param_cells(pg);
    help(pg == PG_FLT ? "SELECT: PAGE  TAP: NEXT GROUP  ENV+K1: SWEEP" : pg == PG_OSC || pg == PG_AMP || pg == PG_LFO ? "SELECT: PAGE  K1-K4: VALUES  TAP: NEXT GROUP"
         : is_fx_slot(page_slot(pg)) ? "SELECT: PAGE  TAP: NEXT  ALGO: SEND"
         : "SELECT: PAGE  TAP: NEXT GROUP  ALGO: MODULE");   /* (2.34: tap the button again for the next group) */
}

/* GATE PATTERN's controls: K1 the lane (GATE 1 / 2, set.arp[A_GSEL]), then its values: page 1 RATE, HITS, STEPS; page 2
 * TURN, CHANCE, MUTATE. The values sit in set.arp as a rhythm generator's do (play.c A_G0: HITS, TURN, STEPS, RATE, CHANCE, MUTATE) */
static int gate_pi(int k)
{
    static const uint8_t GK[2][3] = {{RF_MODE, RF_HIT, RF_LEN}, {RF_ROT, RF_CH, RF_MUT}};
    int L = (int)(set.arp[A_GSEL] + 0.5f) & 1;
    return k == 0 ? A_GSEL : k > 3 ? -1 : A_G0 + L * 6 + GK[mn.sub - UI_LFO.npages - 3][k - 1];
}
static void gate_controls(void)
{
    int i;
    for (i = 0; i < 4; i++) {
        int pi = gate_pi(i);
        gauge(i, &UI_ARP.p[pi], set.arp[pi], set.arp[pi], 0);
    }
}
/* a fixed page's four controls (GLOBAL, SEL, ARP: their values in set.*), also each frame while the sound moves */
static void fixed_controls(int pg)
{
    const ui_mod_t *m = page_mod(data_pg(pg));
    float *fv = page_vals(data_pg(pg));
    int i, off, ds;
    uint16_t c = page_colour(pg);
    if (!m || mn.sub >= npages(pg) || (pg == PG_GLO && mn.sub == 5))
        return;
    ds = data_sub(pg, mn.sub);
    off = page_first(m, ds);
    for (i = 0; i < 4; i++) {
        int ri = rhy_pi(pg, mn.sub, i), pi = ri == -2 ? off + i : ri;
        const ui_param_t *p = ri == -2 ? (i < m->pages[ds] ? &m->p[off + i] : 0) : ri >= 0 ? &m->p[ri] : 0;
        if (picture_first(pg))
            gauge(i, p, p ? fv[pi] : 0.0f, p ? fv[pi] : 0.0f, 0);
        else
            cell(i, p, p ? fv[pi] : 0.0f, 0.0f, 0, c);
    }
}

static void draw_picker(void)
{
    int slot = page_slot(mn.page), n, i;
    const uint8_t *ch;
    uint16_t c = slot_colour(slot);
    char t[40];
    choices(slot, &ch, &n);
    header(SLOT_TAG[slot], c, "LOAD MODULE", module_icon(ch[mn.pick_ix]), 1, 0);
    for (i = 0; i < 4; i++) {
        cv_begin(228, 30, K_BG);
        if (i < n) {
            const ui_mod_t *m = ui_mod(ch[i]);
            int sel = i == mn.pick_ix, here = ch[i] == rc_patch.mod[slot];
            if (sel) {
                rrect(0, 0, 228, 28, K_SEL, 4);
                cv_rect(0, 0, 2, 28, c);
            }
            icon(m ? module_icon(m->id) : IC_EMPTY, 8, 8, sel ? c : K_DIM);
            cv_text(26, 6, &FONT_B, m ? m->name : "EMPTY", K_FG);
            if (here)
                cv_text(222 - text_w(&FONT_T, "LOADED"), 9, &FONT_T, "LOADED", K_OK);
        }
        cv_blit(6, 36 + (uint32_t)i * 31);
    }
    cv_begin(240, 52, K_BG);
    {
        const ui_mod_t *m = ui_mod(ch[mn.pick_ix]);
        const char *b = m ? m->blurb : "SLOT LEFT EMPTY";
        cv_text(120 - text_w(&FONT_XS, b) / 2, 4, &FONT_XS, b, K_FG);
        t[0] = 0;
        cat(t, "PRESS ");
        cat(t, slot == RS_SRC ? "EDIT" : slot == RS_SHP ? "ENV" : slot <= RS_MODB ? "LFO" : "FX");
        cat(t, " TO LOAD   HOME: BACK");
        cv_text(120 - text_w(&FONT_T, t) / 2, 26, &FONT_T, t, K_DIM);
    }
    cv_blit(0, 162);
}

/* the matrix hub: ALGORITHM turns between ROUTES (the 12 rows) and TARGETS (12 Nov 2026: the same rows sorted by
 * what they move, so "what moves the cutoff?" reads off one place; two routes into one parameter sit together).
 * The parameters' own tables (ENV, EDIT, OSC) gave way to each module's MOD page */
static void edited(void);
#define NHUB 2
static const char *const HUB_NAME[NHUB] = {"ROUTES", "TARGETS"};
static int hub_sorted(int *rows)              /* the rows in use, by destination then row */
{
    int r, n = 0, i, j, src, via;
    float amt;
    uint16_t key[12];
    for (r = 0; r < 12; r++) {
        uint16_t d = route_dst(r, &src, &via, &amt);
        if (!d || !src)
            continue;
        key[n] = (uint16_t)(d & 0x7FFFu);
        rows[n++] = r;
    }
    for (i = 1; i < n; i++)                   /* insertion sort: stable, so rows into one target keep their order */
        for (j = i; j > 0 && key[j - 1] > key[j]; j--) {
            uint16_t tk = key[j]; int tr = rows[j];
            key[j] = key[j - 1]; rows[j] = rows[j - 1];
            key[j - 1] = tk; rows[j - 1] = tr;
        }
    return n;
}
static void draw_hub(void)
{
    int rows[12], n = hub_sorted(rows), k, top, sel = mn.hrow[1], lastslot = -99;
    char t[32];
    if (sel >= n) sel = mn.hrow[1] = n ? n - 1 : 0;
    header("MATRIX", K_C_KNOB, "BY TARGET", IC_MATRIX, NHUB, 1);
    cv_begin(240, 16, K_BG);
    cv_text(8, 2, &FONT_T, "TARGET", K_DIM);
    cv_text(120, 2, &FONT_T, "FROM", K_DIM);
    cv_text(196, 2, &FONT_T, "AMT", K_DIM);
    cv_blit(0, 34);
    top = sel - 3;
    if (top > n - 7) top = n - 7;
    if (top < 0) top = 0;
    if (top > 0) {                            /* the slot heading of the first row shown */
        int src, via; float amt;
        uint16_t d = route_dst(rows[top - 1], &src, &via, &amt);
        lastslot = (int)((d >> 8) & 0x7F) - 1;
    }
    for (k = 0; k < 7; k++) {
        int i = top + k, src, via;
        float amt;
        cv_begin(232, 22, K_BG);
        if (i < n) {
            uint16_t d = route_dst(rows[i], &src, &via, &amt);
            int slot = (int)((d >> 8) & 0x7F) - 1, isel = i == sel, same = slot == lastslot && !(d & 0x8000u);
            int32_t a = (int32_t)(amt * 100.0f + (amt < 0 ? -0.5f : 0.5f));
            if (isel) {
                rrect(0, 0, 232, 22, K_SEL, 4);
                cv_rect(0, 0, 2, 22, K_C_KNOB);
            }
            dst_name(d, t);
            if (same) {                       /* under its slot's first row: the parameter alone, indented */
                const char *p = t;
                while (*p && *p != '.') p++;
                cv_text(20, 4, &FONT_T, *p ? p + 1 : t, K_FG);
            } else
                cv_text(8, 4, &FONT_T, t, K_FG);
            rrect(110, 9, 5, 5, src_colour(src), 2);
            cv_text(118, 4, &FONT_T, src_name(src), src_colour(src));
            t[0] = 0;
            if (a >= 0) cat(t, "+");
            int_text(a, t + (a >= 0));
            cv_text(222 - text_w(&FONT_T, t), 4, &FONT_T, t, K_FG);
            lastslot = (d & 0x8000u) ? -99 : slot;
        } else if (i == 0) {
            cv_text(8, 4, &FONT_T, "NO ROUTES YET", K_DIM);
        }
        cv_blit(4, 50 + (uint32_t)k * 23);
    }
    help("ALGO: TABLE  SELECT: ROW  K1 SRC K2 DEST K3 AMT");
}
/* the row SELECT is on in the matrix: ROUTES' row, or TARGETS' sorted row (-1 none) */
static int hub_row(void)
{
    int rows[12], n;
    if (!mn.mtab)
        return mn.row;
    n = hub_sorted(rows);
    return mn.hrow[1] < n ? rows[mn.hrow[1]] : -1;
}

static void draw_matrix(void)
{
    int k, top = mn.row - 2;
    if (mn.mtab) {
        draw_hub();
        return;
    }
    char t[32];
    if (top < 0) top = 0;
    if (top > 6) top = 6;
    t[0] = 0;
    cat(t, "ROW ");
    int_text(mn.row + 1, t + 4);
    cat(t, "/12");
    header("MATRIX", K_C_KNOB, t, IC_MATRIX, NHUB, 0);
    cv_begin(240, 16, K_BG);
    cv_text(8, 2, &FONT_T, "SOURCE", K_DIM);
    cv_text(72, 2, &FONT_T, "DESTINATION", K_DIM);
    cv_text(158, 2, &FONT_T, "AMT", K_DIM);
    cv_text(196, 2, &FONT_T, "VIA", K_DIM);
    cv_blit(0, 34);
    for (k = 0; k < 6; k++) {
        int i = top + k, src, via, sel = i == mn.row;
        float amt;
        uint16_t d = route_dst(i, &src, &via, &amt);
        int on = src && d;
        uint16_t c = on ? K_FG : K_DIM;
        int32_t a = (int32_t)(amt * 100.0f + (amt < 0 ? -0.5f : 0.5f));
        cv_begin(232, 22, K_BG);
        if (sel) {
            rrect(0, 0, 232, 22, K_SEL, 4);
            cv_rect(0, 0, 2, 22, K_C_KNOB);
        }
        if (src) rrect(5, 8, 5, 5, on ? src_colour(src) : mix565(src_colour(src), K_BG, 100), 2);   /* its kind's colour */
        cv_text(13, 4, &FONT_T, src_name(src), on ? src_colour(src) : c);
        if (on) {                             /* update 15: the link as a fine line from the source to the destination, brighter the more amount (a static line: this page is drawn when it changes) */
            int32_t x0 = 13 + text_w(&FONT_T, src_name(src)) + 4, aa = a < 0 ? -a : a;
            uint16_t lc = mix565(src_colour(src), K_BG, (uint32_t)(70 + aa * 185 / 100));
            if (x0 < 62) {
                cv_line(x0, 11, 62, 11, lc);
                cv_rect(62, 9, 3, 5, lc);
            }
        }
        dst_name(d, t);
        cv_text(68, 4, &FONT_T, t, c);
        t[0] = 0;
        if (a >= 0)
            cat(t, "+");
        int_text(a, t + (a >= 0));
        cv_text(176 - text_w(&FONT_T, t), 4, &FONT_T, t, c);
        cv_text(192, 4, &FONT_T, via ? src_name(via) : "-", K_DIM);
        cv_blit(4, 50 + (uint32_t)k * 24);
    }
    help("ALGO: TABLE  K1 SRC K2 DEST K3 AMT K4 VIA");
}

static void rack_links(void)                  /* update 15: the chain as connected windows: a fine line with a dot between neighbours */
{
    uint16_t lc = mix565(K_FG, K_BG, 90);
    cv_line(78, 18, 84, 18, lc);
    cv_line(156, 18, 162, 18, lc);
    cv_rect(80, 17, 3, 3, K_FG);
    cv_rect(158, 17, 3, 3, K_FG);
}
static void rack_tile(int32_t x, const char *tag, int slot, uint16_t c, const char *fixed, int ic)
{
    const ui_mod_t *m = slot >= 0 ? ui_mod(rc_patch.mod[slot]) : 0;
    const char *name = slot >= 0 ? (m ? m->name : 0) : fixed;
    int lost = slot >= 0 && (rk_fm1_status(4) >> slot & 1);
    int idle = is_fx_slot(slot) && (!rk_fx_active(slot) || rk_fx_bypass(slot));   /* (round 3) a rack effect at send 0, or off */
    char lv[8];
    rrect(x, 0, 72, 36, name ? GREY(18) : K_WELL, 4);
    icon(slot >= 0 ? (m ? module_icon(m->id) : IC_EMPTY) : ic, x + 5, 5, lost ? K_WARN : name && !idle ? c : K_FAINT);
    cv_text(x + 21, 4, &FONT_T, tag, c);
    cv_text(x + 5, 20, &FONT_T, name ? name : "--", lost ? K_WARN : name && !idle ? K_FG : K_DIM);
    if (is_fx_slot(slot) && m) {              /* its send, at the right */
        lv[0] = 0;
        if (rk_fx_bypass(slot)) cat(lv, "OFF");
        else int_text((int)(rk_get_param(slot, 3) * 100.0f + 0.5f), lv);
        cv_text(x + 67 - text_w(&FONT_T, lv), 20, &FONT_T, lv, idle ? K_DIM : c);
    }
}

static void draw_rack(void)
{
    char t[24];
    int i, routes = 0, src, via;
    float amt;
    entry_name(cur_entry, t);
    header("RACK", K_FG, t, IC_RACK, 1, 0);
    for (i = 0; i < 12; i++)
        if (route_dst(i, &src, &via, &amt))
            routes++;
    cv_begin(240, 14, K_BG);
    cv_text(8, 0, &FONT_T, "PER VOICE", K_DIM);
    cv_blit(0, 34);
    t[0] = 0;
    cat(t, "AMP ");
    int_text(rc_patch.voices_now, t + 4);
    cat(t, "V");
    cv_begin(240, 40, K_BG);
    rack_tile(6, "SRC", RS_SRC, K_SRC, 0, 0);
    rack_tile(84, "SHP", RS_SHP, K_SHP, 0, 0);
    rack_tile(162, t, -1, K_AMP, "ADSR", IC_AMP);
    rack_links();
    cv_blit(0, 48);
    cv_begin(240, 14, K_BG);
    cv_text(8, 0, &FONT_T, "SHARED", K_DIM);
    cv_blit(0, 90);
    cv_begin(240, 40, K_BG);
    rack_tile(6, "FX 1", RS_FX1, K_FX, 0, 0);      /* (round 3) the fixed rack: CHORUS, DELAY, REVERB, then the output */
    rack_tile(84, "FX 2", RS_FX2, K_FX, 0, 0);
    rack_tile(162, "FX 3", RS_FX3, K_FX, 0, 0);
    rack_links();
    cv_blit(0, 104);
    cv_begin(240, 14, K_BG);
    cv_text(8, 0, &FONT_T, "MODULATION", K_DIM);
    cv_blit(0, 146);
    cv_begin(240, 40, K_BG);
    t[0] = 0;
    int_text(routes, t);
    cat(t, " ROUTES");
    rack_tile(6, "MOD A", RS_MODA, K_MOD, 0, 0);
    rack_tile(84, "MOD B", RS_MODB, K_MOD, 0, 0);
    rack_tile(162, "MATRIX", -1, K_C_KNOB, t, IC_MATRIX);
    rack_links();
    cv_blit(0, 160);
    help("EDIT ENV LFO FX ARP: PAGES   HOME: BACK");
}

/* ---------------------------------------------------------- the controls */
static int is_slot_page(int pg) { return is_slot_pg(pg); }

static void go(int pg)
{
    if (mn.page != pg)
        mn.sub = 0;
    mn.page = pg;
    mn.pick = 0;
    ui.redraw = 1;
}

/* load the picker's choice into the page's slot (the audio stands aside meanwhile) */
static void load_module(void)
{
    int slot = page_slot(mn.page), n, i, other;
    const uint8_t *ch;
    const ui_mod_t *m;
    float vals[32];
    choices(slot, &ch, &n);
    other = slot == RS_FX1 ? RS_FX2 : slot == RS_FX2 ? RS_FX1 : -1;
    if (other >= 0 && ch[mn.pick_ix] && rc_patch.mod[other] == ch[mn.pick_ix]) {
        app_say(ui_mod(ch[mn.pick_ix])->name, other == RS_FX1 ? "IS IN FX 1" : "IS IN FX 2");
        return;
    }
    m = ui_mod(ch[mn.pick_ix]);
    for (i = 0; m && i < m->nparams && i < 32; i++)
        vals[i] = m->p[i].def;
    rc_fade_pause();
    rc_swap(slot, ch[mn.pick_ix], vals, m ? m->nparams : 0);
    rc_resume();
    mn.pick = 0;
    mn.sub = 0;
    if (m && (rk_fm1_status(4) >> slot & 1))
        app_say(m->name, "NO ROOM");
    else {
        char t[8];
        int_text(rk_fm1_status(2), t);
        cat(t, " V");
        app_say(m ? m->name : "EMPTIED", m ? t : SLOT_TAG[slot]);
    }
}

/* a page button (2.34, after Josh: tap again = the next GROUP, SELECT = the next page inside the group): the groups it cycles
 * through, as the page's resolve(); a second press on the picker's slot loads. A cycle entry is a page, or (PB_GATE) the LFO
 * page's GATE PATTERN pages, which are a group of their own. A button of one group stays where it is when tapped again */
#define PB_GATE 0x80u
static void page_button(const uint8_t *cyc, int n)
{
    int i, at = -1, cur = mn.page | (is_gate_sub(mn.page) ? PB_GATE : 0);
    if (mn.pick)
        for (i = 0; i < n; i++)
            if ((cyc[i] & 0x7fu) == mn.page) {
                load_module();
                ui.redraw = 1;
                return;
            }
    for (i = 0; i < n; i++)
        if (cyc[i] == cur)
            at = i;
    if (at >= 0 && n == 1)
        return;
    i = cyc[at < 0 ? 0 : (at + 1) % n];
    go(i & 0x7f);
    if (i & PB_GATE)
        mn.sub = UI_LFO.npages + 3;
}

static void edited(void)
{
    mn.edited = 1;
    mn.edited_at = plat_ms();
    ui.redraw = 1;
}

/* a setting on SEL, GLO or ARP changed: what follows from it, then saved when the knobs rest */
/* DAYLIGHT on or off (update 55): the palette, then the whole screen drawn again */
static void display_set(int day)
{
    set.glo[G_DISP] = day ? 1.0f : 0.0f;
    pal_set(day);
    ui.clear = 1;
    ui.redraw = 1;
    settings_touch();
}
/* JAM on or off (update 28: the JAM page's ON, and a quick double tap on FX): every move ends, the keys held as moves stop being
 * moves, the sound is the preset's own again */
static void jam_end_all(void)
{
    ui.jkeys = 0;
    if (!rc_push(PLE_JAM, 255, 0.0f, 0.0f))
        ui.jam_owed |= 1u;                    /* (sent again, input()) */
}
static void jam_set_on(int on)
{
    char t[24] = "SPLIT KEY ";
    jam_v[JV_ON] = on ? 1.0f : 0.0f;
    jam_end_all();
    if (on)
        int_text((int32_t)(jam_v[JV_SPLIT] + 0.5f), t + 10);
    app_say(on ? "JAM ON" : "JAM OFF", on ? t : "SOUND RESTORED");
    ui.redraw = 1;
}
static void jam_changed(int pi, float old, float v)
{
    if (pi == JV_ON) {
        if ((old > 0.5f) != (v > 0.5f)) {
            jam_end_all();
            ui.redraw = 1;
        }
    } else if (pi == JV_SPLIT || (pi >= JV_MV0 && (pi - JV_MV0) % 2 == 1)) {
        jam_end_all();                        /* the keys' moves, or a move's HOLD / LATCH, changed: nothing is left on */
    }
}
static void fixed_changed(int pg, int pi, float old, float v)
{
    if (pg == PG_GLO) {
        if (pi == G_DISP) {
            display_set(v > 0.5f);
        } else if (pi == G_TEMPO) {
            rk_set_param(RS_GLO, 0, v);
            edited();                         /* a delay synced to the tempo may need a longer buffer */
        } else if (pi == G_VOICES) {
            set.voices = (uint8_t)GI(G_VOICES);
            if (rc_patch.mode == RVM_POLY)
                rc_voices(set.voices ? set.voices : rc_patch.voices > START_VOICES ? START_VOICES : rc_patch.voices);
        } else if (pi == G_TUNE || pi == G_TROOT || pi == G_A4) {
            tune_apply();
        } else if (pi >= G_LOW) {
            master_apply();
        }
    } else if (pg == PG_JAM) {
        jam_changed(pi, old, v);
    } else if (pg == PG_ARP && (pi == A_HOLD || (pi >= A_STYLE && pi <= A_CLEN) || (pi == A_MODE && ((old < 0.5f) != (v < 0.5f))))) {
        rc_push(PLE_ARP_CLEAR, 0, 0.0f, 0.0f);   /* the arp on or off, HOLD or a STYLE setting changed: start again
                                                  * from the keys held now (the layers' notes end first) */
    } else if (pg == PG_ARP && pi >= A_CHCH && pi <= A_SAR) {   /* a layer's channel changed, or a switch turned off: its notes end */
        if (pi <= A_ARCH)
            rc_push(PLE_LAYER, pi - A_CHCH, 2.0f, 0.0f);
        else if (v < 0.5f)
            rc_push(PLE_LAYER, pi == A_LBS ? L_BASS : pi <= A_SCH ? L_CHORD : L_ARP,
                    pi == A_SCH || pi == A_SAR ? 2.0f : 1.0f, 0.0f);
    }
    settings_touch();
}

/* ---------------------------------------------------------- LEARN */
static void learn_set(int on)
{
    mn.learn = on;
    app_say(on ? "LEARN" : "LEARN DONE", on ? src_name(learn_source()) : "");
    ui.redraw = 1;
}
static int learnable(int pg)
{
    if (pg == PG_LFO)
        return mn.sub < UI_LFO.npages;        /* not the LFO target pages */
    return (pg == PG_AMP || pg == PG_OSC || pg == PG_FLT || (is_slot_page(pg) && page_mod(pg))) && !is_mod_sub(pg);
}
/* a knob turned while learning (or, round 2, while LFO is held): msrc linked to its parameter, the turn its amount. Back to 0, the
 * link goes and its matrix row is free again */
static uint16_t link_turn(int k, int32_t e, int msrc)
{
    const ui_mod_t *m = page_mod(mn.page);
    int slot = page_slot(mn.page), pi, r, row = -1, free_row = -1, src, via;
    float amt;
    uint16_t d;
    char t[40], u[24];
    if (!m || mn.sub >= m->npages || k >= m->pages[mn.sub])
        return 0;
    pi = page_ix(m, mn.sub, k);
    if (!m->p[pi].mod) {
        app_say(m->p[pi].l, "CAN'T BE MODULATED");
        return 0;
    }
    if (mn.zero_at && mn.zero_k == k && plat_ms() - mn.zero_at < 350u) {
        mn.zero_at = ms_stamp();              /* a link just taken to 0: the turn rests there until the knob stops a moment */
        return 0;
    }
    d = (uint16_t)((slot + 1) << 8 | (pofs(mn.page) + pi));
    for (r = 0; r < 12; r++) {
        uint16_t rd = route_dst(r, &src, &via, &amt);
        if (rd == d && src == msrc && row < 0)
            row = r;
        if (!rd && free_row < 0)
            free_row = r;
    }
    if (row < 0) {
        if (free_row < 0) {
            app_say("MATRIX FULL", "FREE A ROW");
            return 0;
        }
        row = free_row;
        route_set(row, msrc, d, 0.0f, 0);
    }
    route_dst(row, &src, &via, &amt);
    {   /* (a turn that crosses 0 stops there first, so the link can be taken away without overshooting) */
        float na = fm_clampf(amt + (float)e * 0.02f, -1.0f, 1.0f);
        if ((amt > 0.0f && na < 0.0f) || (amt < 0.0f && na > 0.0f)) na = 0.0f;
        amt = fm_fabsf(na) < 0.005f ? 0.0f : na;
    }
    if (amt == 0.0f) {
        route_set(row, 0, 0, 0.0f, 0);
        mn.zero_k = k;
        mn.zero_at = ms_stamp();
        t[0] = 0;
        cat(t, src_name(msrc));
        cat(t, ">");
        dst_name(d, u);
        cat(t, u);
        app_say(t, "LINK REMOVED");
        edited();
        return d;
    }
    route_set(row, msrc, d, amt, via);
    t[0] = 0;
    cat(t, src_name(msrc));
    cat(t, ">");
    dst_name(d, u);
    cat(t, u);
    u[0] = 0;
    {
        int32_t a = (int32_t)(amt * 100.0f + (amt < 0.0f ? -0.5f : 0.5f));
        if (a >= 0) cat(u, "+");
        int_text(a, u + (a >= 0));
    }
    app_say(t, u);
    edited();
    return d;
}
static void learn_turn(int k, int32_t e) { link_turn(k, e, learn_source()); }
/* (round 2, B) the source a held LFO links */
static int hold_source(void) { return mn.hold_src && src_ok(mn.hold_src) ? mn.hold_src : 13; }
/* (round 2, B) EDIT while LFO is held: the held source's link into the parameter it linked last goes */
static void hold_unlink(void)
{
    int r, src, via, n = 0, hs = hold_source();
    float amt;
    char t[40], u[24];
    for (r = 0; r < 12 && mn.hold_d; r++)
        if (route_dst(r, &src, &via, &amt) == mn.hold_d && src == hs) {
            route_set(r, 0, 0, 0.0f, 0);
            n++;
        }
    t[0] = 0;
    cat(t, src_name(hs));
    if (!n) {
        app_say(t, "NOTHING LINKED YET");
        return;
    }
    cat(t, ">");
    dst_name(mn.hold_d, u);
    cat(t, u);
    app_say(t, "LINK REMOVED");
    edited();
}

/* K1-K4 on a page */
#define SWEEP_STEP 0.02f
static void sweep_say(float v)
{
    char t[24], d[2];
    int n = (int)(v * 50.0f + (v < 0.0f ? -0.5f : 0.5f)), a = n < 0 ? -n : n;
    if (!n) {
        app_say("FILTER SWEEP", "CENTRE");
        return;
    }
    t[0] = n < 0 ? '-' : '+';
    int_text(a / 10, t + 1);
    cat(t, ".");
    d[0] = (char)('0' + a % 10);
    d[1] = 0;
    cat(t, d);
    cat(t, " OCT");
    app_say("FILTER SWEEP", t);
}
static float sweep_snap(float v)              /* on the 0.02 grid, so the centre is exactly 0 (the preset's own sound) */
{
    int n = (int)(v * 50.0f + (v < 0.0f ? -0.5f : 0.5f));
    n = n < -50 ? -50 : n > 50 ? 50 : n;
    return (float)n * SWEEP_STEP;
}
static void knob(int k, int32_t e)
{
    const ui_mod_t *m = page_mod(mn.page);
    int slot = page_slot(mn.page);
    if (mn.page == PG_MATRIX) {               /* ROUTES or TARGETS: the row SELECT is on */
        int src, via, row = hub_row();
        float amt;
        uint16_t d;
        if (row < 0)
            return;
        d = route_dst(row, &src, &via, &amt);
        if (k == 0) src = src_step(src, (int)e);
        if (k == 1) d = dst_step(d, (int)e);
        if (k == 2) { amt += (float)e * 0.01f; amt = amt < -1.0f ? -1.0f : amt > 1.0f ? 1.0f : amt; }
        if (k == 3) via = src_step(via, (int)e);
        if (!src && k != 0 && d)
            src = 1;
        route_set(row, src, d, amt, via);
        edited();
        return;
    }
    if (!m)
        return;
    if (mn.page == PG_GLO && mn.sub == 5) {   /* CPU + MEMORY (update 63): K4 turns the VOICE GUARD on or off (saved) */
        if (k == 3 && e) {
            set.rsv = (uint8_t)((set.rsv & ~2u) | (rc_guard ? 0u : 2u));
            rc_set_guard((set.rsv >> 1) & 1);
            settings_touch();
            ui.redraw = 1;
            app_say("VOICE GUARD", rc_guard ? "ON" : "OFF");
        }
        return;
    }
    if (is_fixed(mn.page)) {
        int dp = data_pg(mn.page), pi;
        float *fv = page_vals(dp), old;
        m = page_mod(dp);
        pi = rhy_pi(mn.page, mn.sub, k);
        if (pi == -1)
            return;
        if (pi == -2) {
            int ds = data_sub(mn.page, mn.sub);
            if (k >= m->pages[ds])
                return;
            pi = page_ix(m, ds, k);
        }
        old = fv[pi];
        undo_note(UN_FIXED, dp, pi, old, 0, 0, 0);
        fv[pi] = step(&m->p[pi], old, e);
        if (pi >= A_R0 && (pi - A_R0) % 6 == RF_MODE) {   /* BASS: STYLE or RING; CHORD, ARP: no STYLE */
            int g = (pi - A_R0) / 6, v = (int)(fv[pi] + 0.5f);
            if (g == 0) v = v < RM_STYLE ? RM_STYLE : v > RM_RING ? RM_RING : v;
            else if (v == RM_STYLE) v = old < 0.5f ? RM_RING : RM_OFF;
            fv[pi] = (float)v;
        }
        if (fv[pi] != old)
            fixed_changed(dp, pi, old, fv[pi]);
        ui.redraw = 1;
        return;
    }
    if (is_gate_sub(mn.page)) {
        int pi = gate_pi(k);
        float old;
        if (pi < 0)
            return;
        old = set.arp[pi];
        undo_note(UN_FIXED, PG_ARP, pi, old, 0, 0, 0);
        set.arp[pi] = step(&UI_ARP.p[pi], old, e);
        if (set.arp[pi] != old)
            fixed_changed(PG_ARP, pi, old, set.arp[pi]);
        ui.redraw = 1;
        return;
    }
    if (is_mod_sub(mn.page)) {
        mod_knob(mn.page, k, e);
        return;
    }
    if (mn.page == PG_LFO && mn.sub >= m->npages) {
        int l = mn.sub - m->npages, r = 12 + l * 2 + (k >> 1), src, via;
        float amt;
        uint16_t d = route_dst(r, &src, &via, &amt);
        if (k & 1) { amt += (float)e * 0.01f; amt = amt < -1.0f ? -1.0f : amt > 1.0f ? 1.0f : amt; }
        else d = dst_step(d, (int)e);
        route_set(r, 13 + l, d, amt, 0);
        edited();
        return;
    }
    {
        int pi;
        const ui_param_t *p;
        float v;
        if (k >= m->pages[mn.sub])
            return;
        pi = page_ix(m, mn.sub, k);
        p = &m->p[pi];
        v = step(p, rk_get_param(slot, pofs(mn.page) + pi), e);
        if (mn.page == PG_FLT && pofs(mn.page) + pi == FLT_SWEEP)
            v = sweep_snap(v);                /* the centre exactly 0 */
        if (slot == RS_SHP && rc_patch.mod[RS_SHP] == 10 && pi == 0) {   /* Rings: only STRING, FM VOICE, STR+VERB */
            static const uint8_t RM[3] = {2, 3, 5};
            int cur = (int)(rk_get_param(slot, 0) + 0.5f), j = cur == 5 ? 2 : cur == 3 ? 1 : 0;
            j += e > 0 ? 1 : -1;
            v = (float)RM[j < 0 ? 0 : j > 2 ? 2 : j];
        }
        undo_note(UN_PARAM, slot, pofs(mn.page) + pi, rk_get_param(slot, pofs(mn.page) + pi), 0, 0, 0);
        if (p->t == UT_NUM || p->t == UT_BIP)   /* continuous: glides; a list or a number of steps: at once */
            rc_set_glide(slot, pofs(mn.page) + pi, v);
        else
            rc_set(slot, pofs(mn.page) + pi, v);
        if (mn.page == PG_AMP && pi == 11) {  /* MODE: the voices follow */
            int md = (int)(v + 0.5f);
            rc_patch.mode = md;
            rk_set_legato(md == RVM_MONO ? 0 : 1);
            rc_voices(md == RVM_MONO || md == RVM_LEGATO ? 1 : START_VOICES);
        }
        edited();
    }
}

/* The filter's SWEEP (update 26): a performance cutoff offset the player turns by hand, from any page: hold ENV and turn K1.
 * Centre (0) is the preset's own cutoff, down darker, up brighter, +-1 = 5 octaves (engine/rack.cc FLT_SWEEP_SEMIS); it adds to
 * the cutoff, the envelope, the matrix and the knob layer. A tap on ENV still turns its page (on letting go, not on the press),
 * unless K1 was turned while it was held. MIDI CC 74 sets it too (app.c). The engine smooths it a block at a time. */
static void sweep_hold(uint32_t press, uint32_t btn)
{
    int32_t e;
    if (press >> B_ENV & 1u) {
        mn.env_at = ms_stamp();
        mn.env_used = 0;
    }
    if (mn.env_at && (btn >> B_ENV & 1u) && !is_seq_page(mn.page) && (e = plat_enc(EN_K1)) != 0) {
        float old = rk_get_param(RS_GLO, FLT_SWEEP), v = step(&UI_FLT.p[UI_FLT.nparams - 1], old, e);
        v = sweep_snap(v);
        mn.env_used = 1;
        undo_note(UN_PARAM, RS_GLO, FLT_SWEEP, old, 0, 0, 0);
        rc_set_glide(RS_GLO, FLT_SWEEP, v);
        edited();
        sweep_say(v);
        ui.redraw = 1;
    }
}

/* EDIT held: the last change put back */
static void undo_last(void)
{
    undo_t *u;
    char t[32];
    while (undo_n && undo_j[undo_n - 1].gen != rc_gen)
        undo_n--;
    if (!undo_n) {
        app_say("UNDO", "NOTHING TO UNDO");
        return;
    }
    u = &undo_j[--undo_n];
    undo_replay = 1;
    if (u->kind == UN_PARAM) {
        uint16_t d = (uint16_t)((u->a + 1) << 8 | u->b);
        rc_set(u->a, u->b, u->v);
        if (u->a == RS_AMP && u->b == 11) {   /* AMP MODE: the voices follow */
            int md = (int)(u->v + 0.5f);
            rc_patch.mode = md;
            rk_set_legato(md == RVM_MONO ? 0 : 1);
            rc_voices(md == RVM_MONO || md == RVM_LEGATO ? 1 : START_VOICES);
        }
        dst_name(d, t);
    } else if (u->kind == UN_ROUTE) {
        route_set(u->a, u->src, u->dst, u->v, u->via);
        t[0] = 0;
        cat(t, "MATRIX ROW ");
        int_text(u->a + 1, t + 11);
    } else {
        float *fv = page_vals(u->a), old = fv[u->b];
        fv[u->b] = u->v;
        fixed_changed(u->a, u->b, old, u->v);
        t[0] = 0;
        cat(t, page_mod(u->a)->p[u->b].l);
    }
    undo_replay = 0;
    app_say("UNDO", t);
    edited();
    ui.redraw = 1;
}

/* Two taps on SEL (update 38, as before update 36): chords off, the keys playing single notes, and two taps again back
 * to the chord type they had; as turning SEL's CHORD knob does (UNDO, saved with the settings) */
static void fixed_toggle(int pg, int pi, float *mem, const char *what)
{
    const ui_mod_t *m = page_mod(pg);
    float *fv = page_vals(pg), old = fv[pi];
    char t[32];
    undo_note(UN_FIXED, pg, pi, old, 0, 0, 0);
    if (old > 0.5f) {
        *mem = old;
        fv[pi] = 0.0f;
    } else {
        fv[pi] = *mem > 0.5f ? *mem : 1.0f;   /* never turned off here: the first choice after OFF */
    }
    fixed_changed(pg, pi, old, fv[pi]);
    t[0] = 0;
    cat(t, fv[pi] > 0.5f ? "ON: " : "OFF");
    if (fv[pi] > 0.5f)
        cat(t, UI_OPT[m->p[pi].opt + (int)(fv[pi] + 0.5f)]);
    app_say(what, t);
    ui.redraw = 1;
}
/* Two taps on ARP: the arp on the FM-1's sound on or off; three taps on SEL / ARP: the chords' / the arp's SEND to
 * their MIDI channel on or off (update 36). As turning the switch on GLOBAL > CHORD + ARP does (UNDO, saved with the settings) */
static void layer_toggle(int pi, const char *title)
{
    float *fv = page_vals(PG_ARP), old = fv[pi];
    int send = pi == A_SCH || pi == A_SAR, ch = AI(pi == A_SCH ? A_CHCH : A_ARCH);
    char t[32], m[8];
    undo_note(UN_FIXED, PG_ARP, pi, old, 0, 0, 0);
    fv[pi] = old > 0.5f ? 0.0f : 1.0f;
    fixed_changed(PG_ARP, pi, old, fv[pi]);
    t[0] = 0;
    if (fv[pi] < 0.5f) cat(t, "OFF");
    else if (!send) cat(t, pi == A_LCH && GI(G_LOCAL) ? "ON (LOCAL IS OFF)" : "ON");
    else if (!GI(G_MOUT)) cat(t, "ON (MIDI OUT IS OFF)");
    else if (!ch) cat(t, "ON (ITS CH IS OFF)");
    else { cat(t, "ON: CH "); int_text(ch, m); cat(t, m); }
    app_say(title, t);
    ui.redraw = 1;
}
/* (round 3) the send: how much of the rack's effect is heard (its MIX); 0 is unused (no time, no memory: raised from 0, the
 * buffers are fitted when the knob rests, MEMORY FITTED) */
static void fx_send_turn(int slot, int32_t e)
{
    const ui_mod_t *m = ui_mod(rc_patch.mod[slot]);
    float old, v;
    char t[16];
    if (!m || m->nparams < 4)
        return;
    old = rk_get_param(slot, 3);
    v = step(&m->p[3], old, e);
    undo_note(UN_PARAM, slot, 3, old, 0, 0, 0);
    rc_set_glide(slot, 3, v);
    edited();
    t[0] = 0;
    if (v < 0.005f)
        cat(t, "SEND OFF");
    else {
        int_text((int)(v * 100.0f + 0.5f), t);
        cat(t, "% SEND");
    }
    app_say(m->name, t);
    ui.redraw = 1;
}
/* Hold FX, then one tap: FX 1 off or on, two taps: FX 2 (14 Nov 2026); round 3: three taps FX 3 (REVERB). The engine skips it (no CPU) and keeps its
 * settings; a preset load turns both on again. Not saved with a preset. */
#define FX_ARM_MS 2000u                       /* armed this long after FX is let go, waiting for the taps */
static void fx_toggle(int slot)
{
    char t[32];
    int off = !rk_fx_bypass(slot);
    t[0] = 0;
    cat(t, slot == RS_FX1 ? "FX 1 " : slot == RS_FX2 ? "FX 2 " : "FX 3 ");
    if (!rc_patch.mod[slot]) {
        cat(t, "IS EMPTY");
        app_say("FX ON/OFF", t);
        return;
    }
    rk_set_fx_bypass(slot, off);
    cat(t, module_name(rc_patch.mod[slot]));
    app_say(t, off ? "OFF" : "ON");
    ui.redraw = 1;
}

/* OCT- and OCT+ held together, off the picture pages: what is sounding, for a note that hangs. ON: voices the engine has not
 * silenced; GATE: of them, held by a key; SND: notes counted sounding; KEY: held keys the play layer has; PED, HLD: the
 * sustain pedal and ARP > HOLD; WD: times the watchdog ended gates held with nothing counted (play.c) */
static void cat_int(char *d, int v)
{
    char n[12];
    int_text(v, n);
    cat(d, n);
}
static void voices_readout(void)
{
    char t[32], u[32];
    int i, ns = 0, na = 0;
    for (i = 0; i < 128; i++)
        ns += pl_snd[i] != 0;
    for (i = 0; i < PL_NRAW; i++)
        na += pl_raw[i].active != 0;
    t[0] = 0;
    cat(t, "ON ");
    cat_int(t, rk_fm1_status(8));
    cat(t, " GATE ");
    cat_int(t, rk_fm1_status(9));
    cat(t, " SND ");
    cat_int(t, ns);
    u[0] = 0;
    cat(u, "KEY ");
    cat_int(u, na);
    cat(u, pl_sus ? " PED 1" : " PED 0");
    cat(u, AI(A_HOLD) ? " HLD 1" : " HLD 0");
    cat(u, " WD ");
    cat_int(u, (int)pl_wd_fired);
    app_say(t, u);
}

/* the buttons and encoders of the menus; 1 when they were the menus' (input() does the rest) */
static int menu_input(uint32_t press, uint32_t btn)
{
    {   /* a picture page: OCT- and OCT+ held together turn the picture's draw-time read-out on or off (their octave steps cancel) */
        int oc = (btn >> B_OCTDN & 1u) && (btn >> B_OCTUP & 1u);
        if (oc && !cp.oct_both && pic_scene(mn.page) < 0)
            voices_readout();
        if (oc && !cp.oct_both && pic_scene(mn.page) >= 0) {
            cp.dbg ^= 1;
            cp.us_max = 0;
            cp.force = 1;
            app_say("PICTURE", cp.dbg ? "DRAW TIME ON" : "DRAW TIME OFF");
        }
        cp.oct_both = oc;
    }
    static const uint8_t ENV_CYC[] = {PG_AMP, PG_FLT, PG_SHP}, LFO_CYC[] = {PG_LFO, PG_LFO | PB_GATE, PG_MODA, PG_MODB, PG_MSEQ, PG_MATRIX}, FX_CYC[] = {PG_FX1, PG_FX2, PG_FX3, PG_JAM};
    static const uint8_t SRC_CYC[] = {PG_SRC, PG_OSC}, ARP_CYC[] = {PG_ARP}, SEL_CYC[] = {PG_SEL}, GLO_CYC[] = {PG_GLO};
    int32_t e;
    int k, both = (btn >> B_EDIT & 1u) && (btn >> B_SEL & 1u);
    /* SEL + EDIT held together (LEARN_MS): LEARN on or off. Neither key then taps, and EDIT's hold is no UNDO */
    if (both) {
        if (!mn.combo_at)
            mn.combo_at = ms_stamp();
        mn.edit_long = mn.sel_long = 1;
        mn.sel_tap = 0;
        mn.sel_n = 0;
        if (!mn.combo_done && plat_ms() - mn.combo_at >= LEARN_MS) {
            mn.combo_done = 1;
            learn_set(!mn.learn);
        }
    } else if (!(btn >> B_EDIT & 1u) && !(btn >> B_SEL & 1u)) {
        mn.combo_at = 0;
        mn.combo_done = 0;
    }
    if (press >> B_EDIT & 1u) {               /* EDIT (10 Nov 2026): a tap turns the page when let go; held, UNDO */
        mn.edit_at = ms_stamp();
        mn.edit_long = both;
        if (mn.lfo_down && !both) {           /* (round 2, B) LFO held: EDIT takes the last link away, and is no tap or UNDO */
            mn.edit_long = 1;
            mn.lfo_used = 1;
            hold_unlink();
        }
    }
    if (mn.edit_at && (btn >> B_EDIT & 1u) && !mn.edit_long && plat_ms() - mn.edit_at >= HOLD_MS) {
        mn.edit_long = 1;
        undo_last();
    }
    if (mn.edit_at && !(btn >> B_EDIT & 1u)) {
        if (!mn.edit_long) {
            if (mn.page == PG_SEQ && mn.sub == 0)   /* (NOTES) */
                seq_delete();                 /* the sequencer's NOTES: EDIT deletes the note picked, or the lasso */
            else
                page_button(SRC_CYC, 2);
        }
        mn.edit_at = 0;
    }
    if (mn.env_at && !(btn >> B_ENV & 1u)) {   /* ENV: a tap turns the page when let go (update 26: not when it was held for the SWEEP) */
        if (!mn.env_used)
            page_button(ENV_CYC, 3);
        mn.env_at = 0;
    }
    /* LFO (update 38; 2.34): a tap on another page opens the LFO page at once; a second tap within 0.3 s: the MATRIX; a tap on one of
     * the LFO button's own pages waits that 0.3 s, then goes to the next group (so a double tap is only ever the MATRIX) */
    /* (round 2, B) the pages move when LFO is let go, not pressed: held, a knob turned links the LFO (or the source SELECT picks)
     * to that knob's parameter, the turn its depth, and then letting go turns no page */
    if (press >> B_LFO & 1u) {
        mn.lfo_down = 1;
        mn.lfo_used = 0;
        mn.lfo_hint = 0;
        if (mn.lfo_at && plat_ms() - mn.lfo_at < EDIT_DOUBLE_MS) {
            mn.lfo_at = 0;
            mn.lfo_pend = 0;
            mn.lfo_dbl = 1;
            go(PG_MATRIX);
        } else {
            mn.lfo_at = ms_stamp();
            mn.lfo_dbl = 0;
        }
    }
    if (mn.lfo_down && (btn >> B_LFO & 1u) && !mn.lfo_used && !mn.lfo_hint && !mn.lfo_dbl && learnable(mn.page)
        && plat_ms() - mn.lfo_at >= 350u) {
        mn.lfo_hint = 1;                      /* held a moment on a page it can link from: say how */
        app_say(src_name(hold_source()), "TURN A KNOB TO LINK");
    }
    if (mn.lfo_down && !(btn >> B_LFO & 1u)) {
        mn.lfo_down = 0;
        if (mn.lfo_used) {
            mn.lfo_at = 0;                    /* (a link was made: no page, and no double tap from it) */
        } else if (!mn.lfo_dbl) {
            int here = mn.page == PG_LFO || mn.page == PG_MODA || mn.page == PG_MODB || mn.page == PG_MSEQ || mn.page == PG_MATRIX;
            if (here && !mn.pick)
                mn.lfo_pend = 1;
            else
                page_button(LFO_CYC, 6);
        }
    }
    if (mn.lfo_pend && !(btn >> B_LFO & 1u) && plat_ms() - mn.lfo_at >= EDIT_DOUBLE_MS) {
        mn.lfo_pend = 0;
        page_button(LFO_CYC, 6);
    }
    /* FX (14 Nov 2026): a tap turns the page when let go; held, FX on/off is armed: then one tap FX 1, two taps FX 2 */
    if (press >> B_FX & 1u) {
        if (mn.fx_arm) {                      /* (round 3) the taps counted: three is FX 3 at once; one or two when they stop */
            if (mn.fx_tap && plat_ms() - mn.fx_tap < EDIT_DOUBLE_MS && mn.fx_ntap < 2) {
                mn.fx_ntap++;
                mn.fx_tap = ms_stamp();
                if (mn.fx_ntap == 2) {
                    mn.fx_tap = mn.fx_arm = 0;
                    mn.fx_ntap = 0;
                    fx_toggle(RS_FX3);
                }
            } else {
                mn.fx_ntap = 0;
                mn.fx_tap = ms_stamp();
            }
        } else {
            mn.fx_second = mn.fx_dt && plat_ms() - mn.fx_dt < EDIT_DOUBLE_MS;
            mn.fx_dt = 0;
            mn.fx_at = ms_stamp();
            mn.fx_long = 0;
        }
    }
    if (mn.fx_at && (btn >> B_FX & 1u) && !mn.fx_long && plat_ms() - mn.fx_at >= HOLD_MS) {
        mn.fx_long = 1;
        mn.fx_second = 0;
        mn.fx_arm = ms_stamp();
        app_say("FX ON/OFF", "TAPS: 1 CHO 2 DLY 3 REV");
    }
    if (mn.fx_at && !(btn >> B_FX & 1u)) {
        if (!mn.fx_long && mn.fx_second) {    /* (update 28) a quick double tap: JAM on or off, back on the page the first tap left */
            mn.fx_second = 0;
            go(mn.fx_pg);
            mn.sub = mn.fx_sub;
            ui.clear = 1;
            jam_set_on(jam_v[JV_ON] < 0.5f);
        } else if (!mn.fx_long) {
            mn.fx_pg = mn.page;
            mn.fx_sub = mn.sub;
            page_button(FX_CYC, 4);
            mn.fx_dt = ms_stamp();            /* let go: a second tap may still come */
        } else
            mn.fx_arm = ms_stamp();       /* the wait for the taps starts when it's let go */
        mn.fx_at = 0;
    }
    if (mn.fx_tap && !(btn >> B_FX & 1u) && plat_ms() - mn.fx_tap >= EDIT_DOUBLE_MS) {
        int two = mn.fx_ntap == 1;            /* one tap and no second: FX 1; two and no third: FX 2 */
        mn.fx_tap = mn.fx_arm = 0;
        mn.fx_ntap = 0;
        fx_toggle(two ? RS_FX2 : RS_FX1);
    }
    if (mn.fx_arm && !mn.fx_at && !mn.fx_tap && plat_ms() - mn.fx_arm >= FX_ARM_MS) {
        mn.fx_arm = 0;
        app_say("FX ON/OFF", "NOTHING CHANGED");
    }
    /* ARP and SEL (update 38): a tap opens the page as soon as it's let go; two taps within 0.3 s of each other:
     * back to the page you were on, and SEL: chords off / on, ARP: the arp on the FM-1 off / on; three taps: their
     * SEND off / on. Held: never a tap (SEL held with EDIT: LEARN, above; with K1 on the sequencer: the lasso) */
    if (press >> B_ARP & 1u) {
        if (!(mn.arp_tap && plat_ms() - mn.arp_tap < EDIT_DOUBLE_MS))
            mn.arp_n = 0;
        mn.arp_tap = 0;
        mn.arp_at = ms_stamp();
        mn.arp_long = 0;
    }
    if (mn.arp_at && (btn >> B_ARP & 1u) && !mn.arp_long && plat_ms() - mn.arp_at >= HOLD_MS) {
        mn.arp_long = 1;
        mn.arp_n = 0;
    }
    if (mn.arp_at && !(btn >> B_ARP & 1u)) {
        if (!mn.arp_long) {
            if (++mn.arp_n == 1) {
                mn.tap_pg = mn.page;
                mn.tap_sub = mn.sub;
                page_button(ARP_CYC, 1);
            }
            mn.arp_tap = ms_stamp();
        }
        mn.arp_at = 0;
    }
    if (mn.arp_tap && !(btn >> B_ARP & 1u) && plat_ms() - mn.arp_tap >= EDIT_DOUBLE_MS) {
        int n = mn.arp_n;
        mn.arp_tap = 0;
        mn.arp_n = 0;
        if (n >= 2) {
            go(mn.tap_pg);
            mn.sub = mn.tap_sub;
            ui.clear = 1;
            if (n >= 3) layer_toggle(A_SAR, "ARP: SEND");
            else layer_toggle(A_LAR, "ARP: ON FM-1");
        }
    }
    if (press >> B_SEL & 1u) {
        if (both || !(mn.sel_tap && plat_ms() - mn.sel_tap < EDIT_DOUBLE_MS))
            mn.sel_n = 0;
        mn.sel_tap = 0;
        mn.sel_at = ms_stamp();
        mn.sel_long = both;
    }
    if (mn.sel_at && (btn >> B_SEL & 1u) && !mn.sel_long && plat_ms() - mn.sel_at >= HOLD_MS)
        mn.sel_long = 1;                      /* held: never a tap */
    if (mn.sel_at && !(btn >> B_SEL & 1u)) {
        if (!mn.sel_long) {
            if (mn.page == PG_SEQ && mn.sub == 0 && sp_lasso_off()) {
                mn.sel_n = 0;                 /* a tap of SEL on a lasso: the lasso goes (update 41), no page */
            } else {
                if (++mn.sel_n == 1) {
                    mn.tap_pg = mn.page;
                    mn.tap_sub = mn.sub;
                    page_button(SEL_CYC, 1);
                }
                mn.sel_tap = ms_stamp();      /* let go: another tap may still come */
            }
        } else {
            mn.sel_n = 0;
        }
        mn.sel_at = 0;
    }
    if (mn.sel_tap && !(btn >> B_SEL & 1u) && plat_ms() - mn.sel_tap >= EDIT_DOUBLE_MS) {
        int n = mn.sel_n;
        mn.sel_tap = 0;
        mn.sel_n = 0;
        if (n >= 2) {
            go(mn.tap_pg);
            mn.sub = mn.tap_sub;
            ui.clear = 1;
            if (n >= 3) layer_toggle(A_SCH, "CHORDS: SEND");
            else fixed_toggle(PG_SEL, C_TYPE, &mn.chord_mem, "CHORDS");
        }
    }
    /* GLO (update 55; update 56, after Josh: two taps): a tap opens GLOBAL (or its next page) as soon as it's let go;
     * two taps within 0.3 s: back to the page you were on and DAYLIGHT on or off. Held: the same switch */
    if (press >> B_GLO & 1u) {
        if (!(mn.glo_tap && plat_ms() - mn.glo_tap < EDIT_DOUBLE_MS))
            mn.glo_n = 0;
        mn.glo_tap = 0;
        mn.glo_at = ms_stamp();
        mn.glo_long = 0;
    }
    if (mn.glo_at && (btn >> B_GLO & 1u) && !mn.glo_long && plat_ms() - mn.glo_at >= HOLD_MS) {
        mn.glo_long = 1;
        mn.glo_n = 0;
        display_set(!pal_day);
        app_say("DISPLAY", pal_day ? "DAYLIGHT" : "NORMAL");
    }
    if (mn.glo_at && !(btn >> B_GLO & 1u)) {
        if (!mn.glo_long) {
            if (++mn.glo_n == 1) {
                mn.glo_pg = mn.page;
                mn.glo_sub = mn.sub;
                page_button(GLO_CYC, 1);
                mn.glo_tap = ms_stamp();
            } else {                          /* the second tap: back, and DAYLIGHT on or off */
                mn.glo_n = 0;
                mn.glo_tap = 0;
                go(mn.glo_pg);
                mn.sub = mn.glo_sub;
                display_set(!pal_day);
                app_say("DISPLAY", pal_day ? "DAYLIGHT" : "NORMAL");
            }
        }
        mn.glo_at = 0;
    }
    if (mn.glo_tap && plat_ms() - mn.glo_tap >= EDIT_DOUBLE_MS) {
        mn.glo_tap = 0;
        mn.glo_n = 0;
    }
    if (press >> B_HOME & 1u) {               /* HOME: a tap on letting go (LEARN is EDIT's double tap now) */
        mn.home_at = ms_stamp();
        mn.home_long = 0;
    }
    if (mn.home_at && (btn >> B_HOME & 1u) && !mn.home_long && plat_ms() - mn.home_at >= HOLD_MS)
        mn.home_long = 1;                     /* held: nothing (a long press is never a tap) */
    if (mn.home_at && !(btn >> B_HOME & 1u)) {
        if (!mn.home_long) {
            if (mn.learn) learn_set(0);
            else if (mn.pick) { mn.pick = 0; ui.redraw = 1; }
            else if (mn.page == PG_HOME) go(PG_RACK);
            else { if (mn.page == PG_RACK) rc_all_off(); go(PG_HOME); }
        }
        mn.home_at = 0;
    }
    if (mn.learn && (e = plat_enc(EN_ALGO)) != 0) {   /* LEARN on: ALGORITHM picks its source, on any page */
        int s2 = src_step(learn_source(), (int)e);
        if (!s2) s2 = src_step(s2, (int)e);   /* never "-" */
        if (s2 >= 1 && s2 <= 4) { mn.learn_m = s2 - 1; mn.learn_src = 0; }
        else mn.learn_src = s2;
        app_say("LEARN", src_name(s2));
        ui.redraw = 1;
    }
    if (mn.lfo_down && !mn.lfo_dbl && mn.page != PG_HOME && !is_seq_page(mn.page) && (e = plat_enc(EN_SELECT)) != 0) {
        int s2 = src_step(hold_source(), (int)e);   /* (round 2, B) LFO held: SELECT picks the source it links */
        if (!s2) s2 = src_step(s2, (int)e);
        mn.hold_src = s2;
        mn.lfo_used = 1;
        app_say(src_name(s2), "TURN A KNOB TO LINK");
        ui.redraw = 1;
    }
    if (mn.page == PG_HOME)
        return 0;                   /* holding LFO on home: the knobs are LEARN's, not the macros' */
    if (is_seq_page(mn.page)) {               /* the sequencer's pages: their own encoders */
        seq_encoders();
        return 1;
    }
    if ((e = plat_enc(EN_SELECT)) != 0) {
        if (mn.page == PG_MATRIX && mn.mtab) {
            int rows[12], n = hub_sorted(rows);
            if (n < 1) n = 1;
            mn.hrow[1] = (mn.hrow[1] + (e > 0 ? 1 : -1) + n) % n;
        } else if (mn.page == PG_MATRIX) {
            mn.row = (mn.row + (e > 0 ? 1 : -1) + 12) % 12;   /* round (all pages loop) */
        } else if (!mn.pick) {
            int lo = 0, n = npages(mn.page), d = e > 0 ? 1 : -1;   /* (2.34) round the page's group; the filter's hidden ADSR page is passed */
            if (mn.page == PG_LFO) {
                lo = is_gate_sub(PG_LFO) ? UI_LFO.npages + 3 : 0;
                n = is_gate_sub(PG_LFO) ? GATE_PAGES : UI_LFO.npages + 3;
            }
            do
                mn.sub = lo + (mn.sub - lo + d + n) % n;
            while (sub_hidden(mn.page, mn.sub));
        }
        ui.redraw = 1;
    }
    if (mn.page == PG_MATRIX && (e = plat_enc(EN_ALGO)) != 0) {   /* the hub's tables, round */
        mn.mtab = (mn.mtab + 1) % NHUB;
        ui.redraw = 1;
    }
    if ((e = plat_enc(EN_ALGO)) != 0 && is_slot_page(mn.page) && is_fx_slot(page_slot(mn.page))) {
        fx_send_turn(page_slot(mn.page), e);  /* (round 3) the rack's effects are fixed: ALGO is the send, from any of its pages */
    } else if (e != 0 && is_slot_page(mn.page)) {
        int slot = page_slot(mn.page), n, i;
        const uint8_t *ch;
        choices(slot, &ch, &n);
        if (!mn.pick) {                       /* the picker opens on the module loaded, and the turn moves it (the page's) */
            mn.pick = 1;
            mn.pick_ix = 0;
            for (i = 0; i < n; i++)
                if (ch[i] == rc_patch.mod[slot])
                    mn.pick_ix = i;
        }
        mn.pick_ix = (mn.pick_ix + (e > 0 ? 1 : -1) + n) % n;   /* round: from EMPTY, one more is the first */
        ui.redraw = 1;
    }
    for (k = 0; k < 4; k++)
        if ((e = plat_enc(EN_K1 + k)) != 0 && mn.page != PG_RACK && !mn.pick) {
            if (mn.lfo_down && !mn.lfo_dbl && learnable(mn.page)) {
                uint16_t d = link_turn(k, e, hold_source());
                if (d) mn.hold_d = d;
                mn.lfo_used = 1;
            } else if (mn.learn && learnable(mn.page))
                learn_turn(k, e);
            else
                knob(k, e);
        }
    return 1;
}

/* the main loop, after input: when the knobs have rested, the buffers fitted again if the patch now reaches past them
 * (a longer delay, STR+VERB, ...): a moment of silence while it lays the arena out */
static void menu_tick(void)
{
    if (mn.edited && plat_ms() - mn.edited_at > 400u) {
        mn.edited = 0;
        if (rk_fm1_fit_needed()) {
            char t[8];
            rc_fade_pause();
            rc_refit();
            rc_resume();
            int_text(rk_fm1_status(2), t);
            cat(t, " V");
            app_say("MEMORY FITTED", t);
        }
    }
}

static void draw_menu(void)
{
    if (mn.page == PG_RACK)
        draw_rack();
    else if (mn.page == PG_MATRIX)
        draw_matrix();
    else if (mn.pick)
        draw_picker();
    else
        draw_param_page(mn.page);
}
