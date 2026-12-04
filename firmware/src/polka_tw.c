/* SPDX-License-Identifier: GPL-3.0-only
 * Polka-FM X: TimeWarp, the song just played kept exactly as it was played (Thomas). While the band plays, the controls
 * as the band sees them are logged: a knob, a button's request, the chord knob, the tempo, the volumes, the singer's
 * keys, the external keyboard's MIDI, each with the audio block it changed in (events_block, seq.c, before the parts
 * play the block), plus what PLAY started from (the meter, the key, the intro, the random seed). Replayed the same way,
 * block for block, the band plays the same song again, note for note. polka_ui.c keeps the log in five beer bottles
 * (flash) and plays them back.
 *
 * The log (tw_buf, polka_ui.c lends it: the RAM cache of a project slot Polka-FM does not use): a header (tw_head_t),
 * then events: the blocks since the last event (7 bits a byte, the top bit: more), then a byte: 0 .. TW_NV - 1 a
 * control's new value (one byte), TW_EV_MIDI a MIDI message (three bytes), TW_EV_END the end (the band stopped). A log
 * that fills up stops there (the song up to then; its replay asks for the outro at the end). */

#define TW_MAGIC 0x31544B50u               /* "PKT1" */
#define TW_NB 5u                           /* the beer bottles (polka_ui.c) */
#define TW_EV_MIDI 0xF0u
#define TW_EV_END 0xFFu
/* the controls logged (tw_cap / tw_set): the levels, the volumes, the chord knob, the harmony mode, the requests (a
 * break, the outro, SEL and its shift, a "Hey!"), the claps, the tempo, the reverb, FX (the yodel), MASTER (two
 * bytes), the singer's 27 keys (four bytes), the outro's number */
enum { TW_LEVEL = 0, TW_VOL = 4, TW_POS = 8, TW_HMODE, TW_BRK, TW_OUTRO_REQ, TW_SEL, TW_SEL_SHIFT, TW_CLAPS, TW_HEY,
       TW_BPM, TW_REV, TW_FX, TW_MASTER, TW_KEYS = TW_MASTER + 2, TW_OUTRO = TW_KEYS + 4, TW_NV };
typedef struct {
    uint32_t magic;
    uint16_t len;                         /* the whole log, header and events, in bytes */
    uint8_t meter, intro;                 /* what PLAY started from */
    int8_t key;
    uint8_t full, rsv[2];                 /* full: the log filled up before the song's end */
    uint32_t seed;                        /* the band's random seed (after PLAY's +1) */
    uint32_t blocks;                      /* the song's length in audio blocks */
    uint8_t v[TW_NV];                     /* the controls at PLAY */
    uint8_t pad[(4u - TW_NV % 4u) % 4u];
} tw_head_t;

static struct {
    uint8_t *buf;                         /* the log (polka_ui.c: tw_buf_set) */
    uint32_t max;                         /* .. its size */
    volatile uint8_t arm;                 /* 1 record from PLAY's first block, 2 replay */
    volatile uint8_t rec, play;           /* recording, replaying */
    volatile uint8_t have;                /* a whole song is in the log (to be saved) */
    volatile uint8_t ended;               /* a replay has just ended (polka_ui.c: its message) */
    uint8_t inj;                          /* (seq.c: the replay's MIDI going in now, not a live keyboard's) */
    uint8_t last[TW_NV];                  /* the controls as last logged / replayed */
    uint32_t at;                          /* the log's write / read position */
    uint32_t now, ev;                     /* blocks since PLAY; the block of the last event (record) / the next (replay) */
    uint32_t keys;                        /* the singer's keys, replayed */
    uint32_t mq[4];                       /* the replay's MIDI for this block (status | d1 << 8 | d2 << 16, 0 none) */
    uint8_t mn, mr;
} tw;

static void tw_buf_set(uint8_t *b, uint32_t n)
{
    tw.buf = b;
    tw.max = n;
}
static tw_head_t *tw_head(void) { return (tw_head_t *)(void *)tw.buf; }

/* the controls now */
static void tw_cap(uint8_t *v)
{
    uint32_t i, k = tw.keys & ps_key_mask();
    for (i = 0; i < NPART; i++) {
        v[TW_LEVEL + i] = polka.level[i];
        v[TW_VOL + i] = polka.vol[i];
    }
    v[TW_POS] = (uint8_t)polka.req_pos;
    v[TW_HMODE] = polka.hmode;
    v[TW_BRK] = polka.brk_req;
    v[TW_OUTRO_REQ] = polka.outro_req;
    v[TW_SEL] = polka.sel_req;
    v[TW_SEL_SHIFT] = (uint8_t)polka.sel_shift;
    v[TW_CLAPS] = polka.claps;
    v[TW_HEY] = polka.hey_req;
    v[TW_BPM] = (uint8_t)polka.bpm;
    v[TW_REV] = polka.rev;
    v[TW_FX] = ps.fx;
    v[TW_MASTER] = (uint8_t)song.master_q12;
    v[TW_MASTER + 1] = (uint8_t)(song.master_q12 >> 8);
    for (i = 0; i < 4u; i++)
        v[TW_KEYS + i] = (uint8_t)(k >> (8u * i));
    v[TW_OUTRO] = polka.outro;
}
/* a control replayed */
static void tw_set(uint32_t k, uint32_t x)
{
    tw.last[k] = (uint8_t)x;
    if (k < TW_VOL)
        polka_set_level(k - TW_LEVEL, x);
    else if (k < TW_POS)
        polka_set_vol(k - TW_VOL, x);
    else if (k >= TW_KEYS && k < TW_KEYS + 4u)
        tw.keys = (uint32_t)tw.last[TW_KEYS] | (uint32_t)tw.last[TW_KEYS + 1] << 8 | (uint32_t)tw.last[TW_KEYS + 2] << 16 |
                  (uint32_t)tw.last[TW_KEYS + 3] << 24;
    else
        switch (k) {
        case TW_POS: polka.req_pos = (int8_t)x; break;
        case TW_HMODE: polka.hmode = (uint8_t)x; break;
        case TW_BRK: polka.brk_req = (uint8_t)x; break;
        case TW_OUTRO_REQ: polka.outro_req = (uint8_t)x; break;
        case TW_SEL: polka.sel_req = (uint8_t)x; break;
        case TW_SEL_SHIFT: polka.sel_shift = (int8_t)x; break;
        case TW_CLAPS: polka.claps = (uint8_t)x; break;
        case TW_HEY: polka.hey_req = (uint8_t)x; break;
        case TW_BPM: polka_set_bpm((int32_t)x); break;
        case TW_REV: polka_set_rev(x); break;
        case TW_FX: ps.fx = (uint8_t)x; break;
        case TW_MASTER: case TW_MASTER + 1:
            song.master_q12 = (uint32_t)tw.last[TW_MASTER] | (uint32_t)tw.last[TW_MASTER + 1] << 8;
            break;
        case TW_OUTRO: polka.outro = (uint8_t)x; break;
        default: break;
        }
}
/* the singer's keys (polka_sound.c ps_keys): the FM-1's as the block began, or the replay's */
static uint32_t tw_keys(void) { return tw.keys; }
/* a live keyboard's MIDI is not heard while a song is replayed */
static int tw_live_off(void) { return tw.play && !tw.inj; }

/* an event into the log: its block, its bytes; 0 = full (the log stops: the song up to here) */
static int tw_put(const uint8_t *e, uint32_t n)
{
    uint8_t d[5];
    uint32_t k = 0, gap = tw.now - tw.ev, i;
    do {
        d[k] = (uint8_t)(gap & 127u);
        gap >>= 7;
        if (gap)
            d[k] |= 128u;
        k++;
    } while (gap);
    if (tw.at + k + n + 1u > tw.max) {                 /* (room kept for the end) */
        tw.rec = 0;
        tw_head()->full = 1;
        tw.buf[tw.at++] = 0;
        tw.buf[tw.at++] = TW_EV_END;
        tw_head()->len = (uint16_t)tw.at;
        tw_head()->blocks = tw.now;
        tw.have = 1;
        return 0;
    }
    for (i = 0; i < k; i++)
        tw.buf[tw.at++] = d[i];
    for (i = 0; i < n; i++)
        tw.buf[tw.at++] = e[i];
    tw.ev = tw.now;
    return 1;
}

/* PLAY (polka_start, the main loop): a new song: log it from its first block. The last one is forgotten */
static void tw_record_arm(void)
{
    tw_head_t *h = tw_head();
    if (!tw.buf || tw.arm == 2u)
        return;
    tw.rec = tw.play = 0;
    tw.have = 0;
    memset(h, 0, sizeof *h);
    h->magic = TW_MAGIC;
    h->meter = polka.meter;
    h->key = polka.key;
    h->intro = polka.intro;
    h->seed = polka.seed;
    tw_cap(h->v);
    memcpy(tw.last, h->v, TW_NV);
    tw.at = sizeof *h;
    tw.arm = 1;
}
/* the end of the log as it stands (the band stopped) */
static void tw_record_end(void)
{
    uint8_t e = TW_EV_END;
    tw.rec = 0;
    if (!tw_put(&e, 1))
        return;
    tw_head()->len = (uint16_t)tw.at;
    tw_head()->blocks = tw.now;
    tw.have = 1;
}
/* seq.c midi_event via polka_midi: the external keyboard's message (status with its channel) */
static void tw_midi(uint32_t st, uint32_t d1, uint32_t d2)
{
    uint8_t e[4];
    if (!tw.rec)
        return;
    e[0] = TW_EV_MIDI;
    e[1] = (uint8_t)st;
    e[2] = (uint8_t)d1;
    e[3] = (uint8_t)d2;
    tw_put(e, 4);
}

/* a saved song back into the band (polka_ui.c, the main loop, stopped): the log is in tw.buf; 0 = not a song */
static int tw_replay_start(void)
{
    tw_head_t *h = tw_head();
    uint32_t i;
    if (!tw.buf || h->magic != TW_MAGIC || h->len < sizeof *h || h->len > tw.max || song.playing)
        return 0;
    tw.rec = 0;
    tw.arm = 0;
    polka_set_meter(h->meter);
    polka.key = polka.req_key = h->key;
    for (i = 0; i < TW_NV; i++)
        tw_set(i, h->v[i]);
    tw.have = 1;                                       /* (it is the last song now: it can go into another bottle) */
    tw.at = sizeof *h;
    tw.mn = tw.mr = 0;
    polka.seed = h->seed - 1u;                         /* (polka_start counts it up) */
    polka.intro_pick = (uint8_t)(h->intro % PK_NINTRO + 1u);
    tw.arm = 2;
    polka_start();
    return 1;
}
/* the next event's block in the replay (tw.ev), or none (end) */
static void tw_next(void)
{
    uint32_t gap = 0, sh = 0, b;
    do {
        b = tw.at < tw.max ? tw.buf[tw.at++] : 0u;
        gap |= (b & 127u) << sh;
        sh += 7u;
    } while ((b & 128u) && sh < 28u);
    tw.ev += gap;
}

/* events_block (seq.c), each audio block before the parts play it: log what changed, or replay what changed then */
static void polka_tw_block(void)
{
    if (!tw.play)
        tw.keys = fm1_in.notes;                        /* (the singer's keys as this block sees them) */
    if (tw.arm && song.playing) {                      /* PLAY's first block */
        tw.now = tw.ev = 0;
        tw.rec = tw.arm == 1u;
        tw.play = tw.arm == 2u;
        tw.arm = 0;
        if (tw.play)
            tw_next();
    }
    if (tw.rec) {
        uint8_t v[TW_NV], e[2];
        uint32_t k;
        if (!song.playing) {
            tw_record_end();
            return;
        }
        tw_cap(v);
        for (k = 0; k < TW_NV && tw.rec; k++)
            if (v[k] != tw.last[k]) {
                e[0] = (uint8_t)k;
                e[1] = v[k];
                if (tw_put(e, 2))
                    tw.last[k] = v[k];
            }
        tw.now++;
    } else if (tw.play) {
        if (!song.playing) {
            tw.play = 0;
            tw.ended = 1;
            return;
        }
        while (tw.play && tw.ev == tw.now) {
            uint32_t t = tw.at < tw.max ? tw.buf[tw.at++] : TW_EV_END;
            if (t < TW_NV) {
                tw_set(t, tw.buf[tw.at++]);
            } else if (t == TW_EV_MIDI) {
                if (tw.mn < 4u)
                    tw.mq[tw.mn++] = (uint32_t)tw.buf[tw.at] | (uint32_t)tw.buf[tw.at + 1u] << 8 |
                                     (uint32_t)tw.buf[tw.at + 2u] << 16;
                tw.at += 3u;
            } else {                                   /* the end: stopped there (or, a full log, the outro) */
                tw.play = 0;
                tw.ended = 1;
                if (tw_head()->full)
                    polka_outro();
                else
                    polka_stop();
                break;
            }
            tw_next();
        }
        tw.now++;
    }
}
/* .. the replay's MIDI of this block, one at a time (seq.c feeds them to midi_event); 0 none left */
static uint32_t polka_tw_midi(void)
{
    uint32_t m;
    if (tw.mr >= tw.mn) {
        tw.mn = tw.mr = 0;
        return 0;
    }
    m = tw.mq[tw.mr++];
    return m ? m : 0x100u;                             /* (a 0 status cannot be: MIDI's are 0x80 and up) */
}
