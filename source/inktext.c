// SPDX-License-Identifier: AGPL-3.0-or-later
#include "inktext.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "stb_truetype.h"

#define TEXT_CODEC_VERSION 1
#define LINE_SPACING 1.0f  // Of the font's own line height.

typedef struct {
    stbtt_fontinfo info;
    const unsigned char *data;
    int ascent, descent, gap, em;  // Font units.
} TextFace;

static TextFace g_faces[INK_TEXT_FACES_MAX];
static int g_face_count;

static bool initFace(TextFace *f, const unsigned char *ttf)
{
    int offset = ttf ? stbtt_GetFontOffsetForIndex(ttf, 0) : -1;
    if (offset < 0 || !stbtt_InitFont(&f->info, ttf, offset))
        return false;
    f->data = ttf;
    stbtt_GetFontVMetrics(&f->info, &f->ascent, &f->descent, &f->gap);
    float one = stbtt_ScaleForMappingEmToPixels(&f->info, 1.0f);
    f->em = one > 0 ? (int)lroundf(1.0f / one) : 0;
    return f->em > 0;
}

bool inkTextInit(const unsigned char *ttf)
{
    g_face_count = initFace(&g_faces[0], ttf) ? 1 : 0;
    return g_face_count == 1;
}

void inkTextAddFallback(const unsigned char *ttf)
{
    if (g_face_count >= 1 && g_face_count < INK_TEXT_FACES_MAX && initFace(&g_faces[g_face_count], ttf))
        g_face_count++;
}

void inkTextExit(void)
{
    g_face_count = 0;
}

bool inkTextReady(void)
{
    return g_face_count > 0;
}

const unsigned char *inkTextFaceData(int face)
{
    return face >= 0 && face < g_face_count ? g_faces[face].data : NULL;
}

// --- Words ---

// The length of the UTF-8 character at p (0 if it isn't a whole one), and its code point.
static size_t utf8Char(const unsigned char *p, uint32_t *cp)
{
    size_t len = *p < 0x80 ? 1 : *p >= 0xF5 ? 0 : *p >= 0xF0 ? 4 : *p >= 0xE0 ? 3 : *p >= 0xC2 ? 2 : 0;
    uint32_t v = len == 1 ? *p : len == 2 ? *p & 0x1Fu : len == 3 ? *p & 0x0Fu : *p & 0x07u;
    for (size_t i = 1; i < len; i++) {
        if ((p[i] & 0xC0) != 0x80)
            return 0;
        v = v << 6 | (p[i] & 0x3Fu);
    }
    bool shortest = len < 3 || (len == 3 && v >= 0x800) || (len == 4 && v >= 0x10000 && v <= 0x10FFFF);
    if (len == 3 && v >= 0xD800 && v <= 0xDFFF)
        return 0;
    *cp = v;
    return shortest ? len : 0;
}

size_t inkTextClean(const char *in, char *out, size_t size)
{
    size_t n = 0, limit = size - 1 < INK_TEXT_BYTES_MAX ? size - 1 : INK_TEXT_BYTES_MAX;
    for (const unsigned char *p = (const unsigned char *)(in ? in : ""); *p;) {
        uint32_t cp = 0;
        size_t len = utf8Char(p, &cp);
        if (len == 0) {
            p++;
            continue;
        }
        bool line = cp == '\n' || cp == '\r';
        if (line && cp == '\r' && p[1] == '\n')
            p++;  // "\r\n" is one line's end.
        if ((cp < 0x20 && !line) || cp == 0x7F || (cp >= 0x80 && cp < 0xA0)) {
            p += len;
            continue;
        }
        if (n + len > limit)
            break;
        if (line)
            out[n] = '\n';
        else
            memcpy(out + n, p, len);
        n += line ? 1 : len;
        p += len;
    }
    out[n] = 0;
    return n;
}

// --- The saved form: version, x and y (int32, little endian), the words ---

static void put32(uint8_t *out, int32_t v)
{
    for (int i = 0; i < 4; i++)
        out[i] = (uint8_t)((uint32_t)v >> (8 * i));
}

static int32_t get32(const uint8_t *in)
{
    uint32_t v = 0;
    for (int i = 0; i < 4; i++)
        v |= (uint32_t)in[i] << (8 * i);
    return (int32_t)v;
}

static bool placeOk(int64_t x, int64_t y)
{
    return x >= -INK_COORD_MAX && x <= INK_COORD_MAX && y >= -INK_COORD_MAX && y <= INK_COORD_MAX;
}

int inkTextEncode(const InkItem *item, uint8_t *out)
{
    if (item->kind != INK_TEXT || item->count != 1 || !item->text || !placeOk(item->points[0].x, item->points[0].y))
        return 0;
    char clean[INK_TEXT_BYTES_MAX + 1];
    size_t len = inkTextClean(item->text, clean, sizeof(clean));
    if (len == 0 || strcmp(clean, item->text))
        return 0;
    out[0] = TEXT_CODEC_VERSION;
    put32(out + 1, item->points[0].x);
    put32(out + 5, item->points[0].y);
    memcpy(out + 9, clean, len);
    return 9 + (int)len;
}

bool inkTextDecode(const uint8_t *data, int size, InkItem *item)
{
    if (!data || size < 10 || size > INK_TEXT_ENCODED_MAX || data[0] != TEXT_CODEC_VERSION)
        return false;
    int32_t x = get32(data + 1), y = get32(data + 5);
    size_t len = (size_t)size - 9;
    char *words = malloc(len + 1), clean[INK_TEXT_BYTES_MAX + 1];
    InkPoint *point = malloc(sizeof(*point));
    bool ok = words && point && placeOk(x, y);
    if (ok) {
        memcpy(words, data + 9, len);
        words[len] = 0;
        ok = strlen(words) == len && inkTextClean(words, clean, sizeof(clean)) == len && !strcmp(clean, words);
    }
    if (!ok) {
        free(words);
        free(point);
        return false;
    }
    *point = (InkPoint){x, y, 0};
    item->points = point;
    item->count = 1;
    item->text = words;
    return true;
}

// --- Laying out ---

// The face that has the character (Noto Sans', a missing glyph box, if none has it).
static int faceFor(uint32_t cp, int *glyph)
{
    for (int i = 0; i < g_face_count; i++) {
        *glyph = stbtt_FindGlyphIndex(&g_faces[i].info, (int)cp);
        if (*glyph)
            return i;
    }
    *glyph = 0;
    return 0;
}

// Every glyph through fn; returns the widest line's width and the lines, units.
static float layout(const InkItem *item, InkGlyphFn fn, void *context, int *lines)
{
    const TextFace *main = &g_faces[0];
    float size = (float)item->width, x0 = (float)item->points[0].x;
    float line = (float)(main->ascent - main->descent + main->gap) * size / (float)main->em * LINE_SPACING;
    float x = x0, y = (float)item->points[0].y + (float)main->ascent * size / (float)main->em, widest = 0;
    int prev_face = -1, prev_glyph = 0;
    *lines = 1;
    for (const unsigned char *p = (const unsigned char *)item->text; *p;) {
        uint32_t cp = 0;
        size_t len = utf8Char(p, &cp);
        p += len ? len : 1;
        if (cp == '\n') {
            widest = fmaxf(widest, x - x0);
            x = x0, y += line, prev_face = -1;
            ++*lines;
            continue;
        }
        int glyph, face = faceFor(cp, &glyph), advance, bearing;
        const TextFace *f = &g_faces[face];
        float scale = size / (float)f->em;
        if (face == prev_face)
            x += (float)stbtt_GetGlyphKernAdvance(&f->info, prev_glyph, glyph) * scale;
        if (fn)
            fn(context, face, glyph, cp, x, y, scale);
        stbtt_GetGlyphHMetrics(&f->info, glyph, &advance, &bearing);
        x += (float)advance * scale;
        prev_face = face, prev_glyph = glyph;
    }
    return fmaxf(widest, x - x0);
}

InkBox inkTextBox(const InkItem *item)
{
    if (!inkTextReady() || item->count < 1 || !item->text)
        return inkBoxEmpty();
    int lines;
    float width = layout(item, NULL, NULL, &lines);
    const TextFace *main = &g_faces[0];
    float line = (float)(main->ascent - main->descent + main->gap) * (float)item->width / (float)main->em;
    int32_t x = item->points[0].x, y = item->points[0].y;
    return (InkBox){x, y, x + (int32_t)ceilf(fmaxf(width, 1.0f)), y + (int32_t)ceilf(line * LINE_SPACING * (float)lines)};
}

void inkTextGlyphs(const InkItem *item, InkGlyphFn fn, void *context)
{
    int lines;
    if (inkTextReady() && item->count >= 1 && item->text)
        layout(item, fn, context, &lines);
}

// --- Pixels ---

typedef struct {
    uint8_t *mask;
    int w, h;
    InkView view;
    InkBox box;
    uint8_t *scratch;
    size_t scratch_size;
} MaskJob;

// The window of a glyph's pixels inside the mask; false if it's outside.
static bool glyphWindow(const MaskJob *m, const TextFace *f, int glyph, float px_scale, float shift_x, float shift_y,
                        int ox, int oy, int win[4])
{
    int ix0, iy0, ix1, iy1;
    stbtt_GetGlyphBitmapBoxSubpixel(&f->info, glyph, px_scale, px_scale, shift_x, shift_y, &ix0, &iy0, &ix1, &iy1);
    win[0] = ox + ix0 < 0 ? 0 : ox + ix0;
    win[1] = oy + iy0 < 0 ? 0 : oy + iy0;
    win[2] = ox + ix1 > m->w ? m->w : ox + ix1;
    win[3] = oy + iy1 > m->h ? m->h : oy + iy1;
    return win[2] > win[0] && win[3] > win[1];
}

static bool roomForScratch(MaskJob *m, size_t size)
{
    if (size <= m->scratch_size)
        return true;
    uint8_t *more = realloc(m->scratch, size);
    if (!more)
        return false;
    m->scratch = more;
    m->scratch_size = size;
    return true;
}

static void maskGlyph(void *context, int face, int glyph, uint32_t character, float x, float y, float scale)
{
    (void)character;
    MaskJob *m = context;
    const TextFace *f = &g_faces[face];
    float px = (x - m->view.ox) * m->view.scale, py = (y - m->view.oy) * m->view.scale;
    float px_scale = scale * m->view.scale;
    int ox = (int)floorf(px), oy = (int)floorf(py), win[4];
    float shift_x = px - (float)ox, shift_y = py - (float)oy;
    if (px_scale <= 0 || !glyphWindow(m, f, glyph, px_scale, shift_x, shift_y, ox, oy, win))
        return;
    int w = win[2] - win[0], h = win[3] - win[1];
    stbtt_vertex *shape = NULL;
    int count = stbtt_GetGlyphShape(&f->info, glyph, &shape);
    if (count > 0 && roomForScratch(m, (size_t)w * h)) {
        memset(m->scratch, 0, (size_t)w * h);
        stbtt__bitmap bitmap = {w, h, w, m->scratch};
        stbtt_Rasterize(&bitmap, 0.35f, shape, count, px_scale, px_scale, shift_x, shift_y, win[0] - ox, win[1] - oy, 1,
                        NULL);
        for (int row = 0; row < h; row++) {
            uint8_t *to = m->mask + (size_t)(win[1] + row) * m->w + win[0], *from = m->scratch + (size_t)row * w;
            for (int i = 0; i < w; i++)
                to[i] = from[i] > to[i] ? from[i] : to[i];
        }
        m->box = inkBoxJoin(m->box, (InkBox){win[0], win[1], win[2] - 1, win[3] - 1});
    }
    stbtt_FreeShape(&f->info, shape);
}

void inkTextMask(uint8_t *mask, int w, int h, InkView view, const InkItem *item, InkBox *box)
{
    MaskJob m = {mask, w, h, view, inkBoxEmpty(), NULL, 0};
    inkTextGlyphs(item, maskGlyph, &m);
    free(m.scratch);
    *box = m.box;
}
