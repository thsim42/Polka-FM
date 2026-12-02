/* SPDX-License-Identifier: GPL-3.0-only
 * Polka-FM: PLEASURE MODE's scenes (v0.4; HOME while the band plays, polka_ui.c): the whole screen a pixel picture
 * that dances in time with the band, one of nine, picked at random each time. Each scene lives in a 120 x 120 world
 * and shows all of it (each pixel 2 x 2) or, closer, an 80 x 80 window of it (3 x 3: the dancers bigger); drawn in two
 * halves through the canvas (240 x 120 each), anew on every eighth note. Included by polka_ui.c.
 *   0 Schuhplattler: three lads by a bench, slapping their Lederhosen, clapping, kicking each other
 *   1 the arm-hook spin: a lad and a girl hooked by the arm, round and round
 *   2 the polka: two couples hopping across the floor
 *   3 the Stammtisch: two friends at their table, swaying, the mugs clinking on the one
 *   4 under the table: the lads asleep under it, a girl dancing on top
 *   5 the cow conga: four cows in a line, bells on the beat, the last one always a step behind
 *   6 the tuba player: his hat flies off on every "oom"
 *   7 the yodeler on his peak: the echoes (more of them, wider, the more reverb)
 *   8 the waitress: ten mugs, wobbling in time */

#define SC_N 9u

static int32_t sc_oy;                     /* the half being drawn: 0 the top, 120 the bottom (screen rows) */
static int32_t sc_z = 2, sc_wx, sc_wy;    /* the zoom (2 or 3), the window's top left in the world */
typedef struct {
    uint32_t t;                           /* eighth notes since PLAY */
    uint32_t e;                           /* the eighth in the bar */
    uint32_t beat;                        /* the beat in the bar */
    uint32_t on;                          /* this eighth is on a beat */
    uint32_t one;                         /* .. the bar's first */
    uint32_t oom;                         /* eighths since the last "oom" (4/4: beats 1 and 3, 3/4: 1, 6/8: 1 and 4) */
} sc_time_t;

#define SC_SKIN RGB(255, 206, 160)
#define SC_LEDER RGB(112, 70, 34)
#define SC_HAT RGB(40, 112, 52)
#define SC_SHIRT RGB(244, 244, 236)
#define SC_CHECK RGB(150, 192, 240)
#define SC_SHOE RGB(46, 32, 22)
#define SC_HAIR RGB(240, 200, 80)
#define SC_SKIRT RGB(206, 40, 52)
#define SC_APRON RGB(120, 172, 232)
#define SC_BODICE RGB(36, 90, 50)
#define SC_BEER RGB(250, 188, 40)
#define SC_FOAM RGB(255, 255, 250)
#define SC_WOOD RGB(160, 104, 56)
#define SC_WOOD_D RGB(112, 70, 36)
#define SC_INK RGB(30, 24, 20)

static void sc_rect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c)
{
    int32_t yy = (y - sc_wy) * sc_z - sc_oy;
    if (w <= 0 || h <= 0 || yy >= 120 || yy + h * sc_z <= 0)
        return;
    cv_rect((x - sc_wx) * sc_z, yy, w * sc_z, h * sc_z, c);
}
static void sc_px(int32_t x, int32_t y, uint16_t c) { sc_rect(x, y, 1, 1, c); }
static void sc_disc(int32_t cx, int32_t cy, int32_t r, uint16_t c)
{
    int32_t y;
    for (y = -r; y <= r; y++) {
        int32_t w = 0;
        while ((w + 1) * (w + 1) + y * y <= r * r + r)
            w++;
        sc_rect(cx - w, cy + y, 2 * w + 1, 1, c);
    }
}
/* a line `w` pixels thick */
static void sc_line(int32_t x0, int32_t y0, int32_t x1, int32_t y1, int32_t w, uint16_t c)
{
    int32_t dx = x1 > x0 ? x1 - x0 : x0 - x1, sx = x0 < x1 ? 1 : -1;
    int32_t dy = y1 > y0 ? y0 - y1 : y1 - y0, sy = y0 < y1 ? 1 : -1;
    int32_t err = dx + dy, guard = 300, o = w / 2;
    while (guard--) {
        int32_t e2 = 2 * err;
        sc_rect(x0 - o, y0 - o, w, w, c);
        if (x0 == x1 && y0 == y1)
            break;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}
/* text, its top left at scene (x, y): only in the half that holds all of it */
static void sc_text(int32_t x, int32_t y, const aafont_t *f, const char *s, uint16_t c)
{
    int32_t yy = (y - sc_wy) * sc_z - sc_oy;
    if (yy >= 0 && yy + 20 <= 120)
        cv_text((x - sc_wx) * sc_z, yy, f, s, c);
}
/* a beer mug, its bottom left at (x, y): 4 x 5, the handle on the right (or the left: -1) */
static void sc_mug(int32_t x, int32_t y, int32_t side)
{
    sc_rect(x, y - 5, 4, 5, SC_BEER);
    sc_rect(x, y - 6, 4, 2, SC_FOAM);
    sc_rect(side > 0 ? x + 4 : x - 1, y - 4, 1, 3, SC_FOAM);
}
/* a little star: a slap, a clink */
static void sc_star(int32_t x, int32_t y, uint16_t c)
{
    sc_rect(x - 2, y, 5, 1, c);
    sc_rect(x, y - 2, 1, 5, c);
    sc_px(x - 1, y - 1, c);
    sc_px(x + 1, y + 1, c);
    sc_px(x + 1, y - 1, c);
    sc_px(x - 1, y + 1, c);
}

/* ---------------------------------------------------------------- people --- */
/* a pose: the hands from the shoulders, the feet from the hips (scene pixels) */
typedef struct { int8_t lh[2], rh[2], lf[2], rf[2]; } sc_pose_t;
enum { P_STAND, P_THIGH, P_HEEL, P_CLAP, P_UP, P_KICK, P_HIPS, P_CUP, P_HOLD, P_WAVE, P_STEP, P_NPOSE };
static const sc_pose_t SC_POSE[P_NPOSE] = {
    {{-5, 11}, {5, 11}, {-2, 14}, {2, 14}},       /* standing */
    {{-3, 12}, {4, 11}, {-2, 14}, {4, 8}},        /* a slap on the thigh, the knee up */
    {{-8, 1}, {7, 13}, {-2, 14}, {6, 9}},         /* a slap on the heel, the foot up behind */
    {{-1, 5}, {1, 5}, {-2, 14}, {2, 14}},         /* a clap */
    {{-6, -9}, {6, -9}, {-3, 14}, {3, 14}},       /* arms up: juchhe! */
    {{-8, 0}, {8, 0}, {-2, 14}, {10, 6}},         /* a kick to the side */
    {{-6, 8}, {6, 8}, {-2, 14}, {2, 14}},         /* hands on the hips */
    {{-2, -3}, {2, -3}, {-3, 14}, {3, 14}},       /* the hands at the mouth: yodelling */
    {{-7, 6}, {7, 6}, {-3, 14}, {3, 14}},         /* the hands out in front (holding something) */
    {{-6, -9}, {6, 8}, {-2, 14}, {2, 14}},        /* one arm up */
    {{-5, 10}, {5, 10}, {-5, 13}, {4, 12}},       /* a step */
};
enum { K_LAD, K_LAD2, K_GIRL, K_NOHAT = 16 };   /* (K_NOHAT: a lad's hat is off: his hair) */

/* a limb: from a to b, the joint pushed out by `out` (sideways, away from the body) */
static void sc_limb(int32_t ax, int32_t ay, int32_t bx, int32_t by, int32_t out, int32_t w, uint16_t c)
{
    int32_t mx = (ax + bx) / 2 + out, my = (ay + by) / 2;
    sc_line(ax, ay, mx, my, w, c);
    sc_line(mx, my, bx, by, w, c);
}
/* a person, the feet at (x, y): a lad (Lederhosen, a hat with a feather) or a girl (a Dirndl, plaits); flare: the
 * skirt swirling out (0 .. 4) */
static void sc_person(int32_t x, int32_t y, uint32_t kind, const sc_pose_t *p, int32_t flare)
{
    int32_t sx = x, sy = y - 26, hx = x, hy = y - 14, nohat = (kind & K_NOHAT) != 0, girl, k;
    uint16_t shirt;
    kind &= 15u;
    girl = kind == K_GIRL;
    shirt = kind == K_LAD2 ? SC_CHECK : SC_SHIRT;
    /* the legs */
    sc_limb(hx - 2, hy, hx + p->lf[0], hy + p->lf[1], p->lf[0] < -2 ? -1 : 1, 3, girl ? SC_SKIN : SC_SKIN);
    sc_limb(hx + 2, hy, hx + p->rf[0], hy + p->rf[1], p->rf[0] > 2 ? 1 : -1, 3, SC_SKIN);
    if (!girl) {                                       /* the socks, the Lederhosen's legs */
        sc_rect(hx + p->lf[0] - 1, hy + p->lf[1] - 4, 3, 3, SC_SHIRT);
        sc_rect(hx + p->rf[0] - 1, hy + p->rf[1] - 4, 3, 3, SC_SHIRT);
        sc_limb(hx - 2, hy, hx - 2 + (p->lf[0] + 2) / 3, hy + 4 + (p->lf[1] - 14) / 3, 0, 4, SC_LEDER);
        sc_limb(hx + 2, hy, hx + 2 + (p->rf[0] - 2) / 3, hy + 4 + (p->rf[1] - 14) / 3, 0, 4, SC_LEDER);
    }
    sc_rect(hx + p->lf[0] - 2, hy + p->lf[1] - 1, 4, 2, SC_SHOE);
    sc_rect(hx + p->rf[0] - 1, hy + p->rf[1] - 1, 4, 2, SC_SHOE);
    /* the body */
    if (girl) {
        for (k = 0; k < 10; k++) {                     /* the skirt, wider down, swirling */
            int32_t w = 8 + k * (2 + flare) / 3;
            sc_rect(x - w / 2, hy - 3 + k, w, 1, SC_SKIRT);
        }
        sc_rect(x - 3, hy - 3, 6, 9, SC_APRON);
        sc_rect(x - 4, sy, 8, 9, SC_SHIRT);            /* the blouse, the bodice */
        sc_rect(x - 3, sy + 4, 6, 7, SC_BODICE);
    } else {
        sc_rect(x - 4, sy, 8, 11, shirt);
        sc_rect(x - 4, hy - 3, 8, 5, SC_LEDER);        /* the Lederhosen */
        sc_rect(x - 3, sy, 1, 9, SC_LEDER);            /* the braces and their bar */
        sc_rect(x + 2, sy, 1, 9, SC_LEDER);
        sc_rect(x - 3, sy + 3, 6, 1, SC_LEDER);
    }
    /* the arms */
    sc_limb(sx - 4, sy + 1, sx + p->lh[0] - 1, sy + p->lh[1], p->lh[0] < -1 ? -2 : 1, 2, shirt);
    sc_limb(sx + 4, sy + 1, sx + p->rh[0] + 1, sy + p->rh[1], p->rh[0] > 1 ? 2 : -1, 2, shirt);
    sc_rect(sx + p->lh[0] - 2, sy + p->lh[1] - 1, 2, 2, SC_SKIN);
    sc_rect(sx + p->rh[0] + 1, sy + p->rh[1] - 1, 2, 2, SC_SKIN);
    /* the head */
    sc_disc(x, sy - 5, 4, SC_SKIN);
    sc_px(x - 2, sy - 6, SC_INK);
    sc_px(x + 1, sy - 6, SC_INK);
    sc_rect(x - 1, sy - 3, 3, 1, RGB(200, 80, 70));
    if (girl) {
        sc_rect(x - 4, sy - 10, 9, 3, SC_HAIR);        /* the hair, the plaits */
        sc_rect(x - 5, sy - 8, 2, 8, SC_HAIR);
        sc_rect(x + 4, sy - 8, 2, 8, SC_HAIR);
        sc_px(x - 5, sy, SC_SKIRT);
        sc_px(x + 5, sy, SC_SKIRT);
    } else if (nohat) {
        sc_rect(x - 4, sy - 10, 9, 3, RGB(130, 80, 40));
    } else {
        sc_rect(x - 6, sy - 9, 13, 2, SC_HAT);         /* the hat, the feather */
        sc_rect(x - 3, sy - 13, 7, 4, SC_HAT);
        sc_rect(x - 3, sy - 10, 7, 1, SC_LEDER);
        sc_line(x + 4, sy - 11, x + 7, sy - 16, 1, SC_SHIRT);
    }
}
/* a hat on its own, its brim's middle at (x, y) (flying) */
static void sc_hat(int32_t x, int32_t y, int32_t tilt)
{
    sc_rect(x - 6, y, 13, 2, SC_HAT);
    sc_rect(x - 3 + tilt, y - 4, 7, 4, SC_HAT);
    sc_rect(x - 3 + tilt, y - 1, 7, 1, SC_LEDER);
    sc_line(x + 4 + tilt, y - 2, x + 7 + tilt, y - 7, 1, SC_SHIRT);
}

/* ------------------------------------------------------------ backgrounds --- */
/* the beer tent: blue and white diamonds under the roof, garlands, a warm wall, the wooden floor from `floor` */
static void sc_tent(int32_t floor)
{
    int32_t x, y, t = sc_wy, n = sc_z == 3 ? 8 : 12;   /* (the roof at the window's top) */
    sc_rect(0, t, 120, floor - t, RGB(255, 236, 196));
    for (y = 0; y < n; y++)
        for (x = 0; x < 120; x++)
            if ((((x + y) / (n / 2)) + ((x - y + 120) / (n / 2))) & 1)
                sc_px(x, t + y, RGB(60, 130, 220));
            else
                sc_px(x, t + y, RGB(250, 250, 255));
    for (x = 0; x < 120; x += 2) {                     /* the garland */
        int32_t d = (x % 20) < 10 ? (x % 20) / 3 : (20 - x % 20) / 3;
        sc_px(x, t + n + 1 + d, x % 6 ? RGB(40, 140, 60) : SC_SKIRT);
    }
    sc_rect(0, floor, 120, 120 - floor, SC_WOOD);
    for (y = floor + 4; y < 120; y += 6)
        sc_rect(0, y, 120, 1, SC_WOOD_D);
}
/* outdoors: the sky, the mountains, the meadow from `grass` */
static void sc_alps(int32_t grass)
{
    int32_t x, y;
    for (y = 0; y < grass; y++)
        sc_rect(0, y, 120, 1, y < 20 ? RGB(120, 180, 250) : y < 40 ? RGB(150, 200, 252) : RGB(184, 220, 255));
    for (x = 0; x < 120; x++) {                        /* two ranges */
        int32_t a = (x % 40) < 20 ? x % 40 : 40 - x % 40, h = grass - 12 - a;
        sc_rect(x, h, 1, grass - h, RGB(120, 130, 170));
        if (a > 14)
            sc_rect(x, h, 1, 3, RGB(250, 250, 255));
    }
    sc_rect(0, grass, 120, 120 - grass, RGB(96, 176, 70));
    for (x = 3; x < 120; x += 9)
        sc_px(x, grass + 6 + (x * 7) % 20, RGB(255, 230, 80));
}
/* a table, its top at y, x0 .. x1 */
static void sc_table(int32_t x0, int32_t x1, int32_t y, int32_t legs)
{
    sc_rect(x0, y, x1 - x0, 3, SC_WOOD_D);
    sc_rect(x0 + 1, y, x1 - x0 - 2, 1, SC_WOOD);
    sc_rect(x0 + 3, y + 3, 3, legs, SC_WOOD_D);
    sc_rect(x1 - 6, y + 3, 3, legs, SC_WOOD_D);
}
/* a cow, its left (tail) end at x, the hooves at y; step: the legs' phase */
static void sc_cow(int32_t x, int32_t y, uint32_t step, int32_t ding)
{
    int32_t a = step & 1u ? 2 : -1;
    sc_rect(x + 3 + a, y - 7, 2, 7, SC_INK);          /* the legs, back and front, in two phases */
    sc_rect(x + 7 - a, y - 7, 2, 7, RGB(60, 50, 40));
    sc_rect(x + 15 - a, y - 7, 2, 7, SC_INK);
    sc_rect(x + 19 + a, y - 7, 2, 7, RGB(60, 50, 40));
    sc_rect(x + 2, y - 16, 20, 10, RGB(250, 250, 245));   /* the body and its spots */
    sc_rect(x + 5, y - 15, 5, 4, SC_INK);
    sc_rect(x + 13, y - 12, 6, 4, SC_INK);
    sc_rect(x + 9, y - 9, 3, 2, SC_INK);
    sc_rect(x + 9, y - 7, 4, 2, RGB(255, 170, 190));  /* the udder */
    sc_line(x + 2, y - 15, x - 1, y - 9, 1, SC_INK);  /* the tail */
    sc_rect(x + 21, y - 19, 7, 7, RGB(250, 250, 245));    /* the head, horns, muzzle, eye */
    sc_rect(x + 25, y - 15, 4, 3, RGB(255, 170, 190));
    sc_rect(x + 21, y - 21, 2, 2, RGB(240, 230, 200));
    sc_rect(x + 26, y - 21, 2, 2, RGB(240, 230, 200));
    sc_px(x + 24, y - 17, SC_INK);
    sc_rect(x + 22, y - 12, 3, 3, SC_BEER);            /* the bell */
    if (ding) {
        sc_line(x + 26, y - 10, x + 29, y - 8, 1, RGB(255, 240, 120));
        sc_line(x + 26, y - 8, x + 30, y - 6, 1, RGB(255, 240, 120));
    }
}

/* ----------------------------------------------------------------- scenes --- */
static void sc_plattler(const sc_time_t *t)
{
    static const uint8_t SEQ[8] = {P_THIGH, P_HEEL, P_THIGH, P_CLAP, P_THIGH, P_KICK, P_CLAP, P_UP};
    uint32_t i;
    sc_tent(84);
    sc_rect(22, 80, 76, 3, SC_WOOD_D);                 /* the bench */
    sc_rect(26, 83, 3, 8, SC_WOOD_D);
    sc_rect(91, 83, 3, 8, SC_WOOD_D);
    for (i = 0; i < 3u; i++) {
        uint32_t ph = (t->e + (i == 1u ? 4u : 0u)) & 7u, pz = SEQ[ph];
        sc_pose_t p = SC_POSE[pz];
        int32_t x = 34 + 26 * (int32_t)i, y = 106, jump = 0;
        if (i == 2u && pz == P_KICK) {                 /* the right one kicks the other way: at the middle one */
            p.rf[0] = 2;
            p.lf[0] = -10;
            p.lf[1] = 6;
        }
        if (i == 1u && (SEQ[t->e & 7u] == P_KICK))     /* the middle one is kicked: he jumps */
            jump = 4;
        sc_person(x, y - jump, i == 1u ? K_LAD2 : K_LAD, &p, 0);
        if (pz == P_THIGH)
            sc_star(x + 6, y - 15, RGB(255, 240, 120));
        else if (pz == P_HEEL)
            sc_star(x + 9, y - 6, RGB(255, 240, 120));
        else if (pz == P_CLAP)
            sc_star(x, y - 23, RGB(255, 240, 120));
    }
    if (SEQ[t->e & 7u] == P_KICK)
        sc_text(66, 52, &AF_S, "AU!", SC_SKIRT);
}

static void sc_spin(const sc_time_t *t)
{
    static const int8_t C8[8] = {16, 11, 0, -11, -16, -11, 0, 11};
    uint32_t a = t->t & 7u, b = (a + 4u) & 7u;
    int32_t bx = 60 + C8[a] * 14 / 16, by = 104 + C8[(a + 6u) & 7u] * 6 / 16;
    int32_t gx = 60 + C8[b] * 14 / 16, gy = 104 + C8[(b + 6u) & 7u] * 6 / 16;
    sc_pose_t pb = SC_POSE[P_WAVE], pg = SC_POSE[P_WAVE];
    sc_tent(80);
    pb.rh[0] = (int8_t)((gx - bx) / 2);              /* the hooked arms meet in the middle */
    pb.rh[1] = 2;
    pg.rh[0] = (int8_t)((bx - gx) / 2);
    pg.rh[1] = 2;
    pg.lf[1] = 13;
    if (by < gy) {                                     /* the one behind first */
        sc_person(bx, by, K_LAD, &pb, 0);
        sc_person(gx, gy, K_GIRL, &pg, 4);
    } else {
        sc_person(gx, gy, K_GIRL, &pg, 4);
        sc_person(bx, by, K_LAD, &pb, 0);
    }
    if (t->one)
        sc_text(44, 48, &AF_S, "JUCHHE!", SC_SKIRT);
}

static void sc_couples(const sc_time_t *t)
{
    uint32_t c;
    sc_tent(78);
    for (c = 0; c < 2u; c++) {
        uint32_t u = (t->t * 4u + c * 40u) % 96u;     /* across the floor and back */
        int32_t x = 26 + (int32_t)(u < 48u ? u : 96u - u), y = c ? 108 : 92;
        int32_t hop = (t->t + c) & 1u ? 3 : 0, swap = (t->t / 8u + c) & 1u;
        sc_pose_t pb = SC_POSE[(t->t & 1u) ? P_STEP : P_STAND], pg = SC_POSE[(t->t & 1u) ? P_STAND : P_STEP];
        int32_t lx = swap ? x + 10 : x, gx = swap ? x : x + 10;
        pb.lh[0] = pb.rh[0] = (int8_t)((gx - lx) / 2 + (gx > lx ? 2 : -2));   /* the hold */
        pb.lh[1] = 4;
        pb.rh[1] = 8;
        pg.lh[0] = pg.rh[0] = (int8_t)((lx - gx) / 2);
        pg.lh[1] = 2;
        pg.rh[1] = 6;
        sc_person(lx, y - hop, c ? K_LAD2 : K_LAD, &pb, 0);
        sc_person(gx, y - hop, K_GIRL, &pg, hop ? 3 : 1);
    }
}

static void sc_stammtisch(const sc_time_t *t)
{
    int32_t clink = t->one, sway = (t->beat & 1u) ? 2 : -2, i;
    sc_tent(96);
    sc_rect(34, 34, 52, 9, SC_WOOD_D);                 /* the sign */
    sc_text(37, 35, &AF_S, "STAMMTISCH", SC_FOAM);
    for (i = 0; i < 2; i++) {                          /* two friends behind the table, upper bodies */
        int32_t x = 44 + 32 * i + (clink ? (i ? -3 : 3) : sway), y = 72;
        sc_rect(x - 5, y - 12, 10, 14, i ? SC_CHECK : SC_SHIRT);
        sc_rect(x - 4, y - 12, 1, 14, SC_LEDER);
        sc_rect(x + 3, y - 12, 1, 14, SC_LEDER);
        sc_disc(x, y - 17, 5, SC_SKIN);
        sc_rect(x - 2, y - 18, 2, 1, SC_INK);          /* happy eyes, red cheeks */
        sc_rect(x + 1, y - 18, 2, 1, SC_INK);
        sc_px(x - 3, y - 16, RGB(240, 120, 110));
        sc_px(x + 3, y - 16, RGB(240, 120, 110));
        sc_rect(x - 7, y - 23, 15, 2, SC_HAT);
        sc_rect(x - 4, y - 27, 9, 4, SC_HAT);
        if (clink) {                                   /* the mugs up and together */
            int32_t hx = 60 + (i ? 3 : -7);
            sc_line(x + (i ? -5 : 5), y - 10, hx + 2, 50, 2, i ? SC_CHECK : SC_SHIRT);
            sc_mug(hx, 52, i ? 1 : -1);
        } else {
            sc_line(x + (i ? -5 : 5), y - 8, x + (i ? -8 : 8), y + 2, 2, i ? SC_CHECK : SC_SHIRT);
            sc_mug(x + (i ? -11 : 7), y + 4, i ? -1 : 1);
        }
    }
    sc_table(20, 100, 76, 20);
    sc_rect(20, 74, 80, 3, SC_WOOD_D);
    if (clink) {
        sc_star(60, 44, RGB(255, 250, 200));
        sc_text(64, 44, &AF_S, "PROST!", SC_SKIRT);
        sc_px(56, 46, SC_FOAM);
        sc_px(64, 45, SC_FOAM);
    }
}

static void sc_under(const sc_time_t *t)
{
    static const uint8_t SEQ[4] = {P_UP, P_HIPS, P_WAVE, P_HIPS};
    sc_pose_t p = SC_POSE[SEQ[t->beat & 3u]];
    int32_t hop = t->on ? 0 : 2, i;
    sc_tent(100);
    sc_table(22, 98, 70, 40);
    if (t->e & 1u) {
        p.lf[0] = -4;
        p.rf[0] = 5;
        p.rf[1] = 11;
    }
    sc_person(60, 70 - hop, K_GIRL, &p, hop ? 4 : 2);
    for (i = 0; i < 2; i++) {                          /* the lads, asleep under it */
        int32_t x = 24 + 34 * i, y = 104;
        sc_rect(x + 8, y - 4, 14, 5, i ? SC_CHECK : SC_SHIRT);
        sc_rect(x + 22, y - 4, 6, 5, SC_LEDER);
        sc_rect(x + 28, y - 3, 8, 3, SC_SKIN);
        sc_rect(x + 35, y - 4, 2, 4, SC_SHOE);
        sc_disc(x + 4, y - 3, 4, SC_SKIN);
        sc_rect(x + 2, y - 4, 2, 1, SC_INK);           /* eyes shut */
        sc_rect(x - 2, y - 2, 4, 2, SC_HAT);           /* the hat fallen off */
        sc_text(x + 6 + (int32_t)(t->t % 4u), y - 20 - 4 * (int32_t)(t->t % 4u), &AF_S, "z", SC_INK);
    }
    sc_rect(84, 98, 5, 4, SC_BEER);                    /* a mug on its side */
    sc_rect(88, 98, 2, 4, SC_FOAM);
    sc_rect(90, 101, 6, 1, SC_BEER);
}

static void sc_conga(const sc_time_t *t)
{
    uint32_t i;
    int32_t base = (int32_t)(t->t * 3u % 150u) - 30;
    sc_alps(70);
    for (i = 0; i < 4u; i++) {
        uint32_t late = i == 0u;                       /* the last in the line (on the left): a step behind */
        uint32_t step = late ? t->t - 1u : t->t;
        int32_t x = base - 30 * (int32_t)(3u - i) + (late ? -3 : 0);
        x = ((x + 40) % 160 + 160) % 160 - 40;
        sc_cow(x, 104 - (int32_t)(step & 1u), step, late ? (t->e % 2u) == 1u : t->on);
    }
    if (t->one)
        sc_text(36, 22, &AF_S, "MUH! MUH!", SC_INK);
}

static void sc_tuba(const sc_time_t *t)
{
    static const int8_t HAT_H[8] = {18, 26, 22, 12, 4, 0, 0, 0};   /* the hat's height by eighths after an "oom" */
    int32_t x = 54, y = 108, h = HAT_H[t->oom < 8u ? t->oom : 7u], k;
    sc_pose_t p = SC_POSE[P_HOLD];
    sc_tent(84);
    sc_person(x, y, h ? K_LAD | K_NOHAT : K_LAD, &p, 0);
    for (k = 0; k < 12; k++)                           /* the tuba: a bell up and to the right, the tube in front */
        sc_rect(x + 6 + k / 2, y - 48 + k, 18 - k, 1, SC_BEER);
    sc_rect(x + 6, y - 49, 20, 2, RGB(255, 228, 120));
    sc_rect(x + 8, y - 36, 8, 20, SC_BEER);
    sc_disc(x + 4, y - 14, 7, SC_BEER);
    sc_disc(x + 4, y - 14, 3, RGB(255, 236, 196));
    sc_rect(x + 1, y - 26, 3, 8, RGB(200, 140, 20));
    if (h)
        sc_hat(x + (int32_t)(t->oom & 1u), y - 35 - h, (int32_t)(t->t & 1u) * 2 - 1);
    if (t->oom == 0u)
        sc_text(x + 4, y - 70, &AF_M, "OOM!", SC_SKIRT);
    else if (t->on)
        sc_text(x + 26, y - 58, &AF_S, "pa", SC_LEDER);
}

static void sc_yodel(const sc_time_t *t)
{
    int32_t k, n = 1 + polka.rev / 2, x, y;
    sc_alps(100);
    for (y = 0; y < 62; y++) {                         /* the peak */
        int32_t w = y * 52 / 62;
        sc_rect(60 - w, 44 + y, 2 * w + 1, 1, RGB(140, 140, 160));
        if (y < 12)
            sc_rect(60 - w, 44 + y, 2 * w + 1, 1, RGB(250, 250, 255));
    }
    {
        sc_pose_t p = SC_POSE[P_CUP];
        sc_person(60, 46, K_LAD, &p, 0);
    }
    for (k = 0; k < n; k++) {                          /* the echoes: rings going out, more and wider with reverb */
        int32_t r = 12 + 9 * k + (int32_t)(t->t % 3u) * 3;
        uint16_t c = k & 1 ? RGB(255, 255, 255) : RGB(255, 236, 120);
        for (x = 0; x <= r; x++) {
            int32_t yy = 0;
            while (yy * yy + x * x <= r * r)
                yy++;
            if (x * 3 > r) {
                sc_px(60 + x, 18 + yy / 2, c);
                sc_px(60 - x, 18 + yy / 2, c);
            }
        }
    }
    sc_text(10, 2, &AF_S, (t->beat & 1u) ? "HOL-LA-DI" : "RI-DI-O!", SC_INK);
    if (polka.rev >= 7u)                               /* the echo answers */
        sc_text(64, 10 + (int32_t)(t->beat & 1u) * 2, &AF_S, (t->beat & 1u) ? "...di-o" : "...la-di", RGB(80, 90, 140));
}

static void sc_waitress(const sc_time_t *t)
{
    sc_pose_t p = SC_POSE[(t->t & 1u) ? P_STEP : P_HOLD];
    int32_t ph = (int32_t)(t->t % 16u), x = 50 + (ph < 8 ? ph * 5 : (16 - ph) * 5) / 2, y = 106;
    int32_t w = t->one ? 2 : t->on ? 1 : 0, s = (t->beat & 1u) ? 1 : -1, h, k;
    sc_tent(84);
    p.lh[0] = -10;
    p.lh[1] = 4;
    p.rh[0] = 10;
    p.rh[1] = 4;
    sc_person(x, y, K_GIRL, &p, 1);
    for (h = -1; h <= 1; h += 2) {                     /* five mugs in each hand: three, two on top */
        int32_t bx = x + h * 14 - 6;
        for (k = 0; k < 3; k++)
            sc_mug(bx + 4 * k - (k == 2), y - 26, h);
        for (k = 0; k < 2; k++)
            sc_mug(bx + 2 + 4 * k + w * s * h, y - 32, h);
        if (t->one)                                    /* a little foam over the side */
            sc_px(bx + (s > 0 ? 12 : -1), y - 30, SC_FOAM);
    }
}

typedef void (*sc_fn_t)(const sc_time_t *);
static const sc_fn_t SC_SCENE[SC_N] = {sc_plattler, sc_spin, sc_couples, sc_stammtisch, sc_under, sc_conga, sc_tuba,
                                        sc_yodel, sc_waitress};

/* the scene now: t eighth notes since PLAY, s the step of the bar */
static void sc_draw(uint32_t scene, uint32_t t, uint32_t s)
{
    sc_time_t tm;
    uint32_t p, m = polka.meter, pe = m == M_68 ? s / 2u : s;   /* the eighth in the bar */
    tm.t = t;
    tm.e = pe;
    tm.beat = m == M_68 ? s / 6u : s / 2u;
    tm.on = m == M_68 ? s % 6u == 0u : s % 2u == 0u;
    tm.one = s == 0u;
    tm.oom = m == M_44 ? pe % 4u : m == M_34 ? pe : pe % 3u;
    /* the window: 3x (x, y) for the dancers, or the whole world at 2x (0xFF) */
    static const uint8_t WX[SC_N] = {20, 20, 20, 20, 20, 0xFF, 20, 0xFF, 20};
    static const uint8_t WY[SC_N] = {38, 40, 40, 30, 28, 0, 38, 0, 40};
    scene %= SC_N;
    sc_z = WX[scene] == 0xFFu ? 2 : 3;
    sc_wx = sc_z == 3 ? WX[scene] : 0;
    sc_wy = sc_z == 3 ? WY[scene] : 0;
    for (p = 0; p < 2u; p++) {
        sc_oy = 120 * (int32_t)p;
        cv_begin(240, 120, T_BG);
        SC_SCENE[scene](&tm);
        cv_blit(0, 120u * p);
    }
}
