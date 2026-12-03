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
 *   PLAY                     a 4-bar intro, then the band, and the playing screen; X: the bottles open and a full
 *                            one picked: its song again, note for note (polka_tw.c), PLAY stops it
 *   REC                      X: TimeWarp's five beer bottles open (under the cow; ALGORITHM picks one, HOME or 20 s
 *                            closes them); REC again: the song just played into the one picked (a full one: held 1 s)
 *   OP6 PIT GLO MONO POLY    (black keys, v0.5) pick one of the five intros for PLAY (pui_intro_keys)
 *   (nothing pressed)        the idle village: the couple strolls, the cow wanders, smoke, a cloud (v0.5)
 * Playing:
 *   ALGORITHM (bottom right) the chord, five places: low IV, low V7, I, high IV, high V7; taken once the knob has
 *                            rested 150 ms; it lands on the next bar line (polka.c). v0.5: the low F held: ii and vi
 *                            beside the I too, the low F#: II7 and VI7 (pui_hidden)
 *   OCT+ / OCT-              a 2-bar break from the next bar line: OCT+ up to the IV (the trio), OCT- to the V (home,
 *                            grander); either held 0.6 s: a break without a key change
 *   SEL (the button by FX)   a quiet key change: the chord sounding becomes the key (it breathes while it can)
 *   PLAY                     a 4-bar outro from the next bar line; held (0.6 s): stop at once
 * Always:
 *   MASTER (top left)        the volume of the band, or of the instrument GLO picked
 *   GLO                      ALL -> tuba -> baritone -> accordion -> clarinet -> ALL; held, or 4 s without MASTER
 *                            moving: back to ALL
 *   SELECT (top right)       the tempo, 80 .. 140 BPM (v0.5: from 80)
 *   PRESETS (bottom left)    the reverb, 0 (dry) .. 10 (over the top of the mountain)
 *   ARP                      SPEAKER MODE on / off (v0.4: it was FX): the sound for the built-in speaker (the brass
 *                            louder, the middle lifted, a little compression; fx.c fx_spk). The FM-1 cannot tell when
 *                            headphones are plugged in, so it is a switch, kept after power-off; ARP lit, a cowbell
 *                            on the playing screen's top line while it is on
 *   EDIT                     the harmony mode (v0.4), one of five (v0.41), the beer glass at the bottom right: home
 *                            key (a full mug), follow the chord (no foam), relative natural / melodic / harmonic minor
 *                            (an empty glass upright / on its side / upside down); kept in the slots. On the start
 *                            screen a big glass and the mode's name over everything while held and ~2 s after (v0.41)
 *   LFO                      the beer tent claps along on the backbeat, on / off; held: a "Hey!" on the next Hey
 *                            beat (the soloists drop out for it). After 16 bars without claps LFO breathes
 *   FX held                  the singer yodels every note (polka_sound.c)
 *   THE KEYS                 the singer (v0.4): aah up, ooh down; held: vibrato, then a yodel
 *   HOME (playing)           PLEASURE MODE on / off: the whole screen a dancing scene, the next one each time
 *   KNOB 1 .. 4              tuba, baritone, accordion, clarinet: OFF, then levels 1 .. 5 (polka.c); knob 3: 1 .. 3 the
 *                            accordion, 4 .. 6 the trombone, then round to OFF
 *   OCT- + OCT+ held 5 s     UPDATE MODE (main.c)
 * LEDs: every button that does something glows faintly (a dark beer hall); the special ones brighter on top (SEL
 * breathing when it can re-anchor, an OCT lit for its break, GLO lit while an instrument is picked). The keys light up
 * with the notes of every instrument at level 4 or 5 (just for show). */

#include "polka_art.h"                   /* (build/gen: tools/gen_polka_art.py) */
#include "polka_scenes.c"                /* PLEASURE MODE's scenes (v0.4) */

#define PUI_LONG_MS 600u
#define PUI_SAVE_LONG_MS 1000u
#define PUI_REST_MS 150u                 /* the chord knob at rest this long: its place is taken */
#define PUI_FLASH_MS 70u
#define PUI_BEAT_MS 110u
#define PUI_BEAT_LEAD_MS 20u                /* v0.41: the beat light that much early (the screen's frame and drawing lag) */
#define PUI_TARGET_MS 4000u              /* GLO's instrument, MASTER untouched this long: back to ALL */
#define PUI_MSG_MS 1600u
#define PUI_BIG_MS 2000u                    /* v0.41: the start screen's big glass, after EDIT is let go */
#define PUI_EDIT_MS 1500u                   /* v0.5: playing, the harmony mode EDIT clicked to is taken this long after */
#define PUI_MOO_MS 1300u
#define PUI_NSLOT 5u
#define PUI_HOME_MS 3000u                /* HOME held this long: the reset */
#define PUI_MASTER(v) ((v) * 3u / 5u)    /* v0.5: MASTER's top is the old 60 % (~9 dB quieter), the same curve */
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
    uint8_t hmode;                       /* the harmony mode (v0.4; 0 in older slots: the home key) */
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
    uint8_t sel_down, glo_down, glo_long, save_down, save_long, arp_down, edit_down, lfo_down, lfo_long;
    uint32_t lfo_t0;
    uint32_t glo_t0, save_t0;
    uint8_t home_down, home_done, home_clear;     /* HOME: held, its reset done, .. with the slots */
    uint32_t home_t0, both_t0;                    /* HOME down since, HOME and SAVE both down since (0: not) */
    char pmsg[32];                                /* the playing screen's message (a button's): a moment */
    uint32_t pmsg_t;
    uint8_t pleasure, scene, sc_shown;            /* PLEASURE MODE (HOME while playing), its scene, drawn */
    uint8_t sc_next;                              /* .. the scene the next HOME shows (v0.41: one after the other) */
    uint32_t edit_t;                              /* EDIT last pressed (the start screen's big glass, v0.41) */
    uint8_t big_shown;                            /* .. the big glass drawn: its mode + 1, 0 none */
    uint32_t sc_t, sc_id;                         /* eighths since PLAY, the step drawn */
    uint8_t prost, prost_id;                      /* the PROST! picture shown (breaks), its frame */
    uint8_t glass, spk_shown, bone_shown, hmode_shown;
    uint8_t hm_pend, hm_cand;                     /* v0.5: EDIT clicked while playing: the mode picked (taken 1.5 s on) */
    uint32_t hm_t;
    uint8_t hidden_shown, intro_shown;            /* the hidden chords shown (0, 3 low F, 4 low F#); the intro picked */
    uint32_t vil_t;                               /* the idle village's last frame (v0.5) */
    int8_t dial;                          /* the chord knob's place as turned (polka.req_pos once it rests) */
    uint32_t dial_t;
    uint8_t anchored;                     /* polka.anchored seen */
    uint8_t target;                       /* MASTER's: 0 ALL, 1 .. 4 the instrument in knob order */
    uint8_t pot_ok;
    int16_t pot;                          /* the pot where MASTER last moved something (0 .. 1023) */
    uint32_t pot_t;
    uint16_t gvol, ivol[NPART];           /* the band's volume, the instruments' (by instrument), 0 .. 1023 */
    uint8_t slot;                         /* the start screen's slot, 0 .. 4 */
    uint8_t shelf, bottle, bottles;       /* X: TimeWarp's bottles open (REC), the one picked, the full ones (bits) */
    uint8_t rec_down, rec_long, s_bott, tw_bottle;   /* REC held, its long press done; the bottles drawn; replaying */
    uint32_t rec_t0, shelf_t;             /* REC down since; the bottles last touched */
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
    uint8_t beat_pre;                             /* the coming beat lit early (PUI_BEAT_LEAD_MS) */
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

/* a button's message: on the start screen in the strip of sky, playing in the state line, a moment */
static void pui_say(const char *s)
{
    uint32_t n = 0;
    if (!song.playing) {
        pui_msg(s);
        return;
    }
    while (s[n] && n + 1u < sizeof pui.pmsg) {
        pui.pmsg[n] = s[n];
        n++;
    }
    pui.pmsg[n] = 0;
    pui.pmsg_t = fm1_ms | 1u;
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
    song.master_q12 = master_of_pot(PUI_MASTER(pui.gvol));
    for (i = 0; i < NPART; i++)
        if (polka.vol[i] != pui_pct(pui.ivol[i]))
            polka_set_vol(i, pui_pct(pui.ivol[i]));
}
/* master.c master_poll: the pot (0 .. 1023), each frame */
static void polka_pot(uint32_t p)
{
    int32_t d = (int32_t)p - pui.pot;
    if (tw.play && pui.pot_ok)                         /* (X: a replay's volumes are its own) */
        return;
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
    polka.hmode = (uint8_t)(s->hmode < PK_NHMODE ? s->hmode : HM_HARM);   /* (v0.4's parallel minor: the harmonic) */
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
    s->hmode = polka.hmode;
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

/* ------------------------------------------------------- X: the beer bottles --- */
/* TimeWarp's songs (polka_tw.c), one in each bottle: five flash objects Polka-FM does not use otherwise (Felucca's
 * project slots 2 .. 4 and its two user preset banks, 3,840 bytes each; a song's log is at most tw.max, the RAM cache of
 * project slot 2, which Polka-FM lends it) */
static const uint8_t PUI_BOTTLE_OBJ[TW_NB] = {OBJ_PROJECT0 + 1, OBJ_PROJECT0 + 2, OBJ_PROJECT0 + 3, OBJ_UPRESET0,
                                              OBJ_UPRESET0 + 1};
/* bottle k's song into the log; 1 = there is one */
static int pui_bottle_load(uint32_t k)
{
    int n = flash_ok ? st_load(PUI_BOTTLE_OBJ[k % TW_NB], tw.buf, tw.max) : -1;
    return n >= (int)sizeof(tw_head_t) && tw_head()->magic == TW_MAGIC && tw_head()->len == (uint32_t)n;
}
/* power-on: which bottles are full (the log is free yet: it reads each) */
static void pui_bottles_scan(void)
{
    uint32_t k;
    tw_buf_set(proj_slot[1].raw, sizeof proj_slot[1]);
    pui.bottles = 0;
    for (k = 0; k < TW_NB; k++)
        if (pui_bottle_load(k))
            pui.bottles |= (uint8_t)(1u << k);
    memset(tw.buf, 0, sizeof(tw_head_t));
    tw.have = 0;
}
static void pui_bottle_msg(uint32_t k)
{
    char b[32];
    uint32_t n = pui_cat(b, 0, "BOTTLE ");
    b[n++] = (char)('1' + k);
    b[n] = 0;
    pui_cat(b, n, (pui.bottles >> k) & 1u ? ": PLAY IT AGAIN" : tw.have ? " EMPTY: REC SAVES" : " IS EMPTY");
    pui_msg(b);
}
/* the last song into bottle k */
static void pui_bottle_save(uint32_t k)
{
    char b[32];
    uint32_t n;
    int ok = flash_ok && tw.have && st_save(PUI_BOTTLE_OBJ[k % TW_NB], tw.buf, tw_head()->len) == 0;
    if (ok)
        pui.bottles |= (uint8_t)(1u << k);
    n = pui_cat(b, 0, ok ? "SONG IN BOTTLE " : "NOT SAVED: BOTTLE ");
    b[n++] = (char)('1' + k);
    b[n] = 0;
    pui_cat(b, n, ok ? ". PROST!" : "");
    pui_msg(b);
}
/* PLAY on a full bottle: its song again, note for note (the last song is then this one) */
static int pui_bottle_play(uint32_t k)
{
    if (!pui_bottle_load(k) || !tw_replay_start()) {
        tw.have = 0;
        pui_msg("THE BOTTLE IS EMPTY");
        return 0;
    }
    pui.tw_bottle = (uint8_t)(k + 1u);
    pui.shelf = 0;
    return 1;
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
    polka.hmode = HM_HOME;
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
    pui_bottles_scan();                                /* X: TimeWarp's songs */
    pui.slot = 0;
    pui_slot_apply(0);
    pui_speaker(pui_slots.spk);
    if (pui_slots.spk)
        pui_msg("SPEAKER MODE ON (ARP)");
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

/* v0.5: the hidden chords: while the lowest F is held, ii and vi (minor: III, VI) join the chord knob's places, to
 * the right and to the left of the I; while the lowest F# is held, II7 and VI7 (minor: II7, VII7). Let go: hidden
 * again (one still sounding stays, the screen marks its place); a turn from there goes to the next place showing */
static int32_t pui_hidden(void)
{
    if (!song.playing)
        return 0;
    return fm1_in.notes & PS_KEY_FS ? 4 : fm1_in.notes & PS_KEY_F ? 3 : 0;
}
/* a place on the knob's way, left to right: low IV, low V7, (vi), I, (ii), high IV, high V7 */
static int32_t pui_place_x(int32_t p) { return p > 2 ? 1 : p < -2 ? -1 : 2 * p; }
static int32_t pui_dial_step(int32_t dial, int32_t d)
{
    static const int8_t NORM[5] = {-2, -1, 0, 1, 2};
    int32_t h = pui_hidden(), dir = d > 0 ? 1 : -1, n = d > 0 ? d : -d, k;
    while (n--) {
        int32_t x = pui_place_x(dial), best = dial, bx = dir * 100;
        for (k = 0; k < 7; k++) {
            int32_t p = k < 5 ? NORM[k] : h ? (k == 5 ? h : -h) : 99, px;
            if (p == 99)
                continue;
            px = pui_place_x(p);
            if ((px - x) * dir > 0 && (px - bx) * dir < 0) {
                bx = px;
                best = p;
            }
        }
        dial = best;
    }
    return dial;
}

/* v0.5: the intro keys (before PLAY): the black keys OP6 PIT GLO MONO POLY pick intro 1 .. 5 for the next PLAY (it
 * glows softly); another takes over, the same one again lets it go (back to the intros in turn) */
static void pui_intro_keys(void)
{
    static const uint8_t K[PK_NINTRO] = {13, 15, 17, 20, 22};
    static const char *const N[PK_NINTRO] = {"INTRO: THE VAMP", "INTRO: STOP HITS", "INTRO: SQUEEZEBOX",
                                             "INTRO: TUBA WALK", "INTRO: FANFARE"};
    static uint32_t was;
    uint32_t now = fm1_in.notes & PS_INTRO_KEYS, on = now & ~was, k;
    was = now;
    if (song.playing || !on)
        return;
    for (k = 0; k < PK_NINTRO; k++)
        if (on >> K[k] & 1u) {
            polka.intro_pick = polka.intro_pick == k + 1u ? 0u : (uint8_t)(k + 1u);
            pui_msg(polka.intro_pick ? N[k] : "INTROS IN TURN");
        }
}

/* the knobs and the buttons: many times a frame (main.c) */
static void polka_input(void)
{
    uint32_t i, play, oct, both, b;
    int32_t d;
    int playing = song.playing != 0;
    if (tw.play || tw.arm == 2u) {                     /* X: a bottle's song replaying: the controls are its; PLAY */
        static const uint8_t EN[7] = {EN_SELECT, EN_PRESET, EN_ALGO, EN_K1, EN_K1 + 1, EN_K1 + 2, EN_K1 + 3};
        for (i = 0; i < 7u; i++)                       /* stops it (the turns meanwhile are dropped) */
            panel_enc(EN[i]);
        pui.dial = polka.req_pos;
        play = pui_btn(B_PLAY);
        if (play && !pui.down) {
            pui.down = pui.held = 1;
            pui.fresh = 0;
            tw.play = 0;
            tw.arm = 0;
            polka_stop();
            pui_say("STOPPED");
        } else if (!play)
            pui.down = 0;
        return;
    }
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
            pui.dial = (int8_t)pui_dial_step(pui.dial, d);
            pui.dial_t = fm1_ms;
        } else if (pui.shelf) {                        /* X: the bottles open: a bottle */
            pui.bottle = (uint8_t)pui_clamp((int32_t)pui.bottle + d, 0, TW_NB - 1);
            pui.shelf_t = fm1_ms;
            pui_bottle_msg(pui.bottle);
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
            if (PUI_INST[i] == PK_ACC)                 /* knob 3: OFF, the accordion, the trombone, round again */
                polka_set_level(PK_ACC, (uint32_t)((((int32_t)polka.level[PK_ACC] + d) % 7 + 7) % 7));
            else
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
    /* ARP: SPEAKER MODE on / off (kept in the slots' file) */
    b = pui_btn(B_ARP);
    if (b && !pui.arp_down) {
        pui_speaker(!polka.spk);
        pui_slots.spk = polka.spk;
        pui_slots_store();
        pui_say(polka.spk ? "SPEAKER MODE ON" : "SPEAKER MODE OFF");
    }
    pui.arp_down = (uint8_t)b;
    /* FX held: the singer yodels every note */
    ps.fx = (uint8_t)pui_btn(B_FX);
    /* EDIT: the next harmony mode. Stopped: at once (the big glass says it). Playing (v0.5): click through them (the
     * glass blinks the one picked); 1.5 s without a press it is taken, and the band leads into it over the last two
     * beats of a bar */
    b = pui_btn(B_EDIT);
    if (b && !pui.edit_down) {
        static const char *const HM[PK_NHMODE] = {"HOME KEY (MAJOR)", "FOLLOW THE CHORD", "NATURAL MINOR",
                                                  "MELODIC MINOR", "HARMONIC MINOR"};
        if (playing) {
            pui.hm_cand = (uint8_t)(((pui.hm_pend ? pui.hm_cand : polka.hmode) + 1u) % PK_NHMODE);
            pui.hm_pend = 1;
            pui.hm_t = fm1_ms;
            pui_say(HM[pui.hm_cand]);
        } else {
            polka.hmode = (uint8_t)((polka.hmode + 1u) % PK_NHMODE);
            pui.hm_pend = 0;
        }
        pui.edit_t = fm1_ms | 1u;                      /* (the start screen: the big glass says it) */
    }
    pui.edit_down = (uint8_t)b;
    if (pui.hm_pend && !b && (fm1_ms - pui.hm_t >= PUI_EDIT_MS || !playing)) {
        pui.hm_pend = 0;
        polka.hmode = pui.hm_cand;
    }
    pui_intro_keys();
    /* LFO: the claps on / off; held: "Hey!" */
    b = pui_btn(B_LFO);
    if (b && !pui.lfo_down) {
        pui.lfo_t0 = fm1_ms;
        pui.lfo_long = 0;
    } else if (b && !pui.lfo_long && fm1_ms - pui.lfo_t0 >= PUI_LONG_MS) {
        pui.lfo_long = 1;
        if (playing) {
            polka.hey_req = 1;
            pui_say("HEY!");
        }
    } else if (!b && pui.lfo_down && !pui.lfo_long) {
        polka.claps = (uint8_t)!polka.claps;
        polka.claps_off = 0;
        pui_say(polka.claps ? "CLAPS ON" : "CLAPS OFF");
    }
    pui.lfo_down = (uint8_t)b;
    /* HOME while playing: PLEASURE MODE on / off, the scenes one after the other, round again (v0.41) */
    b = pui_btn(B_HOME);
    if (playing) {
        if (b && !pui.home_down) {
            pui.pleasure = (uint8_t)!pui.pleasure;
            if (pui.pleasure) {
                pui.scene = pui.sc_next;
                pui.sc_next = (uint8_t)((pui.sc_next + 1u) % SC_N);
            }
            pui.dirty = 1;
        }
        pui.home_done = pui.home_clear = 1;            /* (held on past the song's end: no reset) */
        pui.both_t0 = 0;
    } else {
        /* HOME held (the start screen): the reset; with SAVE held too, the slots emptied as well */
        if (b && !pui.home_down) {
            pui.home_t0 = fm1_ms;
            pui.home_done = pui.home_clear = 0;
            pui.both_t0 = 0;
            if (pui.shelf) {                           /* X: HOME closes the bottles */
                pui.shelf = 0;
                pui_msg("BOTTLES CLOSED");
            }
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
    /* X: REC (the start screen): the beer bottles open (TimeWarp); again: the last song into the bottle picked, a full
     * one only when held (as SAVE); HOME, or 20 s untouched, closes them */
    b = pui_btn(B_REC) && !playing;
    if (b && !pui.rec_down) {
        pui.rec_t0 = pui.shelf_t = fm1_ms;
        pui.rec_long = 1;
        if (!pui.shelf) {
            uint32_t k;
            pui.shelf = 1;
            if (tw.have)                               /* (a new song: the first empty bottle) */
                for (k = 0; k < TW_NB; k++)
                    if (!((pui.bottles >> k) & 1u)) {
                        pui.bottle = (uint8_t)k;
                        break;
                    }
            pui_bottle_msg(pui.bottle);
        } else if (!tw.have)
            pui_msg("NO NEW SONG TO SAVE");
        else if (!((pui.bottles >> pui.bottle) & 1u))
            pui_bottle_save(pui.bottle);
        else
            pui.rec_long = 0;
    } else if (b && !pui.rec_long && fm1_ms - pui.rec_t0 >= PUI_SAVE_LONG_MS) {
        pui.rec_long = 1;
        pui_bottle_save(pui.bottle);
    } else if (!b && pui.rec_down && !pui.rec_long) {
        char m[32];
        uint32_t n = pui_cat(m, 0, "BOTTLE ");
        m[n++] = (char)('1' + pui.bottle);
        m[n] = 0;
        pui_cat(m, n, " IS FULL: HOLD REC");
        pui_msg(m);
    }
    pui.rec_down = (uint8_t)b;
    if (pui.shelf && (playing || fm1_ms - pui.shelf_t >= 20000u))
        pui.shelf = 0;
    /* PLAY */
    play = pui_btn(B_PLAY);
    if (play && !pui.down) {                           /* pressed */
        pui.down = 1;
        pui.held = 0;
        pui.t0 = fm1_ms;
        pui.fresh = !song.playing;
        if (pui.fresh) {
            pui.dial = 0;
            if (pui.shelf && ((pui.bottles >> pui.bottle) & 1u)) {   /* X: a full bottle picked: its song again */
                if (pui_bottle_play(pui.bottle))
                    return;
            }
            pui.shelf = 0;
            pui.tw_bottle = 0;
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
/* v0.5, the idle village: while nothing plays the couple strolls to and fro, the cow wanders (the meter on its side),
 * smoke puffs from the chimney and now and then a cloud drifts by behind the mountains. Picture pixels; a tick every
 * 100 ms (pui_vil_tick) */
#define PUI_VIL_MS 100u
#define PUI_COW_MIN 40                    /* the cow's body between these (its head and tail stay on the screen) */
#define PUI_COW_MAX 80
#define PUI_PPL_MIN 1                     /* the couple (the signature's corner stays free) */
#define PUI_PPL_MAX 64                    /* (X: clear of the beer bottles' corner) */
#define PUI_PPL_Y 94
#define PUI_CLOUD_Y 16
#define PUI_CLOUD_W 18
#define PUI_UP_Y0 14u                     /* the bands redrawn: the sky's (the cloud, the smoke), the meadow's */
#define PUI_UP_Y1 42u
#define PUI_GR_Y0 74u
static struct {
    int16_t cow_x, ppl_x, cloud_x;        /* the cow's body, the couple's left, the cloud's left (-99: none) */
    int8_t cow_dir, ppl_dir;              /* +1 to the right, -1 to the left */
    uint8_t cow_fr, ppl_fr;               /* the walking frames */
    uint16_t cow_wait, ppl_wait, cloud_wait;   /* ticks standing still; until the next cloud */
    uint8_t tick, smoke;                  /* ticks counted; the smoke's step */
    uint8_t up_dirty, gr_dirty;           /* the bands to redraw */
    uint32_t rnd;
} pui_vil = {POLKA_ART_COW_X, 58, -99, -1, 1, 0, 0, 30, 20, 60, 0, 0, 0, 0, 0x2545F491u};

static uint32_t pui_vil_rand(uint32_t n)
{
    pui_vil.rnd = pui_vil.rnd * 1664525u + 1013904223u;
    return (pui_vil.rnd >> 16) % n;
}
static void pui_vil_tick(void)
{
    uint32_t t = ++pui_vil.tick;
    int moo = pui.moo_t != 0;
    if (!(t & 1u)) {                                   /* the smoke: a step every 200 ms */
        pui_vil.smoke++;
        pui_vil.up_dirty = 1;
    }
    if (pui_vil.cloud_x > -99) {                       /* the cloud: a pixel every 400 ms, ~55 s across */
        if (!(t & 3u)) {
            pui_vil.cloud_x++;
            pui_vil.up_dirty = 1;
            if (pui_vil.cloud_x >= (int32_t)POLKA_ART_W) {
                pui_vil.cloud_x = -99;
                pui_vil.cloud_wait = (uint16_t)(300u + pui_vil_rand(600u));   /* the next in 30 .. 90 s */
            }
        }
    } else if (!pui_vil.cloud_wait || !--pui_vil.cloud_wait)
        pui_vil.cloud_x = -PUI_CLOUD_W;
    if (moo || pui_vil.cow_wait) {                     /* the cow: grazing (or saying MUH!), or a step every 300 ms */
        if (!moo)
            pui_vil.cow_wait--;
    } else if (t % 3u == 0u) {
        int32_t x = pui_vil.cow_x + pui_vil.cow_dir;
        if (x < PUI_COW_MIN || x > PUI_COW_MAX || !pui_vil_rand(70u)) {
            pui_vil.cow_dir = (int8_t)-pui_vil.cow_dir;   /* (the fence, or a whim: it turns round) */
            x = pui_vil.cow_x;
        }
        pui_vil.cow_x = (int16_t)x;
        pui_vil.cow_fr ^= 1u;
        if (!pui_vil_rand(25u)) {
            pui_vil.cow_wait = (uint16_t)(30u + pui_vil_rand(90u));
            pui_vil.cow_fr = 0;
        }
        pui_vil.gr_dirty = 1;
    }
    if (pui_vil.ppl_wait)                              /* the couple: a chat, or a step every 200 ms */
        pui_vil.ppl_wait--;
    else if (!(t & 1u)) {
        int32_t x = pui_vil.ppl_x + pui_vil.ppl_dir;
        if (x < PUI_PPL_MIN || x > PUI_PPL_MAX) {
            pui_vil.ppl_dir = (int8_t)-pui_vil.ppl_dir;
            x = pui_vil.ppl_x;
            pui_vil.ppl_wait = (uint16_t)(10u + pui_vil_rand(30u));
        }
        pui_vil.ppl_x = (int16_t)x;
        pui_vil.ppl_fr ^= 1u;
        if (!pui_vil_rand(60u)) {
            pui_vil.ppl_wait = (uint16_t)(20u + pui_vil_rand(60u));
            pui_vil.ppl_fr = 0;
            if (pui_vil_rand(2u))
                pui_vil.ppl_dir = (int8_t)-pui_vil.ppl_dir;
        }
        pui_vil.gr_dirty = 1;
    }
}

/* the cow's body's left on the picture (its sprite mirrored when it walks left) */
static int32_t pui_vil_body(void) { return pui_vil.cow_x; }
/* the meter on the cow's side (v0.5: 4 x 6 digits, a little bigger than v0.3's 3 x 5), on picture row y, into the
 * row's colour indices */
static void pui_vil_meter(uint8_t *row, int32_t y)
{
    static const uint8_t D[5][6] = {                  /* 3 4 6 8 /: rows top to bottom, bit 3 the left column */
        {0xF, 0x1, 0x7, 0x1, 0x1, 0xF}, {0x9, 0x9, 0xF, 0x1, 0x1, 0x1}, {0xF, 0x8, 0xF, 0x9, 0x9, 0xF},
        {0xF, 0x9, 0xF, 0x9, 0x9, 0xF}, {0x1, 0x1, 0x2, 0x2, 0x4, 0x4},
    };
    const char *m = POLKA_METER_NAME[polka.meter % PK_NMETER];
    int32_t r = y - (POLKA_ART_COW_Y + 3), k, x0 = pui_vil_body() + 6 + (pui_vil.cow_dir < 0), c;
    if (r < 0 || r >= 6)
        return;
    for (k = 0; k < 3; k++) {
        uint32_t g = m[k] == '3' ? 0u : m[k] == '4' ? 1u : m[k] == '6' ? 2u : m[k] == '8' ? 3u : 4u;
        int32_t w = g == 4u ? 3 : 4, xs = x0 + (k == 0 ? 0 : k == 1 ? 5 : 9);
        for (c = 0; c < w; c++)
            if ((D[g][r] >> (w - 1 - c)) & 1u && xs + c >= 0 && xs + c < (int32_t)POLKA_ART_W)
                row[xs + c] = (uint8_t)POLKA_ART_I_BLACK;
    }
}
/* a sprite's row r onto the row's colour indices from x0 (dir < 0: mirrored) */
static void pui_vil_sprite(uint8_t *row, const uint8_t *spr, int32_t w, int32_t r, int32_t x0, int32_t dir)
{
    int32_t c;
    for (c = 0; c < w; c++) {
        uint8_t v = spr[r * w + (dir < 0 ? w - 1 - c : c)];
        if (v != 255u && x0 + c >= 0 && x0 + c < (int32_t)POLKA_ART_W)
            row[x0 + c] = v;
    }
}
/* X: TimeWarp's five beer bottles in the corner under the cow: full = a song saved, empty = free; the one picked has
 * a white line under it while the bottles are open (REC). Picture row y */
static void pui_bottles_row(uint8_t *row, int32_t y)
{
    static const char FULL[12][6] = {".ccc.", "..w..", "..w..", ".www.", ".www.", "hwwww", "hwwww", "LLLLL", "LLLLL",
                                     "LLLLL", "wwwww", "dwwwd"};
    static const char EMPTY[12][6] = {".ggg.", ".g.g.", ".g.g.", ".g.g.", "gg.gg", "g...g", "g...g", "g...g", "g...g",
                                      "g...g", "g...g", "ggggg"};
    int32_t r = y - POLKA_ART_BOTTLE_Y, k, x;
    if (r < 0 || r > 13)
        return;
    for (k = 0; k < (int32_t)TW_NB; k++) {
        int32_t x0 = POLKA_ART_BOTTLE_X + k * POLKA_ART_BOTTLE_STEP;
        if (r == 13) {                                 /* (the line under the one picked) */
            if (pui.shelf && k == pui.bottle)
                for (x = 0; x < 5; x++)
                    row[x0 + x] = (uint8_t)POLKA_ART_I_WHITE;
            continue;
        }
        if (r == 12)
            continue;
        for (x = 0; x < 5; x++) {
            char c = ((pui.bottles >> k) & 1u ? FULL : EMPTY)[r][x];
            if (c != '.')
                row[x0 + x] = (uint8_t)(c == 'w' ? POLKA_ART_I_WOOD : c == 'd' ? POLKA_ART_I_WOOD_D :
                                        c == 'c' || c == 'h' ? POLKA_ART_I_LIT : c == 'L' ? POLKA_ART_I_WHITE
                                                                                         : POLKA_ART_I_GRASS_D);
        }
    }
}

/* picture row y as the village has it now: the cloud (only over the sky and the sun), the smoke, the cow, the couple */
static void pui_vil_row(uint8_t *row, int32_t y)
{
    static const uint32_t CLOUD[5] = {0x00F000u, 0x03FC78u, 0x0FFFFEu, 0x3FFFFFu, 0x0FFFF8u};   /* 18 wide, bit 17 left */
    int32_t x, k, r;
    if (pui_vil.cloud_x > -99 && y >= PUI_CLOUD_Y && y < PUI_CLOUD_Y + 5)
        for (x = 0; x < PUI_CLOUD_W; x++) {
            int32_t px = pui_vil.cloud_x + x;
            if (px >= 0 && px < (int32_t)POLKA_ART_W && (CLOUD[y - PUI_CLOUD_Y] >> (PUI_CLOUD_W - 1 - x)) & 1u &&
                (POLKA_ART_SKYMASK >> row[px]) & 1u)
                row[px] = (uint8_t)(y - PUI_CLOUD_Y < 3 ? POLKA_ART_I_SNOW : POLKA_ART_I_SMOKE);
        }
    for (k = 0; k < 4; k++) {                          /* four puffs rising, drifting right, thinning out */
        int32_t a = (int32_t)((pui_vil.smoke + (uint32_t)k * 9u) % 36u), py = POLKA_ART_SMOKE_Y + 1 - a / 2;
        int32_t px = POLKA_ART_SMOKE_X + a / 5, sz = a < 12 ? 3 : a < 26 ? 2 : 1;
        if (y >= py && y < py + (sz > 1 ? 2 : 1) && !(a > 30 && (a & 1)))
            for (x = px; x < px + sz && x < (int32_t)POLKA_ART_W; x++)
                row[x] = (uint8_t)POLKA_ART_I_SMOKE;
    }
    r = y - (POLKA_ART_COW_Y - POLKA_ART_COW_OY);
    if (r >= 0 && r < POLKA_ART_COW_SH) {
        int32_t sx = pui_vil.cow_dir < 0 ? pui_vil_body() - (POLKA_ART_COW_SW - POLKA_ART_COW_OX - 26)
                                         : pui_vil_body() - POLKA_ART_COW_OX;
        pui_vil_sprite(row, POLKA_ART_COW[pui_vil.cow_fr & 1u], POLKA_ART_COW_SW, r, sx, pui_vil.cow_dir);
        pui_vil_meter(row, y);
    }
    r = y - PUI_PPL_Y;
    if (r >= 0 && r < POLKA_ART_PPL_SH)
        pui_vil_sprite(row, POLKA_ART_PPL[pui_vil.ppl_fr & 1u], POLKA_ART_PPL_SW, r, pui_vil.ppl_x, pui_vil.ppl_dir);
    pui_bottles_row(row, y);
}

/* rows y0 .. y1 - 1 of the picture with the village on it (v0.5), at 2x, through the canvas (60 picture rows at a
 * time); the signature in its corner of grass */
static void pui_art(uint32_t y0, uint32_t y1)
{
    uint8_t row[POLKA_ART_W];
    uint32_t i = 0, x = 0, y = 0, n, c0 = y0;
    while (y < y1) {
        uint32_t b = POLKA_ART_RUNS[i++];
        n = (b >> 5) + 1u;
        if (n == 8u)
            n = 8u + POLKA_ART_RUNS[i++];
        while (n-- && y < y1) {
            row[x] = (uint8_t)(b & 31u);
            if (++x < POLKA_ART_W)
                continue;
            x = 0;
            if (y >= y0) {
                uint32_t r = y - c0, k;
                uint16_t *o;
                if (r == 0)
                    cv_begin(240, 2u * (y1 - y < 60u ? y1 - y : 60u), 0);
                pui_vil_row(row, (int32_t)y);
                o = cv_px + 2u * r * 240u;
                for (k = 0; k < POLKA_ART_W; k++) {
                    uint16_t c = swap16(POLKA_ART_PAL[row[k]]);   /* (the canvas: the panel's byte order) */
                    o[2u * k] = o[2u * k + 1u] = o[240u + 2u * k] = o[241u + 2u * k] = c;
                }
                if (r + 1u == cv_h / 2u || y + 1u == y1) {
                    cv_blit(0, 2u * c0);
                    c0 = y + 1u;
                }
            }
            y++;
        }
    }
}
/* a block of picture pixels in one colour */
static void pui_px(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c) { lcd_fill(2u * x, 2u * y, 2u * w, 2u * h, c); }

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

/* the cow's bubble after the meter changed (v0.5: over its head, wherever it is; it stands still meanwhile) */
static void pui_bubble(void)
{
    int right = pui_vil.cow_dir > 0;
    int32_t x = right ? 2 * (pui_vil_body() + POLKA_ART_BUBBLE_X - POLKA_ART_COW_X) - 12 : 2 * (pui_vil_body() - 16);
    cv_begin(52, 26, POLKA_ART_SKY1);
    cv_rrect(0, 0, 52, 22, 8, POLKA_ART_WHITE, POLKA_ART_SKY1);
    cv_rect(right ? 34 : 12, 21, 6, 2, POLKA_ART_WHITE);
    cv_rect(right ? 38 : 11, 23, 3, 2, POLKA_ART_WHITE);
    cv_text(ink_in(&AF_S, "MUH!", 52), 4, &AF_S, "MUH!", POLKA_ART_BLACK);
    cv_blit((uint32_t)(x < 0 ? 0 : x > 188 ? 188 : x), 2u * POLKA_ART_BUBBLE_Y - 12u);
}

/* the start screen: the picture (dirty), then what changed on it */
static int pui_draw_big(int all);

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
    i = pui.bottles | (uint32_t)pui.shelf << 5 | (uint32_t)pui.bottle << 6;
    if (i != pui.s_bott) {                             /* X: the beer bottles changed: the meadow again */
        pui.s_bott = (uint8_t)i;
        pui_vil.gr_dirty = 1;
    }
    if (pui_draw_big(all))                             /* EDIT: the big glass over everything (v0.41) */
        return;
    if (pui.big_shown) {                               /* .. gone: the start screen again, all of it */
        pui.big_shown = 0;
        all = 1;
    }
    if (all) {
        pui_art(0, POLKA_ART_H);
        pui.mode = 1;
        pui.vil_t = fm1_ms;
        pui_vil.up_dirty = pui_vil.gr_dirty = 0;
    } else if (pui.s_moo && !moo) {                    /* the bubble gone: the picture under it again */
        pui_art(POLKA_ART_BUBBLE_Y - 6u, POLKA_ART_BUBBLE_Y + 8u);
        all = 1;
    } else {                                           /* v0.5: the village lives */
        while (fm1_ms - pui.vil_t >= PUI_VIL_MS) {
            pui.vil_t += PUI_VIL_MS;
            pui_vil_tick();
        }
        if (pui.s_meter != polka.meter)
            pui_vil.gr_dirty = 1;
        if (pui_vil.up_dirty)
            pui_art(PUI_UP_Y0, PUI_UP_Y1);
        if (pui_vil.gr_dirty)
            pui_art(PUI_GR_Y0, POLKA_ART_H);
        pui_vil.up_dirty = pui_vil.gr_dirty = 0;
    }
    if (all || pui.s_slots != slots || pui.s_slot != pui.slot || pui.s_twinkle != tw) {
        pui.s_slots = (uint8_t)slots;
        pui.s_slot = pui.slot;
        pui.s_twinkle = (uint8_t)tw;
        pui_windows(tw);
    }
    pui.s_meter = polka.meter;                         /* (the meter is on the cow: the village draws it) */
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
        else                                           /* X: the signature, discreetly, up in the purple sky */
            draw_text_line(150, 5, 84, &AF_S, "Polka FM", RGB(150, 120, 190), POLKA_ART_SKY0, 2);
    }
    if (!msg)
        pui.msg_t = 0;
}

/* ------------------------------------------------------- the playing screen --- */
/* top half: the header (volume, SPEAKER MODE's cowbell, tempo, key), then the four musicians, each with its level as
 * notes above it (and its volume as a line under them while MASTER is its; in a break the PROST! mugs instead); the
 * state; the chord knob's five places (the side ones a little higher); the bottom: the reverb's mountain, the beat,
 * the key (and the one coming), the harmony mode's beer glass */
#define PUI_COL_W 60u
#define PUI_BAND_Y 24u
#define PUI_BAND_H 100u
#define PUI_CHORD_Y 150u
#define PUI_CHORD_SIDE_Y 145u             /* (v0.4: the side chords nudged up) */
#define PUI_CHORD_H 40u
#define PUI_BOT_Y 200u
#define PUI_BEAT_X 64u                    /* (v0.4: the beat by the mountain, the glass in the corner) */
#define PUI_KEY_X 102u
#define PUI_GLASS_X 198u

/* each musician's colour: light, and the darker flash on the beats it plays */
static const uint16_t PUI_LIGHT[NPART] = {RGB(255, 236, 140), RGB(255, 160, 160), RGB(160, 232, 160), RGB(160, 196, 255)};
static const uint16_t PUI_DARK[NPART] = {RGB(205, 160, 0), RGB(205, 30, 30), RGB(30, 150, 40), RGB(30, 80, 215)};
#define PUI_BONE_LIGHT RGB(230, 170, 255)        /* the trombone (knob 3 at 4 .. 6) */
#define PUI_BONE_DARK RGB(150, 60, 200)
static uint16_t pui_light(uint32_t ins) { return ins == PK_ACC && polka.bone ? PUI_BONE_LIGHT : PUI_LIGHT[ins]; }
static uint16_t pui_dark(uint32_t ins) { return ins == PK_ACC && polka.bone ? PUI_BONE_DARK : PUI_DARK[ins]; }
/* the harmony mode shown (EDIT's, at once) */
/* the harmony mode the screen names keys and chords in: the one sounding (v0.5: it lands after a lead-in) */
static int32_t pui_hmode(void) { return (song.playing ? polka.mode : polka.hmode) % PK_NHMODE; }
/* .. the one EDIT's glass shows: asked for, or being picked */
static int32_t pui_glass_mode(void) { return (pui.hm_pend ? pui.hm_cand : polka.hmode) % PK_NHMODE; }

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

/* SPEAKER MODE's cowbell (the top line, between the volume and the tempo); off: nothing */
static void pui_draw_cowbell(void)
{
    int32_t y;
    cv_begin(18, 20, T_BG);
    if (polka.spk) {
        cv_rect(7, 1, 4, 3, RGB(90, 70, 50));          /* the strap's loop */
        for (y = 0; y < 12; y++)                       /* the bell, wider at the mouth */
            cv_rect(5 - y / 4, 4 + y, 8 + y / 2, 1, y < 2 ? RGB(250, 210, 90) : RGB(220, 170, 50));
        cv_rect(2, 15, 14, 2, RGB(170, 120, 30));
        cv_rect(8, 17, 2, 2, RGB(90, 70, 50));         /* the clapper */
        cv_rect(6, 6, 1, 7, RGB(255, 236, 160));       /* a shine */
    }
    cv_blit(62, 2);
}
static void pui_draw_header(void)
{
    char b[16];
    uint32_t n;
    n = pui_cat(b, 0, "VOL ");
    n += pui_num(b + n, (uint32_t)pui_vol());
    pui_cat(b, n, "%");
    draw_text_line(6, 4, 56, &AF_S, b, T_TEXT, T_BG, 0);
    pui_draw_cowbell();
    n = pui_num(b, (uint32_t)polka_tempo_shown());
    pui_cat(b, n, " BPM");
    draw_text_line(82, 4, 76, &AF_S, b, polka.rit ? T_THEME : T_TEXT, T_BG, 1);
    n = pui_cat(b, 0, "KEY ");
    polka_key_label(b + n, polka.key, pui_hmode());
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

static void pui_trombone(uint16_t c, uint16_t d)
{
    int32_t k;
    for (k = 0; k < 12; k++)                           /* the bell, up and to the left */
        cv_rect(4 + k / 3, 30 + k, 20 - k, 1, c);
    cv_rect(3, 29, 22, 2, d);
    cv_line_t(18, 42, 30, 62, c, 4);                   /* the tube from the bell down to the bend */
    cv_line_t(30, 62, 24, 70, c, 4);
    cv_line_t(24, 70, 52, 98, c, 3);                   /* the slide: two tubes, out to the right */
    cv_line_t(30, 64, 56, 92, c, 3);
    cv_line_t(52, 98, 56, 92, d, 3);                   /* its crook */
    cv_rect(20, 64, 6, 4, d);                          /* the brace, the mouthpiece */
    cv_rect(33, 58, 5, 3, d);
    cv_rect(31, 54, 3, 3, d);
}

/* column k (knob k): the instrument (dark: flashing), its level as notes above it, and its volume as a thin line
 * under them (vline: 1 + the line's length, 0 none) */
static void pui_draw_col(uint32_t k, int dark, uint32_t vline)
{
    uint32_t ins = PUI_INST[k], lvl = polka.level[ins], n;
    uint16_t c = dark ? pui_dark(ins) : pui_light(ins), d = dark ? pui_light(ins) : pui_dark(ins);
    if (ins == PK_ACC && lvl >= 4u)                    /* knob 3: the trombone's 1 .. 3 notes */
        lvl -= 3u;
    cv_begin(PUI_COL_W, PUI_BAND_H, T_BG);
    for (n = 0; n < lvl; n++)
        pui_note((int32_t)(5u + n * 10u), 16, pui_dark(ins));
    if (vline) {
        cv_rect(5, 22, 50, 1, T_LINE);
        cv_rect(5, 21, (int32_t)vline - 1, 3, pui_dark(ins));
    }
    switch (ins) {
    case PK_TUBA: pui_tuba(c, d); break;
    case PK_HORN: pui_horn(c, d); break;
    case PK_ACC:
        if (polka.bone)
            pui_trombone(c, d);
        else
            pui_accordion(c, d);
        break;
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
    if (pui.pmsg_t && fm1_ms - pui.pmsg_t < PUI_MSG_MS) {   /* a button pressed: what it did, a moment */
        draw_text_line(0, 128, 240, &AF_S, pui.pmsg, T_THEME, T_BG, 1);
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

/* the chord knob's five places: the one sounding filled, the one turned to (not landed yet) framed. v0.5: while the
 * low F or F# is held, seven: the hidden pair next to the I (pui_hidden); let go while one of them sounds (or is
 * coming), a thin line marks its place between the I and its neighbour, a little note above it (F#: II7, VI7) or
 * below it (F: ii, vi) */
static void pui_draw_chords(void)
{
    static const char *const CAP[5] = {"LOW", "LOW", "ROOT", "HIGH", "HIGH"};
    static const char *const XCAP[2][4] = {{"ii", "vi", "II7", "VI7"}, {"III", "VI", "II7", "VII7"}};
    int32_t k, now = song.playing ? polka.pos : pui.dial, h = pui_hidden(), n = h ? 7 : 5, mk;
    int32_t order[7];
    char name[8];
    for (k = 0; k < n; k++)
        order[k] = h ? (k < 2 ? k - 2 : k == 2 ? -h : k == 3 ? 0 : k == 4 ? h : k - 4) : k - 2;
    lcd_fill(0, PUI_CHORD_SIDE_Y - 3u, 240, PUI_CHORD_Y + PUI_CHORD_H - PUI_CHORD_SIDE_Y + 6u, T_BG);
    for (k = 0; k < n; k++) {
        int32_t p = order[k];
        uint32_t w = h ? 32u : 44u, x = h ? 2u + (uint32_t)k * 34u : 4u + (uint32_t)k * 47u, on = p == now;
        uint32_t next = p == pui.dial && !on, y = p ? PUI_CHORD_SIDE_Y : PUI_CHORD_Y;
        uint16_t bg = on ? T_SEL : T_BG, fg = on ? T_INK : next ? T_THEME : p > 2 || p < -2 ? T_MID : T_DIM;
        lcd_fill(x, y, w, PUI_CHORD_H, next ? T_THEME : bg);
        if (next)
            lcd_fill(x + 2u, y + 2u, w - 4u, PUI_CHORD_H - 4u, bg);
        polka_chord_name(name, polka.key, pk_pos_fn(p), pui_hmode());
        draw_text_line(x + 2u, y + 4u, w - 4u, &AF_M, name, fg, bg, 1);
        draw_text_line(x + 2u, y + 23u, w - 4u, &AF_S,
                       p > 2 || p < -2 ? XCAP[pk_minor(pui_hmode())][(p < 0) + 2 * (p == 4 || p == -4)] : CAP[p + 2],
                       fg, bg, 1);
    }
    mk = h ? 0 : now > 2 || now < -2 ? now : pui.dial > 2 || pui.dial < -2 ? pui.dial : 0;
    if (mk) {                                          /* the marker of a hidden chord, the knob's keys let go */
        uint32_t x = mk > 0 ? 4u + 3u * 47u - 3u : 4u + 2u * 47u - 3u, sharp = mk == 4 || mk == -4;
        uint16_t c = mk == now ? T_TEXT : T_THEME;
        uint32_t y0 = PUI_CHORD_SIDE_Y - 3u, y1 = PUI_CHORD_Y + PUI_CHORD_H + 2u;
        lcd_fill(x, sharp ? y0 + 13u : y0, 2, y1 - y0 - 13u, c);
        {                                              /* the little note (a head and a stem) */
            uint32_t ny = sharp ? y0 : y1 - 11u;
            lcd_fill(x - 2u, ny + 7u, 4, 4, c);
            lcd_fill(x + 1u, ny, 1, 8, c);
            lcd_fill(x + 2u, ny, 2, 2, c);
        }
    }
}

/* the key in the middle of the bottom row: the one sounding filled, and the one a break or SEL goes to framed */
static void pui_draw_key(void)
{
    int32_t nk = polka_next_key();
    char a[6], b[6];
    polka_key_label(a, polka.key, pui_hmode());
    polka_key_label(b, nk, pui_hmode());
    lcd_fill(PUI_KEY_X, PUI_BOT_Y, PUI_GLASS_X - PUI_KEY_X, 36, T_BG);
    if (nk == polka.key) {
        lcd_fill(PUI_KEY_X + 22u, PUI_BOT_Y + 4u, 48, 28, T_SEL);
        draw_text_line(PUI_KEY_X + 24u, PUI_BOT_Y + 8u, 44, &AF_M, a, T_INK, T_SEL, 1);
        return;
    }
    lcd_fill(PUI_KEY_X, PUI_BOT_Y + 4u, 42, 28, T_SEL);
    draw_text_line(PUI_KEY_X + 1u, PUI_BOT_Y + 8u, 40, &AF_M, a, T_INK, T_SEL, 1);
    draw_text_line(PUI_KEY_X + 42u, PUI_BOT_Y + 8u, 10, &AF_M, ">", T_THEME, T_BG, 1);
    lcd_fill(PUI_KEY_X + 52u, PUI_BOT_Y + 4u, 42, 28, T_THEME);
    lcd_fill(PUI_KEY_X + 54u, PUI_BOT_Y + 6u, 38, 24, T_BG);
    draw_text_line(PUI_KEY_X + 54u, PUI_BOT_Y + 8u, 38, &AF_M, b, T_THEME, T_BG, 1);
}

/* EDIT's harmony mode as a beer glass (bottom right): a full mug with foam (the home key), full without (follow the
 * chord), empty: upright (natural minor), on its side (melodic), upside down (harmonic) */
static void pui_glass(int32_t ox, int32_t oy, int32_t z, uint16_t bg)
{
    static const uint16_t G = RGB(196, 222, 240), BEER = RGB(250, 188, 40), FOAM = RGB(255, 255, 250);
    int32_t m = pui_glass_mode();
#define GR(x, y, w, h, c) cv_rect(ox + (x) * z, oy + (y) * z, (w) * z, (h) * z, c)
    if (m == HM_MEL) {                                 /* on its side: the bottom to the left, the handle on top */
        pui_ring(ox + 18 * z, oy + 12 * z, 6 * z, 2 * z, G);
        GR(3, 14, 28, 18, G);
        GR(7, 16, 24, 14, bg);                         /* (open to the right) */
        GR(32, 31, 3, 1, G);                           /* the last drop */
    } else {
        int32_t full = m == HM_HOME || m == HM_FOLLOW;
        pui_ring(ox + 28 * z, oy + 19 * z, 6 * z, 2 * z, G);   /* the handle */
        GR(7, 6, 20, 26, G);                           /* the glass: 2-pixel sides, a thick bottom */
        GR(9, m == HM_HARM ? 10 : 6, 16, 22, full ? BEER : bg);
        if (m == HM_HARM)                              /* upside down: the bottom on top, the rim on the table */
            GR(9, 6, 16, 4, G);
        if (m == HM_HOME) {                            /* the foam, over the rim */
            GR(7, 4, 20, 5, FOAM);
            pui_disc(ox + 11 * z, oy + 4 * z, 3 * z, FOAM);
            pui_disc(ox + 18 * z, oy + 3 * z, 3 * z, FOAM);
            pui_disc(ox + 24 * z, oy + 4 * z, 3 * z, FOAM);
            GR(25, 8, 2, 6, FOAM);
        }
    }
#undef GR
}
static void pui_draw_glass(int blink)
{
    cv_begin(40, 36, T_BG);
    if (!blink)                                        /* (EDIT's pick blinks until it is taken) */
        pui_glass(0, 0, 1, T_BG);
    cv_blit(PUI_GLASS_X, PUI_BOT_Y);
}

/* the start screen while EDIT is held and PUI_BIG_MS after (v0.41): the glass three times as big on a panel over
 * everything, the mode's name under it in the bigger letters. 1: it is up (drawn when it or its mode is new) */
static int pui_draw_big(int all)
{
    static const char *const HM[PK_NHMODE] = {"HOME KEY (MAJOR)", "FOLLOW THE CHORD", "NATURAL MINOR",
                                              "MELODIC MINOR", "HARMONIC MINOR"};
    static const uint16_t PANEL = RGB(40, 30, 22), EDGE = RGB(250, 188, 40);
    int32_t m = pui_glass_mode();
    if (ui.uboot || !(pui.edit_down || (pui.edit_t && fm1_ms - pui.edit_t < PUI_BIG_MS)))
        return 0;
    if (all || pui.big_shown != (uint8_t)(m + 1)) {
        lcd_fill(14, 30, 212, 184, EDGE);
        lcd_fill(17, 33, 206, 178, PANEL);
        cv_begin(120, 108, PANEL);
        pui_glass(-3, 0, 3, PANEL);                   /* (the glass, its handle too, in the middle) */
        cv_blit(60, 44);
        draw_text_line(17, 168, 206, &AF_M, HM[m], RGB(255, 236, 200), PANEL, 1);
        draw_text_line(17, 190, 206, &AF_S, "EDIT: THE NEXT ONE", RGB(176, 150, 110), PANEL, 1);
        pui.big_shown = (uint8_t)(m + 1);
        pui.mode = 1;
    }
    return 1;
}

/* a break: PROST! and two mugs clinking on the beats (over the band) */
static void pui_draw_prost(uint32_t clink)
{
    static const uint16_t BEER = RGB(250, 188, 40), FOAM = RGB(255, 255, 250), G = RGB(196, 222, 240);
    int32_t k, side;
    cv_begin(240, PUI_BAND_H, T_BG);
    {                                                  /* (the big font has no "!": drawn) */
        int32_t e = cv_text(ink_in(&AF_L, "PROST", 228), 2, &AF_L, "PROST", T_TEXT);
        cv_rect(e + 3, 8, 5, 18, T_TEXT);
        cv_rect(e + 3, 29, 5, 5, T_TEXT);
    }
    for (side = -1; side <= 1; side += 2) {
        int32_t cx = 120 + side * (clink ? 22 : 40), tilt = clink ? 6 : 2;
        for (k = 0; k < 40; k++) {                     /* the mug, leaning in: each row shifted */
            int32_t x = cx - 14 - side * (k * tilt / 40) + side * tilt / 2;
            cv_rect(x, 50 + k, 28, 1, k < 7 ? FOAM : BEER);
            cv_rect(x, 50 + k, 2, 1, G);
            cv_rect(x + 26, 50 + k, 2, 1, G);
        }
        pui_ring(cx + side * 18, 70, 9, 3, G);
        cv_rect(cx - 14, 90, 28, 3, G);
        if (clink)
            pui_disc(cx - side * 14, 46, 3, FOAM);     /* a splash */
    }
    if (clink) {                                       /* the clink */
        cv_rect(117, 34, 6, 2, T_ACCENT);
        cv_line(108, 36, 102, 30, T_ACCENT);
        cv_line(132, 36, 138, 30, T_ACCENT);
    }
    cv_blit(0, PUI_BAND_Y);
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

/* the beat light (bottom left, by the mountain): a big flash on the one, a medium one on 4 in 6/8, small ones on the other beats;
 * kind 0: dark */
static void pui_draw_beat(uint32_t kind)
{
    cv_begin(36, 36, T_BG);
    pui_ring(18, 18, 14, 2, T_LINE);
    if (kind == 1u)
        pui_disc(18, 18, 14, T_ACCENT);
    else if (kind == 2u)
        pui_disc(18, 18, 9, T_THEME);
    else if (kind == 3u)
        pui_disc(18, 18, 5, T_MID);
    cv_blit(PUI_BEAT_X, PUI_BOT_Y);
}

/* the next step starts a beat within PUI_BEAT_LEAD_MS (track 1 runs the band's clock: its step's samples left) */
static int pui_beat_soon(void)
{
    const track_t *t = &trk[0];
    uint32_t cur;
    if (!(polka.s & 1u) || polka.sec == PK_IDLE)
        return 0;
    cur = step_samples(t, div_samples((uint32_t)t->p[P_SDIV]), t->seq_idx);
    return t->seq_pos < cur && cur - t->seq_pos < (uint32_t)FS * PUI_BEAT_LEAD_MS / 1000u;
}

static void pui_draw_play(void)
{
    uint32_t i, st = pui_state() | (pui.pmsg_t && fm1_ms - pui.pmsg_t < PUI_MSG_MS) << 4, beat, kind = pui.beat_kind;
    int32_t v = pui_vol(), nk = polka_next_key(), hm = pui_hmode();
    uint32_t prost = polka.sec == PK_BREAK;
    if (pui.pleasure) {                                /* PLEASURE MODE: the scene, anew on every eighth note */
        uint32_t id = (uint32_t)polka.sec << 12 | (uint32_t)polka.bar << 4 | polka.s;
        if (polka.meter == M_68 && (polka.s & 1u))
            id = pui.sc_id;                            /* (6/8: the eighths are two steps) */
        if (!pui.sc_shown || id != pui.sc_id) {
            pui.sc_t += pui.sc_shown && id != pui.sc_id;
            pui.sc_id = id;
            pui.sc_shown = 1;
            sc_draw(pui.scene, pui.sc_t, polka.s);
        }
        pui.mode = 3;
        return;
    }
    pui.sc_shown = 0;
    if (pui.dirty || pui.mode != 2u) {
        lcd_fill(0, 0, 240, 240, T_BG);
        pui.dirty = 1;
        pui.mode = 2;
    }
    if (pui.dirty || pui.bpm != polka_tempo_shown() || pui.vol != v || pui.key != polka.key ||
        pui.spk_shown != polka.spk || pui.hmode_shown != hm) {
        pui.bpm = (int16_t)polka_tempo_shown();
        pui.vol = (int16_t)v;
        pui.spk_shown = polka.spk;
        pui_draw_header();
    }
    if (prost) {                                       /* a break: PROST! over the band */
        uint32_t f = (uint32_t)polka.bar << 4 | (polka.meter == M_68 ? polka.s / 6u : polka.s / 2u);
        if (pui.dirty || !pui.prost || pui.prost_id != f) {
            pui.prost = 1;
            pui.prost_id = (uint8_t)f;
            pui_draw_prost(!(f & 1u));
        }
    } else if (pui.prost) {                            /* .. over: the band again */
        pui.prost = 0;
        for (i = 0; i < NPART; i++)
            pui.level[i] = 0xFFu;
    }
    for (i = 0; i < NPART && !prost; i++) {                      /* the musicians: a new level, a flash, its end, the volume */
        uint32_t ins = PUI_INST[i], f = polka.flash[ins];
        uint32_t vl = pui.target == i + 1u ? 1u + pui.ivol[ins] * 50u / 1023u : 0u;
        int dark = pui.dark[i];
        if (f != pui.flash[i]) {
            pui.flash[i] = (uint8_t)f;
            pui.flash_t[i] = fm1_ms;
            dark = song.playing;
        } else if (dark && fm1_ms - pui.flash_t[i] >= PUI_FLASH_MS)
            dark = 0;
        if (pui.dirty || pui.level[i] != polka.level[ins] || dark != pui.dark[i] || pui.vline[i] != vl ||
            (ins == PK_ACC && pui.bone_shown != polka.bone)) {
            if (ins == PK_ACC)
                pui.bone_shown = polka.bone;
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
    if (pui.dirty || pui.pos != polka.pos || pui.dial_shown != pui.dial || pui.key != polka.key || pui.hmode_shown != hm ||
        pui.hidden_shown != (uint8_t)pui_hidden()) {
        pui.pos = polka.pos;
        pui.dial_shown = pui.dial;
        pui.hidden_shown = (uint8_t)pui_hidden();
        pui_draw_chords();
    }
    if (pui.dirty || pui.key != polka.key || pui.next_key != nk || pui.hmode_shown != hm) {
        pui.next_key = (int8_t)nk;
        pui_draw_key();
    }
    {
        uint32_t g = pui.hm_pend ? 8u | pui.hm_cand | ((fm1_ms / 250u) & 1u) << 4 : (uint32_t)pui_glass_mode();
        if (pui.dirty || pui.glass != g) {
            pui.glass = (uint8_t)g;
            pui_draw_glass((g >> 4) & 1u);
        }
    }
    if (pui.dirty || pui.hmode_shown != hm)
        pui.hmode_shown = (uint8_t)hm;
    if (pui.dirty || pui.rev != polka.rev) {
        pui.rev = polka.rev;
        pui_draw_mountain();
    }
    beat = (uint32_t)polka.sec << 12 | (uint32_t)polka.bar << 4 | polka.s >> 1;   /* the beat light */
    if (pui.beat_pre && fm1_ms - pui.beat_t >= PUI_BEAT_MS)
        pui.beat_pre = 0;                              /* (the beat lit early never came: the song stopped) */
    if (song.playing && beat != pui.beat_id) {
        uint32_t b = polka.s >> 1;
        pui.beat_id = beat;
        if (pui.beat_pre)
            pui.beat_pre = 0;                          /* (lit already) */
        else {
            pui.beat_t = fm1_ms;
            kind = !b ? 1u : polka.meter == M_68 && b == 3u ? 2u : 3u;
        }
    } else if (song.playing && !pui.beat_pre && pui_beat_soon()) {   /* the coming beat, a little early (v0.41) */
        uint32_t b = ((polka.s + 1u) % pk_len()) >> 1;
        pui.beat_pre = 1;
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
    if (!song.playing && pui.pleasure) {               /* the song over: business again */
        pui.pleasure = 0;
        pui.dirty = 1;
    }
    if (song.playing)
        pui_draw_play();
    else
        pui_draw_start();
    pui.dirty = 0;
}

/* ------------------------------------------------------------------ LEDs --- */
/* lit: PLAY green while the band plays, its own LED while an outro is coming; an OCT for its break; GLO while an
 * instrument has MASTER; SAVE a moment after saving; ARP while SPEAKER MODE is on; LFO while the claps are on; FX
 * while it is held; HOME while it is held (the start screen) or PLEASURE MODE is on; the keys of the melodies' notes,
 * or the singer's keys while it sings. Breathing: SEL while it can re-anchor the key; SAVE while it must be held; LFO
 * after 16 bars without claps. The glow (X: ~10 % of lit, the mid level over the brighter glow): every other button that does
 * something now (the start screen: PLAY, OCT- OCT+, SAVE, GLO, ARP, EDIT, LFO, FX, HOME; playing: OCT- OCT+, SEL,
 * GLO, ARP, EDIT, LFO, FX, HOME). (The LEDs have one colour each: no red, no amber.) */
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
        led_put(nd, panel.btn[B_HOME], 1);
        led_put(nl, panel.btn[B_HOME], pui.pleasure);
        led_put(nb, panel.btn[B_LFO], !polka.claps && polka.claps_off >= 16u);
        led_put(nl, panel.btn[B_OCTUP], up == BRK_UP || up == BRK_PLAIN_UP);
        led_put(nl, panel.btn[B_OCTDN], up == BRK_DOWN || up == BRK_PLAIN_DOWN);
        led_put(nl, panel.btn[B_SCL], polka.sel_req != 0u);
        led_put(nb, panel.btn[B_SCL], polka_sel_ready());
        if (st == 3u || st == 4u)
            led_put(nl, panel.btn[B_PLAY], 1);
        nl[LED_PLAY_GREEN >> 3] |= (uint8_t)(1u << (LED_PLAY_GREEN & 7u));
        if (ps.note >= 0 || (fm1_in.notes & ((1u << PS_KEYS) - 1u)))   /* the singer: its own keys */
            for (k = 0; k < PS_KEYS; k++)
                led_put(nl, 14u + k, (fm1_in.notes >> k) & 1u);
        else
        for (i = 0; i < NPART; i++)                    /* the keys: the melodies' notes (F3 .. G5, folded in) */
            for (k = 0; k < polka.mel_n[i] && k < 3u; k++) {
                int32_t n = polka.mel[i][k];
                while (n < 53)
                    n += 12;
                while (n > 79)
                    n -= 12;
                led_put(nl, 14u + (uint32_t)(n - 53), 1);
            }
        led_put(nd, 14u, 1);                           /* v0.5: the low F and F# (the hidden chords) glow softly, */
        led_put(nd, 15u, 1);
        led_put(nl, 14u, (fm1_in.notes & PS_KEY_F) != 0u);   /* lit while held */
        led_put(nl, 15u, (fm1_in.notes & PS_KEY_FS) != 0u);
    } else {
        int full = pui_slots.s[pui.slot].used && pui.save_down && !pui.save_long;
        led_put(nd, panel.btn[B_PLAY], 1);
        led_put(nd, panel.btn[B_OCTDN], 1);
        led_put(nd, panel.btn[B_OCTUP], 1);
        led_put(nd, panel.btn[B_SAVE], 1);
        led_put(nd, panel.btn[B_GLO], 1);
        led_put(nd, panel.btn[B_HOME], 1);
        led_put(nl, panel.btn[B_HOME], pui.home_down);
        for (k = 0; k < PS_KEYS; k++)                  /* the singer's keys */
            led_put(nl, 14u + k, (fm1_in.notes & ps_key_mask()) >> k & 1u);
        if (polka.intro_pick) {                        /* v0.5: the intro picked for PLAY glows softly */
            static const uint8_t K[PK_NINTRO] = {13, 15, 17, 20, 22};
            led_put(nd, 14u + K[(polka.intro_pick - 1u) % PK_NINTRO], 1);
        }
        led_put(nb, panel.btn[B_SAVE], full);
        led_put(nd, panel.btn[B_REC], 1);              /* X: REC, TimeWarp's bottles: lit while open */
        led_put(nl, panel.btn[B_REC], pui.shelf);
        led_put(nl, panel.btn[B_SAVE], pui.save_down && pui.save_long);
        led_put(nl, panel.btn[B_OCTDN], (pui.oct_down & 1u) != 0u);
        led_put(nl, panel.btn[B_OCTUP], (pui.oct_down & 2u) != 0u);
    }
    led_put(nd, panel.btn[B_ARP], 1);
    led_put(nd, panel.btn[B_EDIT], 1);
    led_put(nd, panel.btn[B_LFO], 1);
    led_put(nd, panel.btn[B_FX], 1);
    led_put(nl, panel.btn[B_GLO], pui.target != 0u);
    led_put(nl, panel.btn[B_ARP], polka.spk != 0u);
    led_put(nl, panel.btn[B_LFO], polka.claps != 0u);
    led_put(nl, panel.btn[B_FX], pui_btn(B_FX));
    fm1_led_dim_level(0);                              /* the brighter of the two glows (v0.31; 0.3 had the darker), and
                                                        * X: the steady mid level over it */
    for (c = 0; c < FM1_NCOL; c++) {
        nd[c] &= (uint8_t)~(nl[c] | nb[c]);
        nl[c] &= (uint8_t)~nb[c];
        fm1_led_dim[c] = nd[c];
        fm1_led_breath[c] = nb[c];
        fm1_led_mid[c] = nd[c];                        /* X: the glow brighter, ~10 % (felucca.c FM1_LED_MID_N) */
    }
    for (c = 0; c < FM1_NCOL; c++)
        fm1_led[c] = nl[c];
}

/* the main loop's frame (main.c) */
static void polka_ui(void)
{
    uint32_t i;
    if (tw.ended) {                                    /* X: a bottle's song is over */
        tw.ended = 0;
        if (pui.tw_bottle)
            pui_msg("THE END. PROST!");
        pui.tw_bottle = 0;
    }
    for (i = 0; i < NPART; i++)                        /* X: an external keyboard's Data Entry slider (CC7) on an */
        if (polka.midi_vol[i]) {                       /* instrument's channel: its volume, as MASTER sets it */
            pui.ivol[i] = (uint16_t)((polka.midi_vol[i] & 127u) * 1023u / 127u);
            polka.midi_vol[i] = 0;
            pui_apply_vol();
        }
    polka_input();
    polka_leds();
    polka_draw();
}
