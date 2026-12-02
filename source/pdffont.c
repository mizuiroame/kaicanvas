// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pdffont.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define TABLES_MAX 16
#define COMPOSITE_WORDS 0x0001
#define COMPOSITE_SCALE 0x0008
#define COMPOSITE_MORE 0x0020
#define COMPOSITE_XY_SCALE 0x0040
#define COMPOSITE_2X2 0x0080
#define CHECKSUM_MAGIC 0xB1B0AFBAu

// The tables kept, in the order of their tags (as a font's directory wants them).
static const char KEPT[][5] = {"OS/2", "cmap", "cvt ", "fpgm", "gasp", "glyf", "head", "hhea",
                               "hmtx", "loca", "maxp", "name", "post", "prep"};

typedef struct {
    const unsigned char *data;
    size_t size;
    const unsigned char *glyf, *loca, *head, *maxp;
    size_t glyf_size, loca_size;
    int glyphs;
    bool long_loca;
} Font;

static uint16_t get16(const unsigned char *p)
{
    return (uint16_t)(p[0] << 8 | p[1]);
}

static uint32_t get32(const unsigned char *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

static void put16(unsigned char *p, uint16_t v)
{
    p[0] = (unsigned char)(v >> 8);
    p[1] = (unsigned char)v;
}

static void put32(unsigned char *p, uint32_t v)
{
    put16(p, (uint16_t)(v >> 16));
    put16(p + 2, (uint16_t)v);
}

// The table with tag, within the data (NULL if there's none or it doesn't fit).
static const unsigned char *table(const unsigned char *ttf, size_t size, const char *tag, size_t *length)
{
    int count = size >= 12 ? get16(ttf + 4) : 0;
    for (int i = 0; i < count && 12 + (size_t)(i + 1) * 16 <= size; i++) {
        const unsigned char *r = ttf + 12 + i * 16;
        uint32_t offset = get32(r + 8), n = get32(r + 12);
        if (!memcmp(r, tag, 4) && offset <= size && n <= size - offset) {
            *length = n;
            return ttf + offset;
        }
    }
    return NULL;
}

static bool readFont(Font *f, const unsigned char *ttf, size_t size)
{
    size_t head_size = 0, maxp_size = 0;
    memset(f, 0, sizeof(*f));
    f->data = ttf, f->size = size;
    f->head = table(ttf, size, "head", &head_size);
    f->maxp = table(ttf, size, "maxp", &maxp_size);
    f->glyf = table(ttf, size, "glyf", &f->glyf_size);
    f->loca = table(ttf, size, "loca", &f->loca_size);
    if (!f->head || head_size < 54 || !f->maxp || maxp_size < 6 || !f->glyf || !f->loca)
        return false;
    f->glyphs = get16(f->maxp + 4);
    f->long_loca = get16(f->head + 50) == 1;
    return f->glyphs > 0 && f->loca_size >= (size_t)(f->glyphs + 1) * (f->long_loca ? 4 : 2);
}

// Where glyph g's outline is in glyf, and how long (false if the font says something impossible).
static bool glyphAt(const Font *f, int g, size_t *at, size_t *length)
{
    size_t a = f->long_loca ? get32(f->loca + g * 4) : (size_t)get16(f->loca + g * 2) * 2;
    size_t b = f->long_loca ? get32(f->loca + g * 4 + 4) : (size_t)get16(f->loca + g * 2 + 2) * 2;
    *at = a, *length = b - a;
    return a <= b && b <= f->glyf_size;
}

size_t pdfFontLength(const unsigned char *ttf)
{
    uint32_t version = ttf ? get32(ttf) : 0;
    if (version != 0x00010000 && version != 0x74727565)  // TrueType outlines ("true" on old Macs).
        return 0;
    size_t end = 0;
    for (int i = 0; i < get16(ttf + 4); i++) {
        const unsigned char *r = ttf + 12 + i * 16;
        size_t e = (size_t)get32(r + 8) + get32(r + 12);
        end = e > end ? e : end;
    }
    return end;
}

int pdfFontGlyphs(const unsigned char *ttf, size_t size)
{
    Font f;
    return readFont(&f, ttf, size) ? f.glyphs : 0;
}

// Marks the parts of a composite glyph; returns how many were new.
static int markParts(const Font *f, int g, bool *used)
{
    size_t at, length;
    if (!glyphAt(f, g, &at, &length) || length < 10 || (int16_t)get16(f->glyf + at) >= 0)
        return 0;
    const unsigned char *p = f->glyf + at + 10, *end = f->glyf + at + length;
    int added = 0;
    uint16_t flags = COMPOSITE_MORE;
    while ((flags & COMPOSITE_MORE) && p + 4 <= end) {
        flags = get16(p);
        int part = get16(p + 2);
        if (part < f->glyphs && !used[part]) {
            used[part] = true;
            added++;
        }
        p += 4 + ((flags & COMPOSITE_WORDS) ? 4 : 2);
        p += (flags & COMPOSITE_SCALE) ? 2 : (flags & COMPOSITE_XY_SCALE) ? 4 : (flags & COMPOSITE_2X2) ? 8 : 0;
    }
    return added;
}

// The new glyf and loca (long): only the used glyphs' outlines.
static bool newOutlines(const Font *f, const bool *used, unsigned char **glyf, size_t *glyf_size,
                        unsigned char **loca)
{
    size_t total = 0, at, length;
    for (int g = 0; g < f->glyphs; g++)
        if (used[g] && glyphAt(f, g, &at, &length))
            total += (length + 3) & ~(size_t)3;
    *glyf = malloc(total ? total : 1);
    *loca = malloc((size_t)(f->glyphs + 1) * 4);
    if (!*glyf || !*loca)
        return false;
    size_t n = 0;
    for (int g = 0; g < f->glyphs; g++) {
        put32(*loca + g * 4, (uint32_t)n);
        if (used[g] && glyphAt(f, g, &at, &length)) {
            memcpy(*glyf + n, f->glyf + at, length);
            memset(*glyf + n + length, 0, ((length + 3) & ~(size_t)3) - length);
            n += (length + 3) & ~(size_t)3;
        }
    }
    put32(*loca + f->glyphs * 4, (uint32_t)n);
    *glyf_size = n;
    return true;
}

static uint32_t checksum(const unsigned char *p, size_t size)
{
    uint32_t sum = 0;
    for (size_t i = 0; i < size; i += 4) {
        unsigned char word[4] = {0};
        memcpy(word, p + i, size - i < 4 ? size - i : 4);
        sum += get32(word);
    }
    return sum;
}

typedef struct {
    const char *tag;
    const unsigned char *data;
    size_t size;
} Piece;

// The font file of these tables: directory, then each table (4-byte aligned), with head's sum set.
static unsigned char *assemble(Piece *pieces, int count, size_t *out_size)
{
    size_t total = 12 + (size_t)count * 16;
    for (int i = 0; i < count; i++)
        total += (pieces[i].size + 3) & ~(size_t)3;
    unsigned char *out = calloc(1, total);
    if (!out)
        return NULL;
    int power = 1, log2 = 0;
    while (power * 2 <= count)
        power *= 2, log2++;
    put32(out, 0x00010000);
    put16(out + 4, (uint16_t)count);
    put16(out + 6, (uint16_t)(power * 16));
    put16(out + 8, (uint16_t)log2);
    put16(out + 10, (uint16_t)(count * 16 - power * 16));
    size_t n = 12 + (size_t)count * 16, head_at = 0;
    for (int i = 0; i < count; i++) {
        unsigned char *r = out + 12 + i * 16;
        memcpy(out + n, pieces[i].data, pieces[i].size);
        if (!strcmp(pieces[i].tag, "head")) {
            head_at = n;
            put32(out + n + 8, 0);
            put16(out + n + 50, 1);  // Long loca.
        }
        if (!strcmp(pieces[i].tag, "post"))
            put32(out + n, 0x00030000);  // No glyph names.
        memcpy(r, pieces[i].tag, 4);
        put32(r + 4, checksum(out + n, pieces[i].size));
        put32(r + 8, (uint32_t)n);
        put32(r + 12, (uint32_t)pieces[i].size);
        n += (pieces[i].size + 3) & ~(size_t)3;
    }
    put32(out + head_at + 8, CHECKSUM_MAGIC - checksum(out, total));
    *out_size = total;
    return out;
}

unsigned char *pdfFontSubset(const unsigned char *ttf, size_t size, bool *used, size_t *out_size)
{
    Font f;
    if (!readFont(&f, ttf, size))
        return NULL;
    used[0] = true;  // The glyph for what's missing.
    for (bool again = true; again;) {
        again = false;
        for (int g = 0; g < f.glyphs; g++)
            again = (used[g] && markParts(&f, g, used) > 0) || again;
    }
    unsigned char *glyf = NULL, *loca = NULL, *out = NULL;
    size_t glyf_size = 0;
    if (newOutlines(&f, used, &glyf, &glyf_size, &loca)) {
        Piece pieces[TABLES_MAX];
        int count = 0;
        for (size_t i = 0; i < sizeof(KEPT) / sizeof(KEPT[0]); i++) {
            Piece p = {KEPT[i], NULL, 0};
            p.data = !strcmp(p.tag, "glyf") ? glyf : !strcmp(p.tag, "loca") ? loca : table(ttf, size, p.tag, &p.size);
            p.size = !strcmp(p.tag, "glyf") ? glyf_size : !strcmp(p.tag, "loca") ? (size_t)(f.glyphs + 1) * 4 : p.size;
            bool fits = strcmp(p.tag, "post") || p.size >= 32;
            p.size = !strcmp(p.tag, "post") ? 32 : p.size;
            if (p.data && fits)
                pieces[count++] = p;
        }
        out = assemble(pieces, count, out_size);
    }
    free(glyf);
    free(loca);
    return out;
}
