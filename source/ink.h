// SPDX-License-Identifier: AGPL-3.0-or-later
// What's drawn on a page: strokes of points with a radius each. Lengths are
// whole units of 1/64 of a point (1/72 inch), so nothing is lost in saving.
#pragma once

#include <stdbool.h>
#include <stdint.h>

#define INK_PT(pt) ((int)((pt) * 64))
#define INK_POINTS_MAX 16384     // Of one stroke; a longer one is cut into several.
#define INK_COORD_MAX (1 << 22)  // Coordinates are within -max to max (65536 points: no page is near it).
#define INK_RADIUS_MAX INK_PT(128)
#define INK_WIDTH_MAX INK_PT(64)

typedef struct {
    int32_t x, y;
    uint16_t r;
} InkPoint;

typedef enum {
    INK_PEN = 1,          // Over what's under it.
    INK_HIGHLIGHTER = 2,  // Multiplied with what's under it.
    INK_TEXT = 3,         // Words, over what's under them (notebooks of format 2 on: store.h).
    INK_PIXELS = 4,       // Whole cells of a pixel paper, over what's under them (format 3 on: pixel.h).
    INK_PENCIL = 5,       // The pen's brushes (format 4 on: brush.h): a pencil, with the paper's grain,
    INK_MARKER = 6,       // a marker, its ink not quite opaque,
    INK_SOFT = 7,         // a soft brush, fading to its edge.
} InkKind;

#define INK_TEXT_BYTES_MAX 2000          // Of one text's words, UTF-8.
#define INK_TEXT_SIZE_MIN INK_PT(4)
#define INK_TEXT_SIZE_MAX INK_PT(160)

typedef struct {
    int32_t x0, y0, x1, y1;  // Empty if x1 < x0.
} InkBox;

typedef struct {
    int64_t id;      // Grows with each item of a notebook: also its order, oldest at the bottom.
    InkKind kind;
    uint32_t color;  // 0xRRGGBB.
    uint16_t width;  // The chosen width (each point has its own radius); a text's size (its em).
    InkBox box;      // Of the ink, radii included.
    InkPoint *points;  // A text has one: its top left corner (r 0).
    int count;
    char *text;        // A text's words: UTF-8, lines split by "\n". NULL for strokes.
    // 0: on the page. > 0: erased by that operation. < 0: its drawing was undone (that operation's, negated).
    int64_t deleted_op;
    bool hidden;     // Under the eraser now, not erased yet: never saved.
    int32_t layer;   // The id of its page's layer (layers.h); 0 in a page without layers.
} InkItem;

// The points' box, radii included.
InkBox inkBoxOf(const InkPoint *points, int count);
InkBox inkBoxEmpty(void);
InkBox inkBoxJoin(InkBox a, InkBox b);
bool inkBoxMeets(InkBox a, InkBox b);
// True if the ink of item is within radius of the segment (x0, y0)-(x1, y1): an eraser's path.
bool inkTouches(const InkItem *item, float x0, float y0, float x1, float y1, float radius);
void inkItemFree(InkItem *item);
// A copy with its own points (and words). False if there's no memory.
bool inkItemCopy(InkItem *out, const InkItem *item);
// The same item moved by dx, dy and scaled by scale around (ox, oy): a new copy, as inkItemCopy. Widths, radii
// and a text's size scale too, kept within their limits.
bool inkItemTransformed(InkItem *out, const InkItem *item, float ox, float oy, float scale, float dx, float dy);

// The saved form of the points: a version, how many, then each one's difference with the one before.
#define INK_CODEC_VERSION 1
// Bytes that inkEncode may need for count points.
#define INK_ENCODED_MAX(count) (16 + (count) * 13)
// Returns the bytes written to out (INK_ENCODED_MAX long), 0 if the points can't be kept.
int inkEncode(const InkPoint *points, int count, uint8_t *out);
// NULL if the data isn't a stroke (free it otherwise). Never trusts the data.
InkPoint *inkDecode(const uint8_t *data, int size, int *count);
