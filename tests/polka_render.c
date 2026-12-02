/* SPDX-License-Identifier: GPL-3.0-only
 * Polka-FM: the band on the host (src/polka.c through hostsim.c, the firmware's own sources), to a WAV, with checks.
 *   cc -O2 -w $HALI -Ibuild/gen -Ifirmware/src -o build/host/polka_render tests/polka_render.c -lm
 *   build/host/polka_render OUT.wav [SCRIPT]
 * SCRIPT (default the demo): one letter per bar of the song after the intro: B b-flat, E e-flat, F f7; a digit
 * string after '@' sets the levels (clarinet accordion baritone tuba) from that bar on; 'O' presses PLAY (the outro).
 * Checks: no clipping, at most 8 voices, the transport stops on its own after the outro, no voice left. */
#define main hostsim_main
#include "hostsim.c"
#undef main

static uint32_t voices_now(void)
{
    uint32_t p, i, n = 0;
    for (p = 0; p < NPART; p++)
        for (i = 0; i < NVOICE; i++)
            n += trk[p].v[i].active != 0;
    return n;
}

int main(int argc, char **argv)
{
    /* one token per bar of the song: c the root chord, a b d e the chord knob's other places (low IV, low V, high IV,
     * high V), asked for at the bar line (prepared on beats 3 and 4); upper case: asked for just before beat 4;
     * '-' no change; '<' '>' OCT- / OCT+ (with the bar's token after it); @tuba,horn,acc,clar levels 0..5; O the outro */
    const char *script = argc > 2 ? argv[2]
        : "cc-b -cbc cc-d -c-c @2223 cbc- dcbC ecdc @3334 >c-b- cdcb <c-b- @1115 abca edcB @5251 cc-b dcbc O";
    const char *sp = script;
    uint32_t i, f, frames = 0, vmax = 0, clips = 0, bars = 0, stopped_at = 0, max_frames = 120u * FS;
    int32_t peak = 0, late = -3;
    FILE *w;
    if (argc < 2 || !(w = fopen(argv[1], "wb"))) {
        fprintf(stderr, "usage: polka_render OUT.wav [SCRIPT]\n");
        return 2;
    }
    host_tracks_init();
    song.g[G_RTYPE] = 2;                                 /* HALL, the firmware's power-on reverb */
    song.master_q12 = 3000;
    for (i = 0; i < NPART; i++)
        host_preset(&trk[i], ENGI_FM6, 0);
    polka_band();
    song.g[G_BPM] = 124;
    polka_start();
    wav_hdr(w, 0);
    for (f = 0; f < max_frames; f += CTL) {
        int32_t o[2 * CTL];
        static uint32_t last_bar = 0xFFFFu, last_sec = PK_INTRO;
        if (polka.sec == PK_SONG && polka.s == 0u && polka.song_bars != last_bar) {   /* a new bar of the song */
            last_bar = polka.song_bars;
            while (*sp == ' ')
                sp++;
            while (*sp == '@' || *sp == '<' || *sp == '>') {
                if (*sp == '@') {
                    for (i = 0; i < NPART && sp[1 + i] >= '0' && sp[1 + i] <= '5'; i++)
                        polka_set_level(PK_TUBA - i, (uint32_t)(sp[1 + i] - '0'));   /* knob order: tuba first */
                    sp += 1 + i;
                } else {
                    int32_t k = polka.req_key + (*sp++ == '>' ? 1 : -1);
                    polka.req_key = (int8_t)(k < -1 ? -1 : k > 1 ? 1 : k);
                }
                while (*sp == ' ')
                    sp++;
            }
            if (*sp == 'O') {
                polka_outro();
                sp++;
            } else if (*sp >= 'a' && *sp <= 'e') {
                polka.req_pos = (int8_t)(*sp - 'c');
                sp++;
            } else if (*sp >= 'A' && *sp <= 'E') {
                late = *sp - 'C';
                sp++;
            } else if (*sp)
                sp++;
            bars++;
        }
        if (late >= -2 && polka.sec == PK_SONG && polka.s == 5u) {   /* asked for before beat 4 */
            polka.req_pos = (int8_t)late;
            late = -3;
        }
        (void)last_sec;
        mix_block(o, CTL);
        if (getenv("NOTES") && song.playing) {          /* each step as it plays: bar.step chord, then the four parts */
            static uint32_t last_pos = 0xFFFFFFFFu;
            uint32_t pos = (uint32_t)polka.sec << 16 | (uint32_t)polka.bar << 4 | polka.s;
            if (pos != last_pos) {
                static const char SEC[4] = "-IST";
                last_pos = pos;
                printf("%c%02u.%u %-3s %u%u%u%u t%u |", SEC[polka.sec & 3u], polka.bar, polka.s, POLKA_CHORD_NAME[polka.cur.key + 1][polka.cur.fn + 1],
                       polka.level[3], polka.level[2], polka.level[1], polka.level[0], polka.trans);
                for (i = NPART; i-- > 0;) {                /* (knob order: tuba first) */
                    const step_t *st = &trk[i].step[trk[i].seq_idx];
                    char b[24] = "";
                    uint32_t k;
                    if (st->time == ST_TIE)
                        snprintf(b, sizeof b, "  ~");
                    else if (st->time == ST_NOTE)
                        for (k = 0; k < st->n; k++)
                            snprintf(b + strlen(b), sizeof b - strlen(b), "%3u", st->note[k]);
                    printf(" %-10s|", b);
                }
                printf("\n");
            }
        }
        if (voices_now() > vmax)
            vmax = voices_now();
        for (i = 0; i < CTL; i++) {
            int32_t l = o[2 * i], r = o[2 * i + 1];
            if (l > 32000 || l < -32000 || r > 32000 || r < -32000)
                clips++;
            if ((l < 0 ? -l : l) > peak)
                peak = l < 0 ? -l : l;
            wav_put(w, l, r);
        }
        frames += CTL;
        if (!song.playing && !stopped_at)
            stopped_at = f;
        if (stopped_at && f > stopped_at + 3u * FS)      /* the tails ring out */
            break;
    }
    fseek(w, 0, SEEK_SET);
    wav_hdr(w, frames);
    fclose(w);
    printf("polka: %.1f s, %u song bars, peak %d, clips %u, voices at most %u, stopped %s, voices left %u\n",
           frames / (double)FS, bars, peak, clips, vmax, stopped_at ? "yes" : "NO", voices_now());
    return clips || vmax > NVOICE || !stopped_at || voices_now() || peak < 1000;
}
