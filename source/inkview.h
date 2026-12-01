// SPDX-License-Identifier: AGPL-3.0-or-later
// How ink becomes pixels, shared by both renderers (inkcpu.c, inkgl.c): the
// same view, the same paper, the same order. A stroke is a chain of capsules
// (two radii); its coverage is the largest of theirs, so a stroke that crosses
// itself isn't darker there. Then it goes over the page (pen) or is multiplied with it (highlighter).
#pragma once

#include "ink.h"
#include "page.h"

#define PAPER_COLOR 0xFFFFFFu
#define PAPER_POINTS_MAX 32768

// Pixel = (unit - origin) * scale.
typedef struct {
    float ox, oy, scale;
} InkView;

// The units that w x h pixels show, and a pixel more around.
static inline InkBox inkViewBox(InkView v, int w, int h)
{
    return (InkBox){(int32_t)(v.ox - 1.0f / v.scale) - 1, (int32_t)(v.oy - 1.0f / v.scale) - 1,
                    (int32_t)(v.ox + (float)(w + 1) / v.scale) + 1, (int32_t)(v.oy + (float)(h + 1) / v.scale) + 1};
}

// The paper's lines or dots that fall in box, to draw like one pen stroke of separate pieces: points
// two by two (a line's ends; a dot's, twice). Up to max points; how many. color gets theirs.
int paperPoints(const Page *page, InkBox box, InkPoint *out, int max, uint32_t *color);
const char *paperName(Paper paper);  // In English, for T().
