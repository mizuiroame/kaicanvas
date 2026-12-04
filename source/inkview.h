// SPDX-License-Identifier: AGPL-3.0-or-later
// How ink becomes pixels, shared by both renderers (inkcpu.c, inkgl.c): the
// same view, the same paper, the same order. A stroke is a chain of capsules
// (two radii); its coverage is the largest of theirs, so a stroke that crosses
// itself isn't darker there. Then it goes over the page (pen) or is multiplied with it (highlighter).
#pragma once

#include <stddef.h>

#include "ink.h"
#include "page.h"

#define PAPER_COLOR 0xFFFFFFu
#define PAPER_POINTS_MAX 32768

// A layer at opacity (percent) goes over what's under it as: under + (with it - under) * alpha / 255. Both
// renderers draw the layer onto what's under, then mix the two.
static inline unsigned inkLayerAlpha(unsigned opacity)
{
    return (opacity * 255 + 50) / 100;
}

// The page's layers' items in box, from the layer at index: true if it has any shown.
static inline bool inkLayerHasItems(const Page *page, int index, InkBox box)
{
    int32_t id = page->layers.at[index].id;
    for (int i = 0; i < page->item_count; i++)
        if (page->items[i].layer == id && pageShows(&page->items[i]) && inkBoxMeets(page->items[i].box, box))
            return true;
    return false;
}

// How a stroke's coverage is made (inkcpu.c's maskCapsule, inkgl.c's capsule shader): 0 a pen's, 1 with the
// pencil's grain, 2 the soft brush's. And how much of its color goes over what's under it.
static inline int inkShading(InkKind kind)
{
    return kind == INK_PENCIL ? 1 : kind == INK_SOFT ? 2 : 0;
}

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
// In English, for T(); cells of a size in pixels give "Pixels, cells of %d px" (paperTitle fills it in).
const char *paperName(Paper paper);
// Its name as shown, in the language chosen.
void paperTitle(Paper paper, char *out, size_t size);
