/* SPDX-License-Identifier: GPL-3.0-only
 * Polka-FM: the automatic four-piece polka band (the sound side; the controls and the screen: polka_ui.c).
 *
 * The band: track 1 CLARINET (lead), track 2 ACCORDION, track 3 BARITONE horn, track 4 TUBA (bass), each an FM6
 * part with its own patch (tools/gen_fm6_patches.py POLKA: FM6_POLKA[]). Each instrument has a level 0..3 (one
 * of the four right-hand knobs): 0 silent, then its accompaniment, 2nd voice and solo parts (POLKA_LEVEL_NAME).
 * The key is B-flat major; the chord knob picks F7 (V, -1), B-flat (I, 0) or E-flat (IV, +1). The music is 2/4:
 * a bar is 8 sixteenth steps.
 *
 * How it plays: Felucca's own sequencer runs (every track LEN 8, DIV 1/16, QUANTIZE ON), and each time a step starts
 * seq_tick calls polka_step, which writes that step (and the next one, which the sequencer looks at for a TIE) from
 * the band's state just before the sequencer reads it. So a chord change sounds on the next beat, a level change on
 * the next step, and nothing waits for the main loop. Track 1's call also runs the band's clock (polka_clock: the
 * bar, the section, the chord latched on each beat, the melody's register); the four tracks step in the same block,
 * track 1 first (seq.c events_block).
 *
 * Sections: IDLE (stopped) -> INTRO (2 bars, polka_start) -> SONG -> OUTRO (4 bars, from the next bar line after
 * polka_outro, always ending on B-flat) -> stop. The intros and outros take turns (three of each).
 *
 * Voices (the budget is 8 for all four parts, core.h NVOICE): clarinet, baritone and tuba are MONO (one voice
 * each); the accordion plays at most 3 notes (its offbeat chord) or 2 (its solo in thirds): 6 at most, the
 * release tails in the 2 left. polka.on is 0 until polka_ui.c turns the band on: the host tests and Felucca's own
 * sequencer behave as before. */

enum { PK_CLAR, PK_ACC, PK_HORN, PK_TUBA };
enum { PK_IDLE, PK_INTRO, PK_SONG, PK_OUTRO };
enum { CH_F = -1, CH_BB = 0, CH_EB = 1 };
#define PK_STEPS 8u                       /* one 2/4 bar of sixteenths */
#define PK_INTRO_BARS 2u
#define PK_OUTRO_BARS 4u
#define PK_NINTRO 3u
#define PK_NOUTRO 3u
#define PK_H 100                          /* a cell's hold (TIE) */
#define PK_R 101                          /* a cell's rest */

static struct {
    volatile uint8_t on;                  /* the band drives the sequencer (polka_ui.c) */
    volatile uint8_t level[NPART];        /* 0..3 each (the right-hand knobs) */
    volatile int8_t chord_req;            /* the chord knob: CH_F, CH_BB, CH_EB */
    volatile uint8_t sec;                 /* PK_IDLE .. PK_OUTRO */
    volatile uint8_t outro_req;           /* PLAY pressed while playing: the outro from the next bar line */
    volatile uint8_t intro, outro;        /* the intro / outro playing (they take turns) */
    volatile uint8_t bar, s;              /* the bar of the section, the step of the bar (0..7) */
    int8_t chord;                         /* the chord sounding (latched on each beat) */
    int8_t chord_b1;                      /* .. on this bar's first beat */
    int8_t mroot;                         /* the melody's root: a degree of B-flat major (0 = B-flat 3, 7 = B-flat 4) */
    uint8_t last_mel;                     /* the melody's last note (MIDI), for the register of the next beat */
    uint16_t song_bars;                   /* bars of SONG played (the tune's place) */
} polka;

static const char *const POLKA_NAME[NPART] = {"CLARINET", "ACCORDION", "BARITONE", "TUBA"};
static const char *const POLKA_LEVEL_NAME[NPART][4] = {
    {"OFF", "LONG TONES", "HARMONY", "SOLO"},
    {"OFF", "OOM-PAH", "2ND VOICE", "SOLO"},
    {"OFF", "OOM-PAH", "2ND VOICE", "MELODY"},
    {"OFF", "BASS", "BASS + RUNS", "WALKING"},
};
static const char *const POLKA_CHORD_NAME[3] = {"F7", "Bb", "Eb"};   /* CH_F + 1 .. */
static const uint8_t POLKA_LEVEL_DEF[NPART] = {3, 1, 1, 1};

/* ---------------------------------------------------------------- pitch --- */
/* B-flat major by degree: 0 = B-flat 3 (MIDI 58), 7 = B-flat 4 (70); negative degrees go down */
static const uint8_t PK_SCALE[7] = {0, 2, 4, 5, 7, 9, 11};
static int32_t pk_pitch(int32_t d)
{
    int32_t o = d >= 0 ? d / 7 : -((6 - d) / 7);
    return 58 + 12 * o + PK_SCALE[d - 7 * o];
}
/* the chord's root as a degree (F7 is built on F, the 5th degree: its diatonic thirds F A C E-flat are F7) */
static int32_t pk_root_deg(int32_t c) { return c == CH_F ? 4 : c == CH_EB ? 3 : 0; }

/* the offbeat chord ("pah") of the accordion: close voicings that move little */
static const uint8_t PK_TRIAD[3][3] = {{57, 60, 63}, {58, 62, 65}, {58, 63, 67}};   /* A C Eb, Bb D F, Bb Eb G */
static const uint8_t PK_HORN_PAH[3] = {53, 53, 55};                                 /* F3, F3, G3 */
static const uint8_t PK_TUBA_ROOT[3] = {41, 34, 39};                                /* F2, Bb1, Eb2 */
static int32_t pk_tuba_fifth(int32_t c)
{
    int32_t r = PK_TUBA_ROOT[c + 1];
    return r + 7 <= 45 ? r + 7 : r - 5;                                             /* within Bb1 .. A2 */
}

/* ---------------------------------------------------------------- tunes --- */
/* one-bar melody cells: a degree above the chord's root on each sixteenth, PK_H hold, PK_R rest */
enum { C_ARP_UP, C_ARP_DN, C_BOUNCE, C_TURN, C_RUN_DN, C_RUN_UP, C_LONG, C_HOLD, C_NEIGH, C_LEAP, C_DADA, C_CAD,
       C_PICK8, C_PICK16, C_NCELL };
static const uint8_t PK_CELL[C_NCELL][PK_STEPS] = {
    [C_ARP_UP] = {0, PK_H, 2, PK_H, 4, PK_H, 7, PK_H},
    [C_ARP_DN] = {7, PK_H, 4, PK_H, 2, PK_H, 0, PK_H},
    [C_BOUNCE] = {4, PK_R, 4, PK_R, 2, PK_H, 4, PK_H},
    [C_TURN] = {4, 5, 4, 3, 2, PK_H, 0, PK_H},
    [C_RUN_DN] = {7, 6, 5, 4, 3, 2, 1, 0},
    [C_RUN_UP] = {0, 1, 2, 3, 4, PK_H, 7, PK_H},
    [C_LONG] = {4, PK_H, PK_H, PK_H, 2, PK_H, PK_H, PK_H},
    [C_HOLD] = {0, PK_H, PK_H, PK_H, PK_H, PK_H, PK_R, PK_R},
    [C_NEIGH] = {2, 3, 2, PK_H, 4, PK_H, 2, PK_H},
    [C_LEAP] = {0, PK_H, 7, PK_H, 4, PK_H, 2, PK_H},
    [C_DADA] = {2, PK_H, 2, PK_H, 4, PK_H, PK_H, PK_H},
    [C_CAD] = {2, PK_H, 1, PK_H, 0, PK_H, PK_R, PK_R},
    [C_PICK8] = {0, PK_H, 2, PK_H, 4, PK_H, 6, PK_H},     /* the intros' pickup over F7: F A C E-flat */
    [C_PICK16] = {0, 1, 2, 3, 4, 5, 6, 7},                /* .. the solo's: the scale up from F */
};
/* four-bar phrases, and the tune: the order the phrases come in */
static const uint8_t PK_PHRASE[6][4] = {
    {C_ARP_UP, C_BOUNCE, C_TURN, C_HOLD},
    {C_ARP_UP, C_BOUNCE, C_NEIGH, C_CAD},
    {C_LONG, C_DADA, C_LEAP, C_RUN_DN},
    {C_ARP_DN, C_NEIGH, C_RUN_UP, C_HOLD},
    {C_BOUNCE, C_BOUNCE, C_TURN, C_CAD},
    {C_LEAP, C_ARP_DN, C_DADA, C_RUN_DN},
};
static const uint8_t PK_TUNE[8] = {0, 1, 2, 3, 4, 1, 5, 3};

/* intros: the chord of each bar, the style; outros: the chord of each bar, the melody's cells, the ending */
enum { IN_VAMP, IN_STAB, IN_TUBA };
enum { END_TADA, END_HOLD, END_HITS };
static const struct { int8_t chord[PK_INTRO_BARS]; uint8_t style; } PK_INTROS[PK_NINTRO] = {
    {{CH_F, CH_F}, IN_VAMP},              /* the band vamps on F7, the melody picks up into the tune */
    {{CH_BB, CH_F}, IN_STAB},             /* two hits on B-flat, the tuba walks down from F */
    {{CH_BB, CH_F}, IN_TUBA},             /* the tuba alone, then everyone */
};
static const struct { int8_t chord[PK_OUTRO_BARS]; uint8_t cell[PK_OUTRO_BARS]; uint8_t end, end_bar; } PK_OUTROS[PK_NOUTRO] = {
    {{CH_EB, CH_BB, CH_F, CH_BB}, {C_ARP_UP, C_BOUNCE, C_TURN, C_HOLD}, END_TADA, 3},    /* IV I V7 | ta - ta - DA */
    {{CH_F, CH_F, CH_BB, CH_BB}, {C_LONG, C_RUN_DN, C_HOLD, C_HOLD}, END_HOLD, 2},      /* V7 V7 | a long B-flat */
    {{CH_BB, CH_F, CH_F, CH_BB}, {C_LEAP, C_DADA, C_RUN_DN, C_HOLD}, END_HITS, 3},      /* I V7 V7 | BUM BUM */
};

/* ------------------------------------------------------------ the clock --- */
/* the chord on beat s of bar `bar` of the section */
static int32_t pk_chord_at(uint32_t bar)
{
    if (polka.sec == PK_INTRO)
        return PK_INTROS[polka.intro % PK_NINTRO].chord[bar < PK_INTRO_BARS ? bar : PK_INTRO_BARS - 1u];
    if (polka.sec == PK_OUTRO)
        return PK_OUTROS[polka.outro % PK_NOUTRO].chord[bar < PK_OUTRO_BARS ? bar : PK_OUTRO_BARS - 1u];
    return polka.chord_req < CH_F ? CH_F : polka.chord_req > CH_EB ? CH_EB : polka.chord_req;
}

/* the melody's cell in bar `bar` of the section; C_NCELL: none (the melody rests) */
static uint32_t pk_cell_at(uint32_t bar)
{
    if (polka.sec == PK_INTRO)
        return bar + 1u == PK_INTRO_BARS ? C_PICK8 : C_NCELL;
    if (polka.sec == PK_OUTRO)
        return PK_OUTROS[polka.outro % PK_NOUTRO].cell[bar < PK_OUTRO_BARS ? bar : PK_OUTRO_BARS - 1u];
    if (polka.sec == PK_SONG) {
        uint32_t b = polka.song_bars;
        return PK_PHRASE[PK_TUNE[(b / 4u) % 8u]][b % 4u];
    }
    return C_NCELL;
}

/* the melody's root for this beat: the octave of the chord's root that puts the beat's first note nearest the
 * last one, with the rest of the bar inside the clarinet's comfortable range (C4 .. C6) */
static void pk_mroot(uint32_t cell, uint32_t s)
{
    int32_t base = pk_root_deg(polka.chord), k, best = 0, bd = 1000;
    uint32_t j, first = PK_STEPS;
    int32_t lo = 99, hi = -99;
    if (cell >= C_NCELL)
        return;
    for (j = s; j < PK_STEPS; j++)
        if (PK_CELL[cell][j] < PK_H) {
            int32_t v = PK_CELL[cell][j];
            first = first < PK_STEPS ? first : j;
            lo = v < lo ? v : lo;
            hi = v > hi ? v : hi;
        }
    if (first >= PK_STEPS)
        return;
    for (k = -1; k <= 2; k++) {
        int32_t r = base + 7 * k, p = pk_pitch(r + PK_CELL[cell][first]), d = p - (int32_t)polka.last_mel;
        d = d < 0 ? -d : d;
        if (pk_pitch(r + lo) < 60 || pk_pitch(r + hi) > 84)
            d += 100;                                  /* the whole beat inside C4 .. C6 */
        if (d < bd) {
            bd = d;
            best = r;
        }
    }
    polka.mroot = (int8_t)best;
}

static void polka_clock(uint32_t top)
{
    uint32_t cell;
    if (top) {                                         /* PLAY: the intro's first step */
        polka.bar = 0;
        polka.s = 0;
        polka.song_bars = 0;
        polka.last_mel = 70;
    } else if (++polka.s >= PK_STEPS) {
        polka.s = 0;
        polka.bar++;
        if (polka.sec == PK_SONG)
            polka.song_bars++;
        if (polka.sec == PK_INTRO && polka.bar >= PK_INTRO_BARS) {
            polka.sec = polka.outro_req ? PK_OUTRO : PK_SONG;
            polka.bar = 0;
            polka.outro_req = 0;
        } else if (polka.sec == PK_SONG && polka.outro_req) {
            polka.sec = PK_OUTRO;
            polka.bar = 0;
            polka.outro_req = 0;
        } else if (polka.sec == PK_OUTRO && polka.bar > PK_OUTRO_BARS) {
            polka.sec = PK_IDLE;                       /* the end (the last chord rang half a bar): the transport stops
                                                        * in the next block */
            transport_req = 2;
        }
    }
    if (!(polka.s & 3u)) {                             /* a beat: the chord (and the melody's register) latch */
        polka.chord = (int8_t)pk_chord_at(polka.bar);
        if (!polka.s)
            polka.chord_b1 = polka.chord;
        cell = pk_cell_at(polka.bar);
        pk_mroot(cell, polka.s);
    }
    cell = pk_cell_at(polka.bar);
    if (cell < C_NCELL && PK_CELL[cell][polka.s] < PK_H)
        polka.last_mel = (uint8_t)pk_pitch(polka.mroot + PK_CELL[cell][polka.s]);
}

/* ------------------------------------------------------------ the parts --- */
typedef struct { uint8_t n, note[3], time, vel; } pk_ev_t;

static void pk_note(pk_ev_t *e, int32_t p, uint32_t vel)
{
    if (e->n < 3u)
        e->note[e->n++] = (uint8_t)(p < 24 ? 24 : p > 96 ? 96 : p);
    e->time = ST_NOTE;
    e->vel = (uint8_t)vel;
}

/* the melody's degree on step s of the cell (PK_H / PK_R as they are); solo: a hold between two notes becomes a
 * passing or neighbour note (the clarinet's runs) */
static int32_t pk_mel(uint32_t cell, uint32_t s, int solo)
{
    int32_t v = PK_CELL[cell][s];
    if (solo && v == PK_H && (s & 1u) && s + 1u < PK_STEPS) {
        int32_t a = PK_CELL[cell][s - 1u], b = PK_CELL[cell][s + 1u];
        if (a < PK_H && b < PK_H) {
            int32_t d = b - a, m = (a + b) / 2;
            if (d >= -1 && d <= 1)
                return a + 1;                          /* a neighbour */
            if (d == 2 || d == -2 || d == 3 || d == -3)
                return d > 0 ? b - 1 : b + 1;          /* a passing note */
            return m + (m & 1);                        /* a leap: the chord tone between */
        }
    }
    return v;
}

/* a melody part: off is added to the melody's degree (0 the melody, -2 a third below, +2 a third above, -7 an
 * octave below); pair: a second note a third below (the accordion's solo) */
static void pk_melody(pk_ev_t *e, uint32_t cell, uint32_t s, int32_t off, int solo, int pair, uint32_t vel)
{
    int32_t v;
    if (cell >= C_NCELL) {
        e->time = ST_REST;
        return;
    }
    v = pk_mel(cell, s, solo);
    if (v == PK_H) {
        e->time = ST_TIE;
        return;
    }
    if (v == PK_R) {
        e->time = ST_REST;
        return;
    }
    pk_note(e, pk_pitch(polka.mroot + v + off), vel);
    if (pair)
        pk_note(e, pk_pitch(polka.mroot + v + off - 2), vel);
}

/* the chord tone of the melody's register nearest the last melody note (the clarinet's long tones, the endings) */
static int32_t pk_chord_tone(int32_t c, int32_t which, int32_t near)
{
    int32_t r = pk_root_deg(c) + which, k, best = pk_pitch(r + 7), bd = 1000;
    for (k = -1; k <= 2; k++) {
        int32_t p = pk_pitch(r + 7 * k), d = p > near ? p - near : near - p;
        if (d < bd) {
            bd = d;
            best = p;
        }
    }
    return best;
}

/* the oom-pah: the accordion's or the horn's chord on the offbeats (steps 2 and 6) */
static void pk_pah(pk_ev_t *e, uint32_t inst, int32_t c, uint32_t s)
{
    uint32_t k;
    if ((s & 3u) != 2u) {
        e->time = ST_REST;
        return;
    }
    if (inst == PK_ACC)
        for (k = 0; k < 3u; k++)
            pk_note(e, PK_TRIAD[c + 1][k], 84);
    else
        pk_note(e, PK_HORN_PAH[c + 1], 80);
}

/* the tuba: 1 root and fifth on the beats; 2 .. and a run up into the next phrase; 3 walking eighths */
static void pk_tuba(pk_ev_t *e, uint32_t lvl, int32_t c, uint32_t s, uint32_t bar)
{
    int32_t r = PK_TUBA_ROOT[c + 1], f = pk_tuba_fifth(c);
    int phrase_end = polka.sec == PK_SONG && (polka.song_bars % 4u) == 3u;
    if (lvl >= 3u) {                                   /* eighths: R 3 5 3 / R 5 8 5 */
        static const int8_t W0[4] = {0, 4, 7, 4}, W1[4] = {0, 7, 12, 7};
        if (s & 1u) {
            e->time = ST_TIE;
            return;
        }
        if (phrase_end && s == 6u) {
            pk_note(e, r - 1, 92);                     /* a leading note back to the root */
            return;
        }
        pk_note(e, r + ((bar & 1u) ? W1 : W0)[s >> 1], s ? 90 : 112);
        if (e->note[0] > 50)
            e->note[0] = (uint8_t)(e->note[0] - 12);
        return;
    }
    if (lvl == 2u && phrase_end && s >= 4u) {          /* the third, then the fifth (or the leading note): a lift */
        if (s & 1u) {                                  /* into the next phrase */
            e->time = ST_TIE;
            return;
        }
        pk_note(e, s == 4u ? r + 4 : r + 7 <= 45 ? r + 7 : r - 1, 96);
        return;
    }
    if (s == 0u)
        pk_note(e, r, 112);
    else if (s == 4u)
        pk_note(e, f, 96);
    else
        e->time = s == 1u || s == 5u ? ST_TIE : ST_REST;
}

/* the endings' chord, as each instrument plays it */
static void pk_end_chord(pk_ev_t *e, uint32_t inst, uint32_t lvl, int32_t c, uint32_t vel)
{
    uint32_t k;
    switch (inst) {
    case PK_TUBA:
        pk_note(e, PK_TUBA_ROOT[c + 1], vel);
        break;
    case PK_HORN:
        pk_note(e, lvl >= 3u ? pk_chord_tone(c, 0, 58) : PK_HORN_PAH[c + 1], vel);
        break;
    case PK_ACC:
        for (k = 0; k < 3u; k++)
            pk_note(e, PK_TRIAD[c + 1][k] + (lvl >= 2u ? 12 : 0), vel);
        break;
    default:
        pk_note(e, pk_chord_tone(c, lvl == 1u ? 2 : lvl == 2u ? 2 : 0, lvl == 1u ? 66 : 72), vel);
        break;
    }
}

/* the step of instrument inst at step s of bar `bar` of the section, with the chord c */
static pk_ev_t polka_event(uint32_t inst, uint32_t bar, uint32_t s, int32_t c)
{
    pk_ev_t e = {0, {0, 0, 0}, ST_REST, 0};
    uint32_t lvl = polka.level[inst], cell;
    if (!lvl || polka.sec == PK_IDLE)
        return e;
    if (polka.sec == PK_OUTRO) {                       /* the ending bars */
        uint32_t o = polka.outro % PK_NOUTRO, eb = PK_OUTROS[o].end_bar;
        if (bar >= PK_OUTRO_BARS) {                    /* after the 4 bars: the last chord rings half a bar */
            e.time = s < 4u ? ST_TIE : ST_REST;
            return e;
        }
        if (bar >= eb) {
            switch (PK_OUTROS[o].end) {
            case END_TADA:                             /* ta (B-flat) . ta (F7) DA (B-flat) */
                if (s == 0u || s == 6u)
                    pk_end_chord(&e, inst, lvl, CH_BB, s ? 120 : 104);
                else if (s == 4u)
                    pk_end_chord(&e, inst, lvl, CH_F, 96);
                else
                    e.time = s == 1u || s == 7u ? ST_TIE : ST_REST;
                return e;
            case END_HOLD:                             /* one long B-flat to the end */
                if (bar == eb && s == 0u)
                    pk_end_chord(&e, inst, lvl, CH_BB, 112);
                else
                    e.time = bar > eb && s >= 6u ? ST_REST : ST_TIE;
                return e;
            default:                                   /* BUM . BUM */
                if (s == 0u || s == 4u)
                    pk_end_chord(&e, inst, lvl, CH_BB, s ? 124 : 116);
                else
                    e.time = s == 1u || s >= 5u ? ST_TIE : ST_REST;
                return e;
            }
        }
    }
    if (polka.sec == PK_INTRO) {
        uint32_t st = PK_INTROS[polka.intro % PK_NINTRO].style;
        if (st == IN_STAB && bar == 0u) {             /* two hits */
            if (s == 0u || s == 4u)
                pk_end_chord(&e, inst, lvl, c, s ? 110 : 116);
            else
                e.time = s == 1u || s == 5u ? ST_TIE : ST_REST;
            return e;
        }
        if (st == IN_STAB && inst == PK_TUBA) {        /* F E-flat D C, down into B-flat */
            static const uint8_t WALK[4] = {41, 39, 38, 36};
            if (s & 1u)
                e.time = ST_TIE;
            else
                pk_note(&e, WALK[s >> 1], 100);
            return e;
        }
        if (st == IN_TUBA && bar == 0u && inst != PK_TUBA)
            return e;                                  /* the tuba alone */
    }
    cell = pk_cell_at(bar);
    switch (inst) {
    case PK_CLAR:
        if (lvl == 1u) {                               /* long tones: the chord's third, held */
            if (s == 0u || (s == 4u && c != polka.chord_b1))
                pk_note(&e, pk_chord_tone(c, 2, 66), 76);
            else
                e.time = ST_TIE;
        } else
            pk_melody(&e, polka.sec == PK_INTRO && lvl >= 3u && cell == C_PICK8 ? C_PICK16 : cell, s,
                      lvl == 2u ? 2 : 0, lvl >= 3u, 0, 100);
        break;
    case PK_ACC:
        if (lvl == 1u)
            pk_pah(&e, PK_ACC, c, s);
        else
            pk_melody(&e, cell, s, lvl == 2u ? -2 : 0, 0, lvl >= 3u, 90);
        break;
    case PK_HORN:
        if (lvl == 1u)
            pk_pah(&e, PK_HORN, c, s);
        else
            pk_melody(&e, cell, s, lvl == 2u ? -9 : -7, 0, 0, 92);
        break;
    default:
        pk_tuba(&e, lvl, c, s, bar);
        break;
    }
    return e;
}

static void pk_write(step_t *st, const pk_ev_t *e)
{
    uint32_t k;
    memset(st, 0, sizeof *st);
    st->time = e->time;
    st->n = e->time == ST_NOTE ? e->n : 0u;
    for (k = 0; k < st->n; k++)
        st->note[k] = e->note[k];
    st->vel = e->vel;
}

/* seq.c seq_tick: step t->seq_idx of track t has just started (top: PLAY's first); write it, and the next one */
static __attribute__((noinline)) void polka_step(track_t *t, uint32_t top)
{
    uint32_t i = trk_index(t), len = t->p[P_SLEN] ? (uint32_t)t->p[P_SLEN] : 1u, nb, ns;
    pk_ev_t e;
    if (!i)
        polka_clock(top);
    nb = polka.bar;
    ns = polka.s + 1u;
    e = polka_event(i, polka.bar, polka.s, polka.chord);
    pk_write(&t->step[t->seq_idx % NSTEP], &e);
    if (ns >= PK_STEPS) {
        ns = 0;
        nb++;
    }
    e = polka_event(i, nb, ns, polka.chord);
    pk_write(&t->step[(t->seq_idx + 1u) % len % NSTEP], &e);
}

/* ------------------------------------------------------- the transport --- */
/* PLAY stopped: the next intro, from the top */
static void polka_start(void)
{
    polka.intro = (uint8_t)((polka.intro + 1u) % PK_NINTRO);
    polka.outro_req = 0;
    polka.sec = PK_INTRO;
    transport_req = 1;
}
/* PLAY while playing: the next outro from the next bar line */
static void polka_outro(void)
{
    if (polka.sec == PK_INTRO || polka.sec == PK_SONG) {
        if (!polka.outro_req)
            polka.outro = (uint8_t)((polka.outro + 1u) % PK_NOUTRO);
        polka.outro_req = 1;
    }
}
/* PLAY held: stop now */
static void polka_stop(void)
{
    polka.sec = PK_IDLE;
    polka.outro_req = 0;
    transport_req = 2;
}

/* ----------------------------------------------------------- the sounds --- */
/* an instrument's level: its gate (legato for the melody parts, short for the oom-pah) */
static void polka_set_level(uint32_t inst, uint32_t lvl)
{
    track_t *t = &trk[inst % NPART];
    lvl = lvl > 3u ? 3u : lvl;
    polka.level[inst % NPART] = (uint8_t)lvl;
    if (inst == PK_TUBA)
        t->p[P_SGATE] = 110;
    else
        t->p[P_SGATE] = (int16_t)(lvl >= 2u || (inst == PK_CLAR && lvl == 1u) ? 120 : 90);
}

/* track inst (an FM6 part already) becomes its instrument: the patch, the voice mode, the mix, the sequencer's LEN 8,
 * DIV 1/16, QUANTIZE ON; no ARP, no scale, no swing. Main loop (or before the audio starts) */
static void polka_voice(uint32_t inst)
{
    static const int8_t PAN[NPART] = {14, -18, 20, 0};
    static const int16_t LVL[NPART] = {100, 100, 110, 100};
    static const int16_t REV[NPART] = {30, 22, 22, 10};
    uint8_t v[FP_SIZE + 1u];
    track_t *t = &trk[inst % NPART];
    uint32_t k;
    inst %= NPART;
    fm6_unpack(FM6_POLKA[inst], v);
    fm6_set_patch(inst, v);
    for (k = 0; k < 7u; k++)
        t->p[P_E0 + k] = 0;                            /* FM6's macros neutral: the patch as it is */
    fm6_adopt(inst);                                   /* SLOT OWN */
    t->p[P_VOICE] = inst == PK_ACC ? V_POLY : V_MONO;
    t->p[P_GLIDE] = 0;
    t->p[P_LEVEL] = LVL[inst];
    t->p[P_PAN] = PAN[inst];
    t->p[P_DIST] = 0;
    t->p[P_CHOR] = inst == PK_ACC ? 18 : 0;
    t->p[P_DLY] = 0;
    t->p[P_REV] = REV[inst];
    t->p[P_AMODE] = 0;
    t->p[P_QUANT] = 0;
    t->p[P_TRANS] = 0;
    t->p[P_CHRD] = 0;
    t->p[P_SLEN] = PK_STEPS;
    t->p[P_SDIV] = 2;                                  /* 1/16 */
    t->p[P_SSWING] = 0;
    t->p[P_SQNT] = 1;
    t->p[P_SLCR] = 0;
    for (k = 0; k < NSTEP; k++) {
        memset(&t->step[k], 0, sizeof t->step[k]);
        t->step[k].time = ST_REST;
    }
    polka_set_level(inst, polka.level[inst]);
}

/* the band on: every track its instrument, the levels at their defaults, B-flat, 120 BPM */
static void polka_band(void)
{
    uint32_t i;
    for (i = 0; i < NPART; i++) {
        polka.level[i] = POLKA_LEVEL_DEF[i];
        polka_voice(i);
    }
    polka.chord_req = CH_BB;
    polka.chord = CH_BB;
    polka.sec = PK_IDLE;
    polka.last_mel = 70;
    polka.intro = PK_NINTRO - 1u;                      /* (the first PLAY: intro 1) */
    polka.outro = PK_NOUTRO - 1u;
    song.g[G_BPM] = 120;
    song.g[G_SWING] = 0;
    song.g[G_CLOCK] = 0;
    polka.on = 1;
}
