/* SPDX-License-Identifier: GPL-3.0-only
 * The installer page's pictures, straight from the firmware: the host build of the whole FM-1 (web/emu/felucca_web.c,
 * as tests/polka_ui_test.c) is played with the panel's gestures and its screen is written out, frame by frame.
 * Built and run by tools/gen_installer_art.py (which turns the frames into the PNGs in assets/installer/).
 *   installer_art OUTDIR
 *   OUTDIR/<name>-<nnn>.ppm   240 x 240, one every FRAME_MS, for two bars from a bar line (the scenes loop per bar);
 *   OUTDIR/band.ppm, bottles.ppm   stills: the band playing, the start screen with a song kept in a beer bottle */
#include "../web/emu/felucca_web.c"

static const char *shots;

/* (tests/polka_ui_test.c's helpers, without the WAV) the device runs ms milliseconds */
static void run(uint32_t ms)
{
    uint32_t n = (uint32_t)((uint64_t)ms * FS / 1000u), k;
    for (k = 0; k < n; k += 128u)
        web_render(n - k < 128u ? n - k : 128u);
}
static void press(uint32_t b, uint32_t ms)
{
    web_buttons(1u << b);
    run(ms);
    web_buttons(0);
    run(40);
}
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

#define FRAME_MS 50u

static void film(const char *name, uint32_t ms)
{
    char nm[64];
    uint32_t t, i = 0;
    for (t = 0; t < ms; t += FRAME_MS) {
        snprintf(nm, sizeof nm, "%s-%03u", name, i++);
        shot(nm);
        run(FRAME_MS);
    }
}

int main(int argc, char **argv)
{
    static const char *const N[SC_N] = {"plattler", "spin", "polka", "stammtisch", "under-table",
                                        "cow-conga", "tuba-hat", "yodeler", "waitress"};
    const uint32_t two_bars = 2u * 4u * 60000u / 120u;   /* 4/4 at 120 BPM */
    uint32_t k;
    if (argc < 2)
        return 2;
    shots = argv[1];
    web_nor_erase();
    web_master(820);
    web_boot();
    run(2500);
    press(B_PLAY, 80);                                  /* the intro, then the band */
    bars(6);
    run(300);
    shot("band");
    press(B_HOME, 80);                                  /* pleasure mode: each scene, two bars */
    for (k = 0; k < SC_N; k++) {
        pui.scene = (uint8_t)k;
        pui.sc_shown = 0;
        next_bar();
        film(N[k], two_bars);
    }
    press(B_HOME, 80);
    run(300);
    press(B_OCTUP, 80);                                 /* a break: PROST! */
    next_bar();
    film("prost", 1500);
    bars(3);
    press(B_PLAY, 80);                                  /* the outro, then the start screen */
    for (k = 0; k < 20000u && song.playing; k += 10u)
        run(10);
    run(300);
    press(B_REC, 80);                                   /* the beer bottles: the song goes into one */
    press(B_REC, 80);
    run(2000);
    shot("bottles");
    return 0;
}
