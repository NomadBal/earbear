/* SPDX-License-Identifier: GPL-3.0-or-later */
/* Shapes of the "retro cozy" theme: crisp pixel-art boxes (no anti-aliasing) with stepped cut corners, a one-step outline, a light top edge and a
 * darker bottom edge, like the Companion's buttons. Pure code. Images are RGBA, straight alpha, top row first, like gfx.h. */
#ifndef EB_RETRO_H
#define EB_RETRO_H

#include "gfx.h"

/* A w x h box: outline `edge`, fill `fill`, corners cut by u pixels (the outline follows the cut). relief 1 adds the light top row and the dark
 * bottom row inside the outline. Too small boxes lose the relief, then the cut. NULL when the size is not usable. */
eb_img *eb_retro_box(int w, int h, int u, const uint8_t edge[3], const uint8_t fill[3], int relief);

/* A preset chip: a box whose fill is `fill`; `rainbow` (10 colours or NULL) paints a row of small coloured squares along the top inside. */
eb_img *eb_retro_chip(int w, int h, int u, const uint8_t edge[3], const uint8_t fill[3], const uint8_t (*rainbow)[3]);

/* A card: outline `line`, body `body`, the first header_h rows in `top` followed by a one-step divider in `line`. header_h 0 = no header. */
eb_img *eb_retro_frame(int w, int h, int u, const uint8_t line[3], const uint8_t top[3], const uint8_t body[3], int header_h);

/* A knob under the finger, pixel art: the box swells its corners cut deeper as t grows (0..1, the caller steps it in eighths) until it is a diamond: the
 * "squish" of the retro look. All cells are one art pixel (u) big, so the shape stays crisp and symmetric. t <= 0 gives the plain box. */
eb_img *eb_retro_squash(int d, int u, const uint8_t edge[3], const uint8_t fill[3], int relief, double t);

/* The seven-segment clock as pixel art: every segment is a bar of whole art pixels (cell = h / 11, at least 1), straight, no slant, no anti-aliasing; the unlit
 * segments are drawn in `ghost`. The result is 11 * cell high. NULL for an empty text. */
eb_img *eb_retro_lcd(const char *text, int h, const uint8_t lit[3], const uint8_t ghost[3]);

#endif
