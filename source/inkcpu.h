// SPDX-License-Identifier: AGPL-3.0-or-later
// Ink drawn by the CPU: the previews, the tests' reference pictures and the
// notebooks' thumbnails. The GPU's (inkgl.c) must give the same picture.
#pragma once

#include "inkview.h"

// 0xAABBGGRR pixels, stride of them per row, and a mask of w x h bytes to work in (clean: all 0).
typedef struct {
    uint32_t *pixels;
    int w, h, stride;
    uint8_t *mask;
} InkTarget;

// The page's paper (white, with its lines) over the whole target. Cleans the mask.
void inkCpuPaper(const InkTarget *t, InkView view, const Page *page);
// One stroke: kind, color and points.
void inkCpuStroke(const InkTarget *t, InkView view, InkKind kind, uint32_t color, const InkPoint *points, int count);
// One item of a page: a stroke, or a text's words.
void inkCpuItem(const InkTarget *t, InkView view, const InkItem *item);
// Paper and every item shown.
void inkCpuPage(const InkTarget *t, InkView view, const Page *page);
// Only the coverage, added to the mask: the rectangle touched, in pixels, into box (empty if x1 < x0). A pen's,
// or (inkCpuMaskOf) the kind's: a pencil's grain, a soft brush's edge.
void inkCpuMaskOf(uint8_t *mask, int w, int h, InkView view, InkKind kind, const InkPoint *points, int count,
                  InkBox *box);
void inkCpuMask(uint8_t *mask, int w, int h, InkView view, const InkPoint *points, int count, InkBox *box);
