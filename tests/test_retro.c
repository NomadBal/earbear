/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The "retro cozy" theme: the box shape is what it claims to be, and above all NOTHING MOVES: with the same state the player and every panel record the
 * same hit rectangles, in the same order, as the dark theme, and have the same height. Fake text backend with fixed metrics. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/panel.h"
#include "../src/retro.h"
#include "../src/settings.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: ", __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static int t_measure(void *ctx, int font, const char *s) { (void)ctx; (void)font; return (int)strlen(s) * 7; }
static int t_height(void *ctx, int font) { (void)ctx; (void)font; return 15; }
static void t_draw(void *ctx, eb_canvas *cv, int font, int x, int top, const char *s, eb_rgb c) { (void)ctx; (void)cv; (void)font; (void)x; (void)top; (void)s; (void)c; }

static const uint8_t *px(const eb_img *im, int x, int y) { return im->px + ((size_t)y * im->w + x) * 4; }

static void test_box(void)
{
    static const uint8_t E[3] = {150, 108, 84}, F[3] = {247, 196, 168};
    eb_img *im = eb_retro_box(36, 36, 3, E, F, 1);
    int x, y, opaque = 0, partial = 0;
    CHECK(im != NULL && im->w == 36 && im->h == 36, "box size");
    if (!im) return;
    CHECK(px(im, 0, 0)[3] == 0 && px(im, 35, 0)[3] == 0 && px(im, 0, 35)[3] == 0 && px(im, 35, 35)[3] == 0, "corners are cut");
    CHECK(px(im, 18, 0)[3] == 255 && !memcmp(px(im, 18, 0), E, 3), "edge on the top middle");
    CHECK(!memcmp(px(im, 0, 18), E, 3) && px(im, 0, 18)[3] == 255, "edge on the left");
    CHECK(!memcmp(px(im, 18, 18), F, 3), "fill in the centre");
    CHECK(px(im, 18, 4)[0] > F[0] && px(im, 18, 31)[0] < F[0], "light top row, dark bottom row");
    for (y = 0; y < 36; y++)
        for (x = 0; x < 36; x++) {
            if (px(im, x, y)[3] == 255) opaque++;
            else if (px(im, x, y)[3] != 0) partial++;
        }
    CHECK(partial == 0 && opaque > 36 * 36 - 4 * 9 - 1, "pixel art: only opaque or empty pixels (%d, %d)", opaque, partial);
    eb_img_free(im);
    im = eb_retro_box(5, 5, 3, E, F, 1);
    CHECK(im != NULL, "a tiny box still draws");
    eb_img_free(im);
    CHECK(eb_retro_box(2, 2, 1, E, F, 0) == NULL && eb_retro_box(0, 10, 1, E, F, 0) == NULL && eb_retro_box(100000, 10, 1, E, F, 0) == NULL, "bad sizes give NULL");
    {
        static uint8_t rb[10][3];
        int i;
        for (i = 0; i < 10; i++) { rb[i][0] = (uint8_t)(i * 25); rb[i][1] = 120; rb[i][2] = 200; }
        im = eb_retro_chip(120, 32, 3, E, F, (const uint8_t (*)[3])rb);
        CHECK(im != NULL, "rainbow chip");
        eb_img_free(im);
        im = eb_retro_frame(300, 200, 3, E, F, E, 40);
        CHECK(im != NULL && px(im, 150, 10)[3] == 255 && px(im, 150, 100)[3] == 255, "frame with header");
        eb_img_free(im);
        im = eb_retro_frame(300, 200, 3, E, F, E, 5000);
        CHECK(im != NULL, "header taller than the frame is clamped");
        eb_img_free(im);
    }
}

static int same_layout(const eb_theme *a, const eb_theme *b, int mini, int dlg, int naming)
{
    static eb_hit ha[700], hb[700];
    eb_text_ops ops = {NULL, t_measure, t_height, t_draw};
    eb_view_state sa, sb;
    eb_canvas *ca, *cb;
    int h1, h2, i, ok = 1;
    eb_view_state_default(&sa, a);
    eb_view_state_default(&sb, b);
    sa.playing = sb.playing = 1; sa.mini = sb.mini = mini; sa.n_user = sb.n_user = 2;
    strcpy(sa.user[0], "Mine"); strcpy(sa.user[1], "Wet"); strcpy(sb.user[0], "Mine"); strcpy(sb.user[1], "Wet");
    sa.cur_preset = sb.cur_preset = "Rain"; sa.naming = sb.naming = naming;
    if (dlg) { sa.dlg_title = sb.dlg_title = "Delete"; sa.dlg_text = sb.dlg_text = "Sure?"; }
    sa.hits = ha; sa.max_hits = 700; sb.hits = hb; sb.max_hits = 700;
    h1 = eb_view_height(&ops, &sa);
    h2 = eb_view_height(&ops, &sb);
    if (h1 != h2) ok = 0;
    ca = eb_cv_new(EB_VIEW_W, h1 > 0 ? h1 : 10, &ops);
    cb = eb_cv_new(EB_VIEW_W, h2 > 0 ? h2 : 10, &ops);
    if (!ca || !cb) return 0;
    h1 = eb_view_player(ca, &sa);
    h2 = eb_view_player(cb, &sb);
    if (h1 != h2 || sa.n_hits != sb.n_hits || sa.n_hits <= 0) ok = 0;
    for (i = 0; ok && i < sa.n_hits; i++)
        if (ha[i].x0 != hb[i].x0 || ha[i].y0 != hb[i].y0 || ha[i].x1 != hb[i].x1 || ha[i].y1 != hb[i].y1 || ha[i].kind != hb[i].kind || ha[i].a != hb[i].a)
            ok = 0;
    eb_cv_free(ca);
    eb_cv_free(cb);
    return ok;
}

static int cnt_on(const eb_img *im)
{
    int x, y, n = 0;
    for (y = 0; y < im->h; y++)
        for (x = 0; x < im->w; x++)
            n += px(im, x, y)[3] != 0;
    return n;
}

static void test_squash(void)
{
    static const uint8_t E[3] = {150, 108, 84}, F[3] = {247, 196, 168};
    int d = 22, u = 3, k, x, y, last = 1 << 30, ok = 1, sym = 1;
    eb_img *im;
    im = eb_retro_squash(d, u, E, F, 1, 0);
    CHECK(im != NULL && cnt_on(im) > d * d / 2, "t = 0 is the plain box");
    if (im) eb_img_free(im);
    for (k = 1; k <= 8; k++) {
        im = eb_retro_squash(d, u, E, F, 1, k / 8.0);
        CHECK(im != NULL && im->w == d && im->h == d, "squash step %d size", k);
        if (!im) continue;
        for (y = 0; y < d; y++)
            for (x = 0; x < d; x++) {
                int a = px(im, x, y)[3];
                if (a != 0 && a != 255) ok = 0;
                if (px(im, x, y)[3] != px(im, d - 1 - x, y)[3] || px(im, x, y)[3] != px(im, x, d - 1 - y)[3]) sym = 0;
            }
        CHECK(cnt_on(im) <= last, "step %d is not bigger than the one before (%d, %d)", k, cnt_on(im), last);
        last = cnt_on(im);
        if (k == 8) {
            CHECK(px(im, 0, 0)[3] == 0 && px(im, d - 1, 0)[3] == 0 && px(im, 0, d - 1)[3] == 0 && px(im, d - 1, d - 1)[3] == 0, "the diamond has no corners");
            CHECK(px(im, d / 2, d / 2)[3] == 255 && px(im, d / 2, 3)[3] == 255 && px(im, 3, d / 2)[3] == 255, "the diamond has its tips on the middle of the sides");
            CHECK(cnt_on(im) < d * d * 6 / 10, "a diamond covers about half of the box (%d)", cnt_on(im));
        }
        eb_img_free(im);
    }
    CHECK(ok, "squash: only opaque or empty pixels");
    CHECK(sym, "squash: symmetric left-right and top-bottom");
    im = eb_retro_squash(3, 3, E, F, 0, 0.5);
    CHECK(im != NULL, "a tiny knob still draws");
    if (im) eb_img_free(im);
}

static void test_lcd(void)
{
    static const uint8_t L[3] = {200, 220, 255}, G[3] = {60, 56, 60};
    eb_img *im = eb_retro_lcd("12:30:45", 34, L, G);
    int x, y, ok = 1, lit = 0, ghost = 0;
    CHECK(im != NULL && im->h == 34 && im->w > 100, "clock size (%d x %d)", im ? im->w : 0, im ? im->h : 0);
    if (!im) return;
    for (y = 0; y < im->h; y++)
        for (x = 0; x < im->w; x++) {
            const uint8_t *p = px(im, x, y);
            if (p[3] != 0 && p[3] != 255) ok = 0;
            if (p[3] == 255 && !memcmp(p, L, 3)) lit++;
            else if (p[3] == 255 && !memcmp(p, G, 3)) ghost++;
            else if (p[3] == 255) ok = 0;
        }
    CHECK(ok, "clock: pixel art, only the two colours");
    CHECK(lit > 100 && ghost > 20, "clock: lit and unlit segments (%d, %d)", lit, ghost);
    eb_img_free(im);
    im = eb_retro_lcd("8", 11, L, G);
    CHECK(im != NULL && im->h == 11 && im->w >= 6, "smallest clock: one art pixel per cell");
    if (im) eb_img_free(im);
    CHECK(eb_retro_lcd("", 34, L, G) == NULL && eb_retro_lcd(NULL, 34, L, G) == NULL && eb_retro_lcd("1", 0, L, G) == NULL, "bad input gives NULL");
}

static void test_layout(void)
{
    eb_text_ops ops = {NULL, t_measure, t_height, t_draw};
    int kind, mode;
    CHECK(same_layout(&EB_THEME_DARK, &EB_THEME_RETRO, 0, 0, 0), "player: same hits and height as the dark theme");
    CHECK(same_layout(&EB_THEME_DARK, &EB_THEME_RETRO, 1, 0, 0), "compact view: same hits");
    CHECK(same_layout(&EB_THEME_DARK, &EB_THEME_RETRO, 0, 1, 0), "dialog: same hits");
    CHECK(same_layout(&EB_THEME_DARK, &EB_THEME_RETRO, 0, 0, 1), "naming: same hits");
    for (kind = EB_PANEL_EXT; kind <= EB_PANEL_TIMER; kind++)
        for (mode = 0; mode < 2; mode++) {
            static eb_hit ha[700], hb[700];
            eb_panel_state a, b;
            int h1, h2, i, ok = 1;
            memset(&a, 0, sizeof a);
            a.kind = kind; a.main_h = 772; a.max_hits = 700;
            a.open = mode ? (1u << EB_SEC_COUNT) - 1 : 0; a.advx = mode;
            a.focus_f = 1000; a.focus_slope = 24; a.spread = 1; a.cycle_every = 120; a.anim.count = 2; a.anim.speed = 1; a.anim.depth = 8;
            a.bin.carrier = 220; a.bin.beat = 10; a.bin.level = -22; a.sw.depth = 0.2; a.sw.period = 8;
            a.rh.pattern = EB_RH_DROPS; a.rh.drops = 40; a.rh.tone = 2400; a.rh.decay = 16; a.rh.level = -25; a.rh.bpm = 54;
            a.cue_secs = 1800; a.version = "x"; a.log_text = "a\nb\n";
            a.tm.on = 1; a.tm.show_numbers = !mode; a.tm.running = mode; a.tm.sound = 2; a.tm.nphases = 8; a.tm.index = 2; a.tm.permille = 400;
            a.tm.vals[0] = 25; a.tm.vals[1] = 5; a.tm.vals[2] = 15; a.tm.vals[3] = 4; a.tm.session = 2; a.tm.phase = 1;
            strcpy(a.tm.clock, "24:59"); strcpy(a.tm.preset_text[0], "25 / 5 / 15 x 4"); strcpy(a.tm.preset_text[1], "50 / 10 / 30 x 3");
            a.theme_light = 4;
            b = a;
            a.th = &EB_THEME_DARK; a.hits = ha; b.th = &EB_THEME_RETRO; b.hits = hb;
            h1 = eb_panel_height(&ops, &a);
            h2 = eb_panel_height(&ops, &b);
            CHECK(h1 == h2 && h1 > 0, "panel %d mode %d: same height (%d, %d)", kind, mode, h1, h2);
            if (h1 == h2 && h1 > 0) {
                eb_canvas *ca = eb_cv_new(EB_PANEL_W, h1, &ops), *cb = eb_cv_new(EB_PANEL_W, h2, &ops);
                if (ca && cb) {
                    eb_panel_draw(ca, &a);
                    eb_panel_draw(cb, &b);
                    ok = a.n_hits == b.n_hits && a.n_hits > 0;
                    for (i = 0; ok && i < a.n_hits; i++)
                        ok = ha[i].x0 == hb[i].x0 && ha[i].y0 == hb[i].y0 && ha[i].x1 == hb[i].x1 && ha[i].y1 == hb[i].y1 && ha[i].kind == hb[i].kind && ha[i].a == hb[i].a && ha[i].b == hb[i].b;
                    CHECK(ok, "panel %d mode %d: same hits in the same places", kind, mode);
                    CHECK(eb_opt_count(EB_OPT_THEME) == 5, "five theme chips");
                }
                if (ca) eb_cv_free(ca);
                if (cb) eb_cv_free(cb);
            }
        }
}

static void test_settings(void)
{
    eb_app a, b;
    eb_prefs p, q;
    static char buf[65536];
    size_t n;
    eb_app_init(&a, 0, 1); eb_app_init(&b, 0, 2);
    eb_prefs_default(&p); eb_prefs_default(&q);
    p.theme_mode = 4;
    n = eb_settings_format(&a, &p, buf, sizeof buf);
    CHECK(n > 0 && strstr(buf, "theme=retro") != NULL, "theme=retro is written");
    eb_settings_parse(buf, n, &b, &q);
    CHECK(q.theme_mode == 4 && q.light == 0, "theme=retro is read back");
    eb_settings_parse("theme=purple\n", 13, &b, &q);
    CHECK(q.theme_mode == 0, "an unknown theme falls back to dark");
}

int main(void)
{
    test_box();
    test_squash();
    test_lcd();
    test_layout();
    test_settings();
    printf("%d checks, %d failures\n", checks, fails);
    return fails ? 1 : 0;
}
