/* SPDX-License-Identifier: GPL-3.0-only
 * Polka-FM's controls, screen and LEDs on the host: web/emu/felucca_web.c (the whole firmware, src/felucca.c's
 * order) built natively, played with the panel's gestures. Checks what v0.3, v0.31 and v0.4 promise; optionally writes the
 * session's sound (a demo) and screenshots.
 *   cc -O2 -ffp-contract=off -w -Ibuild/gen -Ifirmware/src -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 \
 *      -o build/host/polka_ui_test tests/polka_ui_test.c -lm
 *   build/host/polka_ui_test [OUT.wav [SHOTS_DIR]]
 * Screenshots: SHOTS_DIR/NAME.ppm, 240 x 240. */
#define POLKA_TEST_HASH 1                 /* (polka.c: the band's steps hashed: TimeWarp's replay checked) */
#include "../web/emu/felucca_web.c"

static FILE *wav;
static uint32_t wav_frames, fails;
static const char *shots;

/* the device runs ms milliseconds (the sound to the WAV) */
static void run(uint32_t ms)
{
    uint32_t n = (uint32_t)((uint64_t)ms * FS / 1000u), k, i;
    for (k = 0; k < n; k += 128u) {
        uint32_t m = n - k < 128u ? n - k : 128u;
        web_render(m);
        for (i = 0; wav && i < m; i++) {
            int16_t s[2];
            float l = out_l[i] * 32767.0f, r = out_r[i] * 32767.0f;
            s[0] = (int16_t)(l > 32767 ? 32767 : l < -32768 ? -32768 : l);
            s[1] = (int16_t)(r > 32767 ? 32767 : r < -32768 ? -32768 : r);
            fwrite(s, sizeof s, 1, wav);
            wav_frames++;
        }
    }
}
static void press(uint32_t b, uint32_t ms)
{
    web_buttons(1u << b);
    run(ms);
    web_buttons(0);
    run(40);
}
static void turn(uint32_t role, int32_t n)
{
    web_enc(role, n);
    run(60);
}
/* until the next bar line of the band (at most 8 s) */
static void next_bar(void)
{
    uint32_t b = polka.bar, sec = polka.sec, t;
    for (t = 0; t < 8000u && polka.bar == b && polka.sec == sec; t += 5u)
        run(5);
}
static void bars(uint32_t n)
{
    while (n--)
        next_bar();
}
static void shot(const char *name)
{
    char p[512];
    FILE *f;
    uint32_t i;
    if (!shots)
        return;
    snprintf(p, sizeof p, "%s/%s.ppm", shots, name);
    if (!(f = fopen(p, "wb")))
        return;
    fprintf(f, "P6\n240 240\n255\n");
    for (i = 0; i < 240u * 240u; i++) {
        uint16_t v = web_fb[i];
        v = (uint16_t)(v >> 8 | v << 8);               /* (high byte first, as the panel gets it) */
        fputc((v >> 11) * 255 / 31, f);
        fputc(((v >> 5) & 63) * 255 / 63, f);
        fputc((v & 31) * 255 / 31, f);
    }
    fclose(f);
}
static void check(int ok, const char *what)
{
    printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    fails += !ok;
}
static uint32_t lit_key(void) { return web_lit_keys(); }

int main(int argc, char **argv)
{
    uint32_t keys = 0, t;
    if (argc > 1 && !(wav = fopen(argv[1], "wb")))
        return 2;
    shots = argc > 2 ? argv[2] : 0;
    if (wav)
        wav_hdr(wav, 0);
    web_nor_erase();
    web_master(820);
    web_boot();
    run(2500);
    shot("01-start");
    check(!song.playing && pui.mode == 1u, "power-on: the start screen");
    check((web_dim_buttons() >> B_PLAY & 1u) && (web_dim_buttons() >> B_OCTUP & 1u) && (web_dim_buttons() >> B_SAVE & 1u),
          "start screen: PLAY, OCT+ and SAVE glow");
    check(web_dim_level() == 0u, "the glow is the brighter one (v0.31)");
    check(polka.rev == 3u, "the reverb starts at 3");

    /* the meter: OCT+ twice -> 6/8, OCT- -> 3/4 */
    press(B_OCTUP, 80);
    press(B_OCTUP, 80);
    check(polka.meter == M_68, "OCT+ twice: 6/8");
    press(B_OCTDN, 80);
    check(polka.meter == M_34, "OCT-: 3/4");
    run(200);
    shot("02-start-meter-3-4");
    run(1500);

    /* slots: save into slot 2, then slot 4; back to 2 loads it */
    turn(EN_ALGO, 1);
    check(pui.slot == 1u, "ALGORITHM: slot 2");
    turn(EN_SELECT, 6);
    press(B_SAVE, 80);
    check(pui_slots.s[1].used && pui_slots.s[1].meter == M_34 && pui_slots.s[1].bpm == 126, "SAVE: slot 2 saved (3/4, 126)");
    turn(EN_ALGO, 2);
    press(B_OCTUP, 80);                                 /* 6/8 */
    turn(EN_SELECT, -10);
    press(B_SAVE, 80);
    check(pui_slots.s[3].used && pui_slots.s[3].meter == M_68, "slot 4 saved (6/8)");
    press(B_OCTDN, 80);
    press(B_SAVE, 80);
    check(pui_slots.s[3].meter == M_68, "a short SAVE on a full slot keeps it");
    web_buttons(1u << B_SAVE);
    run(1200);
    web_buttons(0);
    run(40);
    check(pui_slots.s[3].meter == M_34, "SAVE held overwrites it");
    turn(EN_ALGO, -2);
    check(polka.meter == M_34 && polka.bpm == 126, "back to slot 2: loaded");
    run(400);
    shot("03-start-slots");

    /* power cycle: the slots are kept */
    memset(&pui_slots, 0, sizeof pui_slots);
    pui_slots_load();
    check(pui_slots.s[1].used && pui_slots.s[3].used && !pui_slots.s[0].used, "slots kept in flash");

    /* v0.3's slots file: loaded, the reverb rescaled (its 5, v0.21's hall, is the new 3) */
    {
        pui_slots_v1_t v1;
        memset(&v1, 0, sizeof v1);
        v1.magic = PUI_SLOTS_MAGIC_V1;
        v1.s[0] = pui_slots.s[1];
        v1.s[0].rev = 5;
        v1.s[2] = pui_slots.s[3];
        v1.s[2].rev = 10;
        st_save(OBJ_PROJECT0, &v1, sizeof v1);
        pui_slots_load();
        check(pui_slots.magic == PUI_SLOTS_MAGIC && pui_slots.s[0].used && pui_slots.s[0].rev == 3u &&
              pui_slots.s[2].rev == 10u && !pui_slots.s[1].used && !pui_slots.spk, "v0.3's slots: loaded, reverb 5 -> 3");
        memset(pui_slots.s, 0, sizeof pui_slots.s);
        pui_slots.s[1] = v1.s[0];
        pui_slots.s[3] = v1.s[2];
        pui_slots.s[3].rev = 3;
        pui_slots_store();
    }

    /* ARP (v0.4; it was FX): SPEAKER MODE, kept after power-off */
    press(B_FX, 80);
    check(!polka.spk, "FX no longer switches speaker mode");
    press(B_ARP, 80);
    check(polka.spk && fx_spk && fx_lowcut == 2u && trk[PK_HORN].p[P_LEVEL] == 127 && trk[PK_CLAR].p[P_LEVEL] == 92,
          "ARP: speaker mode on (brass up, the others down, BASS+)");
    check(web_lit_buttons() >> B_ARP & 1u, "ARP lit in speaker mode");
    memset(&pui_slots, 0, sizeof pui_slots);
    pui_slots_load();
    check(pui_slots.spk == 1u && pui_slots.s[1].used, "speaker mode kept in flash");
    press(B_ARP, 80);
    check(!polka.spk && !fx_spk && fx_lowcut == settings.lowcut % 3u && trk[PK_HORN].p[P_LEVEL] == 121 && trk[PK_CLAR].p[P_LEVEL] == 100,
          "ARP again: speaker mode off");

    /* EDIT: the harmony modes, round; kept in a slot */
    press(B_EDIT, 80);
    check(pui.big_shown == HM_FOLLOW + 1u, "EDIT on the start screen: the big glass (v0.41)");
    press(B_EDIT, 80);
    check(polka.hmode == HM_NAT && pui.big_shown == HM_NAT + 1u, "EDIT twice: natural minor, the big glass shows it");
    shot("02b-start-edit-big-glass");
    run(2100);
    check(!pui.big_shown, ".. and gone after 2 s: the start screen again");
    turn(EN_ALGO, 4);
    press(B_SAVE, 80);
    check(pui_slots.s[4].used && pui_slots.s[4].hmode == HM_NAT, "the harmony mode saved in the slot");
    press(B_EDIT, 80);
    press(B_EDIT, 80);
    press(B_EDIT, 80);
    check(polka.hmode == HM_HOME, "EDIT: round to the home key (five modes, v0.41)");
    turn(EN_ALGO, -1);
    turn(EN_ALGO, 1);
    check(polka.hmode == HM_NAT, "the slot loads its harmony mode");
    pui_slots.s[4].used = 0;
    pui_slots_store();
    turn(EN_ALGO, -3);

    /* knob 3: OFF, accordion 1 .. 3, trombone 4 .. 6, round to OFF */
    turn(EN_K3, 2);
    check(polka.level[PK_ACC] == 3u && !polka.bone, "knob 3 at 3: the accordion's solo");
    turn(EN_K3, 1);
    check(polka.level[PK_ACC] == 4u && polka.bone && trk[PK_ACC].p[P_VOICE] == V_MONO, "knob 3 at 4: the trombone");
    turn(EN_K3, 3);
    check(polka.level[PK_ACC] == 0u && !polka.bone, "knob 3 past 6: round to OFF");
    turn(EN_K3, -1);
    check(polka.level[PK_ACC] == 6u && polka.bone, ".. and back: the trombone's showboat");
    turn(EN_K3, 2);
    check(polka.level[PK_ACC] == 1u && !polka.bone, "knob 3 at 1: the accordion again");

    /* the singer on the keys, and LFO's claps (start screen) */
    web_keys(1u << 12);
    run(300);
    check(ps.note == 65 && ps.amp > 0 && (lit_key() >> 12 & 1u), "a key: the singer sings it, the key lit");
    web_keys(1u << 16);
    run(100);
    check(ps.note == 69 && ps.vow == PS_A, ".. a higher one: aah");
    web_keys(1u << 14);
    run(100);
    check(ps.note == 67 && ps.vow == PS_A, ".. a lower one: aah too (v0.41)");
    web_buttons(1u << B_FX);
    run(200);
    check(ps.fx && ps.up > ps.note, "FX held: it yodels");
    web_buttons(0);
    web_keys(0);
    run(400);
    check(ps.note < 0 && !ps.fx, "let go: quiet");
    press(B_LFO, 80);
    check(polka.claps && (web_lit_buttons() >> B_LFO & 1u), "LFO: claps on, LFO lit");
    press(B_LFO, 80);
    check(!polka.claps, "LFO again: claps off");

    /* HOME held 3 s: the defaults, slots kept; HOME + SAVE: the slots emptied too */
    polka_set_bpm(133);
    polka_set_rev(9);
    polka_set_level(PK_TUBA, 5);
    web_buttons(1u << B_HOME);
    run(1500);
    check(polka.bpm == 133, "HOME held 1.5 s: nothing yet");
    run(1700);
    web_buttons(0);
    run(40);
    check(polka.bpm == 120 && polka.rev == 3u && polka.meter == M_44 && polka.key == 0 &&
          polka.level[PK_TUBA] == POLKA_LEVEL_DEF[PK_TUBA] && pui_slots.s[1].used && pui.moo_t,
          "HOME held 3 s: defaults, slots kept, MUH!");
    shot("03b-start-reset");
    web_buttons(1u << B_HOME | 1u << B_SAVE);
    run(3200);
    web_buttons(0);
    run(40);
    check(!pui_slots.s[1].used && !pui_slots.s[3].used, "HOME + SAVE held 3 s: the slots emptied");
    memset(&pui_slots, 0, sizeof pui_slots);
    pui_slots_load();
    check(!pui_slots.s[1].used && pui_slots.magic == PUI_SLOTS_MAGIC, ".. in flash too");
    run(1600);
    press(B_OCTUP, 80);                                 /* (3/4 again for what follows) */

    /* a 4/4 song with breaks */
    press(B_OCTUP, 80);
    press(B_OCTUP, 80);                                 /* 3/4 -> 6/8 -> 4/4 */
    check(polka.meter == M_44, "4/4 again");
    polka_set_bpm(124);
    press(B_PLAY, 80);
    run(100);
    check(song.playing && polka.sec == PK_INTRO && pui.mode == 2u, "PLAY: the intro and the playing screen");
    check(polka.intro == 0u, ".. the first intro");
    shot("04-intro");
    check((web_dim_buttons() >> B_SCL & 1u) && (web_dim_buttons() >> B_GLO & 1u) && !(web_dim_buttons() >> B_SAVE & 1u),
          "playing: SEL and GLO glow, SAVE does not");
    check((web_dim_buttons() >> B_EDIT & 1u) && (web_dim_buttons() >> B_LFO & 1u) && (web_dim_buttons() >> B_HOME & 1u),
          "playing: EDIT, LFO and HOME glow");
    while (polka.sec == PK_INTRO)
        run(10);
    bars(3);
    turn(EN_ALGO, 1);                                   /* high IV */
    bars(2);
    turn(EN_ALGO, -1);
    bars(2);
    turn(EN_K4, 1);                                     /* clarinet 4: the keys light up */
    for (t = 0; t < 3000u; t += 10u) {
        run(10);
        keys |= lit_key();
    }
    check(keys != 0u, "level 4: the keys light with the melody");
    turn(EN_ALGO, 2);                                   /* high V7 */
    bars(2);
    check(web_breath_buttons() >> B_SCL & 1u, "SEL breathes off the I");
    turn(EN_ALGO, -2);
    bars(2);
    press(B_GLO, 80);
    press(B_GLO, 80);                                   /* baritone */
    check(pui.target == 2u, "GLO twice: the baritone");
    web_master(700);
    run(300);
    check(polka.vol[PK_HORN] < PK_VOL_DEF, "MASTER moves the baritone's volume");
    turn(EN_PRESET, 5);                                 /* reverb 8 */
    press(B_ARP, 80);
    turn(EN_K3, 4);                                     /* the trombone, 2 */
    press(B_EDIT, 80);
    press(B_EDIT, 80);
    press(B_EDIT, 80);                                  /* melodic minor */
    run(600);
    check(polka.hmode == HM_HOME && pui.hm_pend && pui.hm_cand == HM_MEL,
          "playing: EDIT clicked through, not taken yet (v0.5)");
    run(1100);
    check(polka.hmode == HM_MEL && !pui.hm_pend, "playing: taken 1.5 s after the last press");
    bars(2);
    check(polka.mode == HM_MEL, ".. and sounding from a bar line, after its lead-in");
    shot("05-playing-volume-reverb");
    {   /* the five glasses */
        static const char *const N[PK_NHMODE] = {"10a-glass-home", "10b-glass-follow", "10c-glass-natural",
                                                 "10d-glass-melodic", "10e-glass-harmonic"};
        uint32_t m;
        for (m = 0; m < PK_NHMODE; m++) {
            polka.hmode = (uint8_t)m;
            run(100);
            shot(N[m]);
        }
        polka.hmode = HM_HOME;
    }
    check(polka.bone && pui.bone_shown, "the trombone on the screen");
    press(B_ARP, 80);
    turn(EN_K3, -4);
    check(polka.rev == 8u, "PRESETS: reverb 8");
    turn(EN_PRESET, -5);
    run(4500);
    check(pui.target == 0u, "4 s later MASTER is the band's again");
    /* the beer tent: claps, "Hey!", the reminder */
    press(B_LFO, 80);
    check(polka.claps, "LFO: claps on");
    {
        uint32_t n = 0, was = 0;
        for (t = 0; t < 4000u; t += 5u) {
            run(5);
            n += ps.clap_t && !was;
            was = ps.clap_t != 0;
        }
        check(n >= 6u && n <= 10u, "the claps on 2 and 4");
    }
    web_buttons(1u << B_LFO);
    run(700);
    web_buttons(0);
    check(polka.hey_req || polka.hey_beat, "LFO held: a Hey! asked for");
    {
        uint32_t hey = 0, rest = 0;
        for (t = 0; t < 3000u; t += 5u) {
            run(5);
            hey |= ps.hey_t != 0;
            rest |= polka.hey_beat && trk[PK_CLAR].step[trk[PK_CLAR].seq_idx % NSTEP].time == ST_REST;
        }
        check(hey && rest && polka.claps, "Hey! on its beat, the clarinet out for it; the claps stay on");
    }
    press(B_LFO, 80);
    check(!polka.claps, "LFO: claps off");
    bars(17);
    check(web_breath_buttons() >> B_LFO & 1u, "16 bars without claps: LFO breathes");
    /* the singer over the band: the soloists a little softer */
    web_keys(1u << 17);
    run(1000);
    check(polka.duck && ps.note == 70, "singing: the clarinet and trombone back off");
    check(lit_key() == 1u << 17, "singing: the keys show the singer's own notes");
    run(1500);
    check(ps.up > 0, "held 1.5 s: the yodel");
    {   /* v0.41: the yodel flips 10 times a second, fast at any tempo */
        static const uint16_t bpm[2] = {80, 170};
        uint32_t t, k, flips;
        uint16_t was = polka.bpm;
        for (k = 0; k < 2u; k++) {
            uint8_t f;
            polka_set_bpm(bpm[k]);
            run(20);
            f = ps.flip;
            for (flips = 0, t = 0; t < 200u; t++) {   /* 2 s, every 10 ms */
                run(10);
                flips += ps.flip != f;
                f = ps.flip;
            }
            printf("    (yodel at %u BPM: %u flips in 2 s)\n", bpm[k], flips);
            check(flips >= 18u && flips <= 22u, k ? "the yodel at 170 BPM: 10 flips a second"
                                                   : "the yodel at 80 BPM: 10 flips a second");
        }
        polka_set_bpm(was);
    }
    {   /* v0.41: the beat light by the mountain a little ahead of the band's step (the screen lags it) */
        uint32_t t, lit = pui.beat_kind != 0u, b = polka.s >> 1, n = 0, ahead = 0;
        int32_t t_lit = -1000, sum = 0;
        for (t = 0; t < 3000u; t++) {
            run(1);
            if (pui.beat_kind && !lit)
                t_lit = (int32_t)t;
            lit = pui.beat_kind != 0u;
            if ((polka.s >> 1) != b) {
                int32_t d = (int32_t)t - t_lit;   /* the light that much before the beat (0..15: lit at the beat's frame) */
                b = polka.s >> 1;
                if (d < 100) {
                    sum += d;
                    n++;
                    ahead += d >= 3;
                }
            }
        }
        printf("    (beat light: %u beats, on average %d ms ahead)\n", n, n ? (int)(sum / (int32_t)n) : 0);
        check(n >= 8u && ahead == n, "the beat light comes on just before the beat (v0.41)");
    }
    web_keys(0);
    run(500);
    /* PLEASURE MODE: HOME on and off, a scene each time */
    {
        static const char *const N[SC_N] = {"11a-plattler", "11b-spin", "11c-polka", "11d-stammtisch", "11e-under-table",
                                            "11f-cow-conga", "11g-tuba-hat", "11h-yodeler", "11i-waitress"};
        uint32_t k, seen = 0, inorder = 1, first;
        press(B_HOME, 80);
        check(pui.pleasure && pui.mode == 3u, "HOME while playing: pleasure mode");
        first = pui.scene;
        seen |= 1u << pui.scene;
        press(B_HOME, 80);
        check(!pui.pleasure && pui.mode == 2u && song.playing, "HOME again: business mode");
        for (k = 1; k <= SC_N; k++) {
            press(B_HOME, 80);
            seen |= 1u << pui.scene;
            inorder &= pui.scene == (first + k) % SC_N;
            press(B_HOME, 80);
        }
        check(inorder && seen == (1u << SC_N) - 1u, "v0.41: the scenes one after the other, all nine, round again");
        press(B_HOME, 80);
        turn(EN_SELECT, 2);
        check(polka.bpm == 126 && pui.pleasure, "pleasure mode: the knobs still work");
        turn(EN_SELECT, -2);
        for (k = 0; k < SC_N; k++) {                    /* each scene, a few frames */
            char nm[40];
            uint32_t f;
            pui.scene = (uint8_t)k;
            pui.sc_shown = 0;
            for (f = 0; f < 3u; f++) {
                run(f ? 250 : 30);
                snprintf(nm, sizeof nm, "%s-%u", N[k], f);
                shot(nm);
            }
        }
        press(B_HOME, 80);
        check(!pui.pleasure, "business mode again");
    }
    press(B_OCTUP, 80);                                 /* the trio break */
    check(polka.brk_req == BRK_UP, "OCT+: a break up");
    shot("06-break-coming");
    next_bar();
    check(polka.sec == PK_BREAK, "the break starts at the bar line");
    run(150);
    check(pui.prost && ps.prost_t, "a break: PROST! on the screen, and said");
    bars(1);
    check(polka.sec == PK_BREAK && polka.bar == 1u && polka.cur.key == 5 && polka.cur.fn == FN_V, "break bar 2: the new key's V7");
    shot("07-break");
    bars(1);
    check(polka.sec == PK_SONG && polka.key == 5 && polka.pos == 0 && pui.dial == 0, "the 2-bar break lands in E-flat, on I");
    bars(4);
    turn(EN_ALGO, -1);                                  /* low V7 (B-flat 7) */
    bars(2);
    press(B_SCL, 60);
    check(polka.sel_req, "SEL taken");
    bars(1);
    check(polka.key == 0 && polka.pos == 0, "SEL: B-flat is the key, on I");
    bars(3);
    press(B_OCTUP, 80);
    bars(9);
    check(polka.key == 5, "a second trio break: E-flat");
    bars(4);
    press(B_OCTDN, 80);                                 /* the big break home */
    next_bar();
    check(polka.sec == PK_BREAK && polka.rit, "OCT-: the big break, slowing down");
    bars(1);
    run(500);
    check(polka.bpm == 124 && song.g[G_BPM] < 124, "slower at its end, the tempo set kept");
    bars(1);
    check(polka.key == 0 && song.g[G_BPM] == 124, "home in B-flat, a tempo");
    bars(4);
    web_buttons(1u << B_OCTUP);                         /* held: a break without a key change */
    run(800);
    web_buttons(0);
    run(40);
    check(polka.brk_req == BRK_PLAIN_UP, "OCT+ held: a plain break");
    bars(6);
    check(polka.key == 0, "the plain break keeps the key");
    shot("08-playing");
    press(B_PLAY, 80);                                  /* the outro */
    for (t = 0; t < 15000u && song.playing; t += 10u)
        run(10);
    check(!song.playing, "the outro ends the song");
    run(1500);
    check(pui.mode == 1u, "after the song: the start screen again");
    shot("09-start-after");

    /* 3/4 and 6/8: a little of each */
    press(B_OCTDN, 80);
    press(B_OCTDN, 80);                                 /* 4/4 -> 6/8 -> 3/4 */
    turn(EN_K4, -1);
    press(B_PLAY, 80);
    check(polka.intro == 1u, "the second PLAY: the second intro (v0.41: they take turns)");
    while (polka.sec == PK_INTRO)
        run(10);
    bars(6);
    turn(EN_ALGO, 1);
    bars(2);
    turn(EN_ALGO, -2);
    bars(2);
    turn(EN_ALGO, 1);
    bars(3);
    press(B_PLAY, 80);
    for (t = 0; t < 15000u && song.playing; t += 10u)
        run(10);
    run(1200);
    press(B_OCTUP, 80);                                 /* 6/8 */
    check(polka.meter == M_68, "6/8");
    press(B_PLAY, 80);
    check(polka.intro == 2u && polka.intro_next == 3u, "the third PLAY: the third intro (v0.5: five in turn)");
    while (polka.sec == PK_INTRO)
        run(10);
    bars(4);
    turn(EN_ALGO, -1);
    bars(2);
    turn(EN_ALGO, 1);
    bars(2);
    press(B_PLAY, 80);
    for (t = 0; t < 15000u && song.playing; t += 10u)
        run(10);
    run(1500);
    /* v0.5: an intro picked on the black keys before PLAY (OP6 PIT GLO MONO POLY: keys 13 15 17 20 22) */
    web_keys(1u << 20);                                 /* MONO: the tuba walk */
    run(100);
    check(polka.intro_pick == 4u && !ps.keys, "MONO before PLAY: intro 4 picked, the singer silent");
    check(web_dim_keys() >> 20 & 1u, ".. and its key glows softly");
    web_keys(0);
    run(60);
    web_keys(1u << 22);                                 /* POLY takes over */
    run(100);
    web_keys(0);
    run(60);
    check(polka.intro_pick == 5u, "POLY takes over: the fanfare");
    shot("12-start-intro-picked");
    press(B_PLAY, 80);
    check(polka.intro == 4u && polka.intro_pick == 0u && polka.intro_next == 3u,
          "PLAY: the fanfare, the intros in turn kept where they were");
    while (polka.sec == PK_INTRO)
        run(10);
    web_keys(1u << 20);
    run(100);
    check(ps.note == 73, "playing: MONO is a key of the singer's again");
    web_keys(0);
    run(300);
    /* v0.5: the hidden chords: the low F held, the knob finds ii and vi next to the I */
    check(web_dim_keys() & 3u, "playing: the low F and F# glow softly");
    web_keys(1u << 0);
    run(100);
    check(ps.note < 0 || ps.note != 53, "the low F: no singer");
    turn(EN_ALGO, 1);
    check(pui.dial == 3, "low F held, the knob right of the I: ii");
    run(200);
    shot("13-playing-hidden-F");
    bars(2);
    check(polka.pos == 3 && polka.cur.fn == FN_X2, ".. the band plays it");
    web_keys(0);
    run(200);
    check(pui.hidden_shown == 0u && polka.pos == 3, "let go: the band keeps the ii, the screen marks it");
    shot("14-playing-hidden-marker");
    turn(EN_ALGO, 1);
    check(pui.dial == 1, "a turn right from there: the high IV");
    web_keys(1u << 1);                                  /* the low F#: II7 and VI7 */
    run(100);
    turn(EN_ALGO, -2);
    check(pui.dial == 0, "low F# held: back to the I");
    turn(EN_ALGO, -1);
    check(pui.dial == -4, ".. left of it the VI7");
    run(200);
    shot("15-playing-hidden-Fsharp");
    bars(2);
    check(polka.pos == -4 && polka.cur.fn == FN_X6D, ".. the band plays it");
    web_keys(0);
    run(200);
    shot("16-playing-hidden-marker-sharp");
    turn(EN_ALGO, 1);
    check(pui.dial == 0, "let go, a turn right: the I");
    press(B_PLAY, 80);
    for (t = 0; t < 15000u && song.playing; t += 10u)
        run(10);
    run(1500);
    /* v0.5: the idle village: the cow and the couple move on the start screen */
    {
        int32_t cx = pui_vil.cow_x, px = pui_vil.ppl_x, moved = 0;
        for (t = 0; t < 30000u && !moved; t += 100u) {
            run(100);
            moved = pui_vil.cow_x != cx || pui_vil.ppl_x != px;
        }
        check(moved, "the start screen: the village lives (the cow, the couple)");
        run(4000);
        shot("17-start-village");
    }
    /* v0.5: the tempo down to 80 */
    turn(EN_SELECT, -80);
    check(polka.bpm == 80, "SELECT: down to 80 BPM");
    /* X: the external keyboard (TRS MIDI IN): channel 1 the singer, two notes; 2 .. 5 the instruments step aside */
    {
#define MIDI(st, d1, d2) midi_enqueue(0x09u | (uint32_t)(st) << 8 | (uint32_t)(d1) << 16 | (uint32_t)(d2) << 24, 2u)
        MIDI(0x90, 60, 100);
        run(50);
        check(ps.note == 60 && ps.from_ext, "MIDI ch 1: the singer sings the external key");
        MIDI(0x90, 64, 100);
        run(50);
        check(ps.note == 64 && ps.note2 == 60 && voice_budget == NVOICE - 2u, ".. two keys: two notes (a voice from the band's)");
        MIDI(0xB0, 64, 127);
        MIDI(0x80, 64, 0);
        MIDI(0x80, 60, 0);
        run(50);
        check(ps.note == 64, ".. the pedal holds them");
        MIDI(0xB0, 64, 0);
        run(400);
        check(ps.note < 0 && voice_budget == NVOICE - 1u, ".. pedal up: she stops, the band gets its voice back");
        press(B_PLAY, 80);
        bars(2);
        MIDI(0x91, 41, 100);
        run(50);
        {
            uint32_t k, on = 0;
            for (k = 0; k < NVOICE; k++)
                on |= trk[PK_TUBA].v[k].active && trk[PK_TUBA].v[k].note == 41u;
            check(polka.guest_held[PK_TUBA] == 1 && on, "MIDI ch 2: the tuba's guest plays, the band's tuba steps back");
        }
        MIDI(0x81, 41, 0);
        bars(3);
        check(!polka.guest_held[PK_TUBA] && !polka.guest_bars[PK_TUBA], ".. and is back a bar or two after the last note");
        MIDI(0xB4, 7, 64);
        run(50);
        check(polka.vol[PK_CLAR] == 50u, "MIDI ch 5, Data Entry slider (CC7): the clarinet's volume");
        press(B_PLAY, 80);
        for (t = 0; t < 15000u && song.playing; t += 10u)
            run(10);
#undef MIDI
    }
    /* X: TimeWarp: a song played, REC, into a bottle; PLAY on the bottle: the same song again, note for note */
    {
        uint32_t h1, h2, k0;
        run(500);
        polka_test_hash = 0;
        press(B_PLAY, 80);
        bars(5);
        turn(EN_ALGO, 1);                              /* the high IV */
        bars(2);
        turn(EN_K1, 1);                                /* the tuba a level up */
        press(B_LFO, 80);                              /* the claps */
        web_keys(1u << 10);                            /* the singer */
        run(700);
        web_keys(0);
        turn(EN_ALGO, -1);
        bars(2);
        press(B_OCTUP, 80);                            /* a break */
        bars(4);
        turn(EN_SELECT, 6);                            /* faster */
        turn(EN_ALGO, -1);                             /* the low V7 */
        bars(2);
        turn(EN_ALGO, 1);
        midi_enqueue(0x09u | 0x91u << 8 | 41u << 16 | 100u << 24, 2u);   /* a guest on the tuba (MIDI ch 2) */
        run(400);
        midi_enqueue(0x09u | 0x81u << 8 | 41u << 16, 2u);
        bars(1);
        press(B_PLAY, 80);                             /* the outro */
        for (t = 0; t < 20000u && song.playing; t += 10u)
            run(10);
        run(300);
        h1 = polka_test_hash;
        check(tw.have && tw_head()->len > sizeof(tw_head_t), "TimeWarp: the song just played is logged");
        press(B_REC, 80);
        check(pui.shelf, ".. REC opens the beer bottles");
        k0 = pui.bottle;
        press(B_REC, 80);
        check((pui.bottles >> k0) & 1u, ".. REC again: the song in the bottle");
        run(2000);
        shot("18-start-bottles-open");
        turn(EN_K1, -1);                               /* (the knobs moved since: the replay has its own) */
        turn(EN_SELECT, -10);
        polka_test_hash = 0;
        press(B_PLAY, 80);
        check(tw.play || tw.arm == 2u, ".. PLAY on the full bottle: the song again");
        for (t = 0; t < 120000u && song.playing; t += 10u)
            run(10);
        run(300);
        h2 = polka_test_hash;
        check(h1 == h2 && h1 != 0u, ".. note for note");
        check(!tw.play && !song.playing, ".. and it ends as it ended");
        pui.bottles = 0;
        pui_bottles_scan();
        check((pui.bottles >> k0) & 1u, ".. kept in flash (power-on finds it)");
    }
    if (wav) {
        fseek(wav, 0, SEEK_SET);
        wav_hdr(wav, wav_frames);
        fclose(wav);
        printf("sound: %.1f s\n", wav_frames / (double)FS);
    }
    printf("%s: %u failed\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
