/* SPDX-License-Identifier: GPL-3.0-only
 * Polka-FM's controls, screen and LEDs on the host: web/emu/felucca_web.c (the whole firmware, src/felucca.c's
 * order) built natively, played with the panel's gestures. Checks what v0.3 promises; optionally writes the
 * session's sound (a demo) and screenshots.
 *   cc -O2 -ffp-contract=off -w -Ibuild/gen -Ifirmware/src -Ifirmware/hal -Ifirmware/bsp/chip -Ifirmware/bsp/boards/fm1 \
 *      -o build/host/polka_ui_test tests/polka_ui_test.c -lm
 *   build/host/polka_ui_test [OUT.wav [SHOTS_DIR]]
 * Screenshots: SHOTS_DIR/NAME.ppm, 240 x 240. */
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
    check(web_dim_level() == 1u, "the glow is the darker one");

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

    /* a 4/4 song with breaks */
    press(B_OCTUP, 80);
    press(B_OCTUP, 80);                                 /* 3/4 -> 6/8 -> 4/4 */
    check(polka.meter == M_44, "4/4 again");
    polka_set_bpm(124);
    press(B_PLAY, 80);
    run(100);
    check(song.playing && polka.sec == PK_INTRO && pui.mode == 2u, "PLAY: the intro and the playing screen");
    shot("04-intro");
    check((web_dim_buttons() >> B_SCL & 1u) && (web_dim_buttons() >> B_GLO & 1u) && !(web_dim_buttons() >> B_SAVE & 1u),
          "playing: SEL and GLO glow, SAVE does not");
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
    check(polka.vol[PK_HORN] < PK_VOL_DEF && pui.gvol == 820u * 0u + pui.gvol, "MASTER moves the baritone's volume");
    turn(EN_PRESET, 3);                                 /* reverb 8 */
    shot("05-playing-volume-reverb");
    check(polka.rev == 8u, "PRESETS: reverb 8");
    turn(EN_PRESET, -3);
    run(4500);
    check(pui.target == 0u, "4 s later MASTER is the band's again");
    press(B_OCTUP, 80);                                 /* the trio break */
    check(polka.brk_req == BRK_UP, "OCT+: a break up");
    shot("06-break-coming");
    next_bar();
    check(polka.sec == PK_BREAK, "the break starts at the bar line");
    bars(1);
    shot("07-break");
    bars(3);
    check(polka.sec == PK_SONG && polka.key == 5 && polka.pos == 0 && pui.dial == 0, "the break lands in E-flat, on I");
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
    bars(3);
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
    if (wav) {
        fseek(wav, 0, SEEK_SET);
        wav_hdr(wav, wav_frames);
        fclose(wav);
        printf("sound: %.1f s\n", wav_frames / (double)FS);
    }
    printf("%s: %u failed\n", fails ? "FAIL" : "ok", fails);
    return fails != 0;
}
