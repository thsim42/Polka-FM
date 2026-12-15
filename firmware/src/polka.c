/* SPDX-License-Identifier: GPL-3.0-only
 * Polka-FM: the automatic four-piece polka band (the sound side; the controls and the screen: polka_ui.c).
 *
 * The band: track 1 CLARINET (lead), track 2 ACCORDION, track 3 BARITONE horn, track 4 TUBA (bass), each an FM6
 * part with its own patch (tools/gen_fm6_patches.py POLKA: FM6_POLKA[]). Each instrument has a level 0..5 (its
 * knob): 0 silent, then five parts from simple to busy (POLKA_LEVEL_NAME), and a volume (polka_set_vol).
 *
 * The meter (polka.meter, chosen on the start screen, polka_ui.c): a bar is counted in eighth-note beats of two
 * sixteenth steps each:
 *   4/4  the polka: 8 steps, four beats, the "oom" on 1 and 3, the "pah" on 2 and 4 (the v0.2 groove)
 *   3/4  the waltz / Laendler: 6 steps, the "oom" on 1, "pah-pah" on 2 and 3
 *   6/8  12 steps, two big beats: the "oom" on 1 and 4, "pa-pa" on 2 3 and 5 6
 * The tunes are written as 4/4 bars of 8 sixteenths (PK_CELL) and fitted to the meter (pk_map): 3/4 keeps beats 1, 3
 * and 4 of the cell, 6/8 swings it (each eighth pair becomes a quarter and an eighth).
 *
 * Harmony: the key (polka.key, in semitones from B-flat, -6 .. 5: E .. E-flat; the breaks and SEL move it, so it can
 * wander round the circle of fifths and stays near B-flat in pitch) and the chord knob's five places, left to right:
 * low IV, low V(7), I, high IV, high V(7) (in B-flat: low E-flat, low F7, B-flat, high E-flat, high F7). The place is
 * also the register: to the right the tuba and the baritone play higher, the accordion's chords lower.
 *
 * The tunes stay in the key whatever the chord knob does: the melody's notes are the key's scale, chord tones on the
 * strong beats counted from the key's tonic (PK_CELL: T(k)), passing notes between, and every phrase comes home.
 *
 * Chord changes land on the next bar line, and until then everyone stays on the chord sounding. One asked for before
 * the bar's last two beats is led into on those two beats, one asked for before the last beat on that beat; later it
 * just lands (polka_clock). The lead-in, a little accented: the tuba walks to the new root, the melodies (and the
 * accordion's right hand) run diatonically and then a chromatic step into the new chord's third, which they land on
 * at the bar line; the baritone leans on the chord tone next to the new third and lands on it.
 *
 * Key changes (v0.3):
 *   a BREAK (polka_break, OCT+ / OCT- while playing): 2 bars from the next bar line (v0.31): a unison stop hit and
 *     the caller's quick fill (the tuba walking into the next bar), then the new key's V7 with a pickup, landing on
 *     its I.
 *     UP: to the IV (B-flat -> E-flat, the trio); DOWN: to the V (E-flat -> B-flat, home), grander, slowing down a
 *     little; PLAIN: the break without a key change. The new key stays; the chord knob counts from its I.
 *   SEL (polka_sel): quietly, at the next bar line: the chord sounding becomes the new key's I.
 *
 * How it plays: Felucca's own sequencer runs (every track LEN 8, DIV 1/16, QUANTIZE ON), and each time a step starts
 * seq_tick calls polka_step, which writes that step (and the next one, which the sequencer looks at for a TIE) from
 * the band's state just before the sequencer reads it. The band counts its own bars (the meter's length), so LEN
 * only wraps the step index. Track 1's call also runs the band's clock (polka_clock).
 *
 * Sections: IDLE (stopped) -> INTRO (4 bars, polka_start) -> SONG <-> BREAK (2 bars) -> OUTRO (4 bars from the next
 * bar line after polka_outro, ending on the key's I chord, then half a bar for it to ring) -> stop.
 *
 * Voices (8 for all four parts, core.h NVOICE): clarinet, baritone and tuba are MONO (one voice each); the accordion
 * plays at most 3 notes: 6 at most, the release tails in the 2 left. polka.on is 0 until polka_ui.c turns the band
 * on: the host tests and Felucca's own sequencer behave as before. */

#define POLKA_VERSION "0.6"              /* (the installer page shows it: .github/workflows/build.yml) */

enum { PK_CLAR, PK_ACC, PK_HORN, PK_TUBA };
enum { PK_IDLE, PK_INTRO, PK_SONG, PK_OUTRO, PK_BREAK };
enum { FN_V = -1, FN_I = 0, FN_IV = 1, FN_X2, FN_X6, FN_X2D, FN_X6D };   /* chord functions; v0.5 the hidden ones:
                                           * major ii, vi, II7, VI7; minor III, VI, II7, VII7 (PK_XFN) */
enum { M_44, M_34, M_68, PK_NMETER };         /* the meters */
enum { BRK_NONE, BRK_UP, BRK_DOWN, BRK_PLAIN_UP, BRK_PLAIN_DOWN };   /* the breaks (PLAIN: no key change) */
#define PK_STEPS 8u                       /* the tunes' cells: one 4/4 bar of sixteenths */
#define PK_LEVELS 5u                      /* levels 1..5 (0 silent) */
#define PK_ACC_LEVELS 6u                  /* knob 3 (v0.4): 1..3 the accordion, 4..6 the trombone (its part) */
#define PK_INTRO_BARS 4u
#define PK_OUTRO_BARS 4u
#define PK_BREAK_BARS 2u
#define PK_NOUTRO 3u
#define PK_NINTRO 5u                      /* (v0.5: five; the black keys OP6 .. POLY pick one before PLAY) */
#define PK_BPM_MIN 80                     /* the slowest tempo (v0.5: 80; it was 100), the fastest 140 */
#define PK_REVS 11u                       /* the reverb's settings, 0 .. 10 */
#define PK_VOL_DEF 80u                    /* an instrument's volume, 0 .. 100 (80: its level as in v0.21) */
#define PK_REV_DEF 3u                     /* (3: about the reverb of v0.21) */
#define PK_H 100                          /* a cell's hold (TIE) */
#define PK_R 101                          /* a cell's rest */

/* the harmony modes (v0.4, EDIT; the screen's beer glasses): HM_HOME the key's major scale over every chord (the IV's
 * flat 7th only as a quick passing note); HM_FOLLOW the scale follows the chord (v0.31: the IV's own scale);
 * HM_NAT / HM_MEL / HM_HARM the key's relative minor (G minor in B-flat): natural (i iv v), melodic and harmonic
 * (i iv V7). (v0.4's sixth, the parallel minor, is gone in v0.41: a slot that has it loads the harmonic minor) */
enum { HM_HOME, HM_FOLLOW, HM_NAT, HM_MEL, HM_HARM, PK_NHMODE };   /* (v0.41: no parallel minor) */
typedef struct { int8_t key, fn, reg, mode; } pk_hx_t;   /* the key (semitones from B-flat, its major); the chord's
                                                          * function; register -2..2; the harmony mode */

static struct {
    volatile uint8_t on;                  /* the band drives the sequencer (polka_ui.c) */
    volatile uint8_t level[NPART];        /* 0..5 each, by instrument (PK_CLAR ..) */
    volatile uint8_t vol[NPART];          /* 0..100 each (polka_set_vol) */
    volatile uint8_t rev;                 /* the reverb, 0..10 (polka_set_rev) */
    volatile uint8_t spk;                 /* SPEAKER MODE (polka_ui.c): the mix for the built-in speaker */
    volatile uint8_t hmode;               /* the harmony mode asked for (HM_HOME ..; EDIT) */
    uint8_t mode;                         /* .. sounding (v0.5): in the song it lands on a bar line after a 2-beat
                                           * lead-in into it (the bar's last two beats: pk_prepare), else at the next one */
    volatile uint8_t bone;                /* knob 3 is the trombone (levels 4 .. 6): its patch is on the part */
    volatile uint8_t hey_beat;            /* the crowd's "Hey!" on this beat: the soloists rest (polka_sound.c) */
    volatile uint8_t duck;                /* the singer sings: the clarinet and the trombone a little softer */
    uint8_t n2[NPART][2];                 /* X: a step's second 32nd (RATCH x2 plays it: polka_rep), by step parity */
    volatile uint8_t guest_held[NPART];   /* X: the external keyboard's notes held on an instrument's channel */
    volatile uint8_t guest_bars[NPART];   /* .. its player steps back while held, and this many bar lines after */
    volatile uint8_t midi_vol[NPART];     /* .. its Data Entry slider (CC7): 0x80 | 0..127 for polka_ui.c, 0 none */
    volatile uint8_t claps;               /* the beer tent claps along (LFO, polka_ui.c) */
    volatile uint8_t claps_off;           /* bars played without them (LFO's reminder after 16) */
    volatile uint8_t hey_req;             /* LFO held: a "Hey!" on the next Hey beat */
    volatile uint8_t clap_go, hey_go, prost_go;   /* the sounds to start now (polka_clock -> polka_sound.c) */
    volatile uint8_t meter;               /* M_44 .. (changed only while stopped) */
    volatile int8_t req_pos;              /* the chord knob's place, -2..2 (polka_ui.c: once the knob rests); v0.5
                                           * the hidden ones (low F / F# held): 3 / -3 ii / vi, 4 / -4 II7 / VI7 */
    volatile int8_t req_key;              /* the key asked for (while stopped: a slot loaded) */
    volatile uint8_t sec;                 /* PK_IDLE .. PK_BREAK */
    volatile uint8_t outro_req;           /* PLAY pressed while playing: the outro from the next bar line */
    volatile uint8_t brk_req, brk;        /* a break asked for (from the next bar line), the one playing */
    volatile uint8_t sel_req;             /* SEL pressed: the chord sounding becomes the key at the next bar line */
    volatile int8_t sel_shift;            /* .. by this many semitones */
    volatile int8_t brk_key;              /* the key the break goes to */
    volatile uint8_t anchored;            /* +1 each time the key re-anchors (the chord knob back to its I: polka_ui) */
    volatile uint8_t outro;               /* the outro playing (they take turns) */
    uint8_t intro, intro_next;            /* the intro playing, the one the next PLAY plays (they take turns, v0.41) */
    uint8_t intro_pick;                   /* v0.5: 1 + the intro a black key picked for the next PLAY, 0 none */
    volatile uint8_t bar, s;              /* the bar of the section, the step of the bar */
    volatile uint8_t flash[NPART];        /* +1 each time the instrument starts a note (the screen's flashes) */
    volatile uint8_t mel[NPART][3], mel_n[NPART];   /* the notes sounding of the parts at level 4 or 5 (the keys' LEDs) */
    volatile int8_t pos, key;             /* the chord place and the key sounding */
    volatile int16_t bpm;                 /* the tempo (SELECT, 100 .. 140; polka_set_bpm) */
    uint8_t tempo_pct;                    /* .. of it now: 100, less while a grand break slows down */
    uint8_t rit;                          /* a grand break is slowing down */
    pk_hx_t cur;                          /* the harmony of this bar */
    pk_hx_t tgt;                          /* .. of the next bar, while a change is prepared */
    uint8_t trans;                        /* the change prepared: 2 on the last two beats, 1 on the last, 0 none */
    uint8_t landed;                       /* this bar is the one a prepared change landed on */
    int8_t lead_d, lead_dir;              /* the melody's way in: the new chord's third (a degree of the new key), from
                                           * above (+1) or below (-1) */
    uint8_t last_mel;                     /* the melody's last note (MIDI): where the way in starts from */
    uint8_t last_n[NPART];                /* X: each part's note sounding (0: resting), for pk_resolve_lt */
    int8_t last_fn[NPART], last_key[NPART];   /* .. the chord it sounded over */
    uint8_t seed;                         /* +1 each PLAY: the accordion's rhythms vary */
    uint16_t song_bars;                   /* bars of SONG played (the tune's place) */
    uint8_t motif_n;                      /* X: +1 after each break (a fresh motif after a modulation) */
} polka;

static const char *const POLKA_NAME[NPART] = {"CLARINET", "ACCORDION", "BARITONE", "TUBA"};
static const char *const POLKA_LEVEL_NAME[NPART][PK_ACC_LEVELS + 1u] = {
    {"OFF", "LONG TONES", "HARMONY", "SOLO", "SOLO + RUNS", "VIRTUOSO"},
    {"OFF", "HELD CHORDS", "2ND VOICE", "SOLO", "TROMBONE", "BONE SLIDES", "BONE SHOWBOAT"},
    {"OFF", "LONG TONES", "OOM-PAH", "OOM-PAH + FILLS", "2ND VOICE", "MELODY"},
    {"OFF", "ON THE ONE", "ROOT + FIFTH", "+ PHRASE LIFTS", "+ PICKUPS", "WALKING"},
};
static const uint8_t POLKA_LEVEL_DEF[NPART] = {3, 1, 2, 2};
/* knob 3's accordion levels 1 .. 3 as the accordion's parts (pk_acc): held chords, the 2nd voice, the solo in thirds */
static const uint8_t PK_ACC_PART[4] = {0, 1, 4, 5};
static const char *const POLKA_METER_NAME[PK_NMETER] = {"4/4", "3/4", "6/8"};
static const uint8_t PK_LEN[PK_NMETER] = {8, 6, 12};
static const int8_t PK_POS_FN[5] = {FN_IV, FN_V, FN_I, FN_IV, FN_V};
/* a chord knob place's function and register (v0.5: the hidden places sit next to the I: ii / II7 to its right, vi /
 * VI7 to its left) */
static int32_t pk_pos_fn(int32_t pos)
{
    return pos == 3 ? FN_X2 : pos == -3 ? FN_X6 : pos == 4 ? FN_X2D : pos == -4 ? FN_X6D : PK_POS_FN[(pos + 2) % 5];
}
static int32_t pk_pos_reg(int32_t pos) { return pos > 2 ? 1 : pos < -2 ? -1 : pos; }
/* the twelve keys by semitones from B-flat (polka.key + 12) % 12 */
static const char *const PK_NOTE_NAME[12] = {"Bb", "B", "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A"};

static uint32_t pk_len(void) { return PK_LEN[polka.meter % PK_NMETER]; }
static int32_t pk_wrap(int32_t k) { return ((k + 6) % 12 + 12) % 12 - 6; }   /* a key back into -6 .. 5 */
/* the hidden chords (v0.5) by mode (0 major, 1 minor): the root as a degree of the key's scale, as semitones from the
 * tonic, the seventh, the scale over them (major: ii and vi the key's own; II7 with its major third, the raised 4th:
 * E in B-flat; VI7 with its major third, the raised tonic: B in B-flat. Minor: III and VI the natural minor's, the
 * II7 with its major third (C-sharp in G minor), the VII7 the natural minor's) */
static const uint8_t PK_XSC[3][7] = {{0, 2, 4, 6, 7, 9, 11}, {1, 2, 4, 5, 7, 9, 11}, {0, 2, 3, 6, 7, 9, 10}};
static const struct { uint8_t deg, semi, has7, sc; } PK_XFN[2][4] = {
    {{1, 2, 0, 9}, {5, 9, 0, 9}, {1, 2, 1, 0}, {5, 9, 1, 1}},          /* (sc 9: the key's own scale) */
    {{2, 3, 0, 9}, {5, 8, 0, 9}, {1, 2, 1, 2}, {6, 10, 1, 9}},
};
static int pk_minor(int32_t mode);
static int32_t pk_fn_semi_m(int32_t fn, int32_t mode)
{
    if (fn >= FN_X2)
        return PK_XFN[pk_minor(mode)][fn - FN_X2].semi;
    return fn == FN_V ? 7 : fn == FN_IV ? 5 : 0;
}
static int32_t pk_fn_semi(int32_t fn) { return pk_fn_semi_m(fn, HM_HOME); }
static const char *polka_key_name(int32_t key) { return PK_NOTE_NAME[((key % 12) + 12) % 12]; }
static int pk_minor(int32_t mode) { return mode >= HM_NAT; }
/* the tonic of key `key` in harmony mode `mode`, in semitones from B-flat: the relative minor's a third below */
static int32_t pk_tonic_of(int32_t key, int32_t mode) { return mode >= HM_NAT ? key - 3 : key; }
/* the chord's name (F7, Bb, Eb; Gm, Cm, D7 ..) into b (5 bytes at least) */
static void polka_chord_name(char *b, int32_t key, int32_t fn, int32_t mode)
{
    const char *n = polka_key_name(pk_tonic_of(key, mode) + pk_fn_semi_m(fn, mode));
    uint32_t i = 0;
    while (*n)
        b[i++] = *n++;
    if (fn >= FN_X2) {                                 /* (the hidden ones: Cm Gm C7 G7; in minor Bb Eb A7 F7) */
        if (PK_XFN[pk_minor(mode)][fn - FN_X2].has7)
            b[i++] = '7';
        else if (!pk_minor(mode))
            b[i++] = 'm';
    } else if (fn == FN_V && mode != HM_NAT)
        b[i++] = '7';
    else if (pk_minor(mode))
        b[i++] = 'm';
    b[i] = 0;
}
/* the key as the screen names it: Bb, or its minor: Gm, Bbm (5 bytes at least) */
static void polka_key_label(char *b, int32_t key, int32_t mode)
{
    const char *n = polka_key_name(pk_tonic_of(key, mode));
    uint32_t i = 0;
    while (*n)
        b[i++] = *n++;
    if (pk_minor(mode))
        b[i++] = 'm';
    b[i] = 0;
}

/* ---------------------------------------------------------------- pitch --- */
/* the scale by degree: 0 = the tonic (pk_tonic_of) near B-flat 3 (B-flat 58; E 52 .. E-flat 63; the relative minor
 * a third lower), 7 an octave up. The scale by harmony mode and chord: the key's major; over the IV in HM_FOLLOW its
 * own (v0.31: A-flat over E-flat in B-flat); the minors' (over the iv the natural minor's: its own) */
enum { SC_MAJ, SC_IV, SC_NAT, SC_MEL, SC_HARM };
static const uint8_t PK_SCALES[5][7] = {
    {0, 2, 4, 5, 7, 9, 11}, {0, 2, 4, 5, 7, 9, 10}, {0, 2, 3, 5, 7, 8, 10}, {0, 2, 3, 5, 7, 9, 11}, {0, 2, 3, 5, 7, 8, 11},
};
static const uint8_t *pk_scale(const pk_hx_t *h)
{
    if (h->fn >= FN_X2) {                              /* (v0.5: the hidden chords' own) */
        uint32_t sc = PK_XFN[pk_minor(h->mode)][h->fn - FN_X2].sc;
        if (sc < 9u)
            return PK_XSC[sc];
        return PK_SCALES[pk_minor(h->mode) ? SC_NAT : SC_MAJ];
    }
    switch (h->mode) {
    case HM_FOLLOW: return PK_SCALES[h->fn == FN_IV ? SC_IV : SC_MAJ];
    case HM_NAT: return PK_SCALES[SC_NAT];
    case HM_MEL: return PK_SCALES[h->fn == FN_IV ? SC_NAT : SC_MEL];
    case HM_HARM: return PK_SCALES[h->fn == FN_IV ? SC_NAT : SC_HARM];
    default: return PK_SCALES[SC_MAJ];
    }
}
static int32_t pk_pitch(const pk_hx_t *h, int32_t d)
{
    int32_t o = d >= 0 ? d / 7 : -((6 - d) / 7), k = d - 7 * o;
    return 58 + pk_tonic_of(h->key, h->mode) + 12 * o + pk_scale(h)[k];
}
/* the V has its seventh (in the natural minor the v is a plain minor triad) */
static int pk_has7(const pk_hx_t *h)
{
    return h->fn >= FN_X2 ? PK_XFN[pk_minor(h->mode)][h->fn - FN_X2].has7 : h->fn == FN_V && h->mode != HM_NAT;
}
/* the chord's root as a degree (V is built on the 5th degree: its diatonic thirds are the dominant seventh) */
static int32_t pk_root_deg(const pk_hx_t *h)
{
    int32_t fn = h->fn;
    return fn >= FN_X2 ? PK_XFN[pk_minor(h->mode)][fn - FN_X2].deg : fn == FN_V ? 4 : fn == FN_IV ? 3 : 0;
}
/* the degree of chord tone `which` (0 root, 2 third, 4 fifth, 6 seventh) nearest MIDI note `near` */
static int32_t pk_tone_deg(const pk_hx_t *h, int32_t which, int32_t near)
{
    int32_t r = pk_root_deg(h) + which, k, best = r, bd = 1000;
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
/* the highest pitch of chord tone `which` below p */
static int32_t pk_tone_below(const pk_hx_t *h, int32_t which, int32_t p) { return pk_tone_above(h, which, p - 1) - 12; }
/* degree d is a tone of the chord's triad */
static int pk_is_ct(const pk_hx_t *h, int32_t d)
{
    int32_t m = ((d - pk_root_deg(h)) % 7 + 7) % 7;
    return m == 0 || m == 2 || m == 4;
}
/* chord tone k of the triad, as a degree: k 0 the one nearest degree a (the lower one on a tie), then counted up or
 * down the chord's tones */
static int32_t pk_ct(const pk_hx_t *h, int32_t a, int32_t k)
{
    int32_t d = a, i;
    for (i = 0; i < 4; i++) {
        if (pk_is_ct(h, a - i)) {
            d = a - i;
            break;
        }
        if (pk_is_ct(h, a + i)) {
            d = a + i;
            break;
        }
    }
    for (; k > 0; k--)
        do
            d++;
        while (!pk_is_ct(h, d));
    for (; k < 0; k++)
        do
            d--;
        while (!pk_is_ct(h, d));
    return d;
}
/* pitch p is in the scale (pk_scale) */
static int pk_in_key(const pk_hx_t *h, int32_t p)
{
    const uint8_t *sc = pk_scale(h);
    int32_t m = ((p - 58 - pk_tonic_of(h->key, h->mode)) % 12 + 12) % 12, k;
    for (k = 0; k < 7; k++)
        if (sc[k] == m)
            return 1;
    return 0;
}
/* the next pitch of the key's scale above (dir +1) or below (-1) p */
static int32_t pk_scale_step(const pk_hx_t *h, int32_t p, int32_t dir)
{
    do
        p += dir;
    while (!pk_in_key(h, p));
    return p;
}
/* pitch p is a tone of the chord (the V with its seventh) */
static int pk_is_ct_pitch(const pk_hx_t *h, int32_t p)
{
    int32_t w;
    for (w = 0; w <= (pk_has7(h) ? 6 : 4); w += 2)
        if ((((pk_pitch(h, pk_root_deg(h) + w) - p) % 12) + 12) % 12 == 0)
            return 1;
    return 0;
}
/* the tone of the chord (the V with its seventh) nearest pitch p, the lower one on a tie */
static int32_t pk_ct_near(const pk_hx_t *h, int32_t p)
{
    int32_t i;
    for (i = 0; i < 12; i++) {
        if (pk_is_ct_pitch(h, p - i))
            return p - i;
        if (pk_is_ct_pitch(h, p + i))
            return p + i;
    }
    return p;
}

/* the registers the chord knob moves: the tuba and the baritone up to the right, the accordion down */
static int32_t pk_tuba_centre(const pk_hx_t *h) { return 42 + 3 * h->reg; }
static int32_t pk_horn_centre(const pk_hx_t *h) { return 53 + 3 * h->reg; }
static int32_t pk_acc_centre(const pk_hx_t *h) { return 63 - 2 * h->reg; }

/* the tuba's root (a degree) */
static int32_t pk_tuba_root(const pk_hx_t *h) { return pk_tone_deg(h, 0, pk_tuba_centre(h)); }
/* the accordion's chord: the voicing (inversion) whose middle is nearest its register */
static void pk_triad(const pk_hx_t *h, int32_t *n)
{
    static const int8_t I[3] = {0, 2, 4}, V7[3] = {2, 4, 6};   /* the V: 3rd 5th 7th (A C E-flat in B-flat) */
    const int8_t *t = pk_has7(h) ? V7 : I;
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
/* .. the voicing with its top note nearest `top` (a lead-in's lean, the landing with the new third on top) */
static void pk_triad_top(const pk_hx_t *h, int32_t top, int32_t *n)
{
    static const int8_t I[3] = {0, 2, 4}, V7[3] = {2, 4, 6};
    const int8_t *t = pk_has7(h) ? V7 : I;
    int32_t j, bd = 1000;
    for (j = 0; j < 3; j++) {
        int32_t e = pk_tone(h, t[j], top), b = pk_tone_below(h, t[(j + 2) % 3], e), a = pk_tone_below(h, t[(j + 1) % 3], b);
        int32_t d = e > top ? e - top : top - e;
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
/* one-bar melody cells (a 4/4 bar), a code on each sixteenth: T(k) chord tone k, counted from the chord tone nearest
 * the melody's anchor (the key's tonic: B-flat 4 in B-flat), so the tune stays around the tonic over any chord and
 * moves to the nearest tones when the chord changes; PS a passing note (a scale step from the note before towards the
 * next chord tone; a neighbour when it is there already); UP / DN a scale step up / down from the note before; PK_H
 * hold, PK_R rest. Steps 0 and 4 (the strong beats) are chord tones; a phrase's last bar ends on T(0) */
#define T(k) ((k) + 8)
#define PS 40
#define UP 41
#define DN 42
enum { C_ARP_UP, C_ARP_DN, C_BOUNCE, C_TURN, C_RUN_DN, C_RUN_UP, C_LONG, C_HOLD, C_NEIGH, C_LEAP, C_DADA, C_CAD,
       C_PICK8, C_PICK16, C_FILL, C_FILL8, C_NCELL };
#define C_VIRT (C_NCELL + 1u)             /* the clarinet's virtuoso runs (level 5: pk_virt), not a PK_CELL */
static const uint8_t PK_CELL[C_NCELL][PK_STEPS] = {
    [C_ARP_UP] = {T(0), PK_H, T(1), PK_H, T(2), PK_H, T(3), PK_H},     /* B-flat D F B-flat */
    [C_ARP_DN] = {T(3), PK_H, T(2), PK_H, T(1), PK_H, T(0), PK_H},
    [C_BOUNCE] = {T(2), PK_R, T(2), PK_R, T(1), PK_H, T(2), PK_H},
    [C_TURN] = {T(1), UP, T(1), PS, T(0), PK_H, T(-1), PK_H},          /* D E-flat D C B-flat F */
    [C_RUN_DN] = {T(2), PS, PS, PS, T(0), PS, PS, T(-1)},              /* F E-flat D C B-flat A G F */
    [C_RUN_UP] = {T(-1), PS, PS, PS, T(1), PK_H, T(2), PK_H},
    [C_LONG] = {T(1), PK_H, PK_H, PK_H, T(0), PK_H, PK_H, PK_H},
    [C_HOLD] = {T(0), PK_H, PK_H, PK_H, PK_H, PK_H, PK_R, PK_R},
    [C_NEIGH] = {T(1), UP, T(1), PK_H, T(2), PK_H, T(1), PK_H},
    [C_LEAP] = {T(0), PK_H, T(3), PK_H, T(2), PK_H, T(1), PK_H},
    [C_DADA] = {T(1), PK_H, T(1), PK_H, T(2), PK_H, PK_H, PK_H},
    [C_CAD] = {T(1), PK_H, PS, PK_H, T(0), PK_H, PK_R, PK_R},          /* D C B-flat: 3 2 1 */
    [C_PICK8] = {T(-1), PK_H, T(0), PK_H, T(1), PK_H, UP, PK_H},       /* the intro's pickup over the V7 */
    [C_PICK16] = {T(-1), UP, UP, UP, T(1), UP, UP, DN},                /* .. the solo's: up the scale */
    [C_FILL] = {PK_R, PK_R, PK_R, PK_R, T(3), DN, DN, DN},             /* a break's fill after the stop hit */
    [C_FILL8] = {PK_R, PK_R, PK_R, PK_R, T(3), PK_H, T(2), PK_H},      /* .. a grand one's */
};
/* four-bar phrases (each ends at home), and the tune: the order the phrases come in */
static const uint8_t PK_PHRASE[6][4] = {
    {C_ARP_UP, C_BOUNCE, C_TURN, C_HOLD},
    {C_ARP_UP, C_BOUNCE, C_NEIGH, C_CAD},
    {C_LONG, C_DADA, C_RUN_DN, C_HOLD},
    {C_ARP_DN, C_NEIGH, C_RUN_UP, C_HOLD},
    {C_BOUNCE, C_BOUNCE, C_TURN, C_CAD},
    {C_LEAP, C_ARP_DN, C_RUN_DN, C_HOLD},
};
static const uint8_t PK_TUNE[8] = {0, 1, 2, 3, 4, 1, 5, 3};


/* ----------------------------------------------------- X: the motifs --- */
/* the soloist's tune (X): a motif of 1 or 2 bars, in the cells' own codes (so it follows the chord knob by itself:
 * T(k) is the chord tone nearest the tonic, counted), developed over a period of 8, 12 or 16 bars by a plan: M the
 * motif, SEQ moved n chord tones up / down, ANS its answer (the contour turned upside down), FRAG its first half twice
 * (the second n tones away), RHY a new rhythm (major: repeated notes; minor: long notes), HALF / CAD the phrase's end:
 * the motif's head, then a held chord tone (HALF: T(1), open; CAD: T(0), home). Each motif comes for two periods (a
 * strain and its repeat: A A B B, as a polka's strains); a break brings fresh ones (polka.motif_n) */
#define C_MOTIF (C_NCELL + 2u)            /* the tune of the song (pk_codes) */
#define C_MFILL (C_NCELL + 3u)            /* .. its first half, then a pickup into the next phrase (the fill) */
#define PK_HAS_CELL(c) ((c) < C_NCELL || (c) == C_MOTIF || (c) == C_MFILL)
enum { MO_M, MO_SEQ, MO_ANS, MO_FRAG, MO_RHY, MO_HALF, MO_CAD };
typedef struct { uint8_t op; int8_t n; uint8_t half; } pk_mop_t;
#define MO(o, n, h) {MO_##o, n, h}
static const pk_mop_t PK_PLAN[2][3][16] = {
    {   /* a 1-bar motif */
        {MO(M, 0, 0), MO(M, 0, 0), MO(SEQ, 1, 0), MO(HALF, 0, 0), MO(M, 0, 0), MO(SEQ, -1, 0), MO(FRAG, -1, 0),
         MO(CAD, 0, 0)},
        {MO(M, 0, 0), MO(M, 0, 0), MO(SEQ, 1, 0), MO(HALF, 0, 0), MO(M, 0, 0), MO(SEQ, 1, 0), MO(ANS, 0, 0),
         MO(HALF, 0, 0), MO(FRAG, -1, 0), MO(FRAG, -2, 0), MO(RHY, 0, 0), MO(CAD, 0, 0)},
        {MO(M, 0, 0), MO(M, 0, 0), MO(SEQ, 1, 0), MO(HALF, 0, 0), MO(M, 0, 0), MO(SEQ, -1, 0), MO(ANS, 0, 0),
         MO(HALF, 0, 0), MO(M, 0, 0), MO(RHY, 0, 0), MO(SEQ, 1, 0), MO(SEQ, 2, 0), MO(FRAG, -1, 0), MO(RHY, 1, 0),
         MO(ANS, 0, 0), MO(CAD, 0, 0)},
    },
    {   /* a 2-bar motif */
        {MO(M, 0, 0), MO(M, 0, 1), MO(SEQ, 1, 0), MO(HALF, 0, 1), MO(M, 0, 0), MO(M, 0, 1), MO(FRAG, -1, 0),
         MO(CAD, 0, 1)},
        {MO(M, 0, 0), MO(M, 0, 1), MO(SEQ, 1, 0), MO(HALF, 0, 1), MO(M, 0, 0), MO(M, 0, 1), MO(ANS, 0, 0),
         MO(HALF, 0, 1), MO(FRAG, -1, 0), MO(FRAG, -2, 0), MO(RHY, 0, 1), MO(CAD, 0, 1)},
        {MO(M, 0, 0), MO(M, 0, 1), MO(SEQ, 1, 0), MO(SEQ, 1, 1), MO(M, 0, 0), MO(M, 0, 1), MO(ANS, 0, 0),
         MO(HALF, 0, 1), MO(M, 0, 0), MO(M, 0, 1), MO(SEQ, -1, 0), MO(SEQ, -1, 1), MO(FRAG, -1, 0), MO(RHY, 0, 1),
         MO(M, 0, 0), MO(CAD, 0, 1)},
    },
};
#ifndef PK_SCHOOL
#define PK_SCHOOL 1
#endif
#if PK_SCHOOL
/* Polka school (Version X): the motif from what real tunes do (polka-fm-x/polka-school/: ~5,000 German folk tunes in
 * 2/4, 3/4, 6/8, the Essen collection, and the polka literature). A motif is a rhythm that comes back (the bar four
 * bars on keeps its rhythm in ~40 % of tunes, its notes in ~15 %), a skeleton of chord tones on the beats (86 %
 * chord tones there; the tune starts on the 5th half the time, falls a little more than it rises) and a surface
 * between them: passing notes, neighbours, repeated notes (a fifth of all moves) and broken chords; a leap is
 * filled in by a step back. A 2-bar motif: a busy bar, then a calmer one (the polka's 16th-8th hop, then eighths).
 * Rhythm cells by weight (x a note, - held, . a rest); 3/4 has its own (the waltz's, on the steps pk_map keeps) */
static const char PK_MRHY[12][9] = {"x-x-x-x-", "xxx-x-x-", "x-xxx-x-", "xxx-xxx-", "x--xx-x-", "x-x-xxx-",
                                    "xxxxx-x-", "x---x-x-", "x-x-x---", "xxxxxxxx", "x-.-x-x-", "x-x-xxxx"};
static const uint8_t PK_MRHY_W[12] = {20, 10, 9, 9, 6, 6, 6, 7, 6, 3, 5, 4};
static const char PK_MRHY_CALM[4][9] = {"x-x-x---", "x---x-x-", "x-x-x-x-", "x---x---"};
static const char PK_MRHY_34[8][9] = {"x---x-x-", "x---x---", "x-xxx-x-", "x---x-xx", "xx--x-x-", "x---xxx-",
                                      "x---x---", "x-xxx---"};   /* (cell steps 2, 3 are dropped in 3/4) */
static const char PK_MRHY_MIN[6][9] = {"x---x---", "x-x-x---", "x---x-x-", "x--xx---", "x-x-x-x-", "x---xxx-"};
static uint32_t pk_rand(uint32_t n);
static const char *pk_rhythm(uint32_t r, uint32_t calm, uint32_t minor)
{
    uint32_t k, w = r % 95u;
    if (minor)
        return PK_MRHY_MIN[r % 6u];
    if (polka.meter == M_34)
        return PK_MRHY_34[(r % 8u) & (calm ? 1u : 7u)];
    if (calm)
        return PK_MRHY_CALM[r & 3u];
    for (k = 0; k < 11u && w >= PK_MRHY_W[k]; k++)
        w -= PK_MRHY_W[k];
    return PK_MRHY[k];
}
static void pk_motif_gen(uint32_t id, uint32_t mode, uint32_t half, uint8_t *m)
{
    static const int8_t START[8] = {2, 2, 2, -1, 0, 0, 1, 2};   /* the 5th above (or below) half the time */
    static const uint8_t AUG2[PK_STEPS] = {T(0), PK_H, DN, PK_H, DN, PK_H, T(-1), PK_H};
    uint32_t r = pk_rand(id * 977u + 11u), rr = pk_rand(id * 977u + 11u + half * 7919u), s, minor = mode >= HM_NAT;
    const char *rh = pk_rhythm(rr >> 3, half, minor);
    int32_t a0 = START[(r >> 4) & 7u], b[2], c = (int32_t)((r >> 8) % 6u), x;
    if (mode == HM_HARM && (r >> 9) % 3u == 0u) {
        for (s = 0; s < PK_STEPS; s++)
            m[s] = AUG2[s];
        return;
    }
    /* the skeleton: the beats' chord tones (counted from the tonic), the contour by c: down a tone, an arch, a broken
     * chord (a leap of two tones, a 4th or 5th), the tone held, up a tone; the second bar goes on down (or home) */
    b[0] = a0;
    b[1] = c == 0 || c == 5 ? a0 - 1 : c == 1 ? a0 + 1 : c == 2 ? (a0 > 1 ? a0 - 2 : a0 + 2) : c == 3 ? a0 : a0 - 1;
    if (minor)
        b[1] = a0 - 1;
    if (half) {
        b[0] = b[1] + ((rr >> 20) & 1u ? 0 : (b[1] > 0 ? -1 : 1));
        b[1] = b[0] > 0 ? b[0] - 1 : b[0] + 1;
    }
    for (s = 0; s < PK_STEPS; s++) {
        uint32_t q = (rr >> (12u + 2u * (s & 7u))) & 3u, beat = s < 4u ? 0u : 1u;
        int32_t cur = b[beat], nxt = s < 4u ? b[1] : b[1] + (b[1] > 0 ? -1 : 1), d;
        if (rh[s] == '-') {
            m[s] = PK_H;
            continue;
        }
        if (rh[s] == '.') {
            m[s] = PK_R;
            continue;
        }
        if (s == 0u || s == 4u) {
            m[s] = (uint8_t)T(cur);
            continue;
        }
        d = nxt - cur;
        if (minor) {
            m[s] = q == 3u ? PS : DN;                  /* the sigh */
            continue;
        }
        if ((s & 1u) == 0u) {                          /* an eighth's place (steps 2, 6): the chord or the way on */
            if ((d == 2 || d == -2) && q != 3u)
                x = cur + d / 2;                       /* the chord tone between: a broken chord */
            else if (!d)
                x = q == 0u ? cur : q == 1u ? cur + 1 : cur - 1;   /* the note again, or the chord's next tone */
            else                                       /* the note again, past the next tone and back (a broken */
                x = q == 0u ? cur : q == 1u ? cur + 2 * d : 99;   /* chord, 1 5 | 3), or a passing note */
            m[s] = x == 99 ? PS : (uint8_t)T(x < -4 ? -4 : x > 5 ? 5 : x);
        } else {                                       /* a sixteenth: the note again (the hop), or a step on */
            if (q <= 1u && rh[s - 1u] == 'x' && m[s - 1u] < PS)
                m[s] = m[s - 1u];
            else
                m[s] = PS;
        }
    }
}
#else
/* the motif's rhythms: x a note, - held, . a rest (the strong steps 0 and 4 always a note); minor: longer notes */
static const char PK_MRHY[8][9] = {"x-x-x-x-", "xxx-x-x-", "x-xxx-x-", "x-x-xxx-", "x.x.x---", "xxxxx-x-",
                                   "x--xx-x-", "x-x-x---"};
static const char PK_MRHY_MIN[6][9] = {"x---x---", "x-x-x---", "x---x-x-", "x--xx---", "x-x-x-x-", "x---xxx-"};
static uint32_t pk_rand(uint32_t n);
/* motif bar `id` (major: up or down, steps, a chord-tone leap now and then; minor: falling, sighs (a note, then the
 * step below), and in the harmonic minor now and then the run down from the tonic through the augmented second:
 * G F-sharp E-flat D in G minor) */
static void pk_motif_gen(uint32_t id, uint32_t mode, uint32_t half, uint8_t *m)
{
    static const uint8_t AUG2[PK_STEPS] = {T(0), PK_H, DN, PK_H, DN, PK_H, T(-1), PK_H};
    uint32_t r = pk_rand(id * 977u + 11u + half * 0u), s, minor = mode >= HM_NAT;
    const char *rh = minor ? PK_MRHY_MIN[r % 6u] : PK_MRHY[r % 8u];
    int32_t a = minor ? (int32_t)((r >> 4) % 3u) : (int32_t)((r >> 4) % 4u) - 1, d = minor ? -1 : (r >> 7) & 1u ? 1 : -1;
    if (mode == HM_HARM && (r >> 9) % 3u == 0u) {
        for (s = 0; s < PK_STEPS; s++)
            m[s] = AUG2[s];
        return;
    }
    for (s = 0; s < PK_STEPS; s++) {
        uint32_t c = (r >> (12u + 2u * s)) & 3u;
        if (rh[s] == '-')
            m[s] = PK_H;
        else if (rh[s] == '.')
            m[s] = PK_R;
        else if (s == 0u)
            m[s] = (uint8_t)T(a);
        else if (s == 4u) {
            int32_t b = a + d * (1 + (int32_t)((r >> 10) & 1u));
            if (b > 3 || b < -2)
                b = a - d;
            a = b;
            m[s] = (uint8_t)T(a);
        } else if (minor)
            m[s] = c == 3u ? PS : DN;                  /* the sigh */
        else if (c <= 1u)
            m[s] = d > 0 ? UP : DN;
        else if (c == 2u)
            m[s] = PS;
        else {
            int32_t b = a + d;
            if (b <= 3 && b >= -2)
                a = b;
            m[s] = (uint8_t)T(a);
        }
    }
}
#endif
/* the period bar b of the section lies in: its number P, the bar in it, its length */
static void pk_period(uint32_t b, uint32_t *P, uint32_t *pb, uint32_t *L)
{
    static const uint8_t PL[4][4] = {{8, 8, 8, 8}, {16, 16, 8, 8}, {12, 12, 8, 8}, {8, 8, 16, 16}};
    const uint8_t *row = PL[polka.motif_n == (uint8_t)(polka.seed * 5u) ? 0u : pk_rand(polka.motif_n * 13u + 5u) & 3u];
    uint32_t tot = row[0] + row[1] + row[2] + row[3], x = b % tot, i = 0;
    while (x >= row[i])
        x -= row[i++];
    *P = b / tot * 4u + i;
    *pb = x;
    *L = row[i];
}
static uint8_t pk_mcodes[PK_STEPS];
static uint8_t pk_mplain;                 /* the period's first half: the motif plain (no runs added) */
static uint8_t pk_mpb;                    /* (Polka school) the bar in the period */
/* the tune's codes in this bar of the song (fill: the first half, then a pickup into the next phrase) */
static const uint8_t *pk_motif_bar(int fill)
{
    static const uint8_t PICK[4] = {T(-1), UP, UP, UP};
    uint32_t P, pb, L, id, two, s, mode = polka.mode % PK_NHMODE;
    uint8_t mo[PK_STEPS], *o = pk_mcodes;
    const pk_mop_t *op;
    pk_period(polka.song_bars, &P, &pb, &L);
    pk_mplain = pb < L / 2u;
    pk_mpb = (uint8_t)pb;
    id = polka.motif_n * 16u + ((P >> 1) & 1u) * 2u;
    two = (pk_rand(id * 31u + 7u) % 3u) == 0u;
    op = &PK_PLAN[two][L == 8u ? 0 : L == 12u ? 1 : 2][pb];
    pk_motif_gen(id + (two ? op->half : 0u) * 101u * (1u - PK_SCHOOL), mode, two ? op->half : 0u, mo);
    for (s = 0; s < PK_STEPS; s++) {
        uint8_t c = mo[s];
        switch (op->op) {
        case MO_SEQ:
            o[s] = c < PS ? (uint8_t)(c + op->n) : c;
            break;
        case MO_ANS:
            o[s] = c < PS ? (uint8_t)(2 * mo[0] - c) : c == UP ? DN : c == DN ? UP : c;
            break;
        case MO_FRAG:
            o[s] = s < 4u ? mo[s] : mo[s - 4u] < PS ? (uint8_t)(mo[s - 4u] + op->n) : mo[s - 4u];
            break;
        case MO_RHY:
            if (mode >= HM_NAT || op->n)               /* long notes: the strong steps held */
                o[s] = s == 0u ? mo[0] : s == 4u ? mo[4] : PK_H;
            else                                       /* repeated notes: a held step struck again */
                o[s] = c == PK_H && s >= 1u && mo[s - 1u] < PS && (s & 1u) ? mo[s - 1u] : c;
            break;
        case MO_HALF:
        case MO_CAD:
#if PK_SCHOOL
            if (mode < HM_NAT) {                       /* the cadence formulas the tunes use */
                static const uint8_t CAD[4][PK_STEPS] = {
                    {T(1), PK_H, PS, PK_H, T(0), PK_H, PK_R, PK_R},        /* 3 2 1 (the commonest ending) */
                    {T(1), PK_H, PK_H, PS, T(0), PK_H, PK_R, PK_R},        /* 3 . 2 | 1: dotted, as at cadences */
                    {T(-1), PK_H, UP, UP, T(0), PK_H, PK_R, PK_R},         /* 5 6 7 | 8: the polka's rising close */
                    {T(1), PS, T(-1), PK_H, T(0), PK_H, PK_R, PK_R},       /* 3 2 7 | 1 (the leading tone) */
                };
                static const uint8_t HALF[3][PK_STEPS] = {
                    {T(0), PK_H, T(1), PK_H, T(2), PK_H, PK_R, PK_R},       /* 1 3 5: up to the 5th, open */
                    {T(2), PS, T(1), PK_H, T(1), PK_H, PK_R, PK_R},         /* 5 4 3 .. the 3rd (the 2nd over V) */
                    {T(0), PK_H, PS, PK_H, T(-1), PK_H, PK_R, PK_R},        /* 1 7 5: down to the 5th below */
                };
                uint32_t v = pk_rand(id * 59u + P * 7u + pb) % 8u;
                if (v < 6u)                            /* (2 in 8: the motif's head, then the held tone, as before) */
                    o[s] = op->op == MO_CAD ? CAD[v & 3u][s] : HALF[v % 3u][s];
                else
                    o[s] = s < 4u ? c : s == 4u ? (op->op == MO_CAD ? T(0) : T(1)) : s < 6u ? PK_H : PK_R;
                if (s == 6u && (v & 1u) && op->op == MO_CAD && pb + 1u < L)   /* a pickup on: the 5th below */
                    o[s] = T(-1);
                break;
            }
#endif
            o[s] = s < 4u ? c : s == 4u ? (op->op == MO_CAD ? T(0) : T(1)) : s < 6u ? PK_H : PK_R;
            break;
        default:
            o[s] = c;
            break;
        }
    }
    for (s = 0; s < PK_STEPS; s++)                     /* (a pickup's or a passing note's way: back to the codes) */
        if (o[s] < PS && (o[s] < T(-4) || o[s] > T(5)))
            o[s] = o[s] < T(-4) ? T(-4) : T(5);
    if (fill)
        for (s = 4u; s < PK_STEPS; s++)
            o[s] = PICK[s - 4u];
    return o;
}
static const uint8_t *pk_codes(uint32_t cell)
{
    if (cell == C_MOTIF || cell == C_MFILL)
        return pk_motif_bar(cell == C_MFILL);
    return PK_CELL[cell];
}

/* X's arranging: the melody instruments at their own top level (clarinet 5, knob 3's 6: the trombone showboat,
 * baritone 5) take turns, when two or three are there: call and response in the period's first half (unit by unit,
 * the motif's), turns of two bars in the second, everyone on the period's last bar; a fill (C_MFILL) only at a
 * phrase's end (every 4th bar), by the one who leads next. The others (below their top) do their own thing */
enum { AR_TUTTI, AR_LEAD, AR_BACK, AR_FILL };
static uint32_t pk_maxers(uint8_t *l)
{
    uint32_t n = 0;
    if (polka.level[PK_CLAR] == 5u)
        l[n++] = PK_CLAR;
    if (polka.level[PK_ACC] == 6u)
        l[n++] = PK_ACC;
    if (polka.level[PK_HORN] == 5u)
        l[n++] = PK_HORN;
    return n;
}
static uint32_t pk_lead_at(uint32_t P, uint32_t pb, uint32_t L, uint32_t two, uint32_t n)
{
    if (pb < L / 2u)
        return (P + (two ? pb / 2u : pb)) % n;
    return (P + 1u + (pb - L / 2u) / 2u) % n;
}
static int pk_arranging(uint32_t ins)
{
    uint8_t l[3];
    uint32_t n = pk_maxers(l), i;
    for (i = 0; i < n && l[i] != ins; i++)
        ;
    return n >= 2u && i < n && polka.sec == PK_SONG;
}
static uint32_t pk_role(uint32_t ins)
{
    uint8_t l[3];
    uint32_t n = pk_maxers(l), i, P, pb, L, id, two, lead, next;
    if (polka.sec != PK_SONG || n < 2u)
        return AR_TUTTI;
    for (i = 0; i < n && l[i] != ins; i++)
        ;
    if (i == n)
        return AR_TUTTI;
    pk_period(polka.song_bars, &P, &pb, &L);
    id = polka.motif_n * 16u + ((P >> 1) & 1u) * 2u;
    two = (pk_rand(id * 31u + 7u) % 3u) == 0u;
    next = pb + 1u == L ? (P + 1u) % n : pk_lead_at(P, pb + 1u, L, two, n);
    if (pb % 4u == 3u && i == next && (pb + 1u == L || next != pk_lead_at(P, pb, L, two, n)))
        return AR_FILL;
    if (pb + 1u == L)
        return AR_TUTTI;
    lead = pk_lead_at(P, pb, L, two, n);
    return i == lead ? AR_LEAD : AR_BACK;
}

/* the intros (v0.41: three, one after the other on each PLAY): the chord of each bar, the crescendo (velocity %, bar
 * by bar), who plays (pk_intro_event); the last bar always everyone and the clarinet's pickup on the V7. The
 * outros: the chord of each bar, the melody's cells, the ending */
enum { IN_VAMP, IN_HITS, IN_SQUEEZE, IN_WALK, IN_FANFARE };
static const struct { int8_t fn[PK_INTRO_BARS]; uint8_t vs[PK_INTRO_BARS]; uint8_t style; } PK_INTROS[PK_NINTRO] = {
    {{FN_I, FN_V, FN_I, FN_V}, {56, 68, 82, 100}, IN_VAMP},       /* the brass vamp, the accordion swells, everyone */
    {{FN_I, FN_IV, FN_I, FN_V}, {92, 96, 100, 100}, IN_HITS},     /* the whole band's stop hits, BUM . BUM, then off */
    {{FN_I, FN_IV, FN_V, FN_V}, {62, 72, 86, 100}, IN_SQUEEZE},   /* the squeezebox alone, the brass joins, everyone */
    {{FN_I, FN_V, FN_IV, FN_V}, {70, 80, 90, 100}, IN_WALK},      /* v0.5: the tuba walks alone, the band joins */
    {{FN_I, FN_IV, FN_I, FN_V}, {90, 94, 100, 100}, IN_FANFARE},  /* v0.5: the fanfare, the tune over held chords */
};
enum { END_TADA, END_HOLD, END_HITS };
static const struct { int8_t fn[PK_OUTRO_BARS]; uint8_t cell[PK_OUTRO_BARS]; uint8_t end, end_bar; } PK_OUTROS[PK_NOUTRO] = {
    {{FN_IV, FN_I, FN_V, FN_I}, {C_ARP_UP, C_BOUNCE, C_TURN, C_HOLD}, END_TADA, 3},    /* IV I V7 | ta - ta - DA */
    {{FN_V, FN_V, FN_I, FN_I}, {C_LONG, C_RUN_DN, C_HOLD, C_HOLD}, END_HOLD, 2},      /* V7 V7 | a long I */
    {{FN_I, FN_V, FN_V, FN_I}, {C_LEAP, C_DADA, C_RUN_DN, C_HOLD}, END_HITS, 3},      /* I V7 V7 | BUM BUM */
};
static int32_t pk_fn_pos(int32_t fn) { return fn == FN_V ? -1 : fn == FN_IV ? 1 : 0; }

/* the meter's beats (two steps each): an "oom" (the tuba's) and a "pah" (the baritone's) */
static int pk_oom(uint32_t s)
{
    switch (polka.meter) {
    case M_34: return s == 0u;
    case M_68: return s == 0u || s == 6u;
    default: return s == 0u || s == 4u;
    }
}
static int pk_pah(uint32_t s)
{
    switch (polka.meter) {
    case M_34: return s == 2u || s == 4u;
    case M_68: return s == 2u || s == 4u || s == 8u || s == 10u;
    default: return s == 2u || s == 6u;
    }
}
/* a beat (6/8: its eighths' 1 and 4, the dotted quarters'), not a step between */
static int pk_beat(uint32_t s) { return polka.meter == M_68 ? s % 3u == 0u : !(s & 1u); }
/* ------------------------------------------------------------ the clock --- */
static int pk_grand(void) { return polka.brk == BRK_DOWN || polka.brk == BRK_PLAIN_DOWN; }

/* the harmony of bar `bar` of the section */
static pk_hx_t pk_hx_at(uint32_t bar)
{
    pk_hx_t h;
    int32_t fn;
    h.key = polka.key;
    h.mode = (int8_t)(polka.mode % PK_NHMODE);
    switch (polka.sec) {
    case PK_INTRO:
        fn = PK_INTROS[polka.intro % PK_NINTRO].fn[bar < PK_INTRO_BARS ? bar : PK_INTRO_BARS - 1u];
        break;
    case PK_OUTRO:
        fn = PK_OUTROS[polka.outro % PK_NOUTRO].fn[bar < PK_OUTRO_BARS ? bar : PK_OUTRO_BARS - 1u];
        break;
    case PK_BREAK:                                     /* the chord sounding (the stop hit, the fill); the new V7 */
        if (!bar) {
            h.fn = (int8_t)pk_pos_fn(polka.pos);
            h.reg = (int8_t)pk_pos_reg(polka.pos);
            return h;
        }
        h.key = polka.brk_key;
        fn = FN_V;
        break;
    default:
        h.fn = (int8_t)pk_pos_fn(polka.pos);
        h.reg = (int8_t)pk_pos_reg(polka.pos);
        return h;
    }
    h.fn = (int8_t)fn;
    h.reg = (int8_t)pk_fn_pos(fn);
    return h;
}

/* the melody's cell in bar `bar` of the section; C_NCELL: none (the melody rests) */
static uint32_t pk_cell_at(uint32_t bar)
{
    switch (polka.sec) {
    case PK_INTRO:
        return bar + 1u == PK_INTRO_BARS ? C_PICK8 : C_NCELL;
    case PK_OUTRO:
        return PK_OUTROS[polka.outro % PK_NOUTRO].cell[bar < PK_OUTRO_BARS ? bar : PK_OUTRO_BARS - 1u];
    case PK_SONG: {
        return C_MOTIF;
    }
    case PK_BREAK:
        return !bar ? (pk_grand() ? C_FILL8 : C_FILL) : (pk_grand() ? C_PICK8 : C_PICK16);
    default:
        return C_NCELL;
    }
}

/* the melody's anchor: the key's tonic an octave above pk_pitch's degree 0 (B-flat 4 in B-flat) */
#define PK_ANCHOR 7

/* a change asked for: prepare it on the rest of this bar (the last two beats, or the last): the new harmony, and the
 * melody's way in: the new chord's third nearest its last note (inside D4 .. A-flat 5), from the side the melody is on */
static void pk_prepare(uint32_t beats)
{
    int32_t d;
    polka.trans = (uint8_t)beats;
    polka.tgt.key = polka.key;
    polka.tgt.mode = (int8_t)(polka.hmode % PK_NHMODE);
    polka.tgt.fn = (int8_t)pk_pos_fn(polka.req_pos);
    polka.tgt.reg = (int8_t)pk_pos_reg(polka.req_pos);
    d = pk_tone_deg(&polka.tgt, 2, polka.last_mel);
    if (pk_pitch(&polka.tgt, d) < 62)
        d += 7;
    if (pk_pitch(&polka.tgt, d) > 80)
        d -= 7;
    polka.lead_d = (int8_t)d;
    polka.lead_dir = (int8_t)(pk_pitch(&polka.tgt, d) < (int32_t)polka.last_mel ? 1 : -1);
}

static int32_t pk_mel_pitch_now(void);

/* a break starts at this bar line: its key; a grand one slows down from here (polka_clock) */
static void pk_break_start(void)
{
    int32_t b = polka.brk_req;
    polka.sec = PK_BREAK;
    polka.bar = 0;
    polka.brk = (uint8_t)b;
    polka.brk_req = 0;
    polka.sel_req = 0;
    polka.brk_key = (int8_t)pk_wrap(polka.key + (b == BRK_UP ? 5 : b == BRK_DOWN ? -5 : 0));
    polka.rit = (uint8_t)pk_grand();
}
/* the sequencer's tempo: the tempo set, slower in a grand break; in 6/8 a third faster (the eighths are steps of
 * two sixteenths, as in 4/4: a dotted quarter 93 at 124 would drag; 124 makes it 124 x 4/3 / 1.5 = 110) */
static void pk_tempo(void)
{
    int32_t b = polka.bpm * (polka.tempo_pct ? polka.tempo_pct : 100) / 100;
    song.g[G_BPM] = (int16_t)(polka.meter == M_68 ? (b * 4 + 1) / 3 : b);
}
/* the tempo shown (SELECT's, and slower while a grand break slows down) */
static int32_t polka_tempo_shown(void) { return polka.bpm * (polka.tempo_pct ? polka.tempo_pct : 100) / 100; }
static void polka_set_bpm(int32_t b)
{
    polka.bpm = (int16_t)(b < PK_BPM_MIN ? PK_BPM_MIN : b > 140 ? 140 : b);
    pk_tempo();
}
/* the meter (stopped only: the start screen) */
static void polka_set_meter(uint32_t m)
{
    if (polka.sec != PK_IDLE)
        return;
    polka.meter = (uint8_t)(m % PK_NMETER);
    pk_tempo();
}
/* the tempo back where a grand break found it */
static void pk_rit_end(void)
{
    polka.rit = 0;
    polka.tempo_pct = 100;
    pk_tempo();
}
/* the break is over: the new key from here (its I, the chord knob counted from it again), a new tune; or the outro */
static void pk_break_end(void)
{
    polka.key = polka.req_key = polka.brk_key;
    polka.pos = polka.req_pos = 0;
    polka.anchored++;
    polka.sec = polka.outro_req ? PK_OUTRO : PK_SONG;
    polka.outro_req = 0;
    polka.bar = 0;
    polka.song_bars = 0;
    polka.motif_n++;
    polka.brk = 0;
    polka.landed = 0;
    pk_rit_end();
}

/* the beer tent (v0.4), each step: the claps on the backbeat (4/4: 2 and 4; 3/4: 2 and 3; 6/8: 1 and 4), the
 * "Hey!" asked for on its beat (4/4 and 6/8: the 4th, 3/4: the 1st; the soloists rest on it: pk_event_after), a
 * "Prost!" on the first beat of every break */
static void pk_crowd(void)
{
    uint32_t s = polka.s, hs = polka.meter == M_34 ? 0u : 6u;
    int song = polka.sec == PK_SONG || polka.sec == PK_BREAK;
    if (polka.claps && song && (polka.meter == M_44 ? (s == 2u || s == 6u)
                                : polka.meter == M_34 ? (s == 2u || s == 4u) : (s == 0u || s == 6u)))
        polka.clap_go = 1;
    if (!s && polka.sec != PK_IDLE && polka.sec != PK_INTRO) {
        if (polka.claps)
            polka.claps_off = 0;
        else if (polka.claps_off < 255u)
            polka.claps_off++;
    }
    if (polka.hey_beat && (s >> 1) != (hs >> 1))
        polka.hey_beat = 0;
    if (polka.hey_req && s == hs && polka.sec == PK_SONG) {
        polka.hey_req = 0;
        polka.hey_beat = 1;
        polka.hey_go = 1;
    }
    if (polka.sec == PK_BREAK && polka.bar == 0u && s == 0u)
        polka.prost_go = 1;
    if (polka.sec == PK_IDLE)
        polka.hey_req = polka.hey_beat = 0;
}

static void polka_clock(uint32_t top)
{
    uint32_t len = pk_len();
    if (top) {                                         /* PLAY: the intro's first step */
        polka.bar = 0;
        polka.s = 0;
        polka.song_bars = 0;
        polka.last_mel = 70;
    } else if (++polka.s >= len) {
        polka.s = 0;
        polka.bar++;
        if (polka.sec == PK_SONG)
            polka.song_bars++;
        if (polka.sec == PK_INTRO && polka.bar >= PK_INTRO_BARS) {
            polka.sec = polka.outro_req ? PK_OUTRO : PK_SONG;
            polka.bar = 0;
            polka.outro_req = 0;
        } else if (polka.sec == PK_BREAK && polka.bar >= PK_BREAK_BARS) {
            pk_break_end();
        } else if (polka.sec == PK_SONG && polka.outro_req) {
            polka.sec = PK_OUTRO;
            polka.bar = 0;
            polka.outro_req = 0;
            polka.brk_req = 0;
            polka.sel_req = 0;
        } else if (polka.sec == PK_SONG && polka.brk_req) {
            pk_break_start();
        } else if (polka.sec == PK_OUTRO && polka.bar > PK_OUTRO_BARS) {
            polka.sec = PK_IDLE;                       /* the end (the fermata held): the transport stops in the next
                                                        * block, the chord fades with the reverb */
            transport_req = 2;
        }
    }
    if (!polka.s) {                                    /* X: the external keyboard's guests: back after their bars */
        uint32_t i;
        for (i = 0; i < NPART; i++)
            if (!polka.guest_held[i] && polka.guest_bars[i])
                polka.guest_bars[i]--;
    }
    if (!polka.s) {                                    /* a bar line: what was asked for lands */
        polka.landed = (uint8_t)(polka.trans && polka.sec == PK_SONG && !top);
        polka.trans = 0;
        if (polka.sel_req && polka.sec == PK_SONG) {   /* SEL: the chord sounding is the new I */
            polka.key = polka.req_key = (int8_t)pk_wrap(polka.key + polka.sel_shift);
            polka.req_pos = 0;
            polka.anchored++;
            polka.landed = 0;
        }
        polka.sel_req = 0;
        if (polka.landed || polka.sec != PK_SONG || top)   /* the harmony mode: after its lead-in (or no song) */
            polka.mode = polka.landed ? (uint8_t)polka.tgt.mode : polka.hmode;
        if (polka.sec != PK_BREAK)
            polka.key = polka.req_key;
        polka.pos = polka.req_pos;
        polka.cur = pk_hx_at(polka.bar);
    } else if ((polka.s + 4u == len || polka.s + 2u == len) && !polka.trans && polka.sec == PK_SONG &&
               (polka.req_pos != polka.pos || (polka.s + 4u == len && polka.hmode != polka.mode)) &&
               !polka.brk_req && !polka.outro_req && !polka.sel_req) {
        pk_prepare(polka.s + 4u == len ? 2u : 1u);     /* asked for before the last two beats: both; else the last */
    }
    if (polka.rit && polka.sec == PK_BREAK) {          /* a grand break: slower over its two bars */
        uint32_t k = polka.bar * len + polka.s, n = PK_BREAK_BARS * len;
        polka.tempo_pct = (uint8_t)(100u - 16u * k / n);   /* .. to -16 % */
        pk_tempo();
    }
    if (polka.sec == PK_OUTRO && polka.bar + 1u >= PK_OUTRO_BARS) {   /* v0.4: the last bar slows down by a third, */
        polka.rit = 1;                                 /* then the fermata (the last chord held, slower still) */
        polka.tempo_pct = (uint8_t)(polka.bar >= PK_OUTRO_BARS ? 60u : 100u - 33u * polka.s / len);
        pk_tempo();
    }
    pk_crowd();
    {
        int32_t p = pk_mel_pitch_now();
        if (p)
            polka.last_mel = (uint8_t)p;
    }
}

/* ------------------------------------------------------------ the parts --- */
typedef struct { uint8_t n, note[3], time, vel, slide, glide, n2; } pk_ev_t;   /* n2 (X): a second 32nd */   /* slide: into the next note (the
                                                                         * trombone); glide: P_GLIDE while it does */

static void pk_note(pk_ev_t *e, int32_t p, uint32_t vel)
{
    if (e->n < 3u)
        e->note[e->n++] = (uint8_t)(p < 24 ? 24 : p > 96 ? 96 : p);
    e->time = ST_NOTE;
    e->vel = (uint8_t)(vel > 127u ? 127u : vel);
}

/* step s lies in the prepared change (the last two beats, or the last): its index there (0..), else -1 */
static int32_t pk_in_trans(uint32_t s)
{
    uint32_t len = pk_len(), from = polka.trans == 2u ? len - 4u : polka.trans == 1u ? len - 2u : len;
    return s >= from && s < len ? (int32_t)(s - from) : -1;
}

/* the melody's degrees on the 8 steps of `cell` over harmony h (PK_H / PK_R as they are); ct moves every chord tone
 * that many tones up (the clarinet's harmony: 1). fill 1: a hold on a sixteenth between two notes becomes a passing
 * or neighbour note (the runs); fill 2: a long note also gets a turn, its upper neighbour and back (v0.31: it used to
 * stay on the neighbour, the II over the I) */
static void pk_resolve(uint32_t cell, const pk_hx_t *h, int32_t ct, uint32_t fill, int32_t *m)
{
    int32_t prev = PK_ANCHOR;
    uint32_t s, j;
    const uint8_t *cc = pk_codes(cell);
    if ((cell == C_MOTIF || cell == C_MFILL) && pk_mplain && fill)
        fill = 0;                                      /* (X: the motif first plain, the runs as it develops) */
#if PK_SCHOOL
    /* Polka school: runs where tunes put them: the bar before a phrase's end (the 3rd of 4), and at the busier
     * levels also the 2nd; elsewhere the motif keeps its own rhythm, so the tune can be recognised when it returns */
    if ((cell == C_MOTIF || cell == C_MFILL) && fill && pk_mpb % 4u != 2u && !(fill >= 2u && pk_mpb % 4u == 1u))
        fill = 0;
#endif
    for (s = 0; s < PK_STEPS; s++) {
        int32_t c = cc[s];
        if (c >= PK_H)
            m[s] = c;
        else if (c < PS)
            m[s] = pk_ct(h, PK_ANCHOR, c - 8 + ct);
        else if (c == UP)
            m[s] = prev + 1;
        else if (c == DN)
            m[s] = prev - 1;
        else {                                         /* PS: towards the next chord tone */
            int32_t d = 2;
            for (j = s + 1u; j < PK_STEPS; j++)
                if (cc[j] < PS) {
                    d = pk_ct(h, PK_ANCHOR, cc[j] - 8 + ct) - prev;
                    break;
                }
            m[s] = d >= 2 ? prev + 1 : d <= -2 ? prev - 1 : d ? prev + 2 * d : prev + 1;
        }
        if (m[s] < PK_H)
            prev = m[s];
    }
    if (fill)
        for (s = 1u; s < PK_STEPS; s += 2u)
            if (m[s] == PK_H && m[s - 1u] < PK_H) {
                int32_t a = m[s - 1u], b = s + 1u < PK_STEPS ? m[s + 1u] : PK_H, d = b - a;
                if (b < PK_H)
                    m[s] = !d ? a + 1 : d == 1 || d == -1 ? a - d : d >= 4 ? a + 2 : d <= -4 ? a - 2 : d > 0 ? a + 1 : a - 1;
                else if (fill >= 2u && s + 1u < PK_STEPS && m[s + 1u] == PK_H) {
                    m[s] = a + 1;
                    m[s + 1u] = a;
                }
            }
}

/* a resolved cell (pk_resolve, a 4/4 bar) on step s of the meter's bar: 3/4 keeps the cell's beats 1, 3 and 4 (a
 * note started on the beat it drops is still sounding: it starts on the next step kept), 6/8 swings it (each eighth
 * pair a quarter and an eighth) */
static int32_t pk_map(const int32_t *m, uint32_t s)
{
    static const int8_t M34[6] = {0, 1, 4, 5, 6, 7};
    static const int8_t M68[12] = {0, -1, 1, -1, 2, 3, 4, -1, 5, -1, 6, 7};
    int32_t src, k;
    switch (polka.meter) {
    case M_34:
        src = M34[s % 6u];
        if (m[src] == PK_H && s == 2u)                 /* (beat 2 dropped: a note there, or a rest, carries on) */
            for (k = 3; k >= 2; k--)
                if (m[k] != PK_H)
                    return m[k];
        return m[src];
    case M_68:
        src = M68[s % 12u];
        return src < 0 ? PK_H : m[src];
    default:
        return m[s % PK_STEPS];
    }
}

/* a lead-in's run into pitch t from above (dir +1) or below (-1): from a tone of the chord sounding (h), 2 to 5
 * semitones away, down (up) the key's scale, the last step into t chromatic (B-flat A A-flat | G; F G G-sharp | A).
 * Step j of the change: the pitch, or 0 (held) */
static int32_t pk_run(const pk_hx_t *h, int32_t t, int32_t dir, uint32_t j)
{
    static const int8_t D[4] = {3, 4, 2, 5};
    int32_t n[8], k = 0, x = t + 3 * dir, i;
    uint32_t slots = polka.trans == 2u ? 4u : 2u, first, m;
    for (i = 0; i < 4; i++)
        if (pk_is_ct_pitch(h, t + D[i] * dir)) {
            x = t + D[i] * dir;
            break;
        }
    n[k++] = x;
    while (k < 6) {
        x = pk_scale_step(h, x, -dir);
        if ((x - t) * dir < 1)
            break;
        n[k++] = x;
        if ((x - t) * dir == 1)
            break;
    }
    if (n[k - 1] != t + dir)
        n[k++] = t + dir;
    first = (uint32_t)k > slots ? (uint32_t)k - slots : 0u;   /* (the run's end, as much as fits) */
    m = (uint32_t)k - first;
    if (m >= slots)
        return n[first + j];
    if (!j)
        return n[first];
    if (m == 3u)                                       /* an eighth, two sixteenths */
        return j == 1u ? 0 : n[first + j - 1u];
    return j == 2u ? n[first + 1u] : 0;                /* two eighths */
}

static int32_t pk_oct(int32_t p)
{
    while (p > 89)
        p -= 12;
    return p;
}

static uint32_t pk_rand(uint32_t n);

/* the clarinet's virtuoso runs (level 5, v0.4): every other phrase, 2 or 3 bars of sixteenths and eighths (scales,
 * arpeggios, turns, trills) from bar to bar, over the chord sounding (each bar's first note a chord tone), the run's
 * last note a chord tone; then a bar holding a chord tone and resting, and the phrase's own last bar if one is left.
 * The run's way through the bars is worked out from the phrase's start (no state: the same each time a step asks).
 * Degrees as pk_resolve's; 1: this bar is one of them */
#define PK_NVPAT 6u
static int pk_virt_bar(void)
{
    uint32_t b = polka.song_bars, ph = b / 4u, j = b % 4u;
    return polka.sec == PK_SONG && (ph & 1u) && j <= 2u + (pk_rand(ph * 7u + 3u) & 1u);
}
static void pk_virt(const pk_hx_t *h, int32_t *m)
{
    static const int8_t STEP_DEG[PK_NVPAT] = {8, 6, 4, 0, 6, 6};   /* how far each pattern goes (degrees, roughly) */
    uint32_t b = polka.song_bars, ph = b / 4u, j = b % 4u, runlen = 2u + (pk_rand(ph * 7u + 3u) & 1u), i, pat = 0, k;
    int32_t a = PK_ANCHOR, d = 1, last;
    for (i = 0; i <= j && i < runlen; i++) {           /* where this bar starts: the bars before, one after another */
        d = a > PK_ANCHOR + 3 ? -1 : 1;
        pat = pk_rand(ph * 16u + i + 101u) % PK_NVPAT;
        if (i < j)
            a += STEP_DEG[pat] * d;
    }
    a = pk_ct(h, a, 0);
    if (j >= runlen) {                                 /* the landing: a chord tone held, then a rest */
        static const int8_t LAND[PK_STEPS] = {0, PK_H, PK_H, PK_H, PK_H, PK_H, PK_R, PK_R};
        for (k = 0; k < PK_STEPS; k++)
            m[k] = LAND[k] == 0 ? a : LAND[k];
        return;
    }
    switch (pat) {
    case 0:                                            /* the scale in sixteenths */
        for (k = 0; k < PK_STEPS; k++)
            m[k] = a + (int32_t)k * d;
        break;
    case 1: {                                          /* an arpeggio up (down) and back a little */
        static const int8_t A[PK_STEPS] = {0, 1, 2, 3, 4, 3, 2, 3};
        for (k = 0; k < PK_STEPS; k++)
            m[k] = pk_ct(h, a, A[k] * d);
        break;
    }
    case 2: {                                          /* a turn, then the scale */
        static const int8_t T[PK_STEPS] = {0, 1, 0, -1, 0, 0, 0, 0};
        for (k = 0; k < PK_STEPS; k++)
            m[k] = k < 4u ? a + T[k] : a + (int32_t)(k - 3u) * d;
        break;
    }
    case 3:                                            /* a trill on the chord tone, out by the step below */
        for (k = 0; k < PK_STEPS; k++)
            m[k] = k == 7u ? a - 1 : a + (int32_t)(k & 1u);
        break;
    case 4:                                            /* the arpeggio in eighths */
        for (k = 0; k < PK_STEPS; k++)
            m[k] = k & 1u ? PK_H : pk_ct(h, a, (int32_t)(k / 2u) * d);
        break;
    default:                                           /* two eighths, then the scale in sixteenths */
        for (k = 0; k < PK_STEPS; k++)
            m[k] = k == 1u || k == 3u ? PK_H : a + (int32_t)(k < 4u ? k / 2u : k - 2u) * d;
        break;
    }
    if (j + 1u == runlen) {                            /* the run's last note: a chord tone */
        for (k = PK_STEPS; k-- > 0;)
            if (m[k] != PK_H) {
                last = m[k];
                m[k] = pk_ct(h, last, 0);
                break;
            }
    }
}

/* X (Thomas, the Stammtisch): a 2nd voice (a third, sixth or tenth below the tune) keeps its whole line, as a good
 * player would, and only steers round its tricky notes. Tricky: a 2nd, 7th or 9th against the tune (a tritone too,
 * unless both are the chord's), a non-chord tone that rests (an eighth or longer) against the chord, or the 6th under
 * the tune's root at a phrase's end (G under B-flat over B-flat). Its ways out, as a player picks them (pk_rand, so
 * not always the same): hold the note before if it still sounds well with the tune; the nearest good note (a chord
 * tone within a minor third, consonant with the tune: often the 5th, a fourth under it); now and then a third or
 * sixth above the tune for a moment; and if nothing fits, a breath. t: the tune's pitch; prev: the voice's note
 * before (0: none); 0 hold, -1 rest, else the pitch */
static int pk_cons(const pk_hx_t *h, int32_t t, int32_t x)
{
    int32_t i = ((t - x) % 12 + 12) % 12;
    if (i == 1 || i == 2 || i == 10 || i == 11)
        return 0;
    return i != 6 || (pk_is_ct_pitch(h, t) && pk_is_ct_pitch(h, x));
}
static int32_t pk_2nd(const pk_hx_t *h, int32_t x, int32_t t, int32_t prev, int beat, uint32_t n, uint32_t salt,
                      int above)
{
    int32_t q, best = 0, up = 0;
    uint32_t r = pk_rand(polka.song_bars * 8u + salt * 3u + 419u) % 20u;
    int root_end = beat && polka.sec == PK_SONG && polka.song_bars % 4u == 3u &&
                   !(((t - pk_tone(h, 0, t)) % 12 + 12) % 12) && !pk_is_ct_pitch(h, x);
    if (t <= 0 || (pk_cons(h, t, x) && (n < 2u || pk_is_ct_pitch(h, x)) && !root_end))
        return x;                                      /* (not tricky) */
    if (prev > 0 && prev < t && pk_is_ct_pitch(h, prev) && pk_cons(h, t, prev) && r < 7u)
        return 0;                                      /* hold the note before */
    for (q = 1; q <= 3 && !best; q++) {                /* the nearest good note (below first) */
        if (x - q < t && pk_is_ct_pitch(h, x - q) && pk_cons(h, t, x - q))
            best = x - q;
        else if (x + q < t && pk_is_ct_pitch(h, x + q) && pk_cons(h, t, x + q))
            best = x + q;
    }
    for (q = 3; q <= 9 && !up && above; q++)           /* above the tune: a third .. a sixth, in notes, */
        if ((q <= 4 || q >= 8) && pk_is_ct_pitch(h, t + q)) {   /* not in pitch: in the voice's own lane, the */
            up = t + q;                                         /* octave nearest its own note */
            while (up > x + 6)
                up -= 12;
            if (up == x || !pk_cons(h, t, up))
                up = 0;
        }
    if (up && (r >= 17u || !best))
        return up;
    return best ? best : -1;                           /* (else a breath) */
}

/* X (Thomas): the key's 4th over the I chord (E-flat over B-flat) rubs against the accompaniment's fifth when it
 * stands out: on a beat (step 0, 2, 4, 6; 6/8 its dotted quarters' and eighths' 1 and 4), or an eighth or longer.
 * There, 7 times in 10 it becomes the nearest chord tone (the 3rd); short passing 4ths off the beat stay. n: the
 * note's length in steps. 1: soften it */
static int pk_soft4(const pk_hx_t *h, int32_t p, uint32_t s, uint32_t n, uint32_t salt)
{
    int32_t r = pk_tone(h, 0, p);
    int beat = pk_beat(s);
    if (h->fn != FN_I || ((p - r) % 12 + 12) % 12 != 5 || (!beat && n < 2u))
        return 0;
    return pk_rand(polka.song_bars * 16u + s + salt * 5u + 555u) % 10u < 7u;
}

/* a cell's note on step s over harmony h, `off` degrees from the tune: the pitch; 0 held; -1 a rest. A long note (a
 * dotted eighth or more) is a chord tone (the V with its seventh): one that is not moves to the nearest that is
 * (v0.31: no held sixth from the voices a third below, no held II); passing notes stay short. In HM_HOME the IV's
 * flat 7th is a quick passing note (a sixteenth) */
static uint8_t pk_in2nd;                  /* (pk_cell_note: working out a 2nd voice's tune, not again) */
static int32_t pk_cell_note(uint32_t cell, const pk_hx_t *h, uint32_t s, int32_t off, int32_t ct, uint32_t fill)
{
    int32_t m[PK_STEPS], v, p;
    uint32_t len = pk_len(), k, n = 1u;
    if (cell == C_VIRT)
        pk_virt(h, m);
    else if (!PK_HAS_CELL(cell))
        return -1;
    else
        pk_resolve(cell, h, ct, fill, m);
    v = pk_map(m, s);
    if (v == PK_H)
        return 0;
    if (v == PK_R)
        return -1;
    p = pk_pitch(h, v + off);
    for (k = s + 1u; k < len && pk_map(m, k) == PK_H; k++)
        n++;
    if (n >= (polka.meter == M_68 ? 4u : 3u) && !pk_is_ct_pitch(h, p))
        p = pk_ct_near(h, p);
    else if (n == 1u && h->mode == HM_HOME && h->fn == FN_IV && ((v + off) % 7 + 7) % 7 == 6)
        p--;
    else if (pk_soft4(h, p, s, n, (uint32_t)off))
        p = pk_ct_near(h, p);
    p = pk_oct(p);
    if (off < 0 && off % 7 && !pk_in2nd) {             /* (a 2nd voice, not an octave below: its tricky notes) */
        int32_t t, pv = 0;
        pk_in2nd = 1;
        t = pk_cell_note(cell, h, s, 0, ct, fill);
        for (k = s; k-- > 0;) {                        /* (its note before, as the line has it) */
            int32_t w = pk_map(m, k);
            if (w == PK_R)
                break;
            if (w != PK_H) {
                pv = pk_cell_note(cell, h, k, off, ct, fill);
                break;
            }
        }
        pk_in2nd = 0;
        p = pk_2nd(h, p, t, pv, pk_beat(s), n, s + (uint32_t)(-off) * 16u, 1);
    }
    return p;
}

/* a melody voice on step s: the tune `off` degrees away (0 the tune, -2 a third below, -7 an octave below, -9 a
 * tenth below, +7 an octave up; ct 1 the chord tones one up: the harmony), or its way into a prepared change and the
 * landing on the new chord. The pitch; 0 held; -1 a rest. *acc: accented (the lead-in and the landing) */
static int32_t pk_voice(uint32_t cell, uint32_t s, int32_t off, int32_t ct, uint32_t fill, int *acc)
{
    int32_t j = pk_in_trans(s), lo = off + 2 * ct;
    *acc = 0;
    if (j >= 0) {
        *acc = 1;
        return pk_run(&polka.cur, pk_oct(pk_pitch(&polka.tgt, polka.lead_d + lo)), polka.lead_dir, (uint32_t)j);
    }
    if (s == 0u && polka.landed) {
        *acc = 1;
        return pk_oct(pk_pitch(&polka.cur, polka.lead_d + lo));
    }
    return pk_cell_note(cell, &polka.cur, s, off, ct, fill);
}

/* the tune's note on this step (0: none / held): where the next way in starts from */
static int32_t pk_mel_pitch_now(void)
{
    int acc;
    int32_t p = pk_voice(pk_cell_at(polka.bar), polka.s, 0, 0, 0, &acc);
    return p > 0 ? p : 0;
}

/* a melody part (pk_voice); pair: a second note a third below (the accordion's solo) */
static void pk_melody(pk_ev_t *e, uint32_t cell, uint32_t s, int32_t off, int32_t ct, uint32_t fill, int pair,
                      uint32_t vel)
{
    int acc;
    int32_t p = pk_voice(cell, s, off, ct, fill, &acc);
    if (!p) {
        e->time = ST_TIE;
        return;
    }
    if (p < 0) {
        e->time = ST_REST;
        return;
    }
    vel += acc ? 14u : 0u;
    pk_note(e, p, vel);
    if (pair) {
        p = pk_voice(cell, s, off - 2, ct, fill, &acc);
        if (p > 0)
            pk_note(e, p, vel);
    }
}

/* a long tone near c: from the bar line, the chord's third (`base` other than 0: that note); on a lead-in's first
 * step it leans on the chord tone nearest the new third, and the landing is the new third (both accented) */
static void pk_long(pk_ev_t *e, uint32_t s, int32_t c, int32_t base, uint32_t vel)
{
    if (s == 0u)
        pk_note(e, polka.landed || !base ? pk_tone(&polka.cur, 2, c) : base, polka.landed ? vel + 14u : vel);
    else if (pk_in_trans(s) == 0)
        pk_note(e, pk_ct_near(&polka.cur, pk_tone(&polka.tgt, 2, c)), vel + 14u);
    else
        e->time = ST_TIE;
}

/* X: the clarinet's virtuoso runs less mechanical (every meter: 3/4 and 6/8 on the steps their bars keep). Now and then:
 *  - a sixteenth split into two 32nds (RATCH x2, the second note in n2): a chromatic passing note between two notes
 *    a whole step apart (C C# D), a scale step between wider ones, a neighbour on a repeated note;
 *  - the run's last bar slides chromatically into its last note (G A-flat A | B-flat), the last two in 32nds;
 *  - the bar before a run starts: a chromatic pickup in 32nds down into its first note (D D-flat C B | B-flat on 1);
 *  - accents: the beats a little louder, the notes between a little softer.
 * pk_rand by bar and step: the same each time a step asks */
static int32_t pk_vnote(uint32_t s)
{
    return s < pk_len() ? pk_cell_note(C_VIRT, &polka.cur, s, 0, 0, 0) : 0;
}
static void pk_virt_shape(pk_ev_t *e, uint32_t cell, uint32_t s)
{
    uint32_t b = polka.song_bars, ph = b / 4u, j = b % 4u, runlen = 2u + (pk_rand(ph * 7u + 3u) & 1u), len = pk_len();
    uint32_t r = pk_rand(b * 8u + s + 977u) % 100u;
    int32_t p, q, d;
    if (polka.sec != PK_SONG || pk_in_trans(s) >= 0)
        return;
    if (cell != C_VIRT) {                              /* the bar before a run: the chromatic pickup */
        uint32_t nb = b + 1u;
        if (j != 3u || !((nb / 4u) & 1u) || s + 2u < len || pk_arranging(PK_CLAR) || pk_rand(nb * 5u + 31u) % 100u >= 60u)
            return;
        p = pk_oct(pk_pitch(&polka.cur, pk_ct(&polka.cur, PK_ANCHOR, 0)));   /* the run's first note */
        d = s + 2u == len ? 4 : 2;
        pk_note(e, p + d, 92u);
        e->n2 = (uint8_t)(p + d - 1);
        return;
    }
    if (j >= runlen || pk_role(PK_CLAR) == AR_FILL)
        return;
    if (e->time == ST_TIE && s && !pk_beat(s) && s + 1u < len && r < 50u) {   /* an eighth: its second half two */
        p = pk_vnote(s - 1u);                                                 /* 32nds, a chromatic way in */
        q = pk_vnote(s + 1u);
        if (p > 0 && q > 0) {
            d = q > p ? 1 : q < p ? -1 : (r & 1u) ? 1 : -1;
            if (q == p) {
                pk_note(e, q + d, 90u);
                e->n2 = (uint8_t)q;
            } else {
                pk_note(e, q - 2 * d, 90u);
                e->n2 = (uint8_t)(q - d);
            }
        }
        return;
    }
    if (e->time != ST_NOTE)
        return;
    e->vel = (uint8_t)(pk_oom(s) ? e->vel + 6u : !pk_beat(s) ? e->vel - 10u : e->vel - 4u);
    if (j + 1u == runlen && pk_rand(ph * 13u + 7u) % 100u < 45u && s >= len / 2u) {   /* the chromatic slide home */
        int32_t t = 0, n1, n2, ref = 0;
        uint32_t k, kl = 0, st;
        for (k = len; k-- > 0;)                        /* (the last note, and the notes just before it) */
            if ((t = pk_vnote(k)) > 0) {
                kl = k;
                break;
            }
        if (t <= 0 || kl < 3u)
            return;
        n1 = pk_vnote(kl - 1u);
        n2 = pk_vnote(kl - 2u);
        st = n1 <= 0 ? kl : n2 > 0 ? kl - 2u : kl - 1u;   /* (three notes, or two in 6/8's swing, or none) */
        if (st == kl || s < st || s > kl)
            return;
        for (k = st; k-- > 0;)                         /* (from the side the note before it is on) */
            if ((ref = pk_vnote(k)) > 0)
                break;
        d = ref <= t ? 1 : -1;
        if (s == kl)
            return;
        if (s + 1u == kl) {
            e->note[0] = (uint8_t)(t - 2 * d);
            e->n2 = (uint8_t)(t - d);
        } else
            e->note[0] = (uint8_t)(t - 3 * d);
        return;
    }
    q = pk_vnote(s + 1u);
    p = e->note[0];
    if (q <= 0 || r >= 45u || s + 1u >= len)
        return;
    d = q - p;
    if (d == 2 || d == -2)
        e->n2 = (uint8_t)(p + d / 2);                  /* chromatic passing */
    else if (d >= 3 && d <= 5)
        e->n2 = (uint8_t)pk_scale_step(&polka.cur, p, 1);
    else if (d <= -3 && d >= -5)
        e->n2 = (uint8_t)pk_scale_step(&polka.cur, p, -1);
    else if (!d)
        e->n2 = (uint8_t)pk_scale_step(&polka.cur, p, 1);
    else if (r < 12u)                                  /* a half step: the neighbour on the other side */
        e->n2 = (uint8_t)pk_scale_step(&polka.cur, p, -d);
}

/* the clarinet: 1 long tones, 2 harmony above the tune, 3 the tune with runs, 4 more runs, 5 virtuoso runs every
 * other phrase (pk_virt). In the intro's last bar it plays the pickup run whatever its level */
static void pk_clar(pk_ev_t *e, uint32_t lvl, uint32_t cell, uint32_t s)
{
    if (polka.sec == PK_INTRO && cell == C_PICK8) {
        pk_melody(e, lvl >= 3u ? C_PICK16 : C_PICK8, s, 0, 0, lvl >= 3u ? 1u : 0u, 0, 104);
        return;
    }
    if (lvl == 1u) {
        pk_long(e, s, 66, 0, 76);
        return;
    }
    {
        uint32_t role = pk_role(PK_CLAR);
        if (role == AR_BACK) {                         /* X: the others' turn: a long tone */
            pk_long(e, s, 66, 0, 74);
            return;
        }
        if (role == AR_FILL)
            cell = C_MFILL;
        else if (lvl == 5u && pk_virt_bar() && !pk_arranging(PK_CLAR))
            cell = C_VIRT;
    }
    pk_melody(e, cell, s, 0, lvl == 2u, lvl >= 4u ? 2u : lvl == 3u ? 1u : 0u, 0, lvl >= 4u ? 104 : 100);
    if (lvl == 5u)
        pk_virt_shape(e, cell, s);
}

/* a little randomness: a hash of n and the PLAY count */
static uint32_t pk_rand(uint32_t n)
{
    uint32_t x = n * 2654435761u + polka.seed * 40503u + 0x9e37u;
    x ^= x >> 15;
    x *= 0x2c1b3c6du;
    x ^= x >> 12;
    return x;
}
/* bar `bar` of the section as a number for the rhythms (the song's bars counted) */
static uint32_t pk_bar_id(uint32_t bar)
{
    return polka.sec == PK_SONG ? polka.song_bars + (bar != polka.bar) : bar + 97u * polka.sec;
}

/* the accordion's rhythms for levels 1..3, by meter, one picked per bar a little at random: X the chord, B the left
 * hand's bass (the root, then the fifth), H held, '.' rest. v0.31: calmer: 1 a chord held through the bar (now and
 * then struck again halfway), 2 the chords on the "pah"s, 3 the bass on the "oom"s and the chords on the "pah"s, with
 * a little push now and then. HELD: the bar a change lands on, and now and then a phrase's last bar */
static const char PK_ACC_44[3][5][9] = {
    {"XHHHHHHH", "XHHHHHHH", "XHHHXHHH", "XHHHHHHH", "XHHHXHHH"},
    {"..XH..XH", "..XH..XH", "..XH..X.", "..XH..XH", "..X...XH"},
    {"B.X.B.X.", "B.X.B.X.", "B.XHB.XH", "B.X.B.X.", "B.X.B.XX"},
};
static const char PK_ACC_34[3][5][7] = {
    {"XHHHHH", "XHHHHH", "XHHHXH", "XHHHHH", "XHHHHH"},
    {"..XHXH", "..XHXH", "..X.X.", "..XHXH", "..XH.."},
    {"B.X.X.", "B.X.X.", "B.XHXH", "B.X.X.", "B.X.XX"},
};
static const char PK_ACC_68[3][5][13] = {
    {"XHHHHHHHHHHH", "XHHHHHHHHHHH", "XHHHHHXHHHHH", "XHHHHHHHHHHH", "XHHHHHXHHHHH"},
    {"..XHXH..XHXH", "..XHXH..XHXH", "..X.X...X.X.", "..XHXH..XHXH", "..XHXH..XH.."},
    {"B.X.X.B.X.X.", "B.X.X.B.X.X.", "B.XHXHB.XHXH", "B.X.X.B.X.X.", "B.X.X.B.X.XX"},
};
static const char PK_HELD_44[3][9] = {"XHHHHHHH", "XHHHHHXH", "XHHHBHXH"};
static const char PK_HELD_34[3][7] = {"XHHHHH", "XHHHXH", "XHHBXH"};
static const char PK_HELD_68[3][13] = {"XHHHHHHHHHHH", "XHHHHHXHHHHH", "XHHHHHBHXHHH"};
static const char *pk_acc_rhythm(uint32_t lvl, uint32_t k, int held)
{
    lvl = (lvl - 1u) % 3u;
    k %= 5u;
    switch (polka.meter) {
    case M_34: return held ? PK_HELD_34[lvl] : PK_ACC_34[lvl][k];
    case M_68: return held ? PK_HELD_68[lvl] : PK_ACC_68[lvl][k];
    default: return held ? PK_HELD_44[lvl] : PK_ACC_44[lvl][k];
    }
}

/* the accordion: 1 held chords, 2 off-beat chords, 3 bass notes and chords, 4 a third below the tune, 5 the tune in
 * thirds. On a lead-in, levels 2 and 3 run into the new third with the right hand, level 1 leans towards it */
/* X (Thomas): the accordion's tune never needs to breathe: its notes join (legato, polka_set_level), each new key a
 * little accented, and only the bellows turning round leaves a short gap: at the end of a bar with many notes (5 or
 * more), else of every second bar (so every 4 to 8 notes), and the first note after it is pushed a little harder */
static uint32_t pk_acc_notes(uint32_t lvl, uint32_t cell)
{
    uint32_t k, n = 0, len = pk_len();
    int acc;
    for (k = 0; k < len; k++)
        n += pk_voice(cell, k, lvl == 4u ? -2 : 0, 0, lvl == 5u ? 1u : 0u, &acc) > 0;
    return n;
}
static int pk_acc_turn(uint32_t lvl, uint32_t cell, uint32_t sb)
{
    return polka.sec == PK_SONG && ((sb & 1u) || pk_acc_notes(lvl, cell) >= 5u);
}
static void pk_acc_bellows(pk_ev_t *e, uint32_t lvl, uint32_t cell, uint32_t s)
{
    uint32_t len = pk_len();
    if (polka.trans || pk_in_trans(s) >= 0)
        return;
    if (e->time == ST_NOTE)
        e->vel = (uint8_t)(e->vel + (s == 0u && polka.song_bars && pk_acc_turn(lvl, polka.bar ? pk_cell_at(polka.bar - 1u) : cell, polka.song_bars - 1u)
                                     ? 14u : 4u));
    else if (e->time == ST_TIE && s + 2u >= len && pk_acc_turn(lvl, cell, polka.song_bars)) {
        int acc;
        if (s + 1u == len || pk_voice(cell, s + 1u, lvl == 4u ? -2 : 0, 0, lvl == 5u ? 1u : 0u, &acc) > 0)
            e->time = ST_REST;                         /* (the bellows turn round) */
    }
}
static void pk_acc(pk_ev_t *e, uint32_t lvl, uint32_t cell, uint32_t s, uint32_t bar)
{
    int32_t t[3], j = pk_in_trans(s);
    uint32_t k, id = pk_bar_id(bar), r = pk_rand(id), vel;
    int land = polka.landed && bar == polka.bar;
    const char *rh;
    if (lvl >= 4u) {
        pk_melody(e, cell, s, lvl == 4u ? -2 : 0, 0, lvl == 5u ? 1u : 0u, lvl == 5u, 90);
        pk_acc_bellows(e, lvl, cell, s);
        return;
    }
    if (j >= 0) {                                      /* the lead-in */
        int32_t n3 = pk_tone(&polka.tgt, 2, pk_acc_centre(&polka.tgt) + 5);
        if (lvl == 1u) {
            if (j)
                e->time = ST_TIE;
            else {
                pk_triad_top(&polka.cur, n3, t);
                for (k = 0; k < 3u; k++)
                    pk_note(e, t[k], 88);
            }
        } else {
            int32_t p = pk_run(&polka.cur, n3, polka.lead_dir, (uint32_t)j);
            if (p)
                pk_note(e, p, 98);
            else
                e->time = ST_TIE;
        }
        return;
    }
    rh = pk_acc_rhythm(lvl, r >> 4, land || (polka.sec == PK_SONG && id % 4u == 3u && (r & 1u)));
    switch (rh[s]) {
    case 'X':
        if (land && !s)
            pk_triad_top(&polka.cur, pk_tone(&polka.cur, 2, pk_acc_centre(&polka.cur) + 5), t);
        else
            pk_triad(&polka.cur, t);
        vel = land && !s ? 96u : lvl == 1u ? 74u : (s & 1u) || !pk_oom(s) ? 82u : 76u;   /* (v0.31: softer off-beats) */
        for (k = 0; k < 3u; k++)
            pk_note(e, t[k], vel);
        break;
    case 'B':
        pk_triad(&polka.cur, t);
        pk_note(e, pk_tone(&polka.cur, s ? 4 : 0, t[0] - 7), 80);
        break;
    case 'H':
        e->time = ST_TIE;
        break;
    default:
        e->time = ST_REST;
        break;
    }
}

/* the trombone (v0.4, knob 3's levels 4 .. 6, here b 1 .. 3): with the clarinet, in parallel sixths or tenths below
 * on its runs and quick notes, in contrary motion on its long notes (b 1 only at a phrase's end; b 3 also on shorter
 * ones); its register moves against the tuba's and the baritone's (as the accordion's) on the chord knob.
 * b 2 slides into a strong beat now and then; b 3 slides up to them more often, from a fourth below out of a rest
 * (slower: the glissando), and drops at a phrase's end ("wah wah wah waah"). A lead-in runs into the new third */
#define PK_GLISS 70                       /* P_GLIDE while the showboat glissando slides */
static int pk_bone_lead;                  /* X: the trombone has the tune (its turn): an octave below, its own */
static int32_t pk_bone_centre(const pk_hx_t *h) { return 57 - 2 * h->reg; }
static int32_t pk_bone_ct_from(const pk_hx_t *h, int32_t p, int32_t dir)   /* the next chord tone above / below p */
{
    int32_t i;
    for (i = 1; i < 13; i++)
        if (pk_is_ct_pitch(h, p + dir * i))
            return p + dir * i;
    return p;
}
/* X (Thomas: "we don't play ze Jazz in here"): the root up to the 4th or 5th in a phrase slides now and then; 4 or
 * more quick notes in a row all going one way, now and then
 * (about 1 in 2) the trombone slides them: the first note, then a slow glissando straight to the last, held. The
 * steps it arrives on: pk_bone_gl (pk_bone: the slide into it, P_GLIDE slow) */
static uint8_t pk_bone_gl;
static void pk_bone_gliss(const pk_hx_t *h, int32_t *out)
{
    uint32_t k = 0, e, i;
    while (k < PK_STEPS) {
        int32_t d = 0;
        for (e = k + 1u; e < PK_STEPS && out[k] < PK_H && out[e] < PK_H; e++) {
            int32_t dd = out[e] > out[e - 1u] ? 1 : out[e] < out[e - 1u] ? -1 : 0;
            if (!dd || (d && dd != d))
                break;
            d = dd;
        }
        int32_t to = e - k >= 4u ? pk_ct_near(h, out[e - 1u]) : 0;   /* (the last note, held: a chord tone) */
        if (e - k >= 4u && (to - out[k]) * d > 2 && pk_rand(polka.song_bars * 8u + k + 917u) % 2u == 0u) {
            out[k + 1u] = to;                          /* (straight to the last note) */
            for (i = k + 2u; i < e; i++)
                out[i] = PK_H;
            pk_bone_gl |= (uint8_t)(1u << (k + 1u));
            k = e;
        } else
            k = e > k + 1u ? e - 1u : k + 1u;
    }
    for (k = 0; k + 1u < PK_STEPS; k++) {              /* the root up to the 4th or the 5th, now and then (1 in 3) */
        int32_t d;
        if (out[k] >= PK_H || ((out[k] - pk_tone(h, 0, out[k])) % 12 + 12) % 12)
            continue;
        for (e = k + 1u; e < PK_STEPS && out[e] == PK_H; e++)
            ;
        if (e >= PK_STEPS || out[e] >= PK_H || ((pk_bone_gl >> e) & 1u))
            continue;
        d = out[e] - out[k];
        if ((d == 5 || d == 7) && pk_rand(polka.song_bars * 8u + k + 1931u) % 3u == 0u)
            pk_bone_gl |= (uint8_t)(1u << e);
    }
}

/* the bar's line (a 4/4 cell's 8 steps: pitches, PK_H, PK_R) over harmony h */
static void pk_bone_line(uint32_t cell, const pk_hx_t *h, uint32_t b, int32_t *out)
{
    int32_t m[PK_STEPS], c = pk_bone_centre(h), off = -5, bp = 0, tp = 0;
    uint32_t k, j, dur, cl = polka.level[PK_CLAR], phrase_end = polka.sec == PK_SONG && polka.song_bars % 4u == 3u;
    int lead = pk_bone_lead;
    if (cl == 5u && pk_virt_bar() && !pk_arranging(PK_CLAR) && !lead)
        cell = C_VIRT;                                 /* (with the clarinet's virtuoso runs) */
    for (k = 0; k < PK_STEPS; k++)
        out[k] = PK_R;
    if (cell == C_VIRT)
        pk_virt(h, m);
    else if (PK_HAS_CELL(cell))
        pk_resolve(cell, h, 0, cl >= 4u ? 2u : cl == 3u ? 1u : 0u, m);
    else
        return;
    for (k = 0; k < PK_STEPS; k++)                     /* the sixth or the tenth below: the one nearer its register */
        if (m[k] < PK_H) {
            int32_t a = pk_pitch(h, m[k] - 5), d = pk_pitch(h, m[k] - 9);
            off = lead ? -7 : (a > c ? a - c : c - a) <= (d > c ? d - c : c - d) ? -5 : -9;
            break;
        }
    for (k = 0; k < PK_STEPS; k++) {
        int32_t x;
        if (m[k] >= PK_H) {
            out[k] = m[k];
            continue;
        }
        for (dur = 1u, j = k + 1u; j < PK_STEPS && m[j] == PK_H; j++)
            dur++;
        x = pk_pitch(h, m[k] + off);
        if (dur >= 3u && !pk_is_ct_pitch(h, x))
            x = pk_ct_near(h, x);
        if (!lead && bp && dur >= (b == 3u ? 3u : 4u) && (b >= 2u || phrase_end)) {   /* contrary motion */
            int32_t y = m[k] > tp ? pk_bone_ct_from(h, bp, -1) : m[k] < tp ? pk_bone_ct_from(h, bp, 1)
                                                              : pk_ct_near(h, bp);
            if (y >= c - 9 && y <= c + 9)
                x = y;
        }
        while (x > 67)
            x -= 12;
        while (x < 45)
            x += 12;
        if (!lead) {                                   /* X: its tricky notes (pk_2nd; no climbing over the */
            int32_t y = pk_2nd(h, x, pk_oct(pk_pitch(h, m[k])), k && out[k - 1u] == PK_R ? 0 : bp, !(k & 1u), dur,
                               k + 200u, 0);           /* clarinet, it is a trombone) */
            if (y <= 0) {
                out[k] = y ? PK_R : PK_H;
                tp = m[k];
                continue;
            }
            x = y;
        }
        out[k] = x;
        bp = x;
        tp = m[k];
    }
    pk_bone_gl = 0;
    if (!lead)
        pk_bone_gliss(h, out);
}
/* a slide into the note on step s (the line's l): b 2 now and then on an "oom", b 3 on half the strong beats */
static int pk_bone_slides(uint32_t b, uint32_t s, uint32_t bar, const int32_t *l)
{
    uint32_t r = pk_rand(pk_bar_id(bar) * 31u + s + 7u) & 255u;
    int32_t v;
    if (b < 2u || !s || s >= pk_len() || !pk_oom(s))
        return 0;
    v = pk_map(l, s);
    return v < PK_H && r < (b == 3u ? 128u : 64u);
}
/* X (Thomas): a lead-in (the knob turned before the bar's last two beats, or its last) is now and then (4 in 10) the
 * trombone's low V sliding up into the new chord's root on the bar line, louder as it goes; bar sb's lead-in */
static int pk_bone_v1(uint32_t sb)
{
    return polka.sec == PK_SONG && pk_rand(sb * 7u + 4441u) % 10u < 4u;
}
/* X: a slide (pk_bone_gl, on the line's 4/4 steps) arrives on the meter's step s: 3/4 and 6/8 by pk_map's steps (3/4's
 * dropped beat 2: a note carried on to step 2) */
static int pk_gl_at(uint32_t s, const int32_t *l)
{
    static const int8_t M34[6] = {0, 1, 4, 5, 6, 7};
    static const int8_t M68[12] = {0, -1, 1, -1, 2, 3, 4, -1, 5, -1, 6, 7};
    int32_t src;
    if (s >= pk_len())
        return 0;
    src = polka.meter == M_34 ? M34[s] : polka.meter == M_68 ? M68[s] : (int32_t)s;
    if (src < 0)
        return 0;
    if ((pk_bone_gl >> src) & 1u)
        return 1;
    return polka.meter == M_34 && s == 2u && l[4] == PK_H && (pk_bone_gl & 0x0Cu);
}
static void pk_bone(pk_ev_t *e, uint32_t b, uint32_t cell, uint32_t s, uint32_t bar)
{
    int32_t l[PK_STEPS], j = pk_in_trans(s), v, nv;
    uint32_t len = pk_len();
    if (j >= 0 && pk_bone_v1(polka.song_bars)) {   /* X: low V, sliding up into the new root */
        int32_t r = pk_tone(&polka.tgt, 0, pk_bone_centre(&polka.tgt)), lv = r - 5;
        uint32_t last = polka.trans == 2u ? 3u : 1u;
        if (lv < 45)
            lv += 12, r += 12;
        if (j == 0)
            pk_note(e, lv, 84);
        else if ((uint32_t)j == last) {
            pk_note(e, r, 124);                        /* (louder as it slides: bravado) */
            e->glide = PK_GLISS;
        } else
            e->time = ST_TIE;
        if ((uint32_t)j + 1u == last)
            e->slide = 1;
        return;
    }
    if (s == 0u && polka.landed && polka.song_bars && pk_bone_v1(polka.song_bars - 1u)) {
        e->time = ST_TIE;                              /* (still on the root it slid to) */
        return;
    }
    if (j >= 0) {                                      /* the lead-in: into the new third */
        int32_t p = pk_run(&polka.cur, pk_tone(&polka.tgt, 2, pk_bone_centre(&polka.tgt)), polka.lead_dir, (uint32_t)j);
        if (p)
            pk_note(e, p, 96);
        else
            e->time = ST_TIE;
        return;
    }
    if (s == 0u && polka.landed) {
        pk_note(e, pk_tone(&polka.cur, 2, pk_bone_centre(&polka.cur)), 100);
        return;
    }
    uint32_t role = pk_role(PK_ACC);
    pk_bone_lead = role == AR_LEAD || role == AR_FILL;
    if (role == AR_BACK) {                             /* X: the others' turn: a long tone */
        pk_long(e, s, pk_bone_centre(&polka.cur), 0, 80);
        return;
    }
    if (role == AR_FILL && b < 3u)
        cell = C_MFILL;
    if (b == 3u && polka.sec == PK_SONG && polka.song_bars % 4u == 3u && s + 8u >= len &&
        (role == AR_FILL || !pk_arranging(PK_ACC))) {   /* the wah-wah drop (X, in turns: its fill) */
        int32_t c = pk_tone(&polka.cur, 2, pk_bone_centre(&polka.cur)), i = (int32_t)(s - (len - 8u)) / 2;
        if (s + 2u == len) {
            pk_note(e, c, 100);
            e->slide = 1;
        } else if (s + 1u == len) {
            pk_note(e, c - 2, 84);
            e->glide = PK_GLISS;
        } else if (!(s & 1u))
            pk_note(e, c + 3 - i, 96);
        else
            e->time = ST_REST;
        return;
    }
    pk_bone_line(cell, &polka.cur, b, l);
    v = pk_map(l, s);
    nv = s + 1u < len ? pk_map(l, s + 1u) : PK_R;
    if (v == PK_H)
        e->time = ST_TIE;
    else if (v == PK_R) {
        if (b == 3u && nv < PK_H && pk_bone_slides(b, s + 1u, bar, l)) {   /* a scoop from a fourth below */
            pk_note(e, nv - 5, 80);
            e->slide = 1;
        } else
            e->time = ST_REST;
    } else {
        int in = pk_bone_slides(b, s, bar, l);
        uint32_t k, n = 1u;
        for (k = s + 1u; k < len && pk_map(l, k) == PK_H; k++)
            n++;
        if (n >= (polka.meter == M_68 ? 4u : 3u) && !pk_is_ct_pitch(&polka.cur, v))
            v = pk_ct_near(&polka.cur, v);             /* (a long note in this meter: a chord tone) */
        int gl = pk_gl_at(s, l), gl_from = pk_gl_at(s + n, l);   /* (n: past its held steps) */
        pk_note(e, v, gl ? 124 : gl_from ? 84 : in ? 104 : 92);   /* (X: louder as it slides up: bravado) */
        if ((in && b == 3u) || gl)
            e->glide = PK_GLISS;
    }
    if (v != PK_R && nv < PK_H && (pk_bone_slides(b, s + 1u, bar, l) ||
                                   pk_gl_at(s + 1u, l)))
        e->slide = 1;                                  /* (this note, or held, slides into the next) */
}

/* the baritone: 1 long tones, 2 oom-pah, 3 oom-pah with a pickup, 4 a tenth below the tune, 5 the tune an octave
 * down. On a lead-in it leans on the chord tone next to the new third (level 3 then steps into it chromatically) and
 * lands on the new third at the bar line */
static void pk_horn(pk_ev_t *e, uint32_t lvl, uint32_t cell, uint32_t s)
{
    int32_t j = pk_in_trans(s);
    uint32_t len = pk_len();
    if (lvl == 5u) {
        uint32_t role = pk_role(PK_HORN);
        if (role == AR_BACK)
            lvl = 2u;                                  /* X: the others' turn: oom-pah */
        else if (role == AR_FILL)
            cell = C_MFILL;
    }
    if (lvl >= 4u) {
        pk_melody(e, cell, s, lvl == 4u ? -9 : -7, 0, 0, 0, 92);
        return;
    }
    if (lvl == 1u) {
        pk_long(e, s, pk_horn_centre(&polka.cur), pk_horn_pah(&polka.cur), 76);
        return;
    }
    if (j >= 0 && s + 2u >= len) {
        int32_t n3 = pk_tone(&polka.tgt, 2, pk_horn_centre(&polka.tgt)), ln = pk_ct_near(&polka.cur, n3);
        if (s + 2u == len)
            pk_note(e, ln, 94);
        else if (lvl == 3u && (ln > n3 + 1 || ln < n3 - 1))   /* (not when the lean is a semitone away already) */
            pk_note(e, n3 + (ln > n3 ? 1 : -1), 86);
        else
            e->time = ST_REST;
        return;
    }
    if (s == 0u && polka.landed)
        pk_note(e, pk_tone(&polka.cur, 2, pk_horn_centre(&polka.cur)), 94);
    else if (pk_pah(s))                                /* (6/8: pa-pa, the second softer) */
        pk_note(e, pk_horn_pah(&polka.cur), polka.meter == M_68 && (s == 4u || s == 10u) ? 70 : 80);
    else if (lvl == 3u && s + 1u == len && !polka.trans)
    {                                                  /* a pickup into the next "pah"; X: over the I not so */
        int32_t pah = pk_horn_pah(&polka.cur), pu = pah - 2;   /* often the key's 4th (E-flat into F): then now and */
        uint32_t r = pk_rand(polka.song_bars * 3u + 71u) % 4u; /* then the semitone below, or the step above */
        if (polka.cur.fn == FN_I && ((pu - pk_tone(&polka.cur, 0, pu)) % 12 + 12) % 12 == 5 && r)
            pu = r == 1u ? pah - 1 : pah + 2;
        pk_note(e, pu, 70);
    }
    else
        e->time = ST_REST;
}

/* the tuba: 1 the root on the one, 2 root and fifth on the "oom"s (3/4: the fifth every other bar), 3 .. and a lift
 * into each phrase, 4 .. and a pickup on the last beat, 5 walking eighths. A prepared change walks into the new root:
 * on the last two beats from the root sounding up (down) the scale (B-flat, C D | E-flat), on the last beat alone by
 * the semitone next to it */
static void pk_tuba(pk_ev_t *e, uint32_t lvl, uint32_t s, uint32_t bar)
{
    const pk_hx_t *h = &polka.cur;
    int32_t rd = pk_tuba_root(h), r = pk_pitch(h, rd), f, j = pk_in_trans(s);
    uint32_t len = pk_len(), m = polka.meter, fs = m == M_68 ? 6u : m == M_34 ? 99u : 4u;   /* (fs: the fifth's step) */
    int phrase_end = polka.sec == PK_SONG && (polka.song_bars % 4u) == 3u;
    f = pk_tone(h, 4, r <= 41 ? r + 7 : r - 5);
    if (j >= 0) {                                      /* the walk into the new root */
        int32_t td = pk_tuba_root(&polka.tgt), dir = pk_pitch(&polka.tgt, td) >= r ? -1 : 1;
        if (polka.trans == 2u && s + 4u == len)
            pk_note(e, r, 106);
        else if (polka.trans == 2u && s + 2u >= len)
            pk_note(e, pk_pitch(&polka.tgt, td + dir * (s + 2u == len ? 2 : 1)), s + 2u == len ? 104 : 110);
        else if (polka.trans == 1u && s + 2u == len)
            pk_note(e, pk_pitch(&polka.tgt, td) + dir, 110);
        else
            e->time = ST_TIE;
        return;
    }
    if (lvl >= 5u) {                                   /* eighths: R 3 5 3 / R 5 8 5 (and the meter's own) */
        static const int8_t W[PK_NMETER][2][6] = {
            {{0, 2, 4, 2}, {0, 4, 7, 4}},
            {{0, 2, 4}, {0, 4, 2}},
            {{0, 2, 4, 7, 4, 2}, {0, 4, 2, 4, 2, 1}},
        };
        if (s & 1u) {
            e->time = ST_TIE;
            return;
        }
        if (phrase_end && s + 2u == len) {
            pk_note(e, pk_pitch(h, rd - 1), 92);       /* the step below the root, back into it */
            return;
        }
        pk_note(e, pk_pitch(h, rd + W[m % PK_NMETER][bar & 1u][(s >> 1) % 6u]), s ? 90 : 112);
        return;
    }
    if (lvl >= 3u && phrase_end && s >= (m == M_34 ? 2u : len / 2u)) {   /* the third, then the fifth: a lift */
        if (s & 1u)
            e->time = ST_TIE;
        else if (s == (m == M_34 ? 2u : len / 2u) || s + 2u == len)
            pk_note(e, pk_pitch(h, rd + (s + 2u == len ? 4 : 2)), 96);
        else
            e->time = ST_REST;
        return;
    }
    if (s == 0u)                                       /* (3/4: every other bar the fifth on the one) */
        pk_note(e, m == M_34 && lvl >= 2u && (pk_bar_id(bar) & 1u) && !polka.landed ? f : r, polka.landed ? 120 : 112);
    else if (s == fs && lvl >= 2u)
        pk_note(e, f, 96);
    else if (s + 2u == len && lvl >= 4u)
        pk_note(e, pk_pitch(h, rd + 2), 84);           /* oom-pa-oom-ba: the third on the last beat */
    else
        e->time = s == 1u || s == fs + 1u || (lvl == 1u && s < len / 2u) ? ST_TIE : ST_REST;
}

/* a chord as each instrument plays it (the endings, the breaks' hits) */
static void pk_chord_of(pk_ev_t *e, uint32_t ins, uint32_t lvl, const pk_hx_t *h, uint32_t vel)
{
    int32_t t[3];
    uint32_t k;
    switch (ins) {
    case PK_TUBA:
        pk_note(e, pk_pitch(h, pk_tuba_root(h)), vel);
        break;
    case PK_HORN:
        pk_note(e, lvl >= 4u ? pk_tone(h, 0, 58) : pk_horn_pah(h), vel);
        break;
    case PK_ACC:
        if (polka.bone) {                              /* the trombone: the third */
            pk_note(e, pk_tone(h, 2, 57 - 2 * h->reg), vel);
            break;
        }
        pk_triad(h, t);
        for (k = 0; k < 3u; k++)
            pk_note(e, t[k] + (lvl >= 2u ? 12 : 0), vel);
        break;
    default:
        pk_note(e, pk_tone(h, lvl <= 2u ? 2 : 0, lvl == 1u ? 66 : 72), vel);
        break;
    }
}
/* the endings' chord (the key's I or V7, in the middle register) */
static void pk_end_chord(pk_ev_t *e, uint32_t ins, uint32_t lvl, int32_t fn, uint32_t vel)
{
    pk_hx_t h;
    h.key = polka.key;
    h.fn = (int8_t)fn;
    h.reg = 0;
    h.mode = polka.cur.mode;
    pk_chord_of(e, ins, lvl, &h, vel);
}

/* the break's caller: the clarinet, else the accordion, else the baritone (NPART: nobody) */
static uint32_t pk_caller(void)
{
    return polka.level[PK_CLAR] ? PK_CLAR : polka.level[PK_ACC] ? PK_ACC : polka.level[PK_HORN] ? PK_HORN : NPART;
}

/* a break's bar (v0.31: two): 0 a unison stop hit (grand: a chord held), the caller's quick fill on the second half
 * and the tuba walking into bar 1; 1 the new key's V7, held, the tuba walking up into the new I and the caller's
 * pickup */
static void pk_break_event(pk_ev_t *e, uint32_t ins, uint32_t lvl, uint32_t bar, uint32_t s)
{
    pk_hx_t h = pk_hx_at(bar);
    uint32_t len = pk_len();
    int grand = pk_grand(), caller = ins == pk_caller();
    int32_t p;
    if (caller && (bar || s >= 2u)) {                  /* the fill (after the hit), the pickup */
        p = pk_cell_note(pk_cell_at(bar), &h, s, ins == PK_HORN || (ins == PK_ACC && polka.bone) ? -7 : 0, 0, grand ? 0u : 1u);
        if (!p || (!bar && p < 0 && grand))
            e->time = ST_TIE;
        else if (p < 0)
            e->time = ST_REST;
        else
            pk_note(e, p, !bar ? 104 : 100 + 2 * s);
        return;
    }
    if (!bar) {
        if (ins == PK_TUBA && s + 4u >= len && !(s & 1u)) {   /* the walk into bar 1's root */
            pk_hx_t n = pk_hx_at(1);
            int32_t td = pk_tuba_root(&n);
            pk_note(e, pk_pitch(&n, td + (grand ? 1 : -1) * (s + 4u == len ? 2 : 1)), grand ? 104 : 96);
            return;
        }
        if (!s)
            pk_chord_of(e, ins, lvl, &h, grand ? 124 : 118);
        else
            e->time = grand || s == 1u ? ST_TIE : ST_REST;
        return;
    }
    {
        pk_hx_t i = h;
        i.fn = FN_I;
        if (ins == PK_TUBA) {                          /* V (a fourth below the I), then up the scale into it */
            int32_t td = pk_tuba_root(&i);
            if (!s || s + 4u == len || s + 2u == len)
                pk_note(e, pk_pitch(&i, td - (!s ? 3 : s + 4u == len ? 2 : 1)), !s ? 112 : 100);
            else
                e->time = ST_TIE;
        } else if (!s)
            pk_chord_of(e, ins, ins == PK_ACC ? 1u : lvl, &h, grand ? 104 : 96);   /* (the accordion held, low) */
        else
            e->time = ST_TIE;
    }
}

/* the intro's bars before the last (that one: everyone as their level, the clarinet's pickup). 1: the step is the
 * intro's own.
 * IN_WALK (v0.5): bars 1 and 2 the tuba alone, walking eighths; bar 3 the baritone's oom-pah and the accordion's
 *   off-beat chords join it.
 * IN_FANFARE (v0.5): a fanfare: the clarinet (or the baritone, an octave down, if the clarinet is off) plays a tune
 *   (up the chord, a leap, down the chord) over the band's held chords on each bar's one, the tuba on every "oom".
 * IN_VAMP: bars 1 and 2 the tuba and the baritone's oom-pah, bar 3 the accordion joins and swells.
 * IN_HITS (v0.41): the whole band's stop hits, a chord on the "oom"s (BUM . BUM), the rest silent.
 * IN_SQUEEZE (v0.41): bar 1 and 2 the accordion alone, the chord on every beat; bar 3 the brass's oom-pah joins it.
 * (No accordion, or the trombone on knob 3: the vamp instead.) Softer at first (PK_INTROS vs) */
static int pk_intro_event(pk_ev_t *e, uint32_t ins, uint32_t lvl, uint32_t bar, uint32_t s)
{
    uint32_t len = pk_len(), style = PK_INTROS[polka.intro % PK_NINTRO].style;
    if (bar + 1u >= PK_INTRO_BARS)
        return 0;                                      /* (the last bar: everyone as their level) */
    if (style == IN_SQUEEZE && (polka.bone || !polka.level[PK_ACC]))
        style = IN_VAMP;
    if (style == IN_FANFARE) {
        static const uint8_t FAN[3] = {C_ARP_UP, C_LEAP, C_ARP_DN};
        uint32_t lead = polka.level[PK_CLAR] ? PK_CLAR : PK_HORN;
        if (ins == lead) {
            pk_melody(e, FAN[bar % 3u], s, ins == PK_HORN ? -7 : 0, 0, 0, 0, 106);
            return 1;
        }
        if (ins == PK_TUBA) {
            if (pk_oom(s))
                pk_note(e, pk_pitch(&polka.cur, pk_tuba_root(&polka.cur)), s ? 100 : 112);
            else
                e->time = s & 1u ? ST_TIE : ST_REST;
            return 1;
        }
        if (s == 0u)
            pk_end_chord(e, ins, ins == PK_ACC ? 1u : lvl, polka.cur.fn, 96);
        else
            e->time = s + 2u >= len ? ST_REST : ST_TIE;
        return 1;
    }
    if (style == IN_WALK) {
        if (ins == PK_TUBA) {
            pk_tuba(e, 5, s, bar);
            return 1;
        }
        if (bar < 2u || ins == PK_CLAR || (ins == PK_ACC && polka.bone))
            return 1;                                  /* (the tuba alone; then the brass and the squeezebox) */
        if (ins == PK_HORN)
            pk_horn(e, 2, C_NCELL, s);
        else
            pk_acc(e, 2, C_NCELL, s, bar);
        return 1;
    }
    if (style == IN_HITS) {                            /* BUM . BUM (3/4: BUM . BUM on 1 and 2) */
        uint32_t h2 = polka.meter == M_34 ? 2u : len / 2u;
        if (s == 0u || s == h2)
            pk_end_chord(e, ins, lvl, polka.cur.fn, s ? 112 : 120);
        else
            e->time = s == 1u || s == h2 + 1u ? ST_TIE : ST_REST;
        return 1;
    }
    switch (ins) {
    case PK_TUBA:
    case PK_HORN:
        if (style == IN_SQUEEZE && bar < 2u)
            return 1;                                  /* (the squeezebox alone) */
        if (ins == PK_TUBA)
            pk_tuba(e, 2, s, bar);
        else
            pk_horn(e, 2, C_NCELL, s);
        return 1;
    case PK_ACC:
        if (polka.bone)
            return 1;                                  /* (the trombone waits for the last bar, as the clarinet) */
        if (bar == 2u || style == IN_SQUEEZE) {        /* the chord again on every beat (the swell: louder) */
            if (s & 1u)
                e->time = ST_TIE;
            else {
                int32_t t[3];
                uint32_t k;
                pk_triad(&polka.cur, t);
                for (k = 0; k < 3u; k++)
                    pk_note(e, t[k], bar == 2u ? 60 + 50 * s / len : 84);
            }
            return 1;
        }
        return 1;
    default:
        return 1;                                      /* (the clarinet waits for the last bar) */
    }
}

/* the outro's ending bars: the chords on the meter's beats (ta . ta DA: the I, the V7 on the bar's second-to-last
 * beat, the I on the last; BUM BUM on the "oom"s; a long I) */
static int pk_ending_event(pk_ev_t *e, uint32_t ins, uint32_t lvl, uint32_t bar, uint32_t s)
{
    uint32_t o = polka.outro % PK_NOUTRO, eb = PK_OUTROS[o].end_bar, len = pk_len(), h2 = polka.meter == M_34 ? 2u : len / 2u;
    if (bar >= PK_OUTRO_BARS) {                        /* after the 4 bars: the fermata, the last chord held (v0.4) */
        e->time = s < len * 3u / 4u ? ST_TIE : ST_REST;
        return 1;
    }
    if (bar < eb)
        return 0;
    switch (PK_OUTROS[o].end) {
    case END_TADA:                                     /* ta (I) . ta (V7) DA (I) */
        if (s == 0u || s + 2u == len)
            pk_end_chord(e, ins, lvl, FN_I, s ? 120 : 104);
        else if (s + 4u == len)
            pk_end_chord(e, ins, lvl, FN_V, 96);
        else
            e->time = s == 1u || s + 1u == len ? ST_TIE : ST_REST;
        return 1;
    case END_HOLD:                                     /* one long I to the end */
        if (bar == eb && s == 0u)
            pk_end_chord(e, ins, lvl, FN_I, 112);
        else
            e->time = ST_TIE;                          /* (into the fermata) */
        return 1;
    default:                                           /* BUM . BUM */
        if (s == 0u || s == h2)
            pk_end_chord(e, ins, lvl, FN_I, s ? 124 : 116);
        else
            e->time = s == 1u || s > h2 ? ST_TIE : ST_REST;
        return 1;
    }
}

/* the step of instrument ins at step s of bar `bar` of the section */
static pk_ev_t polka_event(uint32_t ins, uint32_t bar, uint32_t s)
{
    pk_ev_t e = {0, {0, 0, 0}, ST_REST, 0, 0, 0, 0};
    uint32_t lvl = polka.level[ins], cell;
    if (!lvl || polka.sec == PK_IDLE || polka.guest_held[ins] || polka.guest_bars[ins])
        return e;                                      /* (X: a guest on the external keyboard plays its part) */
    if (polka.sec == PK_OUTRO && pk_ending_event(&e, ins, lvl, bar, s))
        return e;
    if (polka.sec == PK_BREAK) {
        pk_break_event(&e, ins, lvl, bar, s);
        return e;
    }
    if (polka.sec == PK_INTRO && pk_intro_event(&e, ins, lvl, bar, s))
        return e;
    cell = pk_cell_at(bar);
    switch (ins) {
    case PK_CLAR:
        pk_clar(&e, lvl, cell, s);
        break;
    case PK_ACC:
        if (lvl >= 4u)
            pk_bone(&e, lvl - 3u, cell, s, bar);
        else
            pk_acc(&e, PK_ACC_PART[lvl & 3u], cell, s, bar);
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

/* the step as the band's other goings-on change it (polka_sound.c): on the crowd's "Hey!" the soloists rest; while
 * the singer sings, the clarinet and the trombone play a little softer */
static void pk_event_after(pk_ev_t *e, uint32_t ins, uint32_t bar, uint32_t s)
{
    int solo = ins == PK_CLAR || ins == PK_ACC;
    if (!solo || polka.sec == PK_IDLE)
        return;
    if (polka.hey_beat && bar == polka.bar && (s >> 1) == (polka.s >> 1) && polka.sec == PK_SONG) {
        e->time = ST_REST;
        e->slide = 0;
        return;
    }
    if (polka.duck && e->time == ST_NOTE && (ins == PK_CLAR || polka.bone))
        e->vel = (uint8_t)(e->vel * 3u / 4u);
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
    if (e->slide)
        st->flags |= SF_SLIDE;
    if (e->n2 && e->time == ST_NOTE)
        step_set_ratchet(st, 2u);
}

/* the intro's crescendo: the velocity of bar `bar` */
static void pk_intro_vel(pk_ev_t *e, uint32_t bar)
{
    if (polka.sec == PK_INTRO && e->time == ST_NOTE)
        e->vel = (uint8_t)(e->vel * PK_INTROS[polka.intro % PK_NINTRO].vs[bar < PK_INTRO_BARS ? bar : PK_INTRO_BARS - 1u] /
                           100u);
}

/* X (Thomas): the leading tone resolves, in either of two ways (both in play, so it is not always the same). The
 * baritone or the trombone on the old chord's note a semitone under the new root (A over F7 going to B-flat) must not
 * leap to the new chord's third (D: it sounds like a major 7th falling to the 3rd). Before the bar line, when the change
 * is known (1 in 2): it leaves the A on the bar's last sixteenth for the old chord's fifth or seventh next to the new
 * third (C or E-flat, then D is fine). On the new chord, if its first note would leap from the A to the third: it goes
 * up to the root (B-flat) or now and then (1 in 3) down to the fifth (F) instead */
static void pk_resolve_lt(pk_ev_t *e, uint32_t i)
{
    int32_t p = e->time == ST_NOTE && e->n == 1u ? e->note[0] : polka.last_n[i], n, r;
    if (!p || polka.sec == PK_IDLE || !(i == PK_HORN || (i == PK_ACC && polka.bone)))
        return;
    if (polka.s + 1u == pk_len() && polka.sec == PK_SONG) {                    /* (the bar's last sixteenth: start somewhere else) */
        pk_hx_t nh = polka.cur;
        int32_t t3, a, b;
        if (polka.trans || polka.req_pos == polka.pos || e->time == ST_REST)
            return;
        nh.fn = (int8_t)pk_pos_fn(polka.req_pos);
        nh.reg = (int8_t)pk_pos_reg(polka.req_pos);
        if (pk_tone(&nh, 0, p + 1) != p + 1 || pk_rand(polka.song_bars * 3u + i + 389u) & 1u)
            return;
        t3 = pk_tone(&nh, 2, p);
        a = t3 - 2;                                    /* (the old fifth, C) */
        b = t3 + 1;                                    /* (the old seventh, E-flat) */
        a = pk_is_ct_pitch(&polka.cur, a) ? a : 0;
        b = pk_is_ct_pitch(&polka.cur, b) ? b : 0;
        if (a && b)
            a = pk_rand(polka.song_bars + i + 77u) & 1u ? a : b;
        else if (!a)
            a = b;
        if (a) {
            pk_note(e, a, 84);
            e->slide = 0;
        }
        return;
    }
    if (e->time != ST_NOTE || e->n != 1u || !polka.last_n[i] ||
        (polka.last_fn[i] == polka.cur.fn && polka.last_key[i] == polka.cur.key))
        return;                                        /* (only its first note on a new chord) */
    p = polka.last_n[i];
    n = e->note[0];
    r = pk_tone(&polka.cur, 0, p + 1);                 /* (the new root nearest above the old note) */
    if (r != p + 1 || ((n - pk_tone(&polka.cur, 2, n)) % 12 + 12) % 12)
        return;
    e->note[0] = (uint8_t)(pk_rand(polka.song_bars * 5u + i + 613u) % 3u ? r : r - 5);
}

#ifdef POLKA_TEST_HASH
static uint32_t polka_test_hash;           /* every step the band writes, hashed (tests/polka_ui_test.c: TimeWarp) */
#endif
/* seq.c seq_tick: step t->seq_idx of track t has just started (top: PLAY's first); write it, and the next one */
static __attribute__((noinline)) void polka_step(track_t *t, uint32_t top)
{
    uint32_t i = trk_index(t), len = t->p[P_SLEN] ? (uint32_t)t->p[P_SLEN] : 1u, nb, ns, k;
    pk_ev_t e;
    if (!i)
        polka_clock(top);
    e = polka_event(i, polka.bar, polka.s);
    pk_event_after(&e, i, polka.bar, polka.s);
    pk_intro_vel(&e, polka.bar);
    pk_resolve_lt(&e, i);
    pk_write(&t->step[t->seq_idx % NSTEP], &e);
    polka.n2[i][t->seq_idx & 1u] = e.n2;
#ifdef POLKA_NOTE_LOG
    if (polka.sec == PK_SONG)
        fprintf(stderr, "N %u %u %u %u %u %d %d\n", (unsigned)i, (unsigned)polka.song_bars, (unsigned)polka.s,
                (unsigned)e.time, (unsigned)e.note[0], (int)polka.cur.fn, (int)polka.cur.key);
#endif
#ifdef POLKA_TEST_HASH
    polka_test_hash = polka_test_hash * 1000003u ^ (i | (uint32_t)e.time << 2 | (uint32_t)e.note[0] << 8 |
                                                    (uint32_t)e.vel << 16 | (uint32_t)e.n2 << 24);   /* (the tests) */
#endif
    if (e.time == ST_NOTE) {
        polka.last_n[i] = e.note[0];
        polka.last_fn[i] = polka.cur.fn;
        polka.last_key[i] = polka.cur.key;
    }
    else if (e.time == ST_REST)
        polka.last_n[i] = 0;
    if (i == PK_ACC && polka.bone && e.time == ST_NOTE)
        t->p[P_GLIDE] = e.glide;                       /* (the trombone's slow glissando: while it slides in) */
    if (e.time == ST_NOTE) {
        polka.flash[i]++;
        polka.mel_n[i] = 0;                            /* the keys' light show: the melodies' notes */
        if (polka.level[i] >= 4u)
            for (k = 0; k < e.n; k++)
                polka.mel[i][polka.mel_n[i]++] = e.note[k];
    } else if (e.time == ST_REST)
        polka.mel_n[i] = 0;
    nb = polka.bar;
    ns = polka.s + 1u;
    if (ns >= pk_len()) {                              /* (the next bar's first step: as this bar sees it) */
        ns = 0;
        nb++;
    }
    e = polka_event(i, nb, ns);
    pk_event_after(&e, i, nb, ns);
    pk_intro_vel(&e, nb);
    pk_write(&t->step[(t->seq_idx + 1u) % len % NSTEP], &e);
    polka.n2[i][((t->seq_idx + 1u) % len) & 1u] = e.n2;
}

/* seq.c seq_ratchet: a RATCH repeat of step s is due: the band's second 32nd, if it wrote one */
static void polka_rep(track_t *t, const step_t *s)
{
    uint32_t i = trk_index(t);
    uint8_t n = i < NPART ? polka.n2[i][t->seq_idx & 1u] : 0u;
    if (polka.on && n)
        ((step_t *)s)->note[0] = n;
}

/* ------------------------------------------------------- the transport --- */
/* PLAY stopped: the intro, from the top */
static void tw_record_arm(void);
static void polka_start(void)
{
    uint32_t i;
    polka.outro_req = 0;
    polka.brk_req = polka.brk = 0;
    polka.sel_req = 0;
    polka.trans = 0;
    polka.landed = 0;
    pk_rit_end();                                      /* (after an outro's slowing down: a tempo) */
    polka.key = polka.req_key;
    polka.pos = polka.req_pos = 0;
    for (i = 0; i < NPART; i++)
        polka.mel_n[i] = 0;
    polka.seed++;
    polka.motif_n = (uint8_t)(polka.seed * 5u);
    if (polka.intro_pick) {                            /* v0.5: one picked on the black keys (polka_ui.c) */
        polka.intro = (uint8_t)((polka.intro_pick - 1u) % PK_NINTRO);
        polka.intro_pick = 0;
    } else {
        polka.intro = polka.intro_next;                /* the intros take turns (v0.41) */
        polka.intro_next = (uint8_t)((polka.intro_next + 1u) % PK_NINTRO);
    }
    polka.sec = PK_INTRO;
    for (i = 0; i < NPART; i++)                        /* (X: nothing from the song before: TimeWarp replays it */
        polka.last_n[i] = 0;                           /* note for note) */
    tw_record_arm();
    transport_req = 1;
}
/* PLAY while playing: the next outro from the next bar line (after a break: when it is over) */
static void polka_outro(void)
{
    if (polka.sec == PK_INTRO || polka.sec == PK_SONG || polka.sec == PK_BREAK) {
        if (!polka.outro_req)
            polka.outro = (uint8_t)((polka.outro + 1u) % PK_NOUTRO);
        polka.outro_req = 1;
        polka.brk_req = 0;
        polka.sel_req = 0;
    }
}
/* PLAY held: stop now */
static void polka_stop(void)
{
    uint32_t i;
    polka.sec = PK_IDLE;
    polka.outro_req = 0;
    polka.brk_req = 0;
    polka.sel_req = 0;
    if (polka.brk) {                                   /* (stopped in a break: its key stays) */
        polka.key = polka.req_key = polka.brk_key;
        polka.brk = 0;
    }
    pk_rit_end();
    for (i = 0; i < NPART; i++)
        polka.mel_n[i] = 0;
    transport_req = 2;
}
/* OCT+ / OCT- while playing: a break from the next bar line (BRK_UP ..); 1 = taken */
static int polka_break(uint32_t b)
{
    if (polka.sec != PK_SONG || polka.brk_req || polka.outro_req || b == BRK_NONE || b > BRK_PLAIN_DOWN)
        return 0;
    polka.brk_req = (uint8_t)b;
    polka.sel_req = 0;
    return 1;
}
/* SEL can re-anchor the key now: the band plays the song and the chord sounding is not the I */
static int polka_sel_ready(void)
{
    return polka.sec == PK_SONG && polka.pos != 0 && polka.pos >= -2 && polka.pos <= 2 && polka.req_pos == polka.pos &&
           !polka.brk_req &&
           !polka.outro_req && !polka.sel_req;
}
/* SEL: at the next bar line the chord sounding becomes the key's I (quietly: no break, no lead-in); 1 = taken */
static int polka_sel(void)
{
    if (!polka_sel_ready())
        return 0;
    polka.sel_shift = (int8_t)pk_fn_semi(pk_pos_fn(polka.pos));
    polka.sel_req = 1;
    return 1;
}
/* the key a break or SEL asked for will go to (the key sounding when none is) */
static int32_t polka_next_key(void)
{
    if (polka.sec == PK_BREAK)
        return polka.brk_key;
    if (polka.brk_req)
        return pk_wrap(polka.key + (polka.brk_req == BRK_UP ? 5 : polka.brk_req == BRK_DOWN ? -5 : 0));
    if (polka.sel_req)
        return pk_wrap(polka.key + polka.sel_shift);
    return polka.key;
}

/* ----------------------------------------------------------- the sounds --- */
static const int16_t PK_LVL[NPART] = {100, 100, 121, 127};   /* (0.21: the baritone +5.5 dB, the tuba +13.5 dB) */
static const int16_t PK_LVL_SPK[NPART] = {92, 92, 127, 127}; /* SPEAKER MODE: the brass 3 .. 4 dB up on the others */
#define PK_LVL_BONE 113                                      /* the trombone (on the accordion's part); v0.41: +3.5 dB, half as loud again */
#define PK_LVL_BONE_SPK 119                                  /* .. in SPEAKER MODE (the same +3.5 dB) */
static const int16_t PK_REV[NPART] = {30, 22, 22, 10};       /* the reverb sends of v0.21 */
static const int16_t PK_DLY[NPART] = {70, 50, 36, 12};       /* .. the echo's */

/* an instrument's level: its gate (legato for the tunes and the long tones, short for the oom-pah) */
static void polka_set_vol(uint32_t ins, uint32_t v);
static void pk_acc_patch(int bone);
static void polka_set_level(uint32_t ins, uint32_t lvl)
{
    track_t *t = &trk[ins % NPART];
    int legato;
    ins %= NPART;
    lvl = lvl > (ins == PK_ACC ? PK_ACC_LEVELS : PK_LEVELS) ? (ins == PK_ACC ? PK_ACC_LEVELS : PK_LEVELS) : lvl;
    if (ins == PK_ACC && (lvl >= 4u) != (polka.bone != 0)) {   /* knob 3 between the accordion and the trombone (OFF: the accordion) */
        polka.level[ins] = 0;                          /* (silent while the patch changes) */
        pk_acc_patch(lvl >= 4u);
    }
    polka.level[ins] = (uint8_t)lvl;
    legato = ins == PK_CLAR || ins == PK_ACC || lvl == 1u || lvl >= 4u;
    t->p[P_SGATE] = (int16_t)(ins == PK_TUBA ? 100 : ins == PK_ACC && lvl < 4u ? 127 : legato ? 120 : 90);   /* (the tuba: X a little longer, its patch punches) */
}

/* an instrument's volume, 0 .. 100: 80 its v0.21 level, 100 +6 dB (the tuba is at the top already), lower 0.3 dB a
 * step (-24 dB at 1), 0 silent */
static void polka_set_vol(uint32_t ins, uint32_t v)
{
    int32_t l;
    ins %= NPART;
    v = v > 100u ? 100u : v;
    polka.vol[ins] = (uint8_t)v;
    l = ins == PK_ACC && polka.bone ? (polka.spk ? PK_LVL_BONE_SPK : PK_LVL_BONE) : (polka.spk ? PK_LVL_SPK : PK_LVL)[ins];
    l = v ? l + ((int32_t)v - (int32_t)PK_VOL_DEF) * 3 / 5 : 0;
    trk[ins].p[P_LEVEL] = (int16_t)(l < 0 ? 0 : l > 127 ? 127 : l);
}

/* the reverb and the echo, 0 .. 10 (the PRESETS knob), v0.31: 0 dry; 1 a room (0.3's 3); 2 .. 6 the hall growing
 * (3: about v0.21's) to a big hall; 7 .. 10 an echo, longer and more of it, 7 and 8 over 3's hall (v0.4), 9 and 10 the
 * hall growing again: 10 "over the top of the mountain" */
static void polka_set_rev(uint32_t r)
{
    static const struct { uint8_t type, size, damp, send, dmix, dfb, dtime; } R[PK_REVS] = {
        {2, 90, 60, 0, 0, 0, 0},
        {0, 72, 60, 90, 0, 0, 0},                      /* the room */
        {2, 72, 60, 92, 0, 0, 0},                      /* a small hall */
        {2, 90, 60, 100, 0, 0, 0},                     /* the hall (v0.21) */
        {2, 104, 50, 118, 0, 0, 0},
        {2, 116, 40, 138, 0, 0, 0},
        {2, 127, 30, 160, 0, 0, 0},                    /* the big hall */
        {2, 90, 60, 100, 45, 20, 0},                   /* an echo on the beat (1/4), the reverb back to 3's (v0.4: */
        {2, 90, 60, 100, 65, 38, 0},                   /* clear echoes, not mud) */
        {2, 112, 40, 140, 85, 52, 6},                  /* a longer echo (1/2): the next mountain, the hall growing */
        {2, 127, 25, 175, 105, 68, 6},                 /* over the top of the mountain */
    };
    uint32_t i;
    r = r >= PK_REVS ? PK_REVS - 1u : r;
    polka.rev = (uint8_t)r;
    song.g[G_RTYPE] = R[r].type;
    song.g[G_RSIZE] = R[r].size;
    song.g[G_RDAMP] = R[r].damp;
    song.g[G_DMIX] = R[r].dmix;
    song.g[G_DFDBK] = R[r].dfb;
    song.g[G_DTIME] = R[r].dtime;
    song.g[G_DCOLOR] = 60;
    for (i = 0; i < NPART; i++) {
        int32_t s = PK_REV[i] * R[r].send / 100, d = R[r].dmix ? PK_DLY[i] : 0;
        trk[i].p[P_REV] = (int16_t)(s > 127 ? 127 : s);
        trk[i].p[P_DLY] = (int16_t)d;
    }
}

/* knob 3's part becomes the trombone (bone) or the accordion: the patch, the voice mode, its place and its level.
 * Main loop */
static void pk_acc_patch(int bone)
{
    uint8_t v[FP_SIZE + 1u];
    track_t *t = &trk[PK_ACC];
    polka.bone = (uint8_t)(bone != 0);
    fm6_unpack(FM6_POLKA[bone ? 4 : PK_ACC], v);
    fm6_set_patch(PK_ACC, v);
    fm6_adopt(PK_ACC);
    t->p[P_VOICE] = bone ? V_MONO : V_POLY;
    t->p[P_GLIDE] = 0;
    t->p[P_GLMODE] = 0;
    t->p[P_PAN] = bone ? -10 : -18;
    t->p[P_CHOR] = bone ? 0 : 18;
    polka_set_vol(PK_ACC, polka.vol[PK_ACC]);
}

/* track ins (an FM6 part already) becomes its instrument: the patch, the voice mode, the mix, the sequencer's LEN 8,
 * DIV 1/16, QUANTIZE ON; no ARP, no scale, no swing. Main loop (or before the audio starts) */
static void polka_voice(uint32_t ins)
{
    static const int8_t PAN[NPART] = {14, -18, 20, 0};
    uint8_t v[FP_SIZE + 1u];
    track_t *t = &trk[ins % NPART];
    uint32_t k;
    ins %= NPART;
    fm6_unpack(FM6_POLKA[ins == PK_ACC && polka.bone ? 4u : ins], v);
    fm6_set_patch(ins, v);
    for (k = 0; k < 7u; k++)
        t->p[P_E0 + k] = 0;                            /* FM6's macros neutral: the patch as it is */
    fm6_adopt(ins);                                   /* SLOT OWN */
    t->p[P_VOICE] = ins == PK_ACC && !polka.bone ? V_POLY : V_MONO;
    t->p[P_GLIDE] = 0;
    t->p[P_PAN] = (int16_t)(ins == PK_ACC && polka.bone ? -10 : PAN[ins]);
    t->p[P_DIST] = 0;
    t->p[P_CHOR] = ins == PK_ACC && !polka.bone ? 18 : 0;
    t->p[P_DLY] = 0;
    t->p[P_REV] = PK_REV[ins];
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
    polka_set_vol(ins, polka.vol[ins]);
}

/* the band on: every track its instrument, the levels and volumes at their defaults, 4/4, B-flat, 120 BPM, the hall
 * (reverb 3) */
static void polka_band(void)
{
    uint32_t i;
    for (i = 0; i < NPART; i++) {
        polka.level[i] = POLKA_LEVEL_DEF[i];
        polka.vol[i] = PK_VOL_DEF;
        polka_voice(i);
    }
    polka.meter = M_44;
    polka.req_pos = polka.pos = 0;
    polka.req_key = polka.key = 0;
    polka.cur.key = polka.cur.fn = polka.cur.reg = polka.cur.mode = 0;
    polka.sec = PK_IDLE;
    polka.last_mel = 70;
    polka.outro = PK_NOUTRO - 1u;                      /* (the first outro: outro 1) */
    polka.tempo_pct = 100;
    polka_set_bpm(120);
    song.g[G_SWING] = 0;
    song.g[G_CLOCK] = 0;
    polka_set_rev(PK_REV_DEF);
    voice_budget = NVOICE - 1u;                        /* (the singer's voice: polka_sound.c) */
    polka.on = 1;
}

#include "polka_sound.c"                  /* the singer, the claps, "Hey!", "Prost!" (v0.4) */
#include "polka_tw.c"                     /* X: TimeWarp: the song logged as played, and replayed */
