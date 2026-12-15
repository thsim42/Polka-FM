/* SPDX-License-Identifier: GPL-3.0-only
 * Polka-FM: the sounds besides the band's four parts (v0.4), added to the mix after the parts and before the reverb
 * (fx.c mix_block calls polka_extra each block while the band is on): the singer on the keys ("Maedchen"), the beer
 * tent's claps and its "Hey!", and a "Prost!" on each break. The singer synthesised with the VOICE engine's formant
 * voice (eng_formant.c formant_render, Klatt's resonators, on parameters of their own), the claps from noise; X: the
 * "Hey!" and the "Prost!" recorded (Thomas's own takes, a crowd of copies). Included at the end of polka.c (the audio ISR runs it; polka_ui.c sets the requests).
 *
 * The singer: one voice (the band's parts share the other 7 of the 8: polka_band sets voice_budget). The keys play it
 * (F3 .. G5 as the keys are; v0.5: not the lowest F and F#, the hidden chords' keys, nor, before PLAY, the intro keys), the last key pressed sounds; a key let go with others held goes back to the highest
 * of them, legato. "Aah" on every note (v0.41), a little louder the higher it is and when it rises, softer low and
 * falling. Held 0.5 s a vibrato fades in; held 1.5 s it yodels: a hard flip up to the octave and back, 10 flips a
 * second at any tempo, "aah" below and "ee"/"eh" on top, bright and pressed like a yell (v0.41). FX held: every
 * note yodels at once. While it sings the clarinet and the trombone play a little softer
 * (polka.duck). X: an external keyboard on TRS MIDI IN, channel 1, plays her too, two notes at once (the second
 * voice from the band's), with its bender, modulation lever, Data Entry slider and pedal (polka_midi). */

#define PS_KEYS 27u
#define PS_KEY_F 0x1u                     /* v0.5: the lowest F and F# show the hidden chords (polka_ui.c): no singer */
#define PS_KEY_FS 0x2u
#define PS_INTRO_KEYS (1u << 13 | 1u << 15 | 1u << 17 | 1u << 20 | 1u << 22)   /* OP6 PIT GLO MONO POLY: the intros
                                                                              * before PLAY (no singer then) */
/* the keys the singer sings: all but the low F and F#, and while the band is stopped not the intro keys */
static uint32_t ps_key_mask(void)
{
    return ((1u << PS_KEYS) - 1u) & ~(PS_KEY_F | PS_KEY_FS | (polka.sec == PK_IDLE ? PS_INTRO_KEYS : 0u));
}
#define PS_HEY_N 3u
#define PS_PROST_N 2u
#define PS_VIB_INC ((uint32_t)(5602ull * 4294967296ull / 1000ull / FS))   /* 5.6 Hz */
#define PS_MS(x) ((uint32_t)(x) * (FS / 1000u))
#define PS_YODEL PS_MS(100)               /* the yodel: a flip every 100 ms, 10 a second, at any tempo (v0.41) */
enum { PS_A = 0, PS_E = 32, PS_I = 64, PS_O = 96, PS_U = 127 };   /* the formant engine's vowels (VOWL) */
#define PS_YODEL_HI 48                    /* the yodel's top vowel: between "ee" and "eh" */
#define PS_DIR 4                          /* a note reached rising +2 dB, falling -2 dB (0.5 dB steps); the height
                                           * +-4 dB over the keys (0.3 dB a semitone from the middle, F#4) */

typedef struct {                          /* X: one copy of a recorded shout: where it reads, its ADPCM decoder */
    uint32_t ph;                          /* the position, Q16 samples of the take */
    uint32_t pos;                         /* the next sample to decode */
    int32_t pred, idx;
    int16_t s0, s1;                       /* the samples either side of ph */
} ps_copy_t;
/* the formant engine's parameters for each call (only p[] is read; 1.0: in the pool, zeroed at boot, ~1 KB of RAM back) */
static track_t ps_trk __attribute__((section(".pool")));
static struct {
    /* the singer */
    uint32_t keys;                        /* the keys held (as fm1_in.notes) */
    int32_t note;                         /* the key sounding (MIDI), -1 none */
    int32_t last;                         /* the note before (the vowel's direction) */
    int32_t p;                            /* the pitch now, 1/256 semitone (glides) */
    int32_t target;                       /* .. going to */
    int32_t glide;                        /* 1/256 semitone a block */
    int32_t vow, vow_from, talk;          /* the vowel (VOWL) going to, coming from, the TALK speed */
    int32_t amp;                          /* the envelope, Q15 */
    uint32_t held;                        /* samples since the note started */
    uint32_t vib;                         /* the vibrato's phase */
    int32_t up;                           /* the yodel's upper note (MIDI), 0 none */
    uint8_t flip;                         /* the yodel is up */
    volatile uint8_t fx;                  /* FX held: every note yodels (polka_ui.c) */
    int32_t gain, gain_to;                /* the singer's level, Q12: a little louder high and rising, softer low and falling */
    voice_t v;
    /* X: the external keyboard on MIDI channel 1 (TRS MIDI IN) plays the singer too, two notes at once */
    uint32_t ext[4], ext_ped[4];          /* its keys down; let go with the pedal down (CC64) */
    uint32_t all[4];                      /* the keys sung from (the FM-1's and the external ones) last time */
    uint8_t ext_vel, ext_vol, ext_expr, ext_mod, ext_pedal;   /* the last velocity, CC7, CC11, CC1, CC64 */
    uint8_t from_ext;                     /* the note sounding is the external keyboard's */
    int32_t ext_bend;                     /* the bender, 1/256 semitone (+-2 semitones) */
    int32_t note2, amp2, last2;           /* the second note (the external keyboard's next highest held), -1 none;
                                           * its envelope; the last one (its release) */
    voice_t v2;
    /* the claps */
    volatile uint8_t clap_req;
    uint32_t clap_t;                      /* samples since the claps started, 0 none */
    int32_t clap_t0[5], clap_env[5], clap_amp[5];
    fres_t clap_r;
    int32_t cl[2], cr[2];
    /* the "Hey!" and the "Prost!" (X: recorded): samples since each started (0 none), its copies */
    volatile uint8_t hey_go, prost_go;
    uint32_t hey_t, prost_t;
    ps_copy_t hc[PS_HEY_N], pc[PS_PROST_N];
    uint32_t nz;                          /* noise */
} ps = {.note = -1, .last = -1, .gain = 4096, .gain_to = 4096, .nz = 0x13579BDFu, .ext_vel = 100, .ext_vol = 100,
        .ext_expr = 127, .note2 = -1};

static int32_t ps_noise(void)
{
    ps.nz ^= ps.nz << 13;
    ps.nz ^= ps.nz >> 17;
    ps.nz ^= ps.nz << 5;
    return (int32_t)(ps.nz >> 16) - 32768;
}

/* the phase increment of pitch p (1/256 semitone) */
static uint32_t ps_inc(int32_t p)
{
    int32_t q = clamp(p >> 4, 0, 2046), f = p & 15;
    uint32_t a = pitch_inc((uint32_t)q), b = pitch_inc((uint32_t)q + 1u);
    return a + (uint32_t)(((int64_t)(b - a) * f) >> 4);
}

/* one formant voice for n samples added to out: pitch p (1/256 semitone), the amplitude from amp0 to amp1 (Q15), the
 * vowel from vf to vt at TALK speed talk, BUZZ, BREATH, SHIFT (semitones), Q */
static void ps_formant(voice_t *v, int32_t *out, uint32_t n, int32_t p, int32_t amp0, int32_t amp1, int32_t vf, int32_t vt,
                       int32_t talk, int32_t buzz, int32_t breath, int32_t shift, int32_t q)
{
    vmod_t m;
    int16_t *pp = ps_trk.p;
    memset(&m, 0, sizeof m);
    pp[P_E0] = (int16_t)vf;
    pp[P_E1] = (int16_t)vt;
    pp[P_E2] = (int16_t)talk;
    pp[P_E3] = (int16_t)shift;
    pp[P_E4] = (int16_t)buzz;
    pp[P_E5] = (int16_t)breath;
    pp[P_E6] = (int16_t)q;
    pp[P_E7] = 0;
    m.inc = ps_inc(p);
    m.pitch16 = clamp(p >> 4, 0, 2047);
    m.amp0 = amp0;
    m.amp1 = amp1;
    m.shape = 64 << 8;
    v->pitch_cur = m.pitch16;
    v->vel = 96;
    formant_render(&ps_trk, v, out, n, &m);
}
/* a voice from silence: its filters and phase at rest */
static void ps_fresh(voice_t *v)
{
    memset(v, 0, sizeof *v);
}
/* the vowel's way from where it is to vt (TALK from 0) */
static void ps_vowel(int32_t vt, int32_t talk)
{
    int32_t k = (int32_t)(((uint32_t)ps.v.s[7] & FMT_TALK_MASK) >> 9);   /* (the way gone, Q15, as formant_render) */
    if (vt == ps.vow)
        return;
    ps.vow_from = ps.vow_from + (((ps.vow - ps.vow_from) * (k > 32767 ? 32767 : k)) >> 15);
    ps.vow = vt;
    ps.talk = talk;
    ps.v.s[7] = 0;
}

/* the singer's keys: a new note, a legato step back to a key still held, the end. The FM-1's keys (F3 .. G5) and,
 * X, the external keyboard's (any note; held by its pedal too) as one set of 128 */
static int32_t ps_top(const uint32_t *m, int32_t skip)    /* the highest note in m (not skip), -1 none */
{
    int32_t k;
    for (k = 127; k >= 0; k--)
        if (k != skip && (m[k >> 5] >> (k & 31) & 1u))
            return k;
    return -1;
}
static uint32_t tw_keys(void);
static void ps_keys(void)
{
    uint32_t in = tw_keys() & ps_key_mask(), cur[4], on[4], ex[4], k, any = 0, anyon = 0;
    int32_t n = -1;
    for (k = 0; k < 4u; k++) {
        ex[k] = ps.ext[k] | ps.ext_ped[k];
        cur[k] = ex[k];
    }
    cur[1] |= in << 21;                                /* (53 = 32 + 21: F3) */
    cur[2] |= in >> 11;
    for (k = 0; k < 4u; k++) {
        on[k] = cur[k] & ~ps.all[k];
        any |= cur[k];
        anyon |= on[k];
        ps.all[k] = cur[k];
    }
    ps.keys = in;
    if (anyon)
        n = ps_top(on, -1);
    else if (ps.note >= 0 && !(cur[ps.note >> 5] >> (ps.note & 31) & 1u) && any)
        n = ps_top(cur, -1);
    else if (!any)
        ps.note = -1;
    if (n >= 0) {
        ps.from_ext = (uint8_t)(ex[n >> 5] >> (n & 31) & 1u);
        if (ps.last >= 0 && n != ps.last)              /* louder high and rising, softer low and falling (v0.41) */
            ps.gain_to = LEVEL_Q12[clamp(112 + (n - 66) * 3 / 5 + (n > ps.last ? PS_DIR : -PS_DIR), 0, 127)];
        else if (ps.last < 0)                          /* (a repeated note keeps its level) */
            ps.gain_to = LEVEL_Q12[clamp(112 + (n - 66) * 3 / 5, 0, 127)];
        ps_vowel(PS_A, 40);                            /* "aah" on every key (v0.41) */
        if (ps.amp == 0) {                             /* from silence: no glide */
            ps_fresh(&ps.v);
            ps.p = ps.target = n << 8;
            ps.vow_from = ps.vow;
        } else
            ps.target = n << 8;
        ps.glide = 0;
        ps.last = n;
        ps.note = n;
        ps.held = 0;
        ps.up = 0;
        ps.flip = 0;
    }
    n = ps.note >= 0 ? ps_top(ex, ps.note) : -1;       /* X: the second note: the external keyboard's next one */
    if (n != ps.note2 && n >= 0 && !ps.amp2)
        ps_fresh(&ps.v2);
    ps.note2 = n;
}

static void ps_sing(int32_t *buf, uint32_t n)
{
    int32_t a0 = ps.amp, p, vib = 0, buzz = 82, breath = 12;
    uint32_t yodel;
    ps_keys();
    if (ps.note >= 0) {
        ps.amp += ps.amp < 32767 - 1000 ? 1000 : 32767 - ps.amp;   /* (~25 ms attack) */
        ps.held += n;
    } else
        ps.amp -= ps.amp > 140 ? 140 : ps.amp;         /* (~170 ms release) */
    polka.duck = (uint8_t)(ps.amp > 0);
    if (!ps.amp && !a0 && !ps.amp2)
        return;
    yodel = ps.note >= 0 && (ps.fx || ps.held >= PS_MS(1500));
    if (yodel) {
        int32_t up = (int32_t)((ps.held / PS_YODEL) & 1u);   /* (a fixed rate, whatever the tempo: v0.41) */
        if (!ps.up)
            ps.up = ps.note + 12;                      /* the octave (v0.41) */
        if ((uint32_t)up != ps.flip || ps.vow != (up ? PS_YODEL_HI : PS_A)) {
            ps.flip = (uint8_t)up;
            ps_vowel(up ? PS_YODEL_HI : PS_A, 8);      /* "aah" low, "ee"/"eh" high: a hard switch (TALK 8: ~4 ms) */
        }
        ps.target = ps.p = (up ? ps.up : ps.note) << 8;   /* no glide: straight to the note */
        ps.glide = 0;
        buzz = up ? 70 : 120;                          /* bright and pressed: a yell; the top a little rounder */
        breath = up ? 10 : 4;
    } else {
        int32_t d = ps.note >= 0 && ps.held >= PS_MS(500) ? (int32_t)((ps.held - PS_MS(500)) / (PS_MS(600) / 90u)) : 0;
        d = d > 90 ? 90 : d;                           /* the vibrato fades in, to 0.35 semitone (1/256); X: or the */
        if (ps.ext_mod * 160 / 127 > d)                /* external keyboard's modulation lever: up to 0.6 */
            d = ps.ext_mod * 160 / 127;
        if (d) {
            ps.vib += PS_VIB_INC * n;
            vib = (sine_i(ps.vib >> 0) * d) >> 15;
        }
    }
    if (!ps.glide && ps.p != ps.target)
        ps.glide = 4 << 8;                             /* (legato: ~40 ms over a few semitones) */
    if (ps.p != ps.target) {
        int32_t d = ps.target - ps.p, st = ps.glide > 0 ? ps.glide / 8 : 128;
        ps.p += d > 0 ? (d < st ? d : st) : (-d < st ? d : -st);
    }
    p = ps.p + vib + ps.ext_bend;
    ps_formant(&ps.v, buf, n, p, a0, ps.amp, ps.vow_from, ps.vow, ps.talk, buzz, breath, 3, 72);
    a0 = ps.amp2;                                      /* X: the second note (the external keyboard's), its own */
    if (ps.note2 >= 0 && ps.note >= 0)                 /* envelope, the same vowel, vibrato and bend */
        ps.amp2 += ps.amp2 < 32767 - 1000 ? 1000 : 32767 - ps.amp2;
    else
        ps.amp2 -= ps.amp2 > 140 ? 140 : ps.amp2;
    if (ps.amp2 || a0)
        ps_formant(&ps.v2, buf, n, ((ps.note2 >= 0 ? ps.note2 : ps.last2) << 8) + vib + ps.ext_bend, a0, ps.amp2,
                   ps.vow_from, ps.vow, ps.talk, buzz, breath, 3, 72);
    if (ps.note2 >= 0)
        ps.last2 = ps.note2;
    voice_budget = NVOICE - (ps.amp2 || ps.note2 >= 0 ? 2u : 1u);   /* (its voice from the band's: X) */
}

/* X: the external keyboard (TRS MIDI IN, seq.c midi_event). Channel 1 plays the singer: its keys (two at once, the
 * second from the band's voices), the bender (+-2 semitones), the modulation lever (vibrato), the Data Entry slider
 * (CC7: her volume), expression (CC11), the pedal (CC64). Channels 2 .. 5 take over an instrument in the knobs' order:
 * 2 the tuba, 3 the baritone, 4 the accordion (or the trombone), 5 the clarinet: its own player steps back while you
 * play and comes back a bar or two after your last note (polka.guest_*); CC7 sets that instrument's volume (as
 * MASTER does, polka_ui.c). The others are not heard. -1: done here; else the channel of the track that plays it */
static void tw_midi(uint32_t st, uint32_t d1, uint32_t d2);
static int tw_live_off(void);
static int32_t polka_midi(uint32_t st, uint32_t ch, uint32_t d1, uint32_t d2)
{
    uint32_t k;
    if (tw_live_off())                                 /* (a TimeWarp replay: its own MIDI only) */
        return -1;
    tw_midi(st | ch, d1, d2);                          /* (TimeWarp logs it) */
    if (st == 0x90u && !d2)
        st = 0x80u;
    if (ch == 0u) {
        uint32_t w = d1 >> 5, b = 1u << (d1 & 31u);
        if (st == 0x90u) {
            ps.ext[w] |= b;
            ps.ext_ped[w] &= ~b;
            ps.ext_vel = (uint8_t)d2;
        } else if (st == 0x80u) {
            if (ps.ext_pedal && (ps.ext[w] & b))
                ps.ext_ped[w] |= b;
            ps.ext[w] &= ~b;
        } else if (st == 0xE0u)
            ps.ext_bend = ((int32_t)(d1 | d2 << 7) - 8192) / 16;
        else if (st == 0xB0u) {
            if (d1 == 1u)
                ps.ext_mod = (uint8_t)d2;
            else if (d1 == 7u)
                ps.ext_vol = (uint8_t)d2;
            else if (d1 == 11u)
                ps.ext_expr = (uint8_t)d2;
            else if (d1 == 64u) {
                ps.ext_pedal = d2 >= 64u;
                if (!ps.ext_pedal)
                    for (k = 0; k < 4u; k++)
                        ps.ext_ped[k] = 0;
            } else if (d1 == 120u || d1 == 123u)
                for (k = 0; k < 4u; k++)
                    ps.ext[k] = ps.ext_ped[k] = 0;
        }
        return -1;
    }
    if (ch > 4u)
        return -1;
    k = 4u - ch;                                       /* (2 tuba .. 5 clarinet: PK_TUBA .. PK_CLAR) */
    if (st == 0x90u) {
        if (polka.guest_held[k] < 255u)
            polka.guest_held[k]++;
        polka.guest_bars[k] = 2;
    } else if (st == 0x80u) {
        if (polka.guest_held[k])
            polka.guest_held[k]--;
        polka.guest_bars[k] = 2;
    } else if (st == 0xB0u && d1 == 7u) {
        polka.midi_vol[k] = (uint8_t)(0x80u | d2);
        return -1;
    } else if (st == 0xB0u && (d1 == 120u || d1 == 123u))
        polka.guest_held[k] = 0;
    return (int32_t)k;
}

/* the claps: five people clapping, each a burst of noise a few ms apart, through a band around 1.2 kHz */
static void ps_claps(int32_t *l, int32_t *r, uint32_t n)
{
    uint32_t i, k;
    if (ps.clap_req) {
        ps.clap_req = 0;
        ps.clap_t = 1;
        for (k = 0; k < 5u; k++) {
            ps.clap_t0[k] = 1 + (int32_t)(((uint32_t)ps_noise() + 32768u) % PS_MS(16));
            ps.clap_env[k] = 0;
            ps.clap_amp[k] = 15000 + (int32_t)(((uint32_t)ps_noise() + 32768u) % 12000u);
        }
        fres_coef(&ps.clap_r, 1150u * 16u, 1500u * 16u);
    }
    if (!ps.clap_t)
        return;
    for (i = 0; i < n; i++) {
        int32_t xl = 0, xr = 0, a, live = 0;
        for (k = 0; k < 5u; k++) {
            if ((int32_t)ps.clap_t == ps.clap_t0[k])
                ps.clap_env[k] = ps.clap_amp[k];
            if (ps.clap_env[k]) {
                int32_t x = (ps_noise() * ps.clap_env[k]) >> 15;
                ps.clap_env[k] -= (ps.clap_env[k] >> 8) + 1;
                if (ps.clap_env[k] < 0)
                    ps.clap_env[k] = 0;
                if (k & 1u)
                    xl += x;
                else
                    xr += x;
                if (k == 4u) {
                    xl += x >> 1;
                    xr -= x >> 1;
                }
            }
            live |= ps.clap_env[k] || (int32_t)ps.clap_t < ps.clap_t0[k];
        }
        a = (int32_t)(((int64_t)ps.clap_r.a * xl + (int64_t)ps.clap_r.b * ps.cl[0] + (int64_t)ps.clap_r.c * ps.cl[1]) >> 30);
        ps.cl[1] = ps.cl[0];
        ps.cl[0] = a;
        l[i] += a;
        a = (int32_t)(((int64_t)ps.clap_r.a * xr + (int64_t)ps.clap_r.b * ps.cr[0] + (int64_t)ps.clap_r.c * ps.cr[1]) >> 30);
        ps.cr[1] = ps.cr[0];
        ps.cr[0] = a;
        r[i] += a;
        ps.clap_t++;
        if (!live && ps.clap_t > PS_MS(80)) {
            ps.clap_t = 0;
            ps.cl[0] = ps.cl[1] = ps.cr[0] = ps.cr[1] = 0;
            break;
        }
    }
}

/* X: the crowd's "Hey!" and "Prost!", recorded (Thomas's takes, tools/gen_polka_shouts.py: 4-bit IMA ADPCM at
 * 22,050 Hz, ~14.5 KB). A crowd from one take: the "Hey!" three times, the "Prost!" twice, each copy a little apart
 * (0, 11, 23 ms) and pitched a semitone down or up, read at its own speed with linear steps between samples. Its
 * level: PS_REC_G (Thomas: +16 dB; +12 dB, 21800, the fallback if it is over the top) */
#include "polka_shouts.h"
#ifndef PS_REC_G
#define PS_REC_G 34700                    /* Q12 after each copy's own gain: +16 dB (+12 dB: 21800) */
#endif
static const int16_t PS_ADP_STEP[89] = {
    7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107,
    118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408, 449, 494, 544, 598, 658, 724, 796, 876, 963,
    1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894,
    6484, 7132, 7845, 8630, 9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794,
    32767};
static const int8_t PS_ADP_IDX[8] = {-1, -1, -1, -1, 2, 4, 6, 8};
/* the next sample of a copy: its decoder (the generator's own, step for step) */
static int32_t ps_adp_next(ps_copy_t *c, const uint8_t *d)
{
    uint32_t code = (uint32_t)(d[c->pos >> 1] >> ((c->pos & 1u) << 2)) & 15u;
    int32_t st = PS_ADP_STEP[c->idx], df = st >> 3;
    if (code & 4u)
        df += st;
    if (code & 2u)
        df += st >> 1;
    if (code & 1u)
        df += st >> 2;
    c->pred += code & 8u ? -df : df;
    c->pred = c->pred > 32767 ? 32767 : c->pred < -32768 ? -32768 : c->pred;
    c->idx += PS_ADP_IDX[code & 7u];
    c->idx = c->idx < 0 ? 0 : c->idx > 88 ? 88 : c->idx;
    c->pos++;
    return c->pred;
}
/* copies of one take into buf: t samples since it started; 0: all done */
static int ps_rec(int32_t *buf, uint32_t n, const uint8_t *d, uint32_t len, ps_copy_t *cp, uint32_t copies, uint32_t t)
{
    static const uint32_t STEP[3] = {32768u, 30934u, 34716u};   /* Q16 a sample at 44.1 kHz: as recorded, -1, +1 semitone */
    static const uint32_t AT[3] = {0, 11, 23};                  /* ms */
    static const int32_t G[3] = {4096, 3100, 2700};
    uint32_t i, k;
    int live = 0;
    for (k = 0; k < copies; k++) {
        ps_copy_t *c = &cp[k];
        if (!t) {
            c->pos = 0;
            c->pred = c->idx = 0;
            c->s0 = c->s1 = 0;
            c->ph = 0;
        }
        for (i = 0; i < n; i++) {
            uint32_t j;
            int32_t x;
            if (t + i < PS_MS(AT[k])) {
                live = 1;
                continue;
            }
            j = c->ph >> 16;
            if (j + 1u >= len)
                break;
            live = 1;
            while (c->pos < j + 2u) {                  /* (decoded up to the sample after j) */
                c->s0 = c->s1;
                c->s1 = (int16_t)ps_adp_next(c, d);
            }
            x = c->s0 + (((c->s1 - c->s0) * (int32_t)(c->ph & 0xffffu)) >> 16);
            buf[i] += ((x * G[k]) >> 12) * PS_REC_G >> 12;
            c->ph += STEP[k];
        }
    }
    return live;
}
static void ps_hey(int32_t *buf, uint32_t n)
{
    if (ps.hey_go) {
        ps.hey_go = 0;
        ps.hey_t = 1;
    }
    if (ps.hey_t && !ps_rec(buf, n, PS_REC_HEY, PS_REC_HEY_N, ps.hc, PS_HEY_N, ps.hey_t - 1u))
        ps.hey_t = 0;
    else if (ps.hey_t)
        ps.hey_t += n;
}
static void ps_prost(int32_t *buf, uint32_t n)
{
    if (ps.prost_go) {
        ps.prost_go = 0;
        ps.prost_t = 1;
    }
    if (ps.prost_t && !ps_rec(buf, n, PS_REC_PROST, PS_REC_PROST_N, ps.pc, PS_PROST_N, ps.prost_t - 1u))
        ps.prost_t = 0;
    else if (ps.prost_t)
        ps.prost_t += n;
}

/* fx.c mix_block, each block (n <= CTL) after the parts: everything above into the dry mix and the reverb's send */
#ifndef PS_SING_G
#define PS_SING_G 700                     /* Q12: the singer about as loud as the clarinet */
#endif
#define PS_SHOUT_G 1850                   /* .. the shouts */
#define PS_CLAP_G 17000                   /* .. the claps, under the band */
static void polka_extra(int32_t *l, int32_t *r, int32_t *rev, uint32_t n)
{
    int32_t sing[CTL], shout[CTL], cl[CTL], cr[CTL];
    uint32_t i;
    if (!polka.on)
        return;
    if (polka.clap_go) {                               /* (polka_clock's requests) */
        polka.clap_go = 0;
        ps.clap_req = 1;
    }
    if (polka.hey_go) {
        polka.hey_go = 0;
        ps.hey_go = 1;
    }
    if (polka.prost_go) {
        polka.prost_go = 0;
        ps.prost_go = 1;
    }
    for (i = 0; i < n; i++)
        sing[i] = shout[i] = cl[i] = cr[i] = 0;
    ps_sing(sing, n);
    ps.gain += (ps.gain_to - ps.gain) / 4;             /* (a few ms to the new level) */
    {                                                  /* X: the external keyboard's: louder (it leads), its velocity,
                                                        * its Data Entry slider (CC7) and expression (CC11) */
        int32_t g = ps.gain;
        if (ps.from_ext) {
            int32_t v = ps.ext_vel, vol = ps.ext_vol * ps.ext_vol * 10240 / (127 * 127);   /* (CC7 127: x2.5) */
            g = (int32_t)(((int64_t)g * vol >> 12) * (2662 + 1434 * v * v / (127 * 127)) >> 12) * ps.ext_expr / 127;
        }
        for (i = 0; i < n; i++)
            sing[i] = (int32_t)(((int64_t)sing[i] * g) >> 12);
    }
    ps_hey(shout, n);
    ps_prost(shout, n);
    ps_claps(cl, cr, n);
    for (i = 0; i < n; i++) {
        int32_t s = (sing[i] * PS_SING_G) >> 12, h = (shout[i] * PS_SHOUT_G) >> 12;
        int32_t a = (cl[i] * PS_CLAP_G) >> 12, b = (cr[i] * PS_CLAP_G) >> 12;
        l[i] += s + h + a;
        r[i] += s + h + b;
        rev[i] += (s >> 3) + (h >> 2) + ((a + b) >> 3);
    }
}
