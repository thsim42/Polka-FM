/* SPDX-License-Identifier: GPL-3.0-only
 * Polka-FM: the band on the host (src/polka.c through hostsim.c, the firmware's own sources), to a WAV, with checks.
 *   cc -O2 -w $HALI -Ibuild/gen -Ifirmware/src -o build/host/polka_render tests/polka_render.c -lm
 *   build/host/polka_render OUT.wav [SCRIPT]
 *   build/host/polka_render OUT.wav SCRIPT METER REVERB [SPEAKER]   (METER 0 4/4, 1 3/4, 2 6/8; REVERB 0..10;
 *                                                                    SPEAKER 1: SPEAKER MODE)
 * SCRIPT (default the demo): one token per bar of the song (see main). Checks: no clipping, at most 8 voices, the
 * transport stops on its own after the outro, no voice left, every break lands in its new key; in the song the
 * melodies (clarinet, and accordion and baritone at levels 4 and 5) hold only chord tones and play only the chord's
 * scale (but in a lead-in's chromatic run). */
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
     * high V), asked for at the bar line (prepared on the last two beats); f g h i the hidden ones (v0.5: low F held:
     * ii, vi; low F#: II7, VI7; in minor III, VI, II7, VII7); upper case: asked for just before the last beat; '-' no change; '>' '<' OCT+ / OCT- (a break up to the IV / down to the V), '}' '{' the same held (a break,
     * no key change), 'S' SEL (the chord sounding becomes the key), each with the bar's token after it;
     * @tuba,horn,acc,clar levels 0..5 (knob 3: 0..6, 4..6 the trombone); H1 .. H5 the harmony mode; O the outro;
     * v0.4's beer tent: '*' the claps on / off, '!' a "Hey!" (LFO held), Knn the singer holds key nn (00 .. 26, F3
     * up; K-- lets go), 'Y' FX (every note yodels) on / off */
    const char *script = argc > 2 && argv[2][0] ? argv[2]
        : "cc-b -cbc cc-d -c-c @2223 cbc- dcbC ecdc @3334 >c-b- cdcb c-b- <c-b- @1115 abca edcB }c @5251 cc-b dcbc O";
    uint32_t meter = argc > 3 ? (uint32_t)atoi(argv[3]) % PK_NMETER : M_44, breaks = 0, landed_ok = 1;
    const char *sp = script;
    uint32_t i, f, frames = 0, vmax = 0, clips = 0, bars = 0, stopped_at = 0, max_frames = 200u * FS;
    int32_t peak = 0, late = -3;
    static uint32_t held_bad, scale_bad, chrom;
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
    kb_boot_hold = 1;                                    /* (as main.c: the keys are the singer's, not track 1's) */
    polka.meter = (uint8_t)meter;
    if (argc > 4)
        polka_set_rev((uint32_t)atoi(argv[4]));
    if (argc > 5 && atoi(argv[5])) {                     /* SPEAKER MODE (polka_ui.c pui_speaker) */
        polka.spk = 1;
        fx_spk = 1;
        fx_lowcut = 2;
        for (i = 0; i < NPART; i++)
            polka_set_vol(i, PK_VOL_DEF);
    }
    polka_set_bpm(getenv("BPM") ? atoi(getenv("BPM")) : 124);   /* (v0.5: BPM=80 .. 140 for a demo) */
    if (argc > 6)                                        /* the intro (0 .. 2; v0.41: they take turns on PLAY) */
        polka.intro_next = (uint8_t)(atoi(argv[6]) % PK_NINTRO);
    polka_start();
    wav_hdr(w, 0);
    for (f = 0; f < max_frames; f += CTL) {
        int32_t o[2 * CTL];
        static uint32_t last_bar = 0xFFFFu, last_sec = PK_INTRO;
        if (polka.sec == PK_SONG && polka.s == 0u && polka.song_bars != last_bar) {   /* a new bar of the song */
            last_bar = polka.song_bars;
            while (*sp == ' ')
                sp++;
            while (*sp == '@' || *sp == '<' || *sp == '>' || *sp == '{' || *sp == '}' || *sp == 'S' || *sp == 'H' ||
                   *sp == '*' || *sp == '!' || *sp == 'K' || *sp == 'Y') {
                if (*sp == '*') {
                    polka.claps = !polka.claps;
                    sp++;
                } else if (*sp == '!') {
                    polka.hey_req = 1;
                    sp++;
                } else if (*sp == 'Y') {
                    ps.fx = !ps.fx;
                    sp++;
                } else if (*sp == 'K') {                    /* the singer: one key held */
                    fm1_in.notes = sp[1] == '-' ? 0u : 1u << ((sp[1] - '0') * 10 + (sp[2] - '0'));
                    sp += 3;
                } else if (*sp == 'H' && sp[1] >= '1' && sp[1] <= '5') {   /* H1 .. H5: the harmony mode (EDIT) */
                    polka.hmode = (uint8_t)(sp[1] - '1');
                    sp += 2;
                } else if (*sp == '@') {
                    for (i = 0; i < NPART && sp[1 + i] >= '0' && sp[1 + i] <= '6'; i++)
                        polka_set_level(PK_TUBA - i, (uint32_t)(sp[1 + i] - '0'));   /* knob order: tuba first */
                    sp += 1 + i;
                } else if (*sp == 'S') {
                    sp++;
                    if (!polka_sel())
                        printf("SEL not taken at song bar %u\n", polka.song_bars);
                } else {
                    char c = *sp++;
                    breaks += (uint32_t)polka_break(c == '>' ? BRK_UP : c == '<' ? BRK_DOWN : c == '}' ? BRK_PLAIN_UP
                                                                                                  : BRK_PLAIN_DOWN);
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
            } else if (*sp >= 'f' && *sp <= 'i') {          /* v0.5: the hidden chords: f ii, g vi, h II7, i VI7 */
                static const int8_t X[4] = {3, -3, 4, -4};
                polka.req_pos = X[*sp - 'f'];
                sp++;
            } else if (*sp >= 'A' && *sp <= 'E') {
                late = *sp - 'C';
                sp++;
            } else if (*sp)
                sp++;
            bars++;
        }
        {   /* a break's landing: its key, on the I */
            static uint32_t was_break, want_key;
            if (polka.sec == PK_BREAK && !was_break)
                want_key = (uint32_t)(int32_t)polka.brk_key;
            if (was_break && polka.sec != PK_BREAK && (polka.key != (int8_t)want_key || polka.pos != 0))
                landed_ok = 0;
            was_break = polka.sec == PK_BREAK;
        }
        if (late >= -2 && polka.sec == PK_SONG && polka.s + 3u == pk_len()) {   /* asked for before the last beat */
            polka.req_pos = (int8_t)late;
            late = -3;
        }
        (void)last_sec;
        mix_block(o, CTL);
        if (song.playing) {                              /* the melodies: held notes chord tones, the chord's scale */
            static uint32_t last_pos = 0xFFFFFFFFu, held[3], start_ct[3], start_ok[3], sec[3];
            uint32_t pos = (uint32_t)polka.sec << 16 | (uint32_t)polka.bar << 4 | polka.s, k, need = polka.meter == M_68 ? 4u : 3u;
            if (pos != last_pos) {
                last_pos = pos;
                for (i = 0; i < 3u; i++) {
                    const step_t *st = &trk[i].step[trk[i].seq_idx];
                    if (st->time == ST_TIE) {
                        held[i]++;
                        continue;
                    }
                    if (held[i] >= need && sec[i] == PK_SONG && !start_ct[i]) {
                        held_bad++;
                        if (getenv("NOTES"))
                            printf("held non-chord tone, part %u\n", i);
                    }
                    held[i] = 0;
                    if (st->time != ST_NOTE || (i && polka.level[i] < 4u))
                        continue;
                    held[i] = 1;
                    sec[i] = polka.sec;
                    start_ct[i] = start_ok[i] = 1;
                    uint32_t lv = i == PK_ACC && polka.bone && pk_in_trans(polka.s) >= 0;   /* (X: the trombone's low V on
                                                                                     a lead-in, held, sliding into the root) */
                    for (k = 0; k < st->n; k++) {
                        start_ct[i] &= (uint32_t)pk_is_ct_pitch(&polka.cur, st->note[k]) | lv;
                        pk_hx_t hf = polka.cur;   /* (HM_HOME: over the IV its flat 7th as a quick passing note) */
                        hf.mode = polka.cur.mode == HM_HOME ? HM_FOLLOW : polka.cur.mode;
                        start_ok[i] &= (uint32_t)(pk_in_key(&polka.cur, st->note[k]) || pk_in_key(&hf, st->note[k]));
                    }
                    if (polka.sec == PK_SONG && pk_in_trans(polka.s) < 0 && !start_ok[i] && i == PK_CLAR && polka.level[i] == 5u)
                        chrom++;                    /* (X: the virtuoso runs' chromatic passing notes, pickups, slides) */
                    else if (polka.sec == PK_SONG && pk_in_trans(polka.s) < 0 && !start_ok[i] && !(i == PK_ACC && polka.level[i] == 6u)) {
                        scale_bad++;
                        if (getenv("NOTES"))
                            printf("out of the chord's scale, part %u\n", i);
                    }
                }
            }
        }
        if (getenv("NOTES") && song.playing) {          /* each step as it plays: bar.step chord, then the four parts */
            static uint32_t last_pos = 0xFFFFFFFFu;
            uint32_t pos = (uint32_t)polka.sec << 16 | (uint32_t)polka.bar << 4 | polka.s;
            if (pos != last_pos) {
                static const char SEC[5] = "-ISOB";
                char cn[8];
                last_pos = pos;
                polka_chord_name(cn, polka.cur.key, polka.cur.fn, polka.cur.mode);
                printf("%c%02u.%02u %-3s %u%u%u%u t%u |", SEC[polka.sec % 5u], polka.bar, polka.s, cn,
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
        if (getenv("CROWD")) {                          /* the beer tent's sounds as they start */
            static uint32_t c0, h0, p0, s0;
            if (ps.clap_t && !c0) printf("clap at %u.%u\n", polka.bar, polka.s);
            c0 = ps.clap_t;
            if (ps.hey_t && !h0) printf("hey at bar %u step %u\n", polka.bar, polka.s);
            if (ps.prost_t && !p0) printf("prost at sec %u bar %u step %u\n", polka.sec, polka.bar, polka.s);
            if ((ps.note >= 0) != (s0 != 0)) printf("singer %s note %d\n", ps.note >= 0 ? "on" : "off", ps.note);
            h0 = ps.hey_t;
            p0 = ps.prost_t;
            s0 = ps.note >= 0;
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
    for (i = 0; i < NPART; i++) {                    /* (a voice left: which) */
        uint32_t k;
        for (k = 0; k < NVOICE; k++)
            if (trk[i].v[k].active)
                printf("voice left: part %u note %u stage %u\n", i, trk[i].v[k].note, trk[i].v[k].stage);
    }
    fseek(w, 0, SEEK_SET);
    wav_hdr(w, frames);
    fclose(w);
    printf("polka %s: %.1f s, %u song bars, %u breaks (landed %s), key %s, peak %d, clips %u, voices at most %u, "
           "stopped %s, voices left %u, held non-chord tones %u, out of scale %u (clarinet's chromatic notes %u)\n", POLKA_METER_NAME[meter], frames / (double)FS, bars, breaks,
           landed_ok ? "ok" : "WRONG", polka_key_name(polka.key), peak, clips, vmax, stopped_at ? "yes" : "NO",
           voices_now(), held_bad, scale_bad, chrom);
    return clips || vmax > NVOICE || !stopped_at || voices_now() || peak < 1000 || !landed_ok || held_bad || scale_bad;
}
