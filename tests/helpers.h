// SPDX-License-Identifier: AGPL-3.0-or-later
// Made-up strokes, and what a page is, as a number: for the storage tests.
#pragma once

#include <stdlib.h>

#include "check.h"
#include "page.h"

static inline InkItem strokeItem(int64_t id, int points)
{
    InkItem item = {.id = id, .kind = id % 4 ? INK_PEN : INK_HIGHLIGHTER, .color = (uint32_t)(id * 7919) & 0xFFFFFF,
                    .width = 128, .count = points};
    item.points = malloc((size_t)points * sizeof(InkPoint));
    for (int i = 0; i < points; i++)
        item.points[i] = (InkPoint){(int32_t)(id * 1313 % 50000) + i * 50, (int32_t)(id * 3137 % 30000) + (i * i) % 700,
                                    (uint16_t)(40 + i % 30)};
    item.box = inkBoxOf(item.points, points);
    return item;
}

static inline uint64_t mix(uint64_t h, uint64_t v)
{
    return (h ^ v) * 1099511628211ull ^ (h >> 29);
}

// Everything of a page that's saved, in one number.
static inline uint64_t pageDigest(const Page *p)
{
    uint64_t h = 14695981039346656037ull;
    h = mix(mix(mix(h, (uint64_t)p->w), (uint64_t)p->h), (uint64_t)p->paper);
    for (int i = 0; i < p->item_count; i++) {
        const InkItem *it = &p->items[i];
        h = mix(mix(mix(h, (uint64_t)it->id), (uint64_t)it->deleted_op), it->color);
        h = mix(mix(h, (uint64_t)it->kind), it->width);
        for (int k = 0; k < it->count; k++)
            h = mix(mix(mix(h, (uint64_t)it->points[k].x), (uint64_t)it->points[k].y), it->points[k].r);
        for (const char *c = it->text; c && *c; c++)
            h = mix(h, (unsigned char)*c);
    }
    for (int i = 0; i < p->op_count; i++) {
        h = mix(mix(h, (uint64_t)p->ops[i].id), (uint64_t)p->ops[i].kind);
        for (int k = 0; k < p->ops[i].count; k++)
            h = mix(h, (uint64_t)p->ops[i].items[k]);
        for (int k = 0; k < p->ops[i].added_count; k++)
            h = mix(h, (uint64_t)p->ops[i].added[k] * 31);
    }
    return mix(h, (uint64_t)p->op_position);
}
