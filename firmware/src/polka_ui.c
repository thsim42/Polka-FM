/* SPDX-License-Identifier: GPL-3.0-only
 * Polka-FM: the controls, the screen and the LEDs (the band itself: polka.c). With POLKA_FM (felucca.c, on by
 * default) the main loop runs these instead of Felucca's UI (main.c): no pages, no menus.
 *
 *   MASTER (top left)        the volume of the whole band (master.c, as in Felucca)
 *   SELECT (top right)       the tempo, 100 .. 140 BPM
 *   ALGORITHM (bottom right) the chord: left F7 (V), middle B-flat (I), right E-flat (IV); it stops at the ends
 *   PRESETS (bottom left)    not used
 *   KNOB 1 .. 4              clarinet, accordion, baritone, tuba: OFF, then their three parts (polka.c)
 *   PLAY                     stopped: a 2-bar intro, then the song; playing: a 4-bar outro from the next bar line,
 *                            ending on B-flat; held (0.6 s): stop at once
 *   the keys and the other buttons: nothing (OCT- + OCT+ held 5 s: UPDATE MODE, as in Felucca, main.c) */

#define PUI_LONG_MS 600u

static struct {
    uint8_t down, held, fresh;            /* PLAY: down, its long press done, the press started the band */
    uint32_t t0;
    uint8_t dirty;                        /* redraw everything */
    /* what the screen shows (a change redraws that part) */
    int16_t bpm;
    int8_t chord;
    uint8_t level[NPART];
    uint8_t state, bar, uboot, sec;
} pui;

/* power-on (main.c, before the audio starts): every part FM6, then the band */
static void polka_ui_init(void)
{
    uint32_t i;
    undo_depth++;                                      /* (no undo copies of these loads) */
    for (i = 0; i < NPART; i++) {
        track_t *t = &trk[i];
        if (t->eng_req != ENGI_FM6) {
            set_engine_of(t, ENGI_FM6);
            apply_preset_to(t, 0);
            t->engine = t->eng_req;
            eng_mem_claim(t);
        }
    }
    undo_depth--;
    polka_band();
    pui.dirty = 1;
}

static int32_t pui_clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* the knobs and PLAY: many times a frame (main.c) */
static void polka_input(void)
{
    uint32_t i, play;
    int32_t d;
    if ((d = panel_enc(EN_SELECT)) != 0)
        song.g[G_BPM] = (int16_t)pui_clamp(song.g[G_BPM] + d, 100, 140);
    if ((d = panel_enc(EN_ALGO)) != 0)
        polka.chord_req = (int8_t)pui_clamp(polka.chord_req + d, CH_F, CH_EB);
    (void)panel_enc(EN_PRESET);                        /* (not used: its detents dropped) */
    for (i = 0; i < NPART; i++)
        if ((d = panel_enc(EN_K1 + i)) != 0)
            polka_set_level(i, (uint32_t)pui_clamp((int32_t)polka.level[i] + d, 0, 3));
    play = (fm1_in.buttons >> panel.btn[B_PLAY]) & 1u;
    if (play && !pui.down) {                           /* pressed */
        pui.down = 1;
        pui.held = 0;
        pui.t0 = fm1_ms;
        pui.fresh = !song.playing;
        if (pui.fresh)
            polka_start();                             /* stopped: the intro at once */
    } else if (play && !pui.held && !pui.fresh && fm1_ms - pui.t0 >= PUI_LONG_MS) {
        pui.held = 1;                                  /* held: stop now */
        polka_stop();
    } else if (!play && pui.down) {                    /* let go */
        pui.down = 0;
        if (!pui.held && !pui.fresh && song.playing)
            polka_outro();                             /* a short press while playing: the outro */
    }
}

/* ---------------------------------------------------------------- screen --- */
#define PUI_CHORD_Y 70u
#define PUI_CHORD_H 40u
#define PUI_ROW_Y 140u
#define PUI_ROW_H 24u

static void pui_text(uint32_t x, uint32_t y, uint32_t w, const aafont_t *f, const char *s, uint16_t c, uint16_t bg,
                     int align)
{
    draw_text_line(x, y, w, f, s, c, bg, align);
}

static uint32_t pui_num(char *b, uint32_t v)            /* v (0..999) as text; its length */
{
    uint32_t n = 0;
    if (v >= 100u)
        b[n++] = (char)('0' + v / 100u);
    if (v >= 10u)
        b[n++] = (char)('0' + v / 10u % 10u);
    b[n++] = (char)('0' + v % 10u);
    b[n] = 0;
    return n;
}

static uint32_t pui_state(void)                         /* 0 stopped, 1 intro, 2 playing, 3 outro coming, 4 outro */
{
    if (!song.playing)
        return 0;
    if (polka.sec == PK_OUTRO || polka.sec == PK_IDLE)
        return 4;
    if (polka.outro_req)
        return 3;
    return polka.sec == PK_INTRO ? 1 : 2;
}

static void pui_draw_header(void)
{
    char b[12];
    memcpy(b + pui_num(b, (uint32_t)song.g[G_BPM]), " BPM", 5);
    pui_text(10, 8, 130, &AF_M, "POLKA FM", T_THEME, T_BG, 0);
    pui_text(140, 8, 90, &AF_M, b, T_TEXT, T_BG, 2);
}

static void pui_draw_state(void)
{
    static const char *const S[5] = {"PRESS PLAY", "INTRO", "PLAYING", "OUTRO NEXT BAR", "OUTRO"};
    char b[24];
    uint32_t st = pui_state();
    if (ui.uboot) {
        memcpy(b, "UPDATE MODE IN ", 15);
        b[15] = (char)('0' + ui.uboot % 10u);
        b[16] = 0;
        pui_text(0, 36, 240, &AF_S, b, T_WARN, T_BG, 1);
        return;
    }
    pui_text(0, 36, 240, &AF_S, S[st], st ? T_THEME : T_MID, T_BG, 1);
}

static void pui_draw_chords(void)
{
    static const char *const FN[3] = {"V", "I", "IV"};
    uint32_t k;
    for (k = 0; k < 3u; k++) {
        uint32_t x = 12u + k * 74u, on = (int32_t)k - 1 == polka.chord_req;
        uint16_t bg = on ? T_SEL : T_BG;
        lcd_fill(x, PUI_CHORD_Y, 68, PUI_CHORD_H, bg);
        pui_text(x, PUI_CHORD_Y + 4u, 68, &AF_M, POLKA_CHORD_NAME[k], on ? T_INK : T_DIM, bg, 1);
        pui_text(x, PUI_CHORD_Y + 4u + 19u, 68, &AF_S, FN[k], on ? T_INK : T_DIM, bg, 1);
    }
}

static void pui_draw_row(uint32_t i)
{
    uint32_t y = PUI_ROW_Y + i * PUI_ROW_H, k, lvl = polka.level[i];
    pui_text(10, y + 4u, 96, &AF_S, POLKA_NAME[i], lvl ? T_TEXT : T_DIM, T_BG, 0);
    for (k = 0; k < 3u; k++)                           /* the level as three marks */
        lcd_fill(104u + k * 10u, y + 8u, 7, 9, k < lvl ? T_THEME : T_LINE);
    pui_text(138, y + 4u, 94, &AF_S, POLKA_LEVEL_NAME[i][lvl], lvl ? T_THEME : T_DIM, T_BG, 2);
}

static void polka_draw(void)
{
    uint32_t i, st = pui_state();
    if (pui.dirty) {
        lcd_fill(0, 0, 240, 240, T_BG);
        pui_text(0, PUI_CHORD_Y + PUI_CHORD_H + 6u, 240, &AF_S, "CHORD", T_MID, T_BG, 1);
    }
    if (pui.dirty || pui.bpm != song.g[G_BPM]) {
        pui.bpm = song.g[G_BPM];
        pui_draw_header();
    }
    if (pui.dirty || pui.state != st || pui.uboot != ui.uboot) {
        pui.state = (uint8_t)st;
        pui.uboot = ui.uboot;
        pui_draw_state();
    }
    if (pui.dirty || pui.chord != polka.chord_req) {
        pui.chord = polka.chord_req;
        pui_draw_chords();
    }
    for (i = 0; i < NPART; i++)
        if (pui.dirty || pui.level[i] != polka.level[i]) {
            pui.level[i] = polka.level[i];
            pui_draw_row(i);
        }
    pui.dirty = 0;
}

/* ------------------------------------------------------------------ LEDs --- */
/* PLAY green while the band plays; its own LED lit while an outro is coming or playing */
static void polka_leds(void)
{
    uint8_t nl[FM1_NCOL] = {0};
    uint32_t c, st = pui_state();
    static uint8_t ready;
    if (fm1_led_anim_on())                             /* the power-on sweep has them (main.c boot_leds) */
        return;
    if (!ready) {
        led_pos_init();
        ready = 1;
    }
    if (st >= 3u)
        led_put(nl, panel.btn[B_PLAY], 1);
    if (st)
        nl[LED_PLAY_GREEN >> 3] |= (uint8_t)(1u << (LED_PLAY_GREEN & 7u));
    for (c = 0; c < FM1_NCOL; c++) {
        fm1_led_dim[c] = 0;
        fm1_led_breath[c] = 0;
        fm1_led_mid[c] = 0;
        fm1_led[c] = nl[c];
    }
}

/* the main loop's frame (main.c) */
static void polka_ui(void)
{
    polka_input();
    polka_leds();
    polka_draw();
}
