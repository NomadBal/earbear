/* SPDX-License-Identifier: GPL-3.0-or-later */
#include <stdlib.h>
#include <string.h>
#include "retro.h"

#define MAX_DIM 4096

static eb_img *new_img(int w, int h)
{
    eb_img *im;
    if (w <= 0 || h <= 0 || w > MAX_DIM || h > MAX_DIM)
        return NULL;
    im = (eb_img *)calloc(1, sizeof *im);
    if (!im)
        return NULL;
    im->px = (uint8_t *)calloc((size_t)w * (size_t)h, 4);
    if (!im->px) {
        free(im);
        return NULL;
    }
    im->w = w;
    im->h = h;
    return im;
}

static void put(eb_img *im, int x, int y, const uint8_t c[3])
{
    uint8_t *p;
    if (x < 0 || y < 0 || x >= im->w || y >= im->h)
        return;
    p = im->px + ((size_t)y * (size_t)im->w + (size_t)x) * 4;
    p[0] = c[0]; p[1] = c[1]; p[2] = c[2]; p[3] = 255;
}

static int in_cut(int x, int y, int w, int h, int u)         /* inside the w x h box with its four u x u corners cut? */
{
    if (x < 0 || y < 0 || x >= w || y >= h)
        return 0;
    return !((x < u || x >= w - u) && (y < u || y >= h - u));
}

static void mixc(const uint8_t a[3], int toward, int pct, uint8_t out[3])   /* a moved pct % toward the grey level `toward` (0 or 255) */
{
    int i;
    for (i = 0; i < 3; i++)
        out[i] = (uint8_t)(a[i] + (toward - a[i]) * pct / 100);
}

eb_img *eb_retro_box(int w, int h, int u, const uint8_t edge[3], const uint8_t fill[3], int relief)
{
    eb_img *im;
    uint8_t lite[3], dark[3];
    int x, y;
    if (u < 0)
        u = 0;
    if (w < 3 || h < 3)
        return NULL;
    if (2 * u + 2 > w || 2 * u + 2 > h)
        u = (w < h ? w : h) >= 5 ? 1 : 0;
    if (2 * u + 3 > w || 2 * u + 3 > h)
        relief = 0;
    im = new_img(w, h);
    if (!im)
        return NULL;
    mixc(fill, 255, 45, lite);
    mixc(fill, 0, 16, dark);
    for (y = 0; y < h; y++)
        for (x = 0; x < w; x++) {
            int ix = x - u, iy = y - u, iw = w - 2 * u, ih = h - 2 * u;
            if (!in_cut(x, y, w, h, u))
                continue;
            if (!in_cut(ix, iy, iw, ih, u > 0 ? u : 0) || (u == 0 && (x == 0 || y == 0 || x == w - 1 || y == h - 1))) {
                put(im, x, y, edge);
                continue;
            }
            if (relief && ix >= u && ix < iw - u && iy < (u > 0 ? u : 1))
                put(im, x, y, lite);
            else if (relief && ix >= u && ix < iw - u && iy >= ih - (u > 0 ? u : 1))
                put(im, x, y, dark);
            else
                put(im, x, y, fill);
        }
    return im;
}

eb_img *eb_retro_chip(int w, int h, int u, const uint8_t edge[3], const uint8_t fill[3], const uint8_t (*rainbow)[3])
{
    eb_img *im = eb_retro_box(w, h, u, edge, fill, 1);
    int i, n = 10, span, sq, x0, y0;
    if (!im || !rainbow)
        return im;
    sq = h >= 26 ? 4 : 3;
    span = w - 2 * (u + 6);
    if (span < n * sq)
        return im;
    x0 = u + 6 + (span - (n * sq + (n - 1) * 2)) / 2;
    y0 = u + 2;
    for (i = 0; i < n; i++) {
        int dx, dy;
        uint8_t c[3];
        mixc(rainbow[i], 255, 35, c);
        for (dy = 0; dy < sq / 2 + 1; dy++)
            for (dx = 0; dx < sq; dx++)
                put(im, x0 + i * (sq + 2) + dx, y0 + dy, c);
    }
    return im;
}

eb_img *eb_retro_frame(int w, int h, int u, const uint8_t line[3], const uint8_t top[3], const uint8_t body[3], int header_h)
{
    eb_img *im = eb_retro_box(w, h, u, line, body, 0);
    int x, y;
    if (!im)
        return NULL;
    if (header_h > h - 2 * u)
        header_h = h - 2 * u;
    if (header_h <= 0)
        return im;
    for (y = u; y < u + header_h; y++)
        for (x = 0; x < w; x++) {
            uint8_t *p = im->px + ((size_t)y * (size_t)w + (size_t)x) * 4;
            const uint8_t *c = y >= u + header_h - (u > 0 ? u : 1) && y < h - u ? line : top;
            if (p[3] == 0 || x < u || x >= w - u)
                continue;
            p[0] = c[0]; p[1] = c[1]; p[2] = c[2];
        }
    return im;
}

/* ---- the squished knob: an octagon whose corner cuts grow until it is a diamond ---- */
static int sq_inside(double fx, double fy, double bound, double diag)       /* bound: the box, diag: the largest |x| + |y| (both for cell centres) */
{
    double ax = fx < 0 ? -fx : fx, ay = fy < 0 ? -fy : fy;
    return ax <= bound && ay <= bound && ax + ay <= diag;
}

eb_img *eb_retro_squash(int d, int u, const uint8_t edge[3], const uint8_t fill[3], int relief, double t)
{
    eb_img *im;
    uint8_t lite[3], dark[3];
    double half = d / 2.0, cut;
    int x, y;
    if (u < 1)
        u = 1;
    if (t <= 0)
        return eb_retro_box(d, d, u, edge, fill, relief);
    if (t > 1)
        t = 1;
    if (d < 5)
        return eb_retro_box(d, d, u, edge, fill, 0);
    cut = (2 * (half + u / 2.0) - 1) * (1 - t) + t * half;      /* the diagonal bound: the whole box at t = 0, a diamond of radius d / 2 at t = 1 */
    im = new_img(d, d);
    if (!im)
        return NULL;
    mixc(fill, 255, 45, lite);
    mixc(fill, 0, 16, dark);
    for (y = 0; y < d; y++)
        for (x = 0; x < d; x++) {
            /* distances from the centre in whole art pixels: the cell that holds the pixel, measured from the middle, so the shape is symmetric */
            double fx = x + 0.5 - half, fy = y + 0.5 - half;
            double qx = (fx < 0 ? -1 : 1) * ((int)((fx < 0 ? -fx : fx) / u) * u + u / 2.0);
            double qy = (fy < 0 ? -1 : 1) * ((int)((fy < 0 ? -fy : fy) / u) * u + u / 2.0);
            if (!sq_inside(qx, qy, half + u / 2.0, cut))
                continue;
            if (!sq_inside(qx - u, qy, half + u / 2.0, cut) || !sq_inside(qx + u, qy, half + u / 2.0, cut) ||
                !sq_inside(qx, qy - u, half + u / 2.0, cut) || !sq_inside(qx, qy + u, half + u / 2.0, cut)) {
                put(im, x, y, edge);
            } else if (relief && !sq_inside(qx, qy - 2 * u, half + u / 2.0, cut)) {
                put(im, x, y, lite);
            } else if (relief && !sq_inside(qx, qy + 2 * u, half + u / 2.0, cut)) {
                put(im, x, y, dark);
            } else {
                put(im, x, y, fill);
            }
        }
    return im;
}

/* ---- the seven-segment clock as pixel art ---- */
static const char *lcd_segs(char ch)
{
    switch (ch) {
    case '0': return "abcdef";
    case '1': return "bc";
    case '2': return "abged";
    case '3': return "abgcd";
    case '4': return "fgbc";
    case '5': return "afgcd";
    case '6': return "afgedc";
    case '7': return "abc";
    case '8': return "abcdefg";
    case '9': return "abcdfg";
    default: return "";
    }
}

/* a digit is 6 cells wide and 11 high: a, g, d are bars of 4 cells (columns 1..4) on rows 0, 5, 10; f, b are bars of 4 cells (rows 1..4) on columns 0 and 5, e, c the same on rows 6..9 */
static void lcd_digit(eb_img *im, int x0, int oy, int cell, char ch, const uint8_t lit[3], const uint8_t ghost[3])
{
    static const struct { char name; int cx, cy, cw, ch_; } SEG[7] = {
        {'a', 1, 0, 4, 1}, {'b', 5, 1, 1, 4}, {'c', 5, 6, 1, 4}, {'d', 1, 10, 4, 1}, {'e', 0, 6, 1, 4}, {'f', 0, 1, 1, 4}, {'g', 1, 5, 4, 1}};
    const char *on = lcd_segs(ch);
    int i, x, y;
    for (i = 0; i < 7; i++) {
        const uint8_t *col = strchr(on, SEG[i].name) ? lit : ghost;
        for (y = oy + SEG[i].cy * cell; y < oy + (SEG[i].cy + SEG[i].ch_) * cell; y++)
            for (x = x0 + SEG[i].cx * cell; x < x0 + (SEG[i].cx + SEG[i].cw) * cell; x++)
                put(im, x, y, col);
    }
}

eb_img *eb_retro_lcd(const char *text, int h, const uint8_t lit[3], const uint8_t ghost[3])
{
    int cell = h / 11, n, i, total = 0, x0 = 0, oy = 0;
    eb_img *im;
    if (!text || !text[0] || h <= 0 || h > 512)
        return NULL;
    n = (int)strlen(text);
    if (n > 64)
        return NULL;
    if (cell < 1)
        cell = 1;
    for (i = 0; i < n; i++)
        total += (text[i] == ':' ? 1 : 6) * cell + (i + 1 < n ? 2 * cell : 0);
    {   /* the same size as the smooth clock, so that nothing around it moves: the pixel art sits in the middle of that box */
        eb_img *ref = eb_gfx_lcd(text, h, lit, ghost);
        int rw = ref ? ref->w : total;
        if (ref)
            eb_img_free(ref);
        if (rw < total)
            rw = total;
        im = new_img(rw, h > 11 * cell ? h : 11 * cell);
        if (!im)
            return NULL;
        x0 = (rw - total) / 2;
        oy = (im->h - 11 * cell) / 2;
    }
    for (i = 0; i < n; i++) {
        if (text[i] == ':') {                                /* two dots on the rows of the two halves */
            int dy;
            for (dy = 0; dy < cell; dy++) {
                int dx;
                for (dx = 0; dx < cell; dx++) {
                    put(im, x0 + dx, oy + 3 * cell + dy, lit);
                    put(im, x0 + dx, oy + 7 * cell + dy, lit);
                }
            }
            x0 += cell;
        } else {
            lcd_digit(im, x0, oy, cell, text[i], lit, ghost);
            x0 += 6 * cell;
        }
        x0 += 2 * cell;
    }
    return im;
}
