/* SPDX-License-Identifier: GPL-3.0-only
 * Polka-FM: the controls, the screen and the LEDs (the band itself: polka.c). With POLKA_FM (felucca.c, on by
 * default) the main loop runs these instead of Felucca's UI (main.c): no pages, no menus.
 *
 *   MASTER (top left)        the volume of the whole band (master.c, as in Felucca)
 *   SELECT (top right)       the tempo, 100 .. 140 BPM
 *   ALGORITHM (bottom right) the chord, five places: low IV, low V7, I, high IV, high V7 (in B-flat: low E-flat,
 *                            low F7, B-flat, high E-flat, high F7); it stops at the ends. Taken once the knob has
 *                            rested 150 ms; it lands on the next bar line (polka.c)
 *   PRESETS (bottom left)    not used
 *   KNOB 1 .. 4              tuba, baritone, accordion, clarinet: OFF, then levels 1 .. 5 (polka.c)
 *   OCT- / OCT+              the key one step down / up: F <- B-flat -> E-flat (on release; both together are
 *                            UPDATE MODE when held 5 s, main.c, and change nothing here)
 *   PLAY                     stopped: a 2-bar intro, then the song; playing: a 4-bar outro from the next bar line;
 *                            held (0.6 s): stop at once
 *   the keys and the other buttons: nothing */

#define PUI_LONG_MS 600u
#define PUI_REST_MS 150u                 /* the chord knob at rest this long: its place is taken */
#define PUI_FLASH_MS 70u

/* the instruments as the knobs and the screen order them, left to right */
static const uint8_t PUI_INST[NPART] = {PK_TUBA, PK_HORN, PK_ACC, PK_CLAR};

static struct {
    uint8_t down, held, fresh;            /* PLAY: down, its long press done, the press started the band */
    uint32_t t0;
    uint8_t oct_down, oct_both;           /* OCT- / OCT+: the one held (bit 0 OCT-, 1 OCT+), both were down */
    int8_t dial;                          /* the chord knob's place as turned (polka.req_pos once it rests) */
    uint32_t dial_t;
    uint8_t dirty;                        /* redraw everything */
    /* what the screen shows (a change redraws that part) */
    int16_t bpm, vol;
    int8_t key, key_req, pos, dial_shown;
    uint8_t level[NPART], dark[NPART], flash[NPART];
    uint32_t flash_t[NPART];
    uint8_t state, uboot;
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
    pui.dial = 0;
    pui.dirty = 1;
}

static int32_t pui_clamp(int32_t v, int32_t lo, int32_t hi) { return v < lo ? lo : v > hi ? hi : v; }

/* the knobs, OCT- / OCT+ and PLAY: many times a frame (main.c) */
static void polka_input(void)
{
    uint32_t i, play, oct, both;
    int32_t d;
    if ((d = panel_enc(EN_SELECT)) != 0)
        song.g[G_BPM] = (int16_t)pui_clamp(song.g[G_BPM] + d, 100, 140);
    if ((d = panel_enc(EN_ALGO)) != 0) {
        pui.dial = (int8_t)pui_clamp(pui.dial + d, -2, 2);
        pui.dial_t = fm1_ms;
    }
    if (pui.dial != polka.req_pos && fm1_ms - pui.dial_t >= PUI_REST_MS)
        polka.req_pos = pui.dial;                      /* the knob let go: the band takes it */
    (void)panel_enc(EN_PRESET);                        /* (not used: its detents dropped) */
    for (i = 0; i < NPART; i++)
        if ((d = panel_enc(EN_K1 + i)) != 0)
            polka_set_level(PUI_INST[i], (uint32_t)pui_clamp((int32_t)polka.level[PUI_INST[i]] + d, 0, PK_LEVELS));
    /* OCT- / OCT+: on release, alone */
    oct = ((fm1_in.buttons >> panel.btn[B_OCTDN]) & 1u) | ((fm1_in.buttons >> panel.btn[B_OCTUP]) & 1u) << 1;
    both = oct == 3u;
    if (oct) {
        pui.oct_down |= (uint8_t)oct;
        pui.oct_both |= (uint8_t)both;
    } else if (pui.oct_down) {
        if (!pui.oct_both && pui.oct_down != 3u)
            polka.req_key = (int8_t)pui_clamp(polka.req_key + (pui.oct_down == 2u ? 1 : -1), -1, 1);
        pui.oct_down = 0;
        pui.oct_both = 0;
    }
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
/* top half: the header (volume, tempo, key), then the four musicians, each with its level as notes above it; bottom
 * half: what the band does, the chord knob's five places, the three keys */
#define PUI_COL_W 60u
#define PUI_BAND_Y 24u
#define PUI_BAND_H 100u
#define PUI_CHORD_Y 150u
#define PUI_CHORD_H 40u
#define PUI_KEY_Y 206u

/* each musician's colour: light, and the darker flash on the beats it plays */
static const uint16_t PUI_LIGHT[NPART] = {RGB(255, 236, 140), RGB(255, 160, 160), RGB(160, 232, 160), RGB(160, 196, 255)};
static const uint16_t PUI_DARK[NPART] = {RGB(205, 160, 0), RGB(205, 30, 30), RGB(30, 150, 40), RGB(30, 80, 215)};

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
static uint32_t pui_cat(char *b, uint32_t n, const char *s)
{
    while (*s)
        b[n++] = *s++;
    b[n] = 0;
    return n;
}

static int32_t pui_vol(void) { return (int32_t)((uint32_t)(master_knob / 16) * 100u / 1023u); }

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
    char b[16];
    uint32_t n;
    n = pui_cat(b, 0, "VOL ");
    n += pui_num(b + n, (uint32_t)pui_vol());
    pui_cat(b, n, "%");
    pui_text(6, 4, 76, &AF_S, b, T_TEXT, T_BG, 0);
    n = pui_num(b, (uint32_t)song.g[G_BPM]);
    pui_cat(b, n, " BPM");
    pui_text(82, 4, 76, &AF_S, b, T_TEXT, T_BG, 1);
    n = pui_cat(b, 0, "KEY ");
    pui_cat(b, n, POLKA_KEY_NAME[(polka.key + 1) % 3]);
    pui_text(158, 4, 76, &AF_S, b, T_THEME, T_BG, 2);
}

/* the canvas: a filled disc, and a filled ring */
static void pui_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t x, y;
    for (y = -r; y <= r; y++)
        for (x = -r; x <= r; x++)
            if (x * x + y * y <= r * r + r)
                cv_pset(cx + x, cy + y, c);
}
static void pui_ring(int32_t cx, int32_t cy, int32_t r, int32_t w, uint16_t c)
{
    int32_t x, y, ri = (r - w) * (r - w);
    for (y = -r; y <= r; y++)
        for (x = -r; x <= r; x++) {
            int32_t q = x * x + y * y;
            if (q <= r * r + r && q > ri)
                cv_pset(cx + x, cy + y, c);
        }
}
/* an eighth note, its head at (x, y) */
static void pui_note(int32_t x, int32_t y, uint16_t c)
{
    cv_rect(x, y - 1, 5, 4, c);
    cv_rect(x + 1, y - 2, 3, 6, c);
    cv_rect(x + 4, y - 11, 1, 11, c);
    cv_rect(x + 5, y - 11, 1, 2, c);
    cv_rect(x + 6, y - 9, 1, 3, c);
}

/* the instruments, drawn in a 60 x 70 box from (0, 30) of the canvas, in colour c, details in d */
static void pui_tuba(uint16_t c, uint16_t d)
{
    int32_t y;
    for (y = 0; y < 14; y++)                           /* the bell, opening upwards */
        cv_rect(30 - (20 - y) + y / 3, 32 + y, 2 * (20 - y) - 2 * (y / 3), 1, c);
    cv_rect(14, 31, 32, 2, d);                         /* its rim */
    cv_rect(24, 46, 12, 30, c);                        /* the tube */
    pui_ring(28, 82, 14, 6, c);                        /* the loop at the bottom */
    cv_rect(36, 54, 10, 4, d);                         /* the valves */
    cv_rect(37, 60, 9, 4, d);
    cv_rect(38, 66, 8, 4, d);
    cv_rect(10, 70, 12, 3, c);                         /* the mouthpipe */
    cv_rect(8, 66, 3, 7, d);
}
static void pui_horn(uint16_t c, uint16_t d)
{
    int32_t y;
    pui_ring(28, 76, 16, 7, c);                        /* the oval body */
    cv_rect(34, 44, 9, 34, c);                         /* the tube up to the bell */
    for (y = 0; y < 12; y++)                           /* the bell, up and out to the right */
        cv_rect(32 + y / 4, 32 + y, 14 + (12 - y) / 2, 1, c);
    cv_rect(31, 31, 18, 2, d);
    cv_rect(20, 54, 8, 3, d);                          /* the valves */
    cv_rect(20, 59, 8, 3, d);
    cv_rect(20, 64, 8, 3, d);
    cv_rect(8, 46, 14, 3, c);                          /* the mouthpipe */
    cv_rect(6, 43, 3, 7, d);
}
static void pui_accordion(uint16_t c, uint16_t d)
{
    int32_t k;
    cv_rect(6, 40, 10, 48, c);                         /* the left end (bass buttons) */
    for (k = 0; k < 4; k++)
        cv_rect(9, 46 + 10 * k, 4, 4, d);
    for (k = 0; k < 7; k++)                            /* the bellows' folds */
        cv_rect(17 + 4 * k, 42, 3, 44, (k & 1) ? d : c);
    cv_rect(45, 38, 12, 52, c);                        /* the keyboard end */
    for (k = 0; k < 6; k++)
        cv_rect(47, 42 + 8 * k, 8, 1, d);
    cv_rect(48, 44, 5, 3, d);
    cv_rect(48, 60, 5, 3, d);
    cv_rect(48, 76, 5, 3, d);
}
static void pui_clarinet(uint16_t c, uint16_t d)
{
    int32_t y;
    cv_rect(27, 30, 6, 6, d);                          /* the mouthpiece */
    cv_rect(26, 36, 8, 48, c);                         /* the body */
    cv_rect(25, 50, 10, 2, d);                         /* its joints */
    cv_rect(25, 68, 10, 2, d);
    for (y = 0; y < 6; y++)                            /* the tone holes */
        cv_rect(29, 40 + 7 * y, 2, 2, d);
    for (y = 0; y < 10; y++)                           /* the bell */
        cv_rect(26 - y / 2, 84 + y, 8 + y, 1, c);
}

/* column k (knob k): the instrument (dark: flashing) and its level as notes above it */
static void pui_draw_col(uint32_t k, int dark)
{
    uint32_t ins = PUI_INST[k], lvl = polka.level[ins], n;
    uint16_t c = dark ? PUI_DARK[ins] : PUI_LIGHT[ins], d = dark ? PUI_LIGHT[ins] : PUI_DARK[ins];
    cv_begin(PUI_COL_W, PUI_BAND_H, T_BG);
    for (n = 0; n < lvl; n++)
        pui_note((int32_t)(5u + n * 10u), 16, PUI_DARK[ins]);
    switch (ins) {
    case PK_TUBA: pui_tuba(c, d); break;
    case PK_HORN: pui_horn(c, d); break;
    case PK_ACC: pui_accordion(c, d); break;
    default: pui_clarinet(c, d); break;
    }
    cv_blit(k * PUI_COL_W, PUI_BAND_Y);
}

static void pui_draw_state(void)
{
    static const char *const S[5] = {"PRESS PLAY", "INTRO", "PLAYING", "OUTRO NEXT BAR", "OUTRO"};
    char b[24];
    uint32_t st = pui_state();
    if (ui.uboot) {
        uint32_t n = pui_cat(b, 0, "UPDATE MODE IN ");
        b[n] = (char)('0' + ui.uboot % 10u);
        b[n + 1u] = 0;
        pui_text(0, 128, 240, &AF_S, b, T_WARN, T_BG, 1);
        return;
    }
    pui_text(0, 128, 240, &AF_S, S[st], st ? T_THEME : T_MID, T_BG, 1);
}

/* the chord knob's five places: the one sounding filled, the one turned to (not landed yet) framed */
static void pui_draw_chords(void)
{
    static const char *const CAP[5] = {"LOW", "LOW", "ROOT", "HIGH", "HIGH"};
    int32_t k, key = (polka.key + 1) % 3, now = song.playing ? polka.pos : pui.dial;
    for (k = -2; k <= 2; k++) {
        uint32_t x = 4u + (uint32_t)(k + 2) * 47u, on = k == now, next = k == pui.dial && !on;
        uint16_t bg = on ? T_SEL : T_BG, fg = on ? T_INK : next ? T_THEME : T_DIM;
        lcd_fill(x, PUI_CHORD_Y, 44, PUI_CHORD_H, next ? T_THEME : bg);
        if (next)
            lcd_fill(x + 2u, PUI_CHORD_Y + 2u, 40, PUI_CHORD_H - 4u, bg);
        pui_text(x + 2u, PUI_CHORD_Y + 4u, 40, &AF_M, POLKA_CHORD_NAME[key][PK_POS_FN[k + 2] + 1], fg, bg, 1);
        pui_text(x + 2u, PUI_CHORD_Y + 23u, 40, &AF_S, CAP[k + 2], fg, bg, 1);
    }
}

/* the three keys OCT- / OCT+ move through: the one sounding filled, the one asked for framed */
static void pui_draw_keys(void)
{
    int32_t k;
    pui_text(4, PUI_KEY_Y + 6u, 52, &AF_S, "OCT-", T_MID, T_BG, 0);
    pui_text(184, PUI_KEY_Y + 6u, 52, &AF_S, "OCT+", T_MID, T_BG, 2);
    for (k = -1; k <= 1; k++) {
        uint32_t x = 60u + (uint32_t)(k + 1) * 42u, on = k == polka.key, next = k == polka.req_key && !on;
        uint16_t bg = on ? T_SEL : T_BG, fg = on ? T_INK : next ? T_THEME : T_DIM;
        lcd_fill(x, PUI_KEY_Y, 38, 28, next ? T_THEME : bg);
        if (next)
            lcd_fill(x + 2u, PUI_KEY_Y + 2u, 34, 24, bg);
        pui_text(x + 2u, PUI_KEY_Y + 6u, 34, &AF_S, POLKA_KEY_NAME[k + 1], fg, bg, 1);
    }
}

static void polka_draw(void)
{
    uint32_t i, st = pui_state();
    int32_t v = pui_vol();
    if (!song.playing && polka.key != polka.req_key)
        polka.key = polka.req_key;                     /* stopped: a new key at once (playing: at the bar line) */
    if (!song.playing && polka.pos != pui.dial && pui.dial == polka.req_pos)
        polka.pos = pui.dial;
    if (pui.dirty)
        lcd_fill(0, 0, 240, 240, T_BG);
    if (pui.dirty || pui.bpm != song.g[G_BPM] || pui.vol != v || pui.key != polka.key) {
        pui.bpm = song.g[G_BPM];
        pui.vol = (int16_t)v;
        pui_draw_header();
    }
    for (i = 0; i < NPART; i++) {                      /* the musicians: a new level, a flash, its end */
        uint32_t ins = PUI_INST[i], f = polka.flash[ins];
        int dark = pui.dark[i];
        if (f != pui.flash[i]) {
            pui.flash[i] = (uint8_t)f;
            pui.flash_t[i] = fm1_ms;
            dark = song.playing;
        } else if (dark && fm1_ms - pui.flash_t[i] >= PUI_FLASH_MS)
            dark = 0;
        if (pui.dirty || pui.level[i] != polka.level[ins] || dark != pui.dark[i]) {
            pui.level[i] = polka.level[ins];
            pui.dark[i] = (uint8_t)dark;
            pui_draw_col(i, dark);
        }
    }
    if (pui.dirty || pui.state != st || pui.uboot != ui.uboot) {
        pui.state = (uint8_t)st;
        pui.uboot = ui.uboot;
        pui_draw_state();
    }
    if (pui.dirty || pui.pos != polka.pos || pui.dial_shown != pui.dial || pui.key != polka.key) {
        pui.pos = polka.pos;
        pui.dial_shown = pui.dial;
        pui_draw_chords();
    }
    if (pui.dirty || pui.key != polka.key || pui.key_req != polka.req_key) {
        pui.key_req = polka.req_key;
        pui_draw_keys();
    }
    pui.key = polka.key;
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
