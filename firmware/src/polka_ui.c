/* SPDX-License-Identifier: GPL-3.0-only
 * Polka-FM: the controls, the screen and the LEDs (the band itself: polka.c). With POLKA_FM (felucca.c, on by
 * default) the main loop runs these instead of Felucca's UI (main.c): no pages, no menus.
 *
 * Stopped: the START SCREEN, an alpine picture (tools/gen_polka_art.py). The cow's spots spell the meter.
 *   OCT- / OCT+              the meter: 4/4, 3/4, 6/8 (the cow says so)
 *   ALGORITHM                a save slot, 1 .. 5: the chalet's five windows (lit = saved, the selected one twinkles);
 *                            a saved slot loads as it is selected
 *   SAVE                     the settings into the selected slot; a full one needs SAVE held (1 s)
 *   HOME held 3 s            every setting back to its default (tempo, levels, volumes, reverb, meter, B-flat); the
 *                            slots are kept. HOME and SAVE held 3 s: the slots are emptied too (v0.31)
 *   PLAY                     a 4-bar intro, then the band, and the playing screen
 * Playing:
 *   ALGORITHM (bottom right) the chord, five places: low IV, low V7, I, high IV, high V7; taken once the knob has
 *                            rested 150 ms; it lands on the next bar line (polka.c)
 *   OCT+ / OCT-              a 2-bar break from the next bar line: OCT+ up to the IV (the trio), OCT- to the V (home,
 *                            grander); either held 0.6 s: a break without a key change
 *   SEL (the button by FX)   a quiet key change: the chord sounding becomes the key (it breathes while it can)
 *   PLAY                     a 4-bar outro from the next bar line; held (0.6 s): stop at once
 * Always:
 *   MASTER (top left)        the volume of the band, or of the instrument GLO picked
 *   GLO                      ALL -> tuba -> baritone -> accordion -> clarinet -> ALL; held, or 4 s without MASTER
 *                            moving: back to ALL
 *   SELECT (top right)       the tempo, 100 .. 140 BPM
 *   PRESETS (bottom left)    the reverb, 0 (dry) .. 10 (over the top of the mountain)
 *   FX                       SPEAKER MODE on / off (v0.31): the sound for the built-in speaker (the brass louder, the
 *                            middle lifted, a little compression; fx.c fx_spk). The FM-1 cannot tell when headphones
 *                            are plugged in, so it is a switch, kept after power-off
 *   KNOB 1 .. 4              tuba, baritone, accordion, clarinet: OFF, then levels 1 .. 5 (polka.c)
 *   OCT- + OCT+ held 5 s     UPDATE MODE (main.c)
 * LEDs: every button that does something glows faintly (a dark beer hall); the special ones brighter on top (SEL
 * breathing when it can re-anchor, an OCT lit for its break, GLO lit while an instrument is picked). The keys light up
 * with the notes of every instrument at level 4 or 5 (just for show). */

#include "polka_art.h"                   /* (build/gen: tools/gen_polka_art.py) */

#define PUI_LONG_MS 600u
#define PUI_SAVE_LONG_MS 1000u
#define PUI_REST_MS 150u                 /* the chord knob at rest this long: its place is taken */
#define PUI_FLASH_MS 70u
#define PUI_BEAT_MS 110u
#define PUI_TARGET_MS 4000u              /* GLO's instrument, MASTER untouched this long: back to ALL */
#define PUI_MSG_MS 1600u
#define PUI_MOO_MS 1300u
#define PUI_NSLOT 5u
#define PUI_HOME_MS 3000u                /* HOME held this long: the reset */
#define PUI_SLOTS_MAGIC_V1 0x504B5331u   /* "PKS1" (v0.3) */
#define PUI_SLOTS_MAGIC 0x504B5332u      /* "PKS2" (v0.31: SPEAKER MODE, the new reverb scale) */

/* the instruments as the knobs and the screen order them, left to right */
static const uint8_t PUI_INST[NPART] = {PK_TUBA, PK_HORN, PK_ACC, PK_CLAR};
static const char *const PUI_INST_NAME[NPART] = {"TUBA", "BARITONE", "ACCORDION", "CLARINET"};   /* (knob order) */
static const char *const PUI_REV_NAME[PK_REVS] = {"DRY", "ROOM", "SMALL HALL", "HALL", "LARGER HALL", "GRAND HALL",
                                                  "BIG HALL", "HALL + ECHO", "MORE ECHO", "MOUNTAIN ECHO",
                                                  "OVER THE TOP!"};

/* a save slot: what the start screen keeps (kept after power-off in project slot 1's flash, which Polka-FM does not
 * use otherwise: storage.c OBJ_PROJECT0) */
typedef struct {
    uint8_t used, meter, bpm, rev;
    int8_t key;
    uint8_t level[NPART], vol[NPART];    /* (by instrument, PK_CLAR ..) */
    uint8_t rsv;
    uint16_t gvol;                       /* the band's volume, 0 .. 1023 */
} pui_slot_t;
typedef struct {
    uint32_t magic;
    uint8_t spk, rsv[3];                 /* SPEAKER MODE (v0.31) */
    pui_slot_t s[PUI_NSLOT];
} pui_slots_t;
typedef struct {                         /* (v0.3's file: loaded, then kept as v0.31's) */
    uint32_t magic;
    pui_slot_t s[PUI_NSLOT];
} pui_slots_v1_t;
static pui_slots_t pui_slots;

static struct {
    uint8_t down, held, fresh;            /* PLAY: down, its long press done, the press started the band */
    uint32_t t0;
    uint8_t oct_down, oct_both;           /* OCT- / OCT+: the ones held (bit 0 OCT-, 1 OCT+), both were down */
    uint32_t oct_t0;
    uint8_t sel_down, glo_down, glo_long, save_down, save_long, fx_down;
    uint32_t glo_t0, save_t0;
    uint8_t home_down, home_done, home_clear;     /* HOME: held, its reset done, .. with the slots */
    uint32_t home_t0, both_t0;                    /* HOME down since, HOME and SAVE both down since (0: not) */
    uint32_t spk_t;                               /* SPEAKER MODE switched (the playing screen says so a moment) */
    int8_t dial;                          /* the chord knob's place as turned (polka.req_pos once it rests) */
    uint32_t dial_t;
    uint8_t anchored;                     /* polka.anchored seen */
    uint8_t target;                       /* MASTER's: 0 ALL, 1 .. 4 the instrument in knob order */
    uint8_t pot_ok;
    int16_t pot;                          /* the pot where MASTER last moved something (0 .. 1023) */
    uint32_t pot_t;
    uint16_t gvol, ivol[NPART];           /* the band's volume, the instruments' (by instrument), 0 .. 1023 */
    uint8_t slot;                         /* the start screen's slot, 0 .. 4 */
    char msg[32];                         /* the start screen's message (the strip of sky) */
    uint32_t msg_t, moo_t;
    uint8_t dirty;                        /* redraw everything */
    /* what the screen shows (a change redraws that part) */
    uint8_t mode;                         /* 0 nothing yet, 1 the start screen, 2 playing */
    int16_t bpm, vol;
    int8_t key, next_key, pos, dial_shown;
    uint8_t level[NPART], dark[NPART], flash[NPART], vline[NPART];
    uint32_t flash_t[NPART];
    uint8_t state, uboot, rev, beat_kind, target_shown;
    uint32_t beat_id, beat_t;
    uint8_t s_slots, s_slot, s_twinkle, s_meter, s_moo, s_msg, s_uboot;   /* the start screen's */
    char s_text[32];
} pui;

static int32_t pui_clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

static int pui_same(const char *a, const char *b)     /* (no libc on the FM-1) */
{
    while (*a && *a == *b)
        a++, b++;
    return *a == *b;
}

static void pui_msg(const char *s)
{
    uint32_t n = 0;
    while (s[n] && n + 1u < sizeof pui.msg) {
        pui.msg[n] = s[n];
        n++;
    }
    pui.msg[n] = 0;
    pui.msg_t = fm1_ms | 1u;
}

static uint32_t pui_num(char *b, uint32_t v)            /* v (0..999) as text; its length */
{
    uint32_t n = 0;
    if (v >= 100u)
        b[n++] = (char)('0' + v / 100u);
    if (v >= 10u)
        b[n++] = (char)('0' + v / 10u % 10u);
    b[n++] = (char)('0' + v % 10u);
    b[n] = 0;
    return n;
}
static uint32_t pui_cat(char *b, uint32_t n, const char *s)
{
    while (*s)
        b[n++] = *s++;
    b[n] = 0;
    return n;
}

/* ----------------------------------------------------------- the volumes --- */
/* a volume 0 .. 1023 as 0 .. 100 (rounded: a slot saved and loaded keeps it) */
static uint32_t pui_pct(uint32_t v) { return (v * 100u + 511u) / 1023u; }
/* v (0 .. 1023) follows the pot from `from` to `to` so that both reach the ends together: no jump when the pot and
 * the value it moves do not match (another instrument's, a slot loaded) */
static uint32_t pui_follow(uint32_t v, int32_t from, int32_t to)
{
    if (to > from)
        return from >= 1023 ? 1023u : v + (1023u - v) * (uint32_t)(to - from) / (uint32_t)(1023 - from);
    if (to < from)
        return from <= 0 ? 0u : v - v * (uint32_t)(from - to) / (uint32_t)from;
    return v;
}
static void pui_apply_vol(void)
{
    uint32_t i;
    song.master_q12 = master_of_pot(pui.gvol);
    for (i = 0; i < NPART; i++)
        if (polka.vol[i] != pui_pct(pui.ivol[i]))
            polka_set_vol(i, pui_pct(pui.ivol[i]));
}
/* master.c master_poll: the pot (0 .. 1023), each frame */
static void polka_pot(uint32_t p)
{
    int32_t d = (int32_t)p - pui.pot;
    if (!pui.pot_ok) {                                 /* power-on: the band's volume where the pot is */
        pui.pot_ok = 1;
        pui.pot = (int16_t)p;
        pui.gvol = (uint16_t)p;
        pui_apply_vol();
        return;
    }
    if (d < 3 && d > -3)
        return;
    if (pui.target) {
        uint32_t ins = PUI_INST[pui.target - 1u];
        pui.ivol[ins] = (uint16_t)pui_follow(pui.ivol[ins], pui.pot, (int32_t)p);
    } else
        pui.gvol = (uint16_t)pui_follow(pui.gvol, pui.pot, (int32_t)p);
    pui.pot = (int16_t)p;
    pui.pot_t = fm1_ms;
    pui_apply_vol();
    if (!song.playing) {
        char b[32];
        uint32_t n = pui_cat(b, 0, pui.target ? PUI_INST_NAME[pui.target - 1u] : "VOLUME");
        n = pui_cat(b, n, " ");
        n += pui_num(b + n, pui.target ? pui_pct(pui.ivol[PUI_INST[pui.target - 1u]]) : pui.gvol * 100u / 1023u);
        pui_cat(b, n, "%");
        pui_msg(b);
    }
}

/* ------------------------------------------------------------- the slots --- */
static void pui_slots_load(void)
{
    int n = flash_ok ? st_load(OBJ_PROJECT0, &pui_slots, sizeof pui_slots) : -1;
    if (n == (int)sizeof(pui_slots_v1_t) && pui_slots.magic == PUI_SLOTS_MAGIC_V1) {   /* v0.3's: the reverb rescaled */
        static const uint8_t REV[PK_REVS] = {0, 1, 1, 1, 2, 3, 4, 7, 8, 9, 10};
        pui_slots_v1_t v1;
        uint32_t k;
        memcpy(&v1, &pui_slots, sizeof v1);
        memset(&pui_slots, 0, sizeof pui_slots);
        pui_slots.magic = PUI_SLOTS_MAGIC;
        for (k = 0; k < PUI_NSLOT; k++) {
            pui_slots.s[k] = v1.s[k];
            pui_slots.s[k].rev = REV[v1.s[k].rev < PK_REVS ? v1.s[k].rev : PK_REVS - 1u];
        }
        return;
    }
    if (n != (int)sizeof pui_slots || pui_slots.magic != PUI_SLOTS_MAGIC)
        memset(&pui_slots, 0, sizeof pui_slots);
}
static int pui_slots_store(void)
{
    pui_slots.magic = PUI_SLOTS_MAGIC;
    return flash_ok && st_save(OBJ_PROJECT0, &pui_slots, sizeof pui_slots) == 0;
}
static void pui_slot_apply(uint32_t k)
{
    const pui_slot_t *s = &pui_slots.s[k % PUI_NSLOT];
    uint32_t i;
    if (!s->used || song.playing)
        return;
    polka_set_meter(s->meter);
    polka_set_bpm(s->bpm + 0);
    polka_set_rev(s->rev);
    polka.key = polka.req_key = (int8_t)pk_wrap(s->key);
    for (i = 0; i < NPART; i++) {
        polka_set_level(i, s->level[i]);
        pui.ivol[i] = (uint16_t)(s->vol[i] > 100u ? 1023u : (s->vol[i] * 1023u + 50u) / 100u);
    }
    pui.gvol = s->gvol > 1023u ? 1023u : s->gvol;
    pui_apply_vol();
}
static void pui_slot_save(uint32_t k)
{
    pui_slot_t *s = &pui_slots.s[k % PUI_NSLOT];
    uint32_t i, n;
    char b[32];
    s->used = 1;
    s->meter = polka.meter;
    s->bpm = (uint8_t)polka.bpm;
    s->rev = polka.rev;
    s->key = polka.key;
    for (i = 0; i < NPART; i++) {
        s->level[i] = polka.level[i];
        s->vol[i] = (uint8_t)(pui_pct(pui.ivol[i]));
    }
    s->gvol = pui.gvol;
    n = pui_cat(b, 0, pui_slots_store() ? "SAVED IN SLOT " : "NOT SAVED: SLOT ");
    b[n] = (char)('1' + k);
    b[n + 1u] = 0;
    pui_msg(b);
}
/* the slot's message: SLOT 2: 3/4 124 BPM (EMPTY) */
static void pui_slot_msg(uint32_t k)
{
    char b[32];
    uint32_t n = pui_cat(b, 0, "SLOT ");
    b[n++] = (char)('1' + k);
    b[n] = 0;
    if (pui_slots.s[k].used) {
        n = pui_cat(b, n, ": ");
        n = pui_cat(b, n, POLKA_METER_NAME[polka.meter % PK_NMETER]);
        n = pui_cat(b, n, " ");
        n += pui_num(b + n, (uint32_t)polka.bpm);
        pui_cat(b, n, " BPM");
    } else
        pui_cat(b, n, " (EMPTY)");
    pui_msg(b);
}

/* SPEAKER MODE on or off: the band's mix (polka.c PK_LVL_SPK), the master's lift and compression (fx.c fx_spk) and
 * BASS+ (the speaker EQ's: the tuba heard through its harmonics); off: the speaker EQ as MENU set it */
static void pui_speaker(uint32_t on)
{
    uint32_t i;
    polka.spk = (uint8_t)(on != 0);
    fx_spk = polka.spk;
    fx_lowcut = (uint8_t)(on ? 2u : settings.lowcut % 3u);
    for (i = 0; i < NPART; i++)
        polka_set_vol(i, polka.vol[i]);
}

/* HOME held (the start screen): every setting its default, the band's volume where the pot is; clear: the slots
 * emptied too. SPEAKER MODE stays (it is about where the sound comes out, not the music) */
static void pui_reset(int clear)
{
    uint32_t i;
    polka_set_meter(M_44);
    polka_set_bpm(120);
    polka_set_rev(PK_REV_DEF);
    polka.key = polka.req_key = 0;
    for (i = 0; i < NPART; i++) {
        polka_set_level(i, POLKA_LEVEL_DEF[i]);
        pui.ivol[i] = PK_VOL_DEF * 1023u / 100u;
    }
    if (pui.pot_ok)
        pui.gvol = (uint16_t)pui.pot;
    pui.target = 0;
    pui_apply_vol();
    pui.moo_t = fm1_ms | 1u;                           /* MUH! */
    if (clear) {
        memset(pui_slots.s, 0, sizeof pui_slots.s);
        pui_msg(pui_slots_store() ? "ALL RESET, SLOTS EMPTIED" : "RESET, SLOTS NOT SAVED");
    } else
        pui_msg("ALL RESET (SLOTS KEPT)");
}

/* power-on (main.c, before the audio starts): every part FM6, then the band; the first slot, if saved */
static void polka_ui_init(void)
{
    uint32_t i;
    undo_depth++;                                      /* (no undo copies of these loads) */
    for (i = 0; i < NPART; i++) {
        track_t *t = &trk[i];
        if (t->eng_req != ENGI_FM6) {
            set_engine_of(t, ENGI_FM6);
            apply_preset_to(t, 0);
            t->engine = t->eng_req;
            eng_mem_claim(t);
        }
    }
    undo_depth--;
    polka_band();
    for (i = 0; i < NPART; i++)
        pui.ivol[i] = PK_VOL_DEF * 1023u / 100u;
    pui.gvol = 818;
    pui_slots_load();
    pui.slot = 0;
    pui_slot_apply(0);
    pui_speaker(pui_slots.spk);
    if (pui_slots.spk)
        pui_msg("SPEAKER MODE ON (FX)");
    pui.dial = 0;
    pui.dirty = 1;
}

/* ------------------------------------------------------------- the input --- */
static uint32_t pui_btn(uint32_t b) { return (fm1_in.buttons >> panel.btn[b]) & 1u; }

/* a knob turned on the start screen: what it did, in the strip of sky */
static void pui_level_msg(uint32_t k)
{
    char b[32];
    uint32_t ins = PUI_INST[k], n = pui_cat(b, 0, PUI_INST_NAME[k]);
    n = pui_cat(b, n, ": ");
    pui_cat(b, n, POLKA_LEVEL_NAME[ins][polka.level[ins]]);
    pui_msg(b);
}

/* the knobs and the buttons: many times a frame (main.c) */
static void polka_input(void)
{
    uint32_t i, play, oct, both, b;
    int32_t d;
    int playing = song.playing != 0;
    if ((d = panel_enc(EN_SELECT)) != 0) {
        polka_set_bpm(polka.bpm + d);
        if (!playing) {
            char m[16];
            pui_cat(m, pui_num(m, (uint32_t)polka.bpm), " BPM");
            pui_msg(m);
        }
    }
    if ((d = panel_enc(EN_PRESET)) != 0) {
        polka_set_rev((uint32_t)pui_clamp((int32_t)polka.rev + d, 0, PK_REVS - 1));
        if (!playing) {
            char m[32];
            uint32_t n = pui_cat(m, 0, "REVERB ");
            n += pui_num(m + n, polka.rev);
            n = pui_cat(m, n, ": ");
            pui_cat(m, n, PUI_REV_NAME[polka.rev]);
            pui_msg(m);
        }
    }
    if ((d = panel_enc(EN_ALGO)) != 0) {
        if (playing) {
            pui.dial = (int8_t)pui_clamp(pui.dial + d, -2, 2);
            pui.dial_t = fm1_ms;
        } else {                                       /* the start screen: a slot */
            uint32_t k = (uint32_t)pui_clamp((int32_t)pui.slot + d, 0, PUI_NSLOT - 1);
            if (k != pui.slot) {
                pui.slot = (uint8_t)k;
                pui_slot_apply(k);
            }
            pui_slot_msg(pui.slot);
        }
    }
    if (pui.anchored != polka.anchored) {              /* a break or SEL: the chord knob counts from the new I */
        pui.anchored = polka.anchored;
        pui.dial = 0;
        pui.dial_t = fm1_ms;
    }
    if (playing && pui.dial != polka.req_pos && fm1_ms - pui.dial_t >= PUI_REST_MS)
        polka.req_pos = pui.dial;                      /* the knob let go: the band takes it */
    for (i = 0; i < NPART; i++)
        if ((d = panel_enc(EN_K1 + i)) != 0) {
            polka_set_level(PUI_INST[i], (uint32_t)pui_clamp((int32_t)polka.level[PUI_INST[i]] + d, 0, PK_LEVELS));
            if (!playing)
                pui_level_msg(i);
        }
    /* OCT- / OCT+: on release, alone; held: a long press */
    oct = pui_btn(B_OCTDN) | pui_btn(B_OCTUP) << 1;
    both = oct == 3u;
    if (oct) {
        if (!pui.oct_down)
            pui.oct_t0 = fm1_ms;
        pui.oct_down |= (uint8_t)oct;
        pui.oct_both |= (uint8_t)both;
    } else if (pui.oct_down) {
        if (!pui.oct_both && pui.oct_down != 3u) {
            int up = pui.oct_down == 2u, lng = fm1_ms - pui.oct_t0 >= PUI_LONG_MS;
            if (!playing) {                            /* the start screen: the meter (and the cow says so) */
                polka_set_meter((polka.meter + (up ? 1u : PK_NMETER - 1u)) % PK_NMETER);
                pui.moo_t = fm1_ms | 1u;
            } else
                polka_break(up ? (lng ? BRK_PLAIN_UP : BRK_UP) : (lng ? BRK_PLAIN_DOWN : BRK_DOWN));
        }
        pui.oct_down = 0;
        pui.oct_both = 0;
    }
    /* SEL: the quiet key change */
    b = pui_btn(B_SCL);
    if (b && !pui.sel_down && playing)
        polka_sel();
    pui.sel_down = (uint8_t)b;
    /* GLO: the next instrument for MASTER; held: ALL */
    b = pui_btn(B_GLO);
    if (b && !pui.glo_down) {
        pui.glo_t0 = fm1_ms;
        pui.glo_long = 0;
    } else if (b && !pui.glo_long && fm1_ms - pui.glo_t0 >= PUI_LONG_MS) {
        pui.glo_long = 1;
        pui.target = 0;
    } else if (!b && pui.glo_down && !pui.glo_long) {
        pui.target = (uint8_t)((pui.target + 1u) % (NPART + 1u));
        pui.pot_t = fm1_ms;
        if (!playing) {
            char m[32];
            uint32_t n = pui_cat(m, 0, "MASTER: ");
            pui_cat(m, n, pui.target ? PUI_INST_NAME[pui.target - 1u] : "ALL");
            pui_msg(m);
        }
    }
    pui.glo_down = (uint8_t)b;
    if (pui.target && fm1_ms - pui.pot_t >= PUI_TARGET_MS)
        pui.target = 0;
    /* FX: SPEAKER MODE on / off (kept in the slots' file) */
    b = pui_btn(B_FX);
    if (b && !pui.fx_down) {
        pui_speaker(!polka.spk);
        pui_slots.spk = polka.spk;
        pui_slots_store();
        pui.spk_t = fm1_ms | 1u;
        pui_msg(polka.spk ? "SPEAKER MODE ON" : "SPEAKER MODE OFF");
    }
    pui.fx_down = (uint8_t)b;
    /* HOME held (the start screen): the reset; with SAVE held too, the slots emptied as well */
    b = pui_btn(B_HOME) && !playing;
    if (b && !pui.home_down) {
        pui.home_t0 = fm1_ms;
        pui.home_done = pui.home_clear = 0;
        pui.both_t0 = 0;
    }
    if (b) {
        uint32_t sv = pui_btn(B_SAVE);
        if (sv && !pui.both_t0)
            pui.both_t0 = fm1_ms | 1u;
        else if (!sv)
            pui.both_t0 = 0;
        if (sv && !pui.home_clear && fm1_ms - pui.both_t0 >= PUI_HOME_MS) {
            pui.home_clear = pui.home_done = 1;
            pui_reset(1);
        } else if (!sv && !pui.home_done && fm1_ms - pui.home_t0 >= PUI_HOME_MS) {
            pui.home_done = 1;
            pui_reset(0);
        } else if (!pui.home_clear && fm1_ms - (sv ? pui.both_t0 : pui.home_t0) >= 400u && (!pui.home_done || sv)) {
            char m[32];
            uint32_t left = (PUI_HOME_MS - (fm1_ms - (sv ? pui.both_t0 : pui.home_t0)) + 999u) / 1000u, n;
            n = pui_cat(m, 0, sv ? "EMPTY ALL SLOTS IN " : "RESET ALL IN ");
            m[n] = (char)('0' + left % 10u);
            m[n + 1u] = 0;
            pui_msg(m);
        }
    }
    pui.home_down = (uint8_t)b;
    /* SAVE (the start screen): into the selected slot; a full one only when held (not while HOME is held) */
    b = pui_btn(B_SAVE) && !playing;
    if (b && pui.home_down) {
        pui.save_down = 1;
        pui.save_long = 1;                             /* (swallowed: HOME's) */
    } else if (b && !pui.save_down) {
        pui.save_t0 = fm1_ms;
        pui.save_long = 0;
        if (!pui_slots.s[pui.slot].used) {
            pui_slot_save(pui.slot);
            pui.save_long = 1;
        }
    } else if (b && !pui.save_long && fm1_ms - pui.save_t0 >= PUI_SAVE_LONG_MS) {
        pui.save_long = 1;
        pui_slot_save(pui.slot);
    } else if (!b && pui.save_down && !pui.save_long) {
        char m[32];
        uint32_t n = pui_cat(m, 0, "SLOT ");
        m[n++] = (char)('1' + pui.slot);
        m[n] = 0;
        pui_cat(m, n, " IS FULL: HOLD SAVE");
        pui_msg(m);
    }
    pui.save_down = (uint8_t)b;
    /* PLAY */
    play = pui_btn(B_PLAY);
    if (play && !pui.down) {                           /* pressed */
        pui.down = 1;
        pui.held = 0;
        pui.t0 = fm1_ms;
        pui.fresh = !song.playing;
        if (pui.fresh) {
            pui.dial = 0;
            polka_start();                             /* stopped: the intro at once */
        }
    } else if (play && !pui.held && !pui.fresh && fm1_ms - pui.t0 >= PUI_LONG_MS) {
        pui.held = 1;                                  /* held: stop now */
        polka_stop();
    } else if (!play && pui.down) {                    /* let go */
        pui.down = 0;
        if (!pui.held && !pui.fresh && song.playing)
            polka_outro();                             /* a short press while playing: the outro */
    }
}

/* --------------------------------------------------------- the start screen --- */
/* rows y0 .. y1 - 1 of the picture (its pixels), at 2x, through the canvas (60 picture rows at a time) */
static void pui_art(uint32_t y0, uint32_t y1)
{
    uint32_t i = 0, x = 0, y = 0, n;
    while (y < y1) {
        uint32_t b = POLKA_ART_RUNS[i++], c = swap16(POLKA_ART_PAL[b & 31u]);   /* (the canvas: the panel's byte order) */
        n = (b >> 5) + 1u;
        if (n == 8u)
            n = 8u + POLKA_ART_RUNS[i++];
        while (n--) {
            if (y >= y0 && y < y1) {
                uint32_t r = (y - y0) % 60u, o = (2u * r) * 240u + 2u * x;
                if (x == 0 && r == 0)
                    cv_begin(240, 2u * (y1 - y < 60u ? y1 - y : 60u), 0);
                cv_px[o] = cv_px[o + 1u] = cv_px[o + 240u] = cv_px[o + 241u] = (uint16_t)c;
                if (x == POLKA_ART_W - 1u && (r == 59u || y + 1u == y1))
                    cv_blit(0, 2u * (y - r));
            }
            if (++x == POLKA_ART_W) {
                x = 0;
                y++;
            }
        }
    }
}
/* a block of picture pixels in one colour */
static void pui_px(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c) { lcd_fill(2u * x, 2u * y, 2u * w, 2u * h, c); }

/* the cow's spots: the meter, 3 x 5 digits and a slash (tools/gen_polka_art.py DIGITS) */
static void pui_cow_meter(void)
{
    static const uint16_t D[5][5] = {                  /* rows top to bottom, bit 2 the left column */
        {07, 01, 03, 01, 07}, {05, 05, 07, 01, 01}, {07, 04, 07, 05, 07}, {07, 05, 07, 05, 07}, {01, 01, 02, 04, 04},
    };
    const char *m = POLKA_METER_NAME[polka.meter % PK_NMETER];
    uint32_t k, y, x;
    pui_px(POLKA_ART_SPOT_X, POLKA_ART_SPOT_Y, 11, 5, POLKA_ART_WHITE);
    for (k = 0; k < 3u; k++) {
        uint32_t g = m[k] == '3' ? 0u : m[k] == '4' ? 1u : m[k] == '6' ? 2u : m[k] == '8' ? 3u : 4u;
        for (y = 0; y < 5u; y++)
            for (x = 0; x < 3u; x++)
                if ((D[g][y] >> (2u - x)) & 1u)
                    pui_px(POLKA_ART_SPOT_X + 4u * k + x, POLKA_ART_SPOT_Y + y, 1, 1, POLKA_ART_BLACK);
    }
}

/* the chalet's windows: lit = a saved slot, the selected one twinkles (with a sill under it) */
static void pui_windows(uint32_t tw)
{
    uint32_t k;
    for (k = 0; k < PUI_NSLOT; k++) {
        uint32_t x = POLKA_ART_WIN_X0 + k * POLKA_ART_WIN_STEP, sel = k == pui.slot;
        uint16_t c = pui_slots.s[k].used ? POLKA_ART_LIT : POLKA_ART_WIN;
        pui_px(x, POLKA_ART_WIN_Y, POLKA_ART_WIN_W, POLKA_ART_WIN_H, c);
        if (sel && tw) {                               /* the twinkle: a cross of light */
            pui_px(x + 2u, POLKA_ART_WIN_Y + 1u, 1, POLKA_ART_WIN_H - 2u, POLKA_ART_WHITE);
            pui_px(x + 1u, POLKA_ART_WIN_Y + 2u, POLKA_ART_WIN_W - 2u, 2, POLKA_ART_WHITE);
        }
    }
}

/* the cow's bubble after the meter changed */
static void pui_bubble(void)
{
    cv_begin(52, 26, POLKA_ART_SKY1);
    cv_rrect(0, 0, 52, 22, 8, POLKA_ART_WHITE, POLKA_ART_SKY1);
    cv_rect(34, 21, 6, 2, POLKA_ART_WHITE);
    cv_rect(38, 23, 3, 2, POLKA_ART_WHITE);
    cv_text(ink_in(&AF_S, "MUH!", 52), 4, &AF_S, "MUH!", POLKA_ART_BLACK);
    cv_blit(2u * POLKA_ART_BUBBLE_X - 12u, 2u * POLKA_ART_BUBBLE_Y - 12u);
}

/* the start screen: the picture (dirty), then what changed on it */
static void pui_draw_start(void)
{
    uint32_t tw = ((fm1_ms / 350u) & 1u) != 0, i, slots = 0, moo = pui.moo_t && fm1_ms - pui.moo_t < PUI_MOO_MS;
    int msg = pui.msg_t && fm1_ms - pui.msg_t < PUI_MSG_MS, all = pui.dirty || pui.mode != 1u;
    const char *text = ui.uboot ? 0 : msg ? pui.msg : "";
    char ub[24];
    if (!moo)
        pui.moo_t = 0;
    for (i = 0; i < PUI_NSLOT; i++)
        slots |= (uint32_t)pui_slots.s[i].used << i;
    if (all) {
        pui_art(0, POLKA_ART_H);
        draw_text_line(2u * POLKA_ART_TEXT_X, 2u * POLKA_ART_TEXT_Y + 2u, 240u - 2u * POLKA_ART_TEXT_X - 6u, &AF_S,
                       "Polka FM", RGB(176, 222, 140), POLKA_ART_GRASS, 2);
        pui.mode = 1;
    } else if (pui.s_moo && !moo) {                    /* the bubble gone: the picture under it again */
        pui_art(POLKA_ART_BUBBLE_Y - 6u, POLKA_ART_BUBBLE_Y + 8u);
        all = 1;
    }
    if (all || pui.s_slots != slots || pui.s_slot != pui.slot || pui.s_twinkle != tw) {
        pui.s_slots = (uint8_t)slots;
        pui.s_slot = pui.slot;
        pui.s_twinkle = (uint8_t)tw;
        pui_windows(tw);
    }
    if (all || pui.s_meter != polka.meter) {
        pui.s_meter = polka.meter;
        pui_cow_meter();
    }
    if (moo && (all || !pui.s_moo))
        pui_bubble();
    pui.s_moo = (uint8_t)moo;
    if (ui.uboot) {
        uint32_t n = pui_cat(ub, 0, "UPDATE MODE IN ");
        ub[n] = (char)('0' + ui.uboot % 10u);
        ub[n + 1u] = 0;
        text = ub;
    }
    if (all || pui.s_uboot != ui.uboot || !pui_same(pui.s_text, text)) {
        uint32_t n = 0;
        while (text[n] && n + 1u < sizeof pui.s_text) {
            pui.s_text[n] = text[n];
            n++;
        }
        pui.s_text[n] = 0;
        pui.s_uboot = ui.uboot;
        lcd_fill(0, 0, 240, 2u * POLKA_ART_SKY_STRIP, POLKA_ART_SKY0);
        if (text[0])
            draw_text_line(0, 5, 240, &AF_S, text, ui.uboot ? T_WARN : RGB(255, 236, 200), POLKA_ART_SKY0, 1);
    }
    if (!msg)
        pui.msg_t = 0;
}

/* ------------------------------------------------------- the playing screen --- */
/* top half: the header (volume, tempo, key), then the four musicians, each with its level as notes above it (and
 * its volume as a line under them while MASTER is its); the state; the chord knob's five places; the bottom: the
 * reverb's mountain, the key (and the one coming), the beat */
#define PUI_COL_W 60u
#define PUI_BAND_Y 24u
#define PUI_BAND_H 100u
#define PUI_CHORD_Y 150u
#define PUI_CHORD_H 40u
#define PUI_BOT_Y 200u

/* each musician's colour: light, and the darker flash on the beats it plays */
static const uint16_t PUI_LIGHT[NPART] = {RGB(255, 236, 140), RGB(255, 160, 160), RGB(160, 232, 160), RGB(160, 196, 255)};
static const uint16_t PUI_DARK[NPART] = {RGB(205, 160, 0), RGB(205, 30, 30), RGB(30, 150, 40), RGB(30, 80, 215)};

static int32_t pui_vol(void) { return (int32_t)(pui.gvol * 100u / 1023u); }

/* 0 stopped, 1 intro, 2 playing, 3 outro coming, 4 outro, 5 a break coming, 6 a break, 7 a new key coming */
static uint32_t pui_state(void)
{
    if (!song.playing)
        return 0;
    if (polka.sec == PK_OUTRO || polka.sec == PK_IDLE)
        return 4;
    if (polka.outro_req)
        return 3;
    if (polka.sec == PK_BREAK)
        return 6;
    if (polka.brk_req)
        return 5;
    if (polka.sel_req)
        return 7;
    return polka.sec == PK_INTRO ? 1 : 2;
}

static void pui_draw_header(void)
{
    char b[16];
    uint32_t n;
    n = pui_cat(b, 0, "VOL ");
    n += pui_num(b + n, (uint32_t)pui_vol());
    pui_cat(b, n, "%");
    draw_text_line(6, 4, 76, &AF_S, b, T_TEXT, T_BG, 0);
    n = pui_num(b, (uint32_t)polka_tempo_shown());
    pui_cat(b, n, " BPM");
    draw_text_line(82, 4, 76, &AF_S, b, polka.rit ? T_THEME : T_TEXT, T_BG, 1);
    n = pui_cat(b, 0, "KEY ");
    pui_cat(b, n, polka_key_name(polka.key));
    draw_text_line(158, 4, 76, &AF_S, b, T_THEME, T_BG, 2);
}

/* the canvas: a filled disc, and a filled ring */
static void pui_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t x, y;
    for (y = -r; y <= r; y++)
        for (x = -r; x <= r; x++)
            if (x * x + y * y <= r * r + r)
                cv_pset(cx + x, cy + y, c);
}
static void pui_ring(int32_t cx, int32_t cy, int32_t r, int32_t w, uint16_t c)
{
    int32_t x, y, ri = (r - w) * (r - w);
    for (y = -r; y <= r; y++)
        for (x = -r; x <= r; x++) {
            int32_t q = x * x + y * y;
            if (q <= r * r + r && q > ri)
                cv_pset(cx + x, cy + y, c);
        }
}
/* an eighth note, its head at (x, y) */
static void pui_note(int32_t x, int32_t y, uint16_t c)
{
    cv_rect(x, y - 1, 5, 4, c);
    cv_rect(x + 1, y - 2, 3, 6, c);
    cv_rect(x + 4, y - 11, 1, 11, c);
    cv_rect(x + 5, y - 11, 1, 2, c);
    cv_rect(x + 6, y - 9, 1, 3, c);
}

/* the instruments, drawn in a 60 x 70 box from (0, 30) of the canvas, in colour c, details in d */
static void pui_tuba(uint16_t c, uint16_t d)
{
    int32_t y;
    for (y = 0; y < 14; y++)                           /* the bell, opening upwards */
        cv_rect(30 - (20 - y) + y / 3, 32 + y, 2 * (20 - y) - 2 * (y / 3), 1, c);
    cv_rect(14, 31, 32, 2, d);                         /* its rim */
    cv_rect(24, 46, 12, 30, c);                        /* the tube */
    pui_ring(28, 82, 14, 6, c);                        /* the loop at the bottom */
    cv_rect(36, 54, 10, 4, d);                         /* the valves */
    cv_rect(37, 60, 9, 4, d);
    cv_rect(38, 66, 8, 4, d);
    cv_rect(10, 70, 12, 3, c);                         /* the mouthpipe */
    cv_rect(8, 66, 3, 7, d);
}
static void pui_horn(uint16_t c, uint16_t d)
{
    int32_t y;
    pui_ring(28, 76, 16, 7, c);                        /* the oval body */
    cv_rect(34, 44, 9, 34, c);                         /* the tube up to the bell */
    for (y = 0; y < 12; y++)                           /* the bell, up and out to the right */
        cv_rect(32 + y / 4, 32 + y, 14 + (12 - y) / 2, 1, c);
    cv_rect(31, 31, 18, 2, d);
    cv_rect(20, 54, 8, 3, d);                          /* the valves */
    cv_rect(20, 59, 8, 3, d);
    cv_rect(20, 64, 8, 3, d);
    cv_rect(8, 46, 14, 3, c);                          /* the mouthpipe */
    cv_rect(6, 43, 3, 7, d);
}
static void pui_accordion(uint16_t c, uint16_t d)
{
    int32_t k;
    cv_rect(6, 40, 10, 48, c);                         /* the left end (bass buttons) */
    for (k = 0; k < 4; k++)
        cv_rect(9, 46 + 10 * k, 4, 4, d);
    for (k = 0; k < 7; k++)                            /* the bellows' folds */
        cv_rect(17 + 4 * k, 42, 3, 44, (k & 1) ? d : c);
    cv_rect(45, 38, 12, 52, c);                        /* the keyboard end */
    for (k = 0; k < 6; k++)
        cv_rect(47, 42 + 8 * k, 8, 1, d);
    cv_rect(48, 44, 5, 3, d);
    cv_rect(48, 60, 5, 3, d);
    cv_rect(48, 76, 5, 3, d);
}
static void pui_clarinet(uint16_t c, uint16_t d)
{
    int32_t y;
    cv_rect(27, 30, 6, 6, d);                          /* the mouthpiece */
    cv_rect(26, 36, 8, 48, c);                         /* the body */
    cv_rect(25, 50, 10, 2, d);                         /* its joints */
    cv_rect(25, 68, 10, 2, d);
    for (y = 0; y < 6; y++)                            /* the tone holes */
        cv_rect(29, 40 + 7 * y, 2, 2, d);
    for (y = 0; y < 10; y++)                           /* the bell */
        cv_rect(26 - y / 2, 84 + y, 8 + y, 1, c);
}

/* column k (knob k): the instrument (dark: flashing), its level as notes above it, and its volume as a thin line
 * under them (vline: 1 + the line's length, 0 none) */
static void pui_draw_col(uint32_t k, int dark, uint32_t vline)
{
    uint32_t ins = PUI_INST[k], lvl = polka.level[ins], n;
    uint16_t c = dark ? PUI_DARK[ins] : PUI_LIGHT[ins], d = dark ? PUI_LIGHT[ins] : PUI_DARK[ins];
    cv_begin(PUI_COL_W, PUI_BAND_H, T_BG);
    for (n = 0; n < lvl; n++)
        pui_note((int32_t)(5u + n * 10u), 16, PUI_DARK[ins]);
    if (vline) {
        cv_rect(5, 22, 50, 1, T_LINE);
        cv_rect(5, 21, (int32_t)vline - 1, 3, PUI_DARK[ins]);
    }
    switch (ins) {
    case PK_TUBA: pui_tuba(c, d); break;
    case PK_HORN: pui_horn(c, d); break;
    case PK_ACC: pui_accordion(c, d); break;
    default: pui_clarinet(c, d); break;
    }
    cv_blit(k * PUI_COL_W, PUI_BAND_Y);
}

static void pui_draw_state(void)
{
    static const char *const S[8] = {"PRESS PLAY", "INTRO", "PLAYING", "OUTRO NEXT BAR", "OUTRO", "BREAK NEXT BAR",
                                     "BREAK", "NEW KEY NEXT BAR"};
    char b[32];
    uint32_t st = pui_state(), n;
    if (ui.uboot) {
        n = pui_cat(b, 0, "UPDATE MODE IN ");
        b[n] = (char)('0' + ui.uboot % 10u);
        b[n + 1u] = 0;
        draw_text_line(0, 128, 240, &AF_S, b, T_WARN, T_BG, 1);
        return;
    }
    if (pui.spk_t && fm1_ms - pui.spk_t < PUI_MSG_MS) {   /* FX pressed: what it did, a moment */
        draw_text_line(0, 128, 240, &AF_S, polka.spk ? "SPEAKER MODE ON" : "SPEAKER MODE OFF", T_THEME, T_BG, 1);
        return;
    }
    n = pui_cat(b, 0, st == 6u && pk_grand() ? "BIG BREAK" : S[st]);
    if (st >= 5u && polka_next_key() != polka.key) {   /* .. TO E-flat */
        if (st == 5u)
            n = pui_cat(b, 0, polka.brk_req == BRK_DOWN ? "BIG BREAK" : "BREAK");
        n = pui_cat(b, n, " TO ");
        n = pui_cat(b, n, polka_key_name(polka_next_key()));
        if (st == 5u)
            pui_cat(b, n, " NEXT BAR");
    }
    draw_text_line(0, 128, 240, &AF_S, b, st ? T_THEME : T_MID, T_BG, 1);
}

/* the chord knob's five places: the one sounding filled, the one turned to (not landed yet) framed */
static void pui_draw_chords(void)
{
    static const char *const CAP[5] = {"LOW", "LOW", "ROOT", "HIGH", "HIGH"};
    int32_t k, now = song.playing ? polka.pos : pui.dial;
    char name[8];
    for (k = -2; k <= 2; k++) {
        uint32_t x = 4u + (uint32_t)(k + 2) * 47u, on = k == now, next = k == pui.dial && !on;
        uint16_t bg = on ? T_SEL : T_BG, fg = on ? T_INK : next ? T_THEME : T_DIM;
        lcd_fill(x, PUI_CHORD_Y, 44, PUI_CHORD_H, next ? T_THEME : bg);
        if (next)
            lcd_fill(x + 2u, PUI_CHORD_Y + 2u, 40, PUI_CHORD_H - 4u, bg);
        polka_chord_name(name, polka.key, PK_POS_FN[k + 2], polka.hmode % PK_NHMODE);
        draw_text_line(x + 2u, PUI_CHORD_Y + 4u, 40, &AF_M, name, fg, bg, 1);
        draw_text_line(x + 2u, PUI_CHORD_Y + 23u, 40, &AF_S, CAP[k + 2], fg, bg, 1);
    }
}

/* the key in the middle of the bottom row: the one sounding filled, and the one a break or SEL goes to framed */
static void pui_draw_key(void)
{
    int32_t nk = polka_next_key();
    lcd_fill(64, PUI_BOT_Y, 112, 36, T_BG);
    if (nk == polka.key) {
        lcd_fill(98, PUI_BOT_Y + 4u, 44, 28, T_SEL);
        draw_text_line(100, PUI_BOT_Y + 8u, 40, &AF_M, polka_key_name(polka.key), T_INK, T_SEL, 1);
        return;
    }
    lcd_fill(70, PUI_BOT_Y + 4u, 44, 28, T_SEL);
    draw_text_line(72, PUI_BOT_Y + 8u, 40, &AF_M, polka_key_name(polka.key), T_INK, T_SEL, 1);
    draw_text_line(114, PUI_BOT_Y + 8u, 12, &AF_M, ">", T_THEME, T_BG, 1);
    lcd_fill(126, PUI_BOT_Y + 4u, 44, 28, T_THEME);
    lcd_fill(128, PUI_BOT_Y + 6u, 40, 24, T_BG);
    draw_text_line(130, PUI_BOT_Y + 8u, 36, &AF_M, polka_key_name(nk), T_THEME, T_BG, 1);
}

/* the reverb's mountain (bottom left): a hill when dry, a peak that grows with the setting, snow on it from 4, and
 * from 7 the echo's rings beside it */
static void pui_draw_mountain(void)
{
    int32_t r = polka.rev, h = 4 + r * 5 / 2, w = 14 + r * 3, x0 = 22, base = 33, y, k;
    uint16_t m = T_THEME, sn = RGB(250, 250, 255);
    cv_begin(60, 36, T_BG);
    cv_rect(0, base, 60, 2, T_LINE);
    for (y = 0; y < h; y++) {                          /* the peak, x0 its top */
        int32_t half = (w / 2) * (y + 1) / h;
        cv_rect(x0 - half, base - h + y, 2 * half + 1, 1, m);
        if (r >= 4 && y < h / 3)
            cv_rect(x0 - half, base - h + y, half + 1, 1, sn);
    }
    if (r >= 2)                                        /* a smaller peak behind */
        for (y = 0; y < h / 2; y++) {
            int32_t half = (w / 3) * (y + 1) / (h / 2 > 0 ? h / 2 : 1);
            cv_rect(x0 - 12 - half, base - h / 2 + y, 2 * half + 1, 1, T_MID);
        }
    for (k = 0; k < r - 6; k++) {                      /* the echoes: arcs to the right of the top */
        int32_t cx = x0 + 3, cy = base - h + 3, rr = 7 + 5 * k, xx, yy;
        for (yy = -rr; yy <= rr; yy++)
            for (xx = 1; xx <= rr; xx++) {
                int32_t q = xx * xx + yy * yy;
                if (q <= rr * rr + rr && q > (rr - 1) * (rr - 1) + (rr - 1) && xx * 2 > (yy < 0 ? -yy : yy))
                    cv_pset(cx + xx, cy + yy, k & 1 ? T_MID : T_THEME);
            }
    }
    cv_rect(0, 0, 60, 1, T_BG);
    cv_blit(2, PUI_BOT_Y);
}

/* the beat light (bottom right): a big flash on the one, a medium one on 4 in 6/8, small ones on the other beats;
 * kind 0: dark */
static void pui_draw_beat(uint32_t kind)
{
    cv_begin(52, 36, T_BG);
    pui_ring(26, 18, 15, 2, T_LINE);
    if (kind == 1u)
        pui_disc(26, 18, 15, T_ACCENT);
    else if (kind == 2u)
        pui_disc(26, 18, 10, T_THEME);
    else if (kind == 3u)
        pui_disc(26, 18, 5, T_MID);
    cv_blit(186, PUI_BOT_Y);
}

static void pui_draw_play(void)
{
    uint32_t i, st = pui_state() | (pui.spk_t && fm1_ms - pui.spk_t < PUI_MSG_MS) << 4, beat, kind = pui.beat_kind;
    int32_t v = pui_vol(), nk = polka_next_key();
    if (pui.dirty || pui.mode != 2u) {
        lcd_fill(0, 0, 240, 240, T_BG);
        pui.dirty = 1;
        pui.mode = 2;
    }
    if (pui.dirty || pui.bpm != polka_tempo_shown() || pui.vol != v || pui.key != polka.key) {
        pui.bpm = (int16_t)polka_tempo_shown();
        pui.vol = (int16_t)v;
        pui_draw_header();
    }
    for (i = 0; i < NPART; i++) {                      /* the musicians: a new level, a flash, its end, the volume */
        uint32_t ins = PUI_INST[i], f = polka.flash[ins];
        uint32_t vl = pui.target == i + 1u ? 1u + pui.ivol[ins] * 50u / 1023u : 0u;
        int dark = pui.dark[i];
        if (f != pui.flash[i]) {
            pui.flash[i] = (uint8_t)f;
            pui.flash_t[i] = fm1_ms;
            dark = song.playing;
        } else if (dark && fm1_ms - pui.flash_t[i] >= PUI_FLASH_MS)
            dark = 0;
        if (pui.dirty || pui.level[i] != polka.level[ins] || dark != pui.dark[i] || pui.vline[i] != vl) {
            pui.level[i] = polka.level[ins];
            pui.dark[i] = (uint8_t)dark;
            pui.vline[i] = (uint8_t)vl;
            pui_draw_col(i, dark, vl);
        }
    }
    if (pui.dirty || pui.state != st || pui.uboot != ui.uboot || pui.next_key != nk) {
        pui.state = (uint8_t)st;
        pui.uboot = ui.uboot;
        pui_draw_state();
    }
    if (pui.dirty || pui.pos != polka.pos || pui.dial_shown != pui.dial || pui.key != polka.key) {
        pui.pos = polka.pos;
        pui.dial_shown = pui.dial;
        pui_draw_chords();
    }
    if (pui.dirty || pui.key != polka.key || pui.next_key != nk) {
        pui.next_key = (int8_t)nk;
        pui_draw_key();
    }
    if (pui.dirty || pui.rev != polka.rev) {
        pui.rev = polka.rev;
        pui_draw_mountain();
    }
    beat = (uint32_t)polka.sec << 12 | (uint32_t)polka.bar << 4 | polka.s >> 1;   /* the beat light */
    if (song.playing && beat != pui.beat_id) {
        uint32_t b = polka.s >> 1;
        pui.beat_id = beat;
        pui.beat_t = fm1_ms;
        kind = !b ? 1u : polka.meter == M_68 && b == 3u ? 2u : 3u;
    } else if (kind && fm1_ms - pui.beat_t >= PUI_BEAT_MS)
        kind = 0;
    if (pui.dirty || kind != pui.beat_kind) {
        pui.beat_kind = (uint8_t)kind;
        pui_draw_beat(kind);
    }
    pui.key = polka.key;
}

static void polka_draw(void)
{
    if (song.playing)
        pui_draw_play();
    else
        pui_draw_start();
    pui.dirty = 0;
}

/* ------------------------------------------------------------------ LEDs --- */
/* lit: PLAY green while the band plays, its own LED while an outro is coming; an OCT for its break; GLO while an
 * instrument has MASTER; SAVE a moment after saving; the keys of the melodies' notes. Breathing: SEL while it can
 * re-anchor the key; SAVE while it must be held; FX while SPEAKER MODE is on; HOME while it is held. The faint glow
 * (v0.31: the brighter of the two): every other button that does something now (the start screen: PLAY, OCT- OCT+,
 * SAVE, GLO, FX, HOME; playing: OCT- OCT+, SEL, GLO, FX) */
static void polka_leds(void)
{
    uint8_t nl[FM1_NCOL] = {0}, nd[FM1_NCOL] = {0}, nb[FM1_NCOL] = {0};
    uint32_t c, i, k, st = pui_state(), playing = song.playing != 0;
    static uint8_t ready;
    if (fm1_led_anim_on())                             /* the power-on sweep has them (main.c boot_leds) */
        return;
    if (!ready) {
        led_pos_init();
        ready = 1;
    }
    if (playing) {
        uint32_t up = polka.brk_req ? polka.brk_req : polka.sec == PK_BREAK ? polka.brk : 0u;
        led_put(nd, panel.btn[B_OCTDN], 1);
        led_put(nd, panel.btn[B_OCTUP], 1);
        led_put(nd, panel.btn[B_SCL], 1);
        led_put(nd, panel.btn[B_GLO], 1);
        led_put(nd, panel.btn[B_FX], 1);
        led_put(nl, panel.btn[B_OCTUP], up == BRK_UP || up == BRK_PLAIN_UP);
        led_put(nl, panel.btn[B_OCTDN], up == BRK_DOWN || up == BRK_PLAIN_DOWN);
        led_put(nl, panel.btn[B_SCL], polka.sel_req != 0u);
        led_put(nb, panel.btn[B_SCL], polka_sel_ready());
        if (st == 3u || st == 4u)
            led_put(nl, panel.btn[B_PLAY], 1);
        nl[LED_PLAY_GREEN >> 3] |= (uint8_t)(1u << (LED_PLAY_GREEN & 7u));
        for (i = 0; i < NPART; i++)                    /* the keys: the melodies' notes (F3 .. G5, folded in) */
            for (k = 0; k < polka.mel_n[i] && k < 3u; k++) {
                int32_t n = polka.mel[i][k];
                while (n < 53)
                    n += 12;
                while (n > 79)
                    n -= 12;
                led_put(nl, 14u + (uint32_t)(n - 53), 1);
            }
    } else {
        int full = pui_slots.s[pui.slot].used && pui.save_down && !pui.save_long;
        led_put(nd, panel.btn[B_PLAY], 1);
        led_put(nd, panel.btn[B_OCTDN], 1);
        led_put(nd, panel.btn[B_OCTUP], 1);
        led_put(nd, panel.btn[B_SAVE], 1);
        led_put(nd, panel.btn[B_GLO], 1);
        led_put(nd, panel.btn[B_FX], 1);
        led_put(nd, panel.btn[B_HOME], 1);
        led_put(nl, panel.btn[B_HOME], pui.home_down);
        led_put(nb, panel.btn[B_SAVE], full);
        led_put(nl, panel.btn[B_SAVE], pui.save_down && pui.save_long);
        led_put(nl, panel.btn[B_OCTDN], (pui.oct_down & 1u) != 0u);
        led_put(nl, panel.btn[B_OCTUP], (pui.oct_down & 2u) != 0u);
    }
    led_put(nl, panel.btn[B_GLO], pui.target != 0u);
    led_put(nl, panel.btn[B_FX], polka.spk != 0u);
    fm1_led_dim_level(0);                              /* the brighter of the two glows (v0.31; 0.3 had the darker) */
    for (c = 0; c < FM1_NCOL; c++) {
        nd[c] &= (uint8_t)~(nl[c] | nb[c]);
        nl[c] &= (uint8_t)~nb[c];
        fm1_led_dim[c] = nd[c];
        fm1_led_breath[c] = nb[c];
        fm1_led_mid[c] = 0;
    }
    for (c = 0; c < FM1_NCOL; c++)
        fm1_led[c] = nl[c];
}

/* the main loop's frame (main.c) */
static void polka_ui(void)
{
    polka_input();
    polka_leds();
    polka_draw();
}
