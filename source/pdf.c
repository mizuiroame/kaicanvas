// SPDX-License-Identifier: AGPL-3.0-or-later
#include "pdf.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

#include "fileio.h"
#include "inktext.h"
#include "pdf_private.h"
#include "pdffont.h"
#include "stb_truetype.h"
#include "util.h"

// Objects written at the end, with numbers known from the start; the pages' come after them.
enum { OBJ_CATALOG = 1, OBJ_PAGES, OBJ_FONT, OBJ_CIDFONT, OBJ_DESCRIPTOR, OBJ_FONTFILE, OBJ_TOUNICODE, OBJ_MULTIPLY,
       OBJ_INFO, OBJ_FIRST_PAGE };

#define FONT_NAME "KAICVS+NotoSans-Regular"
#define TITLE_MAX 512
#define CMAP_BATCH 100  // bfchar entries in one block, as the CMap format allows.

struct PdfDoc {
    FileOut *out;
    bool ok;
    size_t *offsets;  // Of each object, by number.
    int objects, objects_cap;
    int *pages, page_count;
    PdfGlyphs glyphs;
    char title[TITLE_MAX];
};

static void put(PdfDoc *d, const void *data, size_t size)
{
    d->ok = d->ok && fileOutWrite(d->out, data, size);
}

static int newObject(PdfDoc *d)
{
    if (d->objects + 1 >= d->objects_cap) {
        int cap = d->objects_cap * 2;
        size_t *more = realloc(d->offsets, (size_t)cap * sizeof(*more));
        if (!more) {
            d->ok = false;
            return 0;
        }
        memset(more + d->objects_cap, 0, (size_t)(cap - d->objects_cap) * sizeof(*more));
        d->offsets = more, d->objects_cap = cap;
    }
    return ++d->objects;
}

// Object number's dictionary (and stream, if data): Flate-compressed when packed.
static void object(PdfDoc *d, int number, const char *dict, const unsigned char *data, size_t size, bool packed)
{
    if (!d->ok || number <= 0)
        return;
    d->offsets[number] = fileOutSize(d->out);
    Buf b = {.ok = true};
    bufPrintf(&b, "%d 0 obj\n", number);
    if (!data) {
        bufAdd(&b, dict, strlen(dict));
        bufAdd(&b, "\nendobj\n", 8);
        d->ok = d->ok && b.ok;
        put(d, b.data, b.size);
        free(b.data);
        return;
    }
    uLongf length = packed ? compressBound((uLong)size) : (uLongf)size;
    unsigned char *body = packed ? malloc(length) : NULL;
    if (packed && (!body || compress2(body, &length, data, (uLong)size, 6) != Z_OK))
        d->ok = false;
    bufAdd(&b, "<< ", 3);
    bufAdd(&b, dict, strlen(dict));  // Apart: a dict can be longer than one bufPrintf line.
    bufPrintf(&b, " /Length %lu%s >>\nstream\n", (unsigned long)length, packed ? " /Filter /FlateDecode" : "");
    d->ok = d->ok && b.ok;
    put(d, b.data, b.size);
    put(d, packed ? body : data, length);
    put(d, "\nendstream\nendobj\n", 18);
    free(b.data);
    free(body);
}

PdfDoc *pdfBegin(const char *path, const char *title)
{
    PdfDoc *d = calloc(1, sizeof(*d));
    const unsigned char *ttf = inkTextFaceData(0);
    int glyphs = ttf ? pdfFontGlyphs(ttf, pdfFontLength(ttf)) : 0;
    if (d) {
        d->objects_cap = 64;
        d->offsets = calloc((size_t)d->objects_cap, sizeof(*d->offsets));
        d->glyphs = (PdfGlyphs){calloc((size_t)glyphs + 1, 1), calloc((size_t)glyphs + 1, sizeof(uint32_t)), glyphs};
        d->objects = OBJ_FIRST_PAGE - 1;
        snprintf(d->title, sizeof(d->title), "%s", title ? title : "");
    }
    if (!d || !d->offsets || !d->glyphs.used || !d->glyphs.chars || glyphs <= 0 || !(d->out = fileOutBegin(path))) {
        pdfAbort(d);
        return NULL;
    }
    d->ok = true;
    put(d, "%PDF-1.7\n%\xE2\xE3\xCF\xD3\n", 15);
    return d;
}

// Each layer under opacity as a transparency group (a form): its object's number in forms, 0 for the others.
static void layerForms(PdfDoc *d, const Page *page, int forms[LAYERS_MAX])
{
    char dict[512];
    for (int k = 0; k < page->layers.count; k++) {
        forms[k] = 0;
        if (!pdfLayerFaded(page, k))
            continue;
        Buf content = {.ok = true};
        pdfLayerContent(&content, &d->glyphs, page, k);
        forms[k] = newObject(d);
        snprintf(dict, sizeof(dict),
                 "/Type /XObject /Subtype /Form /BBox [0 0 %d %d] /Group << /S /Transparency >> "
                 "/Resources << /Font << /F1 %d 0 R >> /ExtGState << /M %d 0 R " PDF_BRUSH_STATES " >> >>",
                 page->w, page->h, OBJ_FONT, OBJ_MULTIPLY);
        d->ok = d->ok && content.ok && content.data;
        if (content.data)
            object(d, forms[k], dict, content.data, content.size, true);
        free(content.data);
    }
}

// The page's resources: the font, the highlighter's multiply, and the layers' groups with their opacity.
static void resources(Buf *dict, const Page *page, const int forms[LAYERS_MAX])
{
    bufPrintf(dict, "/Resources << /Font << /F1 %d 0 R >> /ExtGState << /M %d 0 R ", OBJ_FONT, OBJ_MULTIPLY);
    bufAdd(dict, PDF_BRUSH_STATES, strlen(PDF_BRUSH_STATES));
    for (int k = 0; k < page->layers.count; k++)
        if (forms[k])
            bufPrintf(dict, " /L%d << /ca %.2f /CA %.2f >>", k, page->layers.at[k].opacity / 100.0,
                      page->layers.at[k].opacity / 100.0);
    bufPrintf(dict, " >> /XObject <<");
    for (int k = 0; k < page->layers.count; k++)
        if (forms[k])
            bufPrintf(dict, " /X%d %d 0 R", k, forms[k]);
    bufPrintf(dict, " >> >>\n");
}

bool pdfAddPage(PdfDoc *d, const Page *page)
{
    int *more = realloc(d->pages, (size_t)(d->page_count + 1) * sizeof(*more));
    int forms[LAYERS_MAX];
    layerForms(d, page, forms);
    Buf content = {.ok = true};
    pdfPageContent(&content, &d->glyphs, page);
    int content_obj = newObject(d), page_obj = newObject(d);
    d->ok = d->ok && more && content.ok;
    if (more)
        d->pages = more;
    object(d, content_obj, "", content.data, content.size, true);
    free(content.data);
    Buf dict = {.ok = true};
    bufPrintf(&dict, "<< /Type /Page /Parent %d 0 R /MediaBox [0 0 %.4f %.4f]\n", OBJ_PAGES, page->w / 64.0,
              page->h / 64.0);
    resources(&dict, page, forms);
    bufPrintf(&dict, "/Contents %d 0 R >>", content_obj);
    bufAdd(&dict, "", 1);
    d->ok = d->ok && dict.ok;
    object(d, page_obj, dict.ok ? (const char *)dict.data : "", NULL, 0, false);
    free(dict.data);
    if (d->ok)
        d->pages[d->page_count++] = page_obj;
    return d->ok;
}

// A PDF text string: UTF-16 (big-endian, with its mark) in hex.
static void utf16(Buf *b, uint32_t c)
{
    if (c >= 0x10000) {
        c -= 0x10000;
        bufPrintf(b, "%04X%04X", 0xD800 + (unsigned)(c >> 10), 0xDC00 + (unsigned)(c & 0x3FF));
    } else {
        bufPrintf(b, "%04X", (unsigned)c);
    }
}

static void info(PdfDoc *d)
{
    Buf b = {.ok = true};
    bufAdd(&b, "<< /Producer (KaiCanvas) /Title <FEFF", 37);
    for (const char *s = d->title; *s;)
        utf16(&b, utilNextCodePoint(&s));
    bufAdd(&b, "> >>", 5);
    d->ok = d->ok && b.ok;
    object(d, OBJ_INFO, b.ok ? (const char *)b.data : "", NULL, 0, false);
    free(b.data);
}

// The text's characters, for copying and searching: glyph -> UTF-16.
static void toUnicode(PdfDoc *d)
{
    Buf b = {.ok = true};
    static const char HEAD[] = "/CIDInit /ProcSet findresource begin 12 dict begin begincmap\n"
                               "/CIDSystemInfo << /Registry (Adobe) /Ordering (UCS) /Supplement 0 >> def\n"
                               "/CMapName /Adobe-Identity-UCS def /CMapType 2 def\n"
                               "1 begincodespacerange <0000> <FFFF> endcodespacerange\n";
    bufAdd(&b, HEAD, sizeof(HEAD) - 1);
    int g = 0;
    while (g < d->glyphs.count) {
        int n = 0;
        for (int k = g; k < d->glyphs.count && n < CMAP_BATCH; k++)
            n += d->glyphs.chars[k] != 0;
        if (n == 0)
            break;
        bufPrintf(&b, "%d beginbfchar\n", n);
        for (int done = 0; done < n; g++) {
            if (!d->glyphs.chars[g])
                continue;
            bufPrintf(&b, "<%04X> <", g);
            utf16(&b, d->glyphs.chars[g]);
            bufAdd(&b, ">\n", 2);
            done++;
        }
        bufAdd(&b, "endbfchar\n", 10);
    }
    static const char TAIL[] = "endcmap CMapName currentdict /CMap defineresource pop end end\n";
    bufAdd(&b, TAIL, sizeof(TAIL) - 1);
    d->ok = d->ok && b.ok;
    object(d, OBJ_TOUNICODE, "", b.data, b.size, true);
    free(b.data);
}

// The CIDFont: its glyphs' widths (in thousandths of the em) and its descriptor.
static void cidFont(PdfDoc *d, const stbtt_fontinfo *f)
{
    float k = stbtt_ScaleForMappingEmToPixels(f, 1000.0f);
    int x0, y0, x1, y1, ascent, descent, gap;
    stbtt_GetFontBoundingBox(f, &x0, &y0, &x1, &y1);
    stbtt_GetFontVMetrics(f, &ascent, &descent, &gap);
    Buf b = {.ok = true};
    bufPrintf(&b, "<< /Type /FontDescriptor /FontName /%s /Flags 32 /FontBBox [%d %d %d %d]\n", FONT_NAME,
              (int)(x0 * k), (int)(y0 * k), (int)(x1 * k), (int)(y1 * k));
    bufPrintf(&b, "/ItalicAngle 0 /Ascent %d /Descent %d /CapHeight %d /StemV 80 /FontFile2 %d 0 R >>",
              (int)(ascent * k), (int)(descent * k), (int)(ascent * k), OBJ_FONTFILE);
    bufAdd(&b, "", 1);
    object(d, OBJ_DESCRIPTOR, b.ok ? (const char *)b.data : "", NULL, 0, false);
    b.size = 0;
    bufPrintf(&b, "<< /Type /Font /Subtype /CIDFontType2 /BaseFont /%s /CIDToGIDMap /Identity\n", FONT_NAME);
    bufPrintf(&b, "/CIDSystemInfo << /Registry (Adobe) /Ordering (Identity) /Supplement 0 >> /FontDescriptor %d 0 R\n",
              OBJ_DESCRIPTOR);
    bufAdd(&b, "/W [", 4);
    for (int g = 0; g < d->glyphs.count; g++) {
        int advance, bearing;
        if (!d->glyphs.used[g])
            continue;
        stbtt_GetGlyphHMetrics(f, g, &advance, &bearing);
        bufPrintf(&b, " %d [%d]", g, (int)(advance * k + 0.5f));
    }
    bufAdd(&b, " ] >>", 6);
    d->ok = d->ok && b.ok;
    object(d, OBJ_CIDFONT, b.ok ? (const char *)b.data : "", NULL, 0, false);
    free(b.data);
}

static void font(PdfDoc *d)
{
    const unsigned char *ttf = inkTextFaceData(0);
    size_t length = pdfFontLength(ttf), size = 0;
    stbtt_fontinfo f;
    unsigned char *subset = pdfFontSubset(ttf, length, d->glyphs.used, &size);
    if (!subset || !stbtt_InitFont(&f, ttf, 0)) {
        d->ok = false;
        free(subset);
        return;
    }
    char dict[64];
    snprintf(dict, sizeof(dict), "/Length1 %lu", (unsigned long)size);
    object(d, OBJ_FONTFILE, dict, subset, size, true);
    free(subset);
    cidFont(d, &f);
    Buf b = {.ok = true};
    bufPrintf(&b, "<< /Type /Font /Subtype /Type0 /BaseFont /%s /Encoding /Identity-H\n", FONT_NAME);
    bufPrintf(&b, "/DescendantFonts [%d 0 R] /ToUnicode %d 0 R >>", OBJ_CIDFONT, OBJ_TOUNICODE);
    bufAdd(&b, "", 1);
    d->ok = d->ok && b.ok;
    object(d, OBJ_FONT, b.ok ? (const char *)b.data : "", NULL, 0, false);
    free(b.data);
    toUnicode(d);
}

static void tree(PdfDoc *d)
{
    Buf b = {.ok = true};
    bufAdd(&b, "<< /Type /Pages /Kids [", 23);
    for (int i = 0; i < d->page_count; i++)
        bufPrintf(&b, "%d 0 R ", d->pages[i]);
    bufPrintf(&b, "] /Count %d >>", d->page_count);
    bufAdd(&b, "", 1);
    d->ok = d->ok && b.ok;
    object(d, OBJ_PAGES, b.ok ? (const char *)b.data : "", NULL, 0, false);
    free(b.data);
    char catalog[64];
    snprintf(catalog, sizeof(catalog), "<< /Type /Catalog /Pages %d 0 R >>", OBJ_PAGES);
    object(d, OBJ_CATALOG, catalog, NULL, 0, false);
    object(d, OBJ_MULTIPLY, "<< /Type /ExtGState /BM /Multiply >>", NULL, 0, false);
}

static void crossReference(PdfDoc *d)
{
    size_t at = fileOutSize(d->out);
    Buf b = {.ok = true};
    bufPrintf(&b, "xref\n0 %d\n0000000000 65535 f \n", d->objects + 1);
    for (int i = 1; i <= d->objects; i++)
        bufPrintf(&b, "%010lu 00000 n \n", (unsigned long)d->offsets[i]);
    bufPrintf(&b, "trailer\n<< /Size %d /Root %d 0 R /Info %d 0 R >>\n", d->objects + 1, OBJ_CATALOG, OBJ_INFO);
    bufPrintf(&b, "startxref\n%lu\n%%%%EOF\n", (unsigned long)at);
    d->ok = d->ok && b.ok;
    put(d, b.data, b.size);
    free(b.data);
}

bool pdfEnd(PdfDoc *d)
{
    if (!d)
        return false;
    d->ok = d->ok && d->page_count > 0;
    if (d->ok) {
        font(d);
        tree(d);
        info(d);
    }
    for (int i = 1; i <= d->objects; i++)
        d->ok = d->ok && d->offsets[i] > 0;  // Every object written.
    if (d->ok)
        crossReference(d);
    bool ok = d->ok && fileOutEnd(d->out);
    if (!d->ok)
        fileOutAbort(d->out);
    d->out = NULL;
    pdfAbort(d);
    return ok;
}

void pdfAbort(PdfDoc *d)
{
    if (!d)
        return;
    fileOutAbort(d->out);
    free(d->offsets);
    free(d->pages);
    free(d->glyphs.used);
    free(d->glyphs.chars);
    free(d);
}
