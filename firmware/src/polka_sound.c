/* SPDX-License-Identifier: GPL-3.0-only
 * Polka-FM: the sounds besides the band's four parts (v0.4), added to the mix after the parts and before the reverb
 * (fx.c mix_block calls polka_extra each block while the band is on): the singer on the keys ("Maedchen"), the beer
 * tent's claps and its "Hey!", and a "Prost!" on each break. All synthesised: the voices with the VOICE engine's
 * formant voice (eng_formant.c formant_render, Klatt's resonators, on parameters of their own), the claps and the
 * consonants from noise. Included at the end of polka.c (the audio ISR runs it; polka_ui.c sets the requests).
 *
 * The singer: one voice (the band's parts share the other 7 of the 8: polka_band sets voice_budget). The keys play it
 * (F3 .. G5 as the keys are; v0.5: not the lowest F and F#, the hidden chords' keys, nor, before PLAY, the intro keys), the last key pressed sounds; a key let go with others held goes back to the highest
 * of them, legato. "Aah" on every note (v0.41), a little louder the higher it is and when it rises, softer low and
 * falling. Held 0.5 s a vibrato fades in; held 1.5 s it yodels: a hard flip up to the octave and back, 10 flips a
 * second at any tempo, "aah" below and "ee"/"eh" on top, bright and pressed like a yell (v0.41). FX held: every
 * note yodels at once. While it sings the clarinet and the trombone play a little softer
 * (polka.duck). */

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

static track_t ps_trk;                    /* the formant engine's parameters for each call (only p[] is read) */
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
    /* the claps */
    volatile uint8_t clap_req;
    uint32_t clap_t;                      /* samples since the claps started, 0 none */
    int32_t clap_t0[5], clap_env[5], clap_amp[5];
    fres_t clap_r;
    int32_t cl[2], cr[2];
    /* the "Hey!" */
    volatile uint8_t hey_go;
    uint32_t hey_t;
    voice_t hv[PS_HEY_N];
    /* the "Prost!" */
    volatile uint8_t prost_go;
    uint32_t prost_t;
    voice_t pv[PS_PROST_N];
    fres_t nr;                            /* the consonants' noise colour */
    int32_t n1, n2, nlp;
    uint32_t nz;                          /* noise */
} ps = {.note = -1, .last = -1, .gain = 4096, .gain_to = 4096, .nz = 0x13579BDFu};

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

/* the singer's keys: a new note, a legato step back to a key still held, the end */
static void ps_keys(void)
{
    uint32_t cur = fm1_in.notes & ps_key_mask(), on = cur & ~ps.keys, k;
    int32_t n = -1;
    if (on) {
        for (k = PS_KEYS; k-- > 0;)
            if (on >> k & 1u) {
                n = 53 + (int32_t)k;
                break;
            }
    } else if (ps.note >= 0 && !(cur >> (ps.note - 53) & 1u) && cur) {
        for (k = PS_KEYS; k-- > 0;)
            if (cur >> k & 1u) {
                n = 53 + (int32_t)k;
                break;
            }
    } else if (!cur)
        ps.note = -1;
    ps.keys = cur;
    if (n < 0)
        return;
    if (ps.last >= 0 && n != ps.last)                  /* louder high and rising, softer low and falling (v0.41) */
        ps.gain_to = LEVEL_Q12[112 + (n - 66) * 3 / 5 + (n > ps.last ? PS_DIR : -PS_DIR)];
    else if (ps.last < 0)                              /* (a repeated note keeps its level) */
        ps.gain_to = LEVEL_Q12[112 + (n - 66) * 3 / 5];
    ps_vowel(PS_A, 40);                                /* "aah" on every key (v0.41) */
    if (ps.amp == 0) {                                 /* from silence: no glide */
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
    if (!ps.amp && !a0)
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
    } else if (ps.note >= 0 && ps.held >= PS_MS(500)) {
        int32_t d = (int32_t)((ps.held - PS_MS(500)) / (PS_MS(600) / 90u));   /* the vibrato fades in, to 0.35 */
        d = d > 90 ? 90 : d;                           /* semitone (1/256) */
        ps.vib += PS_VIB_INC * n;
        vib = (sine_i(ps.vib >> 0) * d) >> 15;
    }
    if (!ps.glide && ps.p != ps.target)
        ps.glide = 4 << 8;                             /* (legato: ~40 ms over a few semitones) */
    if (ps.p != ps.target) {
        int32_t d = ps.target - ps.p, st = ps.glide > 0 ? ps.glide / 8 : 128;
        ps.p += d > 0 ? (d < st ? d : st) : (-d < st ? d : -st);
    }
    p = ps.p + vib;
    ps_formant(&ps.v, buf, n, p, a0, ps.amp, ps.vow_from, ps.vow, ps.talk, buzz, breath, 3, 72);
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

/* the crowd's "Hey!": three men shouting (h - e - y), a little apart, the pitch up and then falling off */
static void ps_hey(int32_t *buf, uint32_t n)
{
    static const int8_t NOTE[PS_HEY_N] = {57, 61, 54};
    static const uint8_t AT[PS_HEY_N] = {0, 9, 17};   /* ms */
    uint32_t k;
    if (ps.hey_go) {
        ps.hey_go = 0;
        ps.hey_t = 1;
        for (k = 0; k < PS_HEY_N; k++)
            ps_fresh(&ps.hv[k]);
    }
    if (!ps.hey_t)
        return;
    for (k = 0; k < PS_HEY_N; k++) {
        int32_t t = (int32_t)ps.hey_t - (int32_t)PS_MS(AT[k]), ms = t / (int32_t)(FS / 1000u), a0, a1, p;
        if (t < 0 || ms > 330)
            continue;
        a0 = ms < 18 ? ms * 1800 : ms < 170 ? 32000 : ms < 330 ? 32000 - (ms - 170) * 200 : 0;
        ms += (int32_t)(n * 1000u / FS);
        a1 = ms < 18 ? ms * 1800 : ms < 170 ? 32000 : ms < 330 ? 32000 - (ms - 170) * 200 : 0;
        a1 = a1 < 0 ? 0 : a1;
        p = (NOTE[k] << 8) + (ms < 100 ? ms * 3 : 300 - (ms - 100) * 4);
        ps_formant(&ps.hv[k], buf, n, p, a0, a1, PS_E, PS_I, 22, 112, ms < 35 ? 100 : 24, 0, 58);
    }
    ps.hey_t += n;
    if (ps.hey_t > PS_MS(380))
        ps.hey_t = 0;
}

/* "Prost!": two men, p - r - o - s - t: the p and the t bursts of noise, the r and the o voiced (the vowel from a
 * dark "u" into "o", the r a few quick dips), the s a hiss */
static void ps_prost(int32_t *buf, uint32_t n)
{
    static const int8_t NOTE[PS_PROST_N] = {48, 52};
    uint32_t k, i;
    int32_t ms, a0, a1, g, f, bw;
    if (ps.prost_go) {
        ps.prost_go = 0;
        ps.prost_t = 1;
        for (k = 0; k < PS_PROST_N; k++)
            ps_fresh(&ps.pv[k]);
        ps.n1 = ps.n2 = ps.nlp = 0;
    }
    if (!ps.prost_t)
        return;
    ms = (int32_t)(ps.prost_t / (FS / 1000u));
    for (k = 0; k < PS_PROST_N; k++) {                 /* r - o, voiced */
        int32_t m0 = ms - (int32_t)k * 6, m1 = m0 + (int32_t)(n * 1000u / FS);
#define PS_VAMP(t) ((t) < 12 ? 0 : (t) < 30 ? ((t) - 12) * 1800 : (t) < 200 ? 32000 : (t) < 240 ? 32000 - ((t) - 200) * 800 : 0)
        a0 = PS_VAMP(m0);
        a1 = PS_VAMP(m1);
#undef PS_VAMP
        if (m0 >= 12 && m0 < 62) {                     /* the r: quick dips */
            int32_t dip = ((m0 - 12) % 36) < 12 ? 2 : 1;
            a0 /= dip;
            a1 /= dip;
        }
        if (a0 || a1)
            ps_formant(&ps.pv[k], buf, n, (NOTE[k] << 8) - (m0 > 60 ? (m0 - 60) * 3 : 0), a0, a1, PS_U, PS_O, 45, 96,
                       18, 0, 66);
    }
    /* the consonants: p (0 .. 12 ms), s (205 .. 340), t (365 .. 382) */
    g = ms < 12 ? 26000 - ms * 2000 : ms >= 205 && ms < 340 ? (ms < 225 ? (ms - 205) * 700 : ms > 310 ? (340 - ms) * 460 : 14000)
        : ms >= 365 && ms < 382 ? 20000 - (ms - 365) * 1100 : 0;
    if (g > 0) {
        f = ms < 12 ? 900 : ms < 350 ? 5600 : 4200;
        bw = ms < 12 ? 900 : 2600;
        fres_coef(&ps.nr, (uint32_t)f * 16u, (uint32_t)bw * 16u);
        for (i = 0; i < n; i++) {
            int32_t x = (ps_noise() * g) >> 15, a;
            if (f > 1000) {                            /* (the hiss: the lows off first) */
                ps.nlp += (x - ps.nlp) >> 2;
                x -= ps.nlp;
            }
            a = (int32_t)(((int64_t)ps.nr.a * x + (int64_t)ps.nr.b * ps.n1 + (int64_t)ps.nr.c * ps.n2) >> 30);
            ps.n2 = ps.n1;
            ps.n1 = a;
            buf[i] += a >> 1;
        }
    }
    ps.prost_t += n;
    if (ms > 400)
        ps.prost_t = 0;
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
    for (i = 0; i < n; i++)
        sing[i] = (int32_t)(((int64_t)sing[i] * ps.gain) >> 12);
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
