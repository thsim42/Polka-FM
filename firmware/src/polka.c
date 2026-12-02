/* SPDX-License-Identifier: GPL-3.0-only
 * Polka-FM: the automatic four-piece polka band (the sound side; the controls and the screen: polka_ui.c).
 *
 * The band: track 1 CLARINET (lead), track 2 ACCORDION, track 3 BARITONE horn, track 4 TUBA (bass), each an FM6
 * part with its own patch (tools/gen_fm6_patches.py POLKA: FM6_POLKA[]). Each instrument has a level 0..5 (its
 * knob): 0 silent, then five parts from simple to busy (POLKA_LEVEL_NAME). The music is 2/4: a bar is 8 sixteenth
 * steps, four eighth-note beats (beats 1 and 3 the "oom", 2 and 4 the "pah").
 *
 * Harmony: the key (polka.key: F, B-flat or E-flat; OCT- / OCT+ move it one step, B-flat always in the middle) and the
 * chord knob's five places, left to right: low IV, low V(7), I, high IV, high V(7) (in B-flat: low E-flat, low F7,
 * B-flat, high E-flat, high F7). The place is also the register: to the right the tuba and the baritone play higher,
 * the accordion's chords lower (the other way), to the left the reverse.
 *
 * Chord and key changes land on the next bar line. One asked for before beat 3 (step 4) is prepared on beats 3 and 4
 * (a walk-up in the tuba, the melody leading into the new chord, the offbeat chord of beat 4 already the new one);
 * one asked for before beat 4 (step 6) on beat 4 only; one asked for during beat 4 just lands (polka_clock).
 *
 * How it plays: Felucca's own sequencer runs (every track LEN 8, DIV 1/16, QUANTIZE ON), and each time a step starts
 * seq_tick calls polka_step, which writes that step (and the next one, which the sequencer looks at for a TIE) from
 * the band's state just before the sequencer reads it: a level change sounds on the next step, and nothing waits for
 * the main loop. Track 1's call also runs the band's clock (polka_clock); the four tracks step in the same block,
 * track 1 first (seq.c events_block).
 *
 * Sections: IDLE (stopped) -> INTRO (2 bars, polka_start) -> SONG -> OUTRO (4 bars from the next bar line after
 * polka_outro, ending on the key's I chord, then half a bar for it to ring) -> stop. Intros and outros take turns.
 *
 * Voices (8 for all four parts, core.h NVOICE): clarinet, baritone and tuba are MONO (one voice each); the accordion
 * plays at most 3 notes: 6 at most, the release tails in the 2 left. polka.on is 0 until polka_ui.c turns the band
 * on: the host tests and Felucca's own sequencer behave as before. */

enum { PK_CLAR, PK_ACC, PK_HORN, PK_TUBA };
enum { PK_IDLE, PK_INTRO, PK_SONG, PK_OUTRO };
enum { FN_V = -1, FN_I = 0, FN_IV = 1 };      /* chord functions */
#define PK_STEPS 8u                       /* one 2/4 bar of sixteenths */
#define PK_LEVELS 5u                      /* levels 1..5 (0 silent) */
#define PK_INTRO_BARS 2u
#define PK_OUTRO_BARS 4u
#define PK_NINTRO 3u
#define PK_NOUTRO 3u
#define PK_H 100                          /* a cell's hold (TIE) */
#define PK_R 101                          /* a cell's rest */

typedef struct { int8_t key, fn, reg; } pk_hx_t;   /* key -1 F, 0 B-flat, +1 E-flat; the chord's function; register -2..2 */

static struct {
    volatile uint8_t on;                  /* the band drives the sequencer (polka_ui.c) */
    volatile uint8_t level[NPART];        /* 0..5 each, by instrument (PK_CLAR ..) */
    volatile int8_t req_pos;              /* the chord knob's place, -2..2 (polka_ui.c: once the knob rests) */
    volatile int8_t req_key;              /* the key asked for, -1..1 (OCT- / OCT+) */
    volatile uint8_t sec;                 /* PK_IDLE .. PK_OUTRO */
    volatile uint8_t outro_req;           /* PLAY pressed while playing: the outro from the next bar line */
    volatile uint8_t intro, outro;        /* the intro / outro playing (they take turns) */
    volatile uint8_t bar, s;              /* the bar of the section, the step of the bar (0..7) */
    volatile uint8_t flash[NPART];        /* +1 each time the instrument starts a note (the screen's flashes) */
    volatile int8_t pos, key;             /* the chord place and the key sounding */
    pk_hx_t cur;                          /* the harmony of this bar */
    pk_hx_t tgt;                          /* .. of the next bar, while a change is prepared */
    uint8_t trans;                        /* the change prepared: 2 on beats 3 and 4, 1 on beat 4, 0 none */
    int8_t lead_t, lead_dir;              /* the melody's way in: the new chord's root (a degree), from below (-1) or above */
    int8_t mroot;                         /* the melody's root: a degree of the key (0 = its tonic around B-flat 3) */
    uint8_t last_mel;                     /* the melody's last note (MIDI), for the register of the next bar */
    uint16_t song_bars;                   /* bars of SONG played (the tune's place) */
} polka;

static const char *const POLKA_NAME[NPART] = {"CLARINET", "ACCORDION", "BARITONE", "TUBA"};
static const char *const POLKA_LEVEL_NAME[NPART][PK_LEVELS + 1u] = {
    {"OFF", "LONG TONES", "HARMONY", "SOLO", "SOLO + RUNS", "HOT SOLO"},
    {"OFF", "HELD CHORDS", "OOM-PAH", "BASS + CHORDS", "2ND VOICE", "SOLO"},
    {"OFF", "LONG TONES", "OOM-PAH", "OOM-PAH + FILLS", "2ND VOICE", "MELODY"},
    {"OFF", "ON THE ONE", "ROOT + FIFTH", "+ PHRASE LIFTS", "+ PICKUPS", "WALKING"},
};
static const uint8_t POLKA_LEVEL_DEF[NPART] = {3, 2, 2, 2};
/* chord names by key (F, B-flat, E-flat) and function (V, I, IV) */
static const char *const POLKA_CHORD_NAME[3][3] = {{"C7", "F", "Bb"}, {"F7", "Bb", "Eb"}, {"Bb7", "Eb", "Ab"}};
static const char *const POLKA_KEY_NAME[3] = {"F", "Bb", "Eb"};
static const int8_t PK_POS_FN[5] = {FN_IV, FN_V, FN_I, FN_IV, FN_V};

/* ---------------------------------------------------------------- pitch --- */
/* the key's major scale by degree: 0 = its tonic near B-flat 3 (B-flat 58; F 53, E-flat 63), 7 an octave up */
static const uint8_t PK_SCALE[7] = {0, 2, 4, 5, 7, 9, 11};
static int32_t pk_pitch(const pk_hx_t *h, int32_t d)
{
    int32_t o = d >= 0 ? d / 7 : -((6 - d) / 7);
    return 58 + 5 * h->key + 12 * o + PK_SCALE[d - 7 * o];
}
/* the chord's root as a degree (V is built on the 5th degree: its diatonic thirds are the dominant seventh) */
static int32_t pk_root_deg(int32_t fn) { return fn == FN_V ? 4 : fn == FN_IV ? 3 : 0; }
/* the degree of chord tone `which` (0 root, 2 third, 4 fifth, 6 seventh) nearest MIDI note `near` */
static int32_t pk_tone_deg(const pk_hx_t *h, int32_t which, int32_t near)
{
    int32_t r = pk_root_deg(h->fn) + which, k, best = r, bd = 1000;
    for (k = -5; k <= 4; k++) {
        int32_t p = pk_pitch(h, r + 7 * k), d = p > near ? p - near : near - p;
        if (d < bd) {
            bd = d;
            best = r + 7 * k;
        }
    }
    return best;
}
static int32_t pk_tone(const pk_hx_t *h, int32_t which, int32_t near) { return pk_pitch(h, pk_tone_deg(h, which, near)); }
/* the lowest pitch of chord tone `which` above p */
static int32_t pk_tone_above(const pk_hx_t *h, int32_t which, int32_t p)
{
    int32_t d = pk_tone_deg(h, which, p);
    while (pk_pitch(h, d) <= p)
        d += 7;
    while (pk_pitch(h, d - 7) > p)
        d -= 7;
    return pk_pitch(h, d);
}

/* the registers the chord knob moves: the tuba and the baritone up to the right, the accordion down */
static int32_t pk_tuba_centre(const pk_hx_t *h) { return 38 + 3 * h->reg; }
static int32_t pk_horn_centre(const pk_hx_t *h) { return 53 + 3 * h->reg; }
static int32_t pk_acc_centre(const pk_hx_t *h) { return 63 - 2 * h->reg; }

/* the tuba's root (a degree) */
static int32_t pk_tuba_root(const pk_hx_t *h) { return pk_tone_deg(h, 0, pk_tuba_centre(h)); }
/* the accordion's chord: the voicing (inversion) whose middle is nearest its register */
static void pk_triad(const pk_hx_t *h, int32_t *n)
{
    static const int8_t I[3] = {0, 2, 4}, V7[3] = {2, 4, 6};   /* the V: 3rd 5th 7th (A C E-flat in B-flat) */
    const int8_t *t = h->fn == FN_V ? V7 : I;
    int32_t c = pk_acc_centre(h), j, bd = 1000;
    for (j = 0; j < 3; j++) {
        int32_t a = pk_tone(h, t[j], c - 4), b = pk_tone_above(h, t[(j + 1) % 3], a);
        int32_t e = pk_tone_above(h, t[(j + 2) % 3], b), d = (a + b + e) / 3 - c;
        d = d < 0 ? -d : d;
        if (d < bd) {
            bd = d;
            n[0] = a;
            n[1] = b;
            n[2] = e;
        }
    }
}
/* the baritone's offbeat note: the chord's third or fifth, whichever is nearer its register */
static int32_t pk_horn_pah(const pk_hx_t *h)
{
    int32_t c = pk_horn_centre(h), a = pk_tone(h, 2, c), b = pk_tone(h, 4, c);
    return (a > c ? a - c : c - a) <= (b > c ? b - c : c - b) ? a : b;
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
    [C_PICK8] = {0, PK_H, 2, PK_H, 4, PK_H, 6, PK_H},     /* the intros' pickup over the V7 */
    [C_PICK16] = {0, 1, 2, 3, 4, 5, 6, 7},                /* .. the solo's: the scale up */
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
static const struct { int8_t fn[PK_INTRO_BARS]; uint8_t style; } PK_INTROS[PK_NINTRO] = {
    {{FN_V, FN_V}, IN_VAMP},              /* the band vamps on the V7, the melody picks up into the tune */
    {{FN_I, FN_V}, IN_STAB},              /* two hits on the I, the tuba walks down from the V */
    {{FN_I, FN_V}, IN_TUBA},              /* the tuba alone, then everyone */
};
static const struct { int8_t fn[PK_OUTRO_BARS]; uint8_t cell[PK_OUTRO_BARS]; uint8_t end, end_bar; } PK_OUTROS[PK_NOUTRO] = {
    {{FN_IV, FN_I, FN_V, FN_I}, {C_ARP_UP, C_BOUNCE, C_TURN, C_HOLD}, END_TADA, 3},    /* IV I V7 | ta - ta - DA */
    {{FN_V, FN_V, FN_I, FN_I}, {C_LONG, C_RUN_DN, C_HOLD, C_HOLD}, END_HOLD, 2},      /* V7 V7 | a long I */
    {{FN_I, FN_V, FN_V, FN_I}, {C_LEAP, C_DADA, C_RUN_DN, C_HOLD}, END_HITS, 3},      /* I V7 V7 | BUM BUM */
};
static int32_t pk_fn_pos(int32_t fn) { return fn == FN_V ? -1 : fn == FN_IV ? 1 : 0; }

/* ------------------------------------------------------------ the clock --- */
/* the harmony of bar `bar` of the section */
static pk_hx_t pk_hx_at(uint32_t bar)
{
    pk_hx_t h;
    int32_t fn;
    h.key = polka.key;
    if (polka.sec == PK_INTRO || polka.sec == PK_OUTRO) {
        fn = polka.sec == PK_INTRO ? PK_INTROS[polka.intro % PK_NINTRO].fn[bar < PK_INTRO_BARS ? bar : PK_INTRO_BARS - 1u]
                                   : PK_OUTROS[polka.outro % PK_NOUTRO].fn[bar < PK_OUTRO_BARS ? bar : PK_OUTRO_BARS - 1u];
        h.fn = (int8_t)fn;
        h.reg = (int8_t)pk_fn_pos(fn);
    } else {
        h.fn = PK_POS_FN[(polka.pos + 2) % 5];
        h.reg = polka.pos;
    }
    return h;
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

/* the melody's root for this bar: the octave of the chord's root that puts the bar's first note nearest the last
 * one, with the whole bar inside the clarinet's comfortable range (C4 .. C6) */
static void pk_mroot(uint32_t cell)
{
    int32_t base = pk_root_deg(polka.cur.fn), k, best = base, bd = 1000, lo = 99, hi = -99;
    uint32_t j, first = PK_STEPS;
    if (cell >= C_NCELL)
        return;
    for (j = 0; j < PK_STEPS; j++)
        if (PK_CELL[cell][j] < PK_H) {
            int32_t v = PK_CELL[cell][j];
            first = first < PK_STEPS ? first : j;
            lo = v < lo ? v : lo;
            hi = v > hi ? v : hi;
        }
    if (first >= PK_STEPS)
        return;
    for (k = -2; k <= 2; k++) {
        int32_t r = base + 7 * k, p = pk_pitch(&polka.cur, r + PK_CELL[cell][first]), d = p - (int32_t)polka.last_mel;
        d = d < 0 ? -d : d;
        if (pk_pitch(&polka.cur, r + lo) < 60 || pk_pitch(&polka.cur, r + hi) > 84)
            d += 100;
        if (d < bd) {
            bd = d;
            best = r;
        }
    }
    polka.mroot = (int8_t)best;
}

/* a change asked for: prepare it on the rest of this bar (from beat 3 or beat 4): the new harmony, and where the
 * melody goes in (the new chord's root nearest the last note, from below when it is higher) */
static void pk_prepare(uint32_t beats)
{
    int32_t t;
    polka.trans = (uint8_t)beats;
    polka.tgt.key = polka.req_key;
    polka.tgt.fn = PK_POS_FN[(polka.req_pos + 2) % 5];
    polka.tgt.reg = polka.req_pos;
    t = pk_tone_deg(&polka.tgt, 0, polka.last_mel);
    if (pk_pitch(&polka.tgt, t) < 62)
        t += 7;
    if (pk_pitch(&polka.tgt, t) > 82)
        t -= 7;
    polka.lead_t = (int8_t)t;
    polka.lead_dir = (int8_t)(pk_pitch(&polka.tgt, t) >= (int32_t)polka.last_mel ? -1 : 1);
}

static int32_t pk_mel_pitch_now(void);

static void polka_clock(uint32_t top)
{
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
    if (!polka.s) {                                    /* a bar line: what was asked for lands */
        polka.trans = 0;
        polka.key = polka.req_key;
        polka.pos = polka.req_pos;
        polka.cur = pk_hx_at(polka.bar);
        pk_mroot(pk_cell_at(polka.bar));
    } else if ((polka.s == 4u || polka.s == 6u) && !polka.trans && polka.sec == PK_SONG &&
               (polka.req_pos != polka.pos || polka.req_key != polka.key)) {
        pk_prepare(polka.s == 4u ? 2u : 1u);           /* asked for before beat 3: beats 3 and 4; before beat 4: beat 4 */
    }
    {
        int32_t p = pk_mel_pitch_now();
        if (p)
            polka.last_mel = (uint8_t)p;
    }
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

/* step s lies in the prepared change (beats 3 and 4, or 4): its index there (0..), else -1 */
static int32_t pk_in_trans(uint32_t s)
{
    uint32_t from = polka.trans == 2u ? 4u : polka.trans == 1u ? 6u : PK_STEPS;
    return s >= from && s < PK_STEPS ? (int32_t)(s - from) : -1;
}
/* the harmony step s plays: the new one on beat 4 of a change (the offbeat chords anticipate it) */
static const pk_hx_t *pk_hx_for(uint32_t s) { return polka.trans && s >= 6u ? &polka.tgt : &polka.cur; }

/* the melody's degree on step s of the cell (PK_H / PK_R as they are). fill 1: a hold between two notes becomes a
 * passing or neighbour note (the clarinet's runs); fill 2: a held note also turns to its upper neighbour */
static int32_t pk_mel(uint32_t cell, uint32_t s, uint32_t fill)
{
    int32_t v = PK_CELL[cell][s];
    if (fill && v == PK_H && s) {
        int32_t a = PK_CELL[cell][s - 1u], b = s + 1u < PK_STEPS ? PK_CELL[cell][s + 1u] : PK_H;
        if (a < PK_H && b < PK_H) {
            int32_t d = b - a, m = (a + b) / 2;
            if (d >= -1 && d <= 1)
                return a + 1;                          /* a neighbour */
            if (d == 2 || d == -2 || d == 3 || d == -3)
                return d > 0 ? b - 1 : b + 1;          /* a passing note */
            return m + (m & 1);                        /* a leap: the chord tone between */
        }
        if (fill >= 2u && a < PK_H && (s & 1u))
            return a + 1;                              /* a held note: its upper neighbour */
    }
    return v;
}

/* the melody's way into a prepared change, on step j of it: eighths (two, or one), or with fill sixteenths */
static int32_t pk_lead(uint32_t j, uint32_t fill)
{
    uint32_t n = polka.trans == 2u ? 4u : 2u;         /* sixteenths in the change */
    if (fill)
        return polka.lead_t + polka.lead_dir * (int32_t)(n - j);
    if (j & 1u)
        return PK_H;
    return polka.lead_t + polka.lead_dir * (int32_t)((n - j) / 2u);
}

/* the melody line's note on step s of this bar (0: none / held), for the register of the next bar */
static int32_t pk_mel_pitch_now(void)
{
    uint32_t cell = pk_cell_at(polka.bar);
    int32_t j = pk_in_trans(polka.s), v;
    if (j >= 0) {
        v = pk_lead((uint32_t)j, 0);
        return v < PK_H ? pk_pitch(&polka.tgt, v) : 0;
    }
    if (cell >= C_NCELL || PK_CELL[cell][polka.s] >= PK_H)
        return 0;
    return pk_pitch(&polka.cur, polka.mroot + PK_CELL[cell][polka.s]);
}

/* a melody part: off is added to the melody's degree (0 the melody, -2 a third below, +2 a third above, -7 an
 * octave below); pair: a second note a third below (the accordion's solo); fill: the runs (pk_mel) */
static void pk_melody(pk_ev_t *e, uint32_t cell, uint32_t s, int32_t off, uint32_t fill, int pair, uint32_t vel)
{
    const pk_hx_t *h = &polka.cur;
    int32_t v, j = pk_in_trans(s), p;
    if (j >= 0) {                                      /* leading into the next chord */
        v = pk_lead((uint32_t)j, fill);
        h = &polka.tgt;
        v = v < PK_H ? v - polka.mroot : v;            /* (pk_lead's degrees are absolute) */
    } else if (cell >= C_NCELL) {
        e->time = ST_REST;
        return;
    } else
        v = pk_mel(cell, s, fill);
    if (v == PK_H) {
        e->time = ST_TIE;
        return;
    }
    if (v == PK_R) {
        e->time = ST_REST;
        return;
    }
    p = pk_pitch(h, polka.mroot + v + off);
    while (p > 89)
        p -= 12;
    pk_note(e, p, vel);
    if (pair)
        pk_note(e, pk_pitch(h, polka.mroot + v + off - 2), vel);
}

/* the start of a long tone: on the bar line, or the new harmony at the start of a prepared change */
static int pk_long_start(uint32_t s) { return s == 0u || pk_in_trans(s) == 0; }

/* the clarinet: 1 long tones, 2 a third above the tune, 3 the tune with runs, 4 more runs, 5 a hot solo (every
 * other phrase an octave up) */
static void pk_clar(pk_ev_t *e, uint32_t lvl, uint32_t cell, uint32_t s)
{
    if (lvl == 1u) {
        if (pk_long_start(s))
            pk_note(e, pk_tone(pk_hx_for(s >= 4u ? 7u : s), 2, 66), 76);
        else
            e->time = ST_TIE;
        return;
    }
    if (polka.sec == PK_INTRO && lvl >= 3u && cell == C_PICK8)
        cell = C_PICK16;
    pk_melody(e, cell, s, lvl == 2u ? 2 : lvl == 5u && polka.sec == PK_SONG && (polka.song_bars / 4u) & 1u ? 7 : 0,
              lvl >= 4u ? 2u : lvl == 3u ? 1u : 0u, 0, lvl >= 4u ? 104 : 100);
}

/* the accordion: 1 held chords, 2 oom-pah (chords on beats 2 and 4), 3 bass notes on 1 and 3 with the chords,
 * 4 a third below the tune, 5 the tune in thirds */
static void pk_acc(pk_ev_t *e, uint32_t lvl, uint32_t cell, uint32_t s)
{
    int32_t t[3];
    uint32_t k;
    if (lvl >= 4u) {
        pk_melody(e, cell, s, lvl == 4u ? -2 : 0, 0, lvl == 5u, 90);
        return;
    }
    if (lvl == 1u) {
        if (pk_long_start(s)) {
            pk_triad(pk_hx_for(s >= 4u ? 7u : s), t);
            for (k = 0; k < 3u; k++)
                pk_note(e, t[k], 72);
        } else
            e->time = ST_TIE;
        return;
    }
    if ((s & 3u) == 2u) {                              /* pah */
        pk_triad(pk_hx_for(s), t);
        for (k = 0; k < 3u; k++)
            pk_note(e, t[k], 84);
    } else if (lvl == 3u && !(s & 3u)) {               /* the left hand's bass: root, then fifth */
        const pk_hx_t *h = pk_hx_for(s);
        pk_triad(h, t);
        pk_note(e, pk_tone(h, s ? 4 : 0, t[0] - 7), 80);
    } else
        e->time = ST_REST;
}

/* the baritone: 1 long tones, 2 oom-pah, 3 oom-pah with a pickup, 4 a tenth below the tune, 5 the tune an octave
 * down */
static void pk_horn(pk_ev_t *e, uint32_t lvl, uint32_t cell, uint32_t s)
{
    if (lvl >= 4u) {
        pk_melody(e, cell, s, lvl == 4u ? -9 : -7, 0, 0, 92);
        return;
    }
    if (lvl == 1u) {
        if (pk_long_start(s))
            pk_note(e, pk_horn_pah(pk_hx_for(s >= 4u ? 7u : s)), 76);
        else
            e->time = ST_TIE;
        return;
    }
    if ((s & 3u) == 2u)
        pk_note(e, pk_horn_pah(pk_hx_for(s)), 80);
    else if (lvl == 3u && s == 7u && !polka.trans)
        pk_note(e, pk_horn_pah(&polka.cur) - 2, 70);   /* a pickup into the next "pah" */
    else
        e->time = ST_REST;
}

/* the tuba: 1 the root on the one, 2 root and fifth on beats 1 and 3, 3 .. and a lift into each phrase, 4 .. and a
 * pickup on every beat 4, 5 walking eighths. From 2 up, a prepared change walks into the new root */
static void pk_tuba(pk_ev_t *e, uint32_t lvl, uint32_t s, uint32_t bar)
{
    const pk_hx_t *h = &polka.cur;
    int32_t rd = pk_tuba_root(h), r = pk_pitch(h, rd), f, j = pk_in_trans(s);
    int phrase_end = polka.sec == PK_SONG && (polka.song_bars % 4u) == 3u;
    f = pk_tone(h, 4, r <= 37 ? r + 7 : r - 5);
    if (lvl >= 2u && j >= 0) {                         /* the walk into the new root */
        int32_t td = pk_tuba_root(&polka.tgt), dir = pk_pitch(&polka.tgt, td) >= r ? -1 : 1;
        if (s & 1u)
            e->time = ST_TIE;
        else if (polka.trans == 2u)
            pk_note(e, pk_pitch(&polka.tgt, td + dir * (j ? 1 : 2)), 100);
        else
            pk_note(e, pk_pitch(&polka.tgt, td) + dir, 100);   /* one beat: the semitone next to it */
        return;
    }
    if (lvl >= 5u) {                                   /* eighths: R 3 5 3 / R 5 8 5 */
        static const int8_t W0[4] = {0, 2, 4, 2}, W1[4] = {0, 4, 7, 4};
        if (s & 1u) {
            e->time = ST_TIE;
            return;
        }
        if (phrase_end && s == 6u) {
            pk_note(e, pk_pitch(h, rd - 1), 92);       /* the step below the root, back into it */
            return;
        }
        pk_note(e, pk_pitch(h, rd + ((bar & 1u) ? W1 : W0)[s >> 1]), s ? 90 : 112);
        return;
    }
    if (lvl >= 3u && phrase_end && s >= 4u) {          /* the third, then the fifth: a lift into the next phrase */
        if (s & 1u)
            e->time = ST_TIE;
        else
            pk_note(e, pk_pitch(h, rd + (s == 4u ? 2 : 4)), 96);
        return;
    }
    if (s == 0u)
        pk_note(e, r, 112);
    else if (s == 4u && lvl >= 2u)
        pk_note(e, f, 96);
    else if (s == 6u && lvl >= 4u)
        pk_note(e, pk_pitch(h, rd + 2), 84);           /* oom-pa-oom-ba: the third on beat 4 */
    else
        e->time = s == 1u || s == 5u || (lvl == 1u && s == 2u) ? ST_TIE : ST_REST;
}

/* the endings' chord, as each instrument plays it */
static void pk_end_chord(pk_ev_t *e, uint32_t ins, uint32_t lvl, int32_t fn, uint32_t vel)
{
    pk_hx_t h;
    int32_t t[3];
    uint32_t k;
    h.key = polka.key;
    h.fn = (int8_t)fn;
    h.reg = 0;
    switch (ins) {
    case PK_TUBA:
        pk_note(e, pk_pitch(&h, pk_tuba_root(&h)), vel);
        break;
    case PK_HORN:
        pk_note(e, lvl >= 4u ? pk_tone(&h, 0, 58) : pk_horn_pah(&h), vel);
        break;
    case PK_ACC:
        pk_triad(&h, t);
        for (k = 0; k < 3u; k++)
            pk_note(e, t[k] + (lvl >= 4u ? 12 : 0), vel);
        break;
    default:
        pk_note(e, pk_tone(&h, lvl <= 2u ? 2 : 0, lvl == 1u ? 66 : 72), vel);
        break;
    }
}

/* the step of instrument ins at step s of bar `bar` of the section */
static pk_ev_t polka_event(uint32_t ins, uint32_t bar, uint32_t s)
{
    pk_ev_t e = {0, {0, 0, 0}, ST_REST, 0};
    uint32_t lvl = polka.level[ins], cell;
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
            case END_TADA:                             /* ta (I) . ta (V7) DA (I) */
                if (s == 0u || s == 6u)
                    pk_end_chord(&e, ins, lvl, FN_I, s ? 120 : 104);
                else if (s == 4u)
                    pk_end_chord(&e, ins, lvl, FN_V, 96);
                else
                    e.time = s == 1u || s == 7u ? ST_TIE : ST_REST;
                return e;
            case END_HOLD:                             /* one long I to the end */
                if (bar == eb && s == 0u)
                    pk_end_chord(&e, ins, lvl, FN_I, 112);
                else
                    e.time = bar > eb && s >= 6u ? ST_REST : ST_TIE;
                return e;
            default:                                   /* BUM . BUM */
                if (s == 0u || s == 4u)
                    pk_end_chord(&e, ins, lvl, FN_I, s ? 124 : 116);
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
                pk_end_chord(&e, ins, lvl, polka.cur.fn, s ? 110 : 116);
            else
                e.time = s == 1u || s == 5u ? ST_TIE : ST_REST;
            return e;
        }
        if (st == IN_STAB && ins == PK_TUBA) {        /* down the scale from the V into the I */
            pk_hx_t i = {polka.key, FN_I, 0};
            int32_t rd = pk_tuba_root(&i);
            if (s & 1u)
                e.time = ST_TIE;
            else
                pk_note(&e, pk_pitch(&i, rd + 4 - (int32_t)(s >> 1)), 100);
            return e;
        }
        if (st == IN_TUBA && bar == 0u && ins != PK_TUBA)
            return e;                                  /* the tuba alone */
    }
    cell = pk_cell_at(bar);
    switch (ins) {
    case PK_CLAR:
        pk_clar(&e, lvl, cell, s);
        break;
    case PK_ACC:
        pk_acc(&e, lvl, cell, s);
        break;
    case PK_HORN:
        pk_horn(&e, lvl, cell, s);
        break;
    default:
        pk_tuba(&e, lvl, s, bar);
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
    e = polka_event(i, polka.bar, polka.s);
    pk_write(&t->step[t->seq_idx % NSTEP], &e);
    if (e.time == ST_NOTE)
        polka.flash[i]++;
    nb = polka.bar;
    ns = polka.s + 1u;
    if (ns >= PK_STEPS) {                              /* (the next bar's first step: as this bar sees it) */
        ns = 0;
        nb++;
    }
    e = polka_event(i, nb, ns);
    pk_write(&t->step[(t->seq_idx + 1u) % len % NSTEP], &e);
}

/* ------------------------------------------------------- the transport --- */
/* PLAY stopped: the next intro, from the top */
static void polka_start(void)
{
    polka.intro = (uint8_t)((polka.intro + 1u) % PK_NINTRO);
    polka.outro_req = 0;
    polka.trans = 0;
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
/* an instrument's level: its gate (legato for the tunes and the long tones, short for the oom-pah) */
static void polka_set_level(uint32_t ins, uint32_t lvl)
{
    track_t *t = &trk[ins % NPART];
    int legato;
    ins %= NPART;
    lvl = lvl > PK_LEVELS ? PK_LEVELS : lvl;
    polka.level[ins] = (uint8_t)lvl;
    legato = ins == PK_CLAR || lvl == 1u || lvl >= 4u;
    t->p[P_SGATE] = (int16_t)(ins == PK_TUBA ? 110 : legato ? 120 : 90);
}

/* track ins (an FM6 part already) becomes its instrument: the patch, the voice mode, the mix, the sequencer's LEN 8,
 * DIV 1/16, QUANTIZE ON; no ARP, no scale, no swing. Main loop (or before the audio starts) */
static void polka_voice(uint32_t ins)
{
    static const int8_t PAN[NPART] = {14, -18, 20, 0};
    static const int16_t LVL[NPART] = {100, 100, 110, 100};
    static const int16_t REV[NPART] = {30, 22, 22, 10};
    uint8_t v[FP_SIZE + 1u];
    track_t *t = &trk[ins % NPART];
    uint32_t k;
    ins %= NPART;
    fm6_unpack(FM6_POLKA[ins], v);
    fm6_set_patch(ins, v);
    for (k = 0; k < 7u; k++)
        t->p[P_E0 + k] = 0;                            /* FM6's macros neutral: the patch as it is */
    fm6_adopt(ins);                                   /* SLOT OWN */
    t->p[P_VOICE] = ins == PK_ACC ? V_POLY : V_MONO;
    t->p[P_GLIDE] = 0;
    t->p[P_LEVEL] = LVL[ins];
    t->p[P_PAN] = PAN[ins];
    t->p[P_DIST] = 0;
    t->p[P_CHOR] = ins == PK_ACC ? 18 : 0;
    t->p[P_DLY] = 0;
    t->p[P_REV] = REV[ins];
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
    polka_set_level(ins, polka.level[ins]);
}

/* the band on: every track its instrument, the levels at their defaults, B-flat, 120 BPM */
static void polka_band(void)
{
    uint32_t i;
    for (i = 0; i < NPART; i++) {
        polka.level[i] = POLKA_LEVEL_DEF[i];
        polka_voice(i);
    }
    polka.req_pos = polka.pos = 0;
    polka.req_key = polka.key = 0;
    polka.cur.key = polka.cur.fn = polka.cur.reg = 0;
    polka.sec = PK_IDLE;
    polka.last_mel = 70;
    polka.intro = PK_NINTRO - 1u;                      /* (the first PLAY: intro 1) */
    polka.outro = PK_NOUTRO - 1u;
    song.g[G_BPM] = 120;
    song.g[G_SWING] = 0;
    song.g[G_CLOCK] = 0;
    polka.on = 1;
}
