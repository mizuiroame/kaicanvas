// SPDX-License-Identifier: AGPL-3.0-or-later
// Pages as a vector PDF (pdf.c, pdf_content.c, pdffont.c): the font's subset
// keeps the glyphs used and drops the others' outlines; the file's objects are
// where its cross-reference says; it's put in place whole or not at all. The
// files left in pdfcheck/ are read by qpdf, poppler and MuPDF (make pdfcheck).
#define _GNU_SOURCE  // memmem.
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <zlib.h>

#include "cutdisk.h"
#include "export.h"
#include "fileio.h"
#include "font_regular_ttf.h"
#include "helpers.h"
#include "inktext.h"
#include "pdf.h"
#include "pdffont.h"
#include "stb_truetype.h"

#define FOLDER TMP_ROOT "/pdf"
#define CHECKED TMP_ROOT "/pdfcheck"
#define PDF_MAX (16 * 1024 * 1024)

static int glyphOf(const stbtt_fontinfo *f, uint32_t c)
{
    return stbtt_FindGlyphIndex(f, (int)c);
}

static int verticesOf(const stbtt_fontinfo *f, int glyph)
{
    stbtt_vertex *v = NULL;
    int n = stbtt_GetGlyphShape(f, glyph, &v);
    stbtt_FreeShape(f, v);
    return n;
}

static uint32_t wholeSum(const unsigned char *p, size_t size)
{
    uint32_t sum = 0;
    for (size_t i = 0; i + 4 <= size; i += 4)
        sum += (uint32_t)p[i] << 24 | (uint32_t)p[i + 1] << 16 | (uint32_t)p[i + 2] << 8 | p[i + 3];
    return sum;
}

static void subset(void)
{
    const unsigned char *ttf = font_regular_ttf;
    size_t length = pdfFontLength(ttf);
    int count = pdfFontGlyphs(ttf, length);
    stbtt_fontinfo whole, part;
    CHECK(stbtt_InitFont(&whole, ttf, 0));
    CHECK(length <= font_regular_ttf_size && length + 4 > font_regular_ttf_size && count > 1000);  // Padded to 4.
    bool *used = calloc((size_t)count, 1);
    const uint32_t KEEP[] = {'H', 0xE9 /* é */, 0x1EA0 /* Ạ */, 0x3BB /* λ */};
    for (size_t i = 0; i < sizeof(KEEP) / sizeof(KEEP[0]); i++)
        used[glyphOf(&whole, KEEP[i])] = true;
    size_t size = 0;
    unsigned char *font = pdfFontSubset(ttf, length, used, &size);
    CHECK(font && size < length / 4 && size % 4 == 0 && wholeSum(font, size) == 0xB1B0AFBAu);
    bool readable = font && stbtt_InitFont(&part, font, 0);
    CHECK(readable && pdfFontGlyphs(font, size) == count);
    for (size_t i = 0; readable && i < sizeof(KEEP) / sizeof(KEEP[0]); i++) {
        int g = glyphOf(&whole, KEEP[i]);
        CHECK(glyphOf(&part, KEEP[i]) == g && verticesOf(&part, g) == verticesOf(&whole, g) && verticesOf(&part, g) > 0);
        int a1, b1, a2, b2;
        stbtt_GetGlyphHMetrics(&whole, g, &a1, &b1);
        stbtt_GetGlyphHMetrics(&part, g, &a2, &b2);
        CHECK(a1 == a2 && b1 == b2);
    }
    int z = glyphOf(&whole, 'Z');
    CHECK(readable && verticesOf(&whole, z) > 0 && verticesOf(&part, z) == 0 && !used[z]);
    int parts = 0;
    for (int g = 0; g < count; g++)
        parts += used[g];
    CHECK(used[0] && parts >= 5);  // The missing glyph, and what é and Ạ are made of when they're composites.
    free(font);
    // Not fonts, or cut short.
    unsigned char junk[64] = {0, 1, 0, 0, 0, 3};
    CHECK(pdfFontGlyphs(junk, sizeof(junk)) == 0 && !pdfFontSubset(junk, sizeof(junk), used, &size));
    CHECK(pdfFontLength(junk + 8) == 0 && pdfFontGlyphs(ttf, 300) == 0);
    free(used);
}

static InkItem textItem(int64_t id, int x, int y, int size, const char *words)
{
    InkItem item = {.id = id, .kind = INK_TEXT, .color = 0x204080, .width = (uint16_t)size, .count = 1};
    item.points = malloc(sizeof(InkPoint));
    item.points[0] = (InkPoint){x, y, 0};
    item.text = strdup(words);
    item.box = inkTextBox(&item);
    return item;
}

// A stroke of count points along a wave, from x, y; radius r, or growing if r is 0.
static InkItem wave(int64_t id, InkKind kind, uint32_t color, int x, int y, int count, int r)
{
    InkItem item = {.id = id, .kind = kind, .color = color, .count = count};
    item.points = malloc((size_t)count * sizeof(InkPoint));
    for (int i = 0; i < count; i++)
        item.points[i] = (InkPoint){x + i * 400, y + (i % 2) * 900, (uint16_t)(r ? r : 40 + i * 12)};
    item.width = item.points[0].r * 2;
    item.box = inkBoxOf(item.points, count);
    return item;
}

static void samplePage(Page *page, Paper paper)
{
    pageInit(page);
    page->w = INK_PT(595), page->h = INK_PT(842), page->paper = paper;
    pageAdd(page, wave(1, INK_PEN, 0x101010, INK_PT(60), INK_PT(100), 40, 90), 1);
    pageAdd(page, wave(2, INK_PEN, 0xC02020, INK_PT(60), INK_PT(200), 30, 0), 2);
    pageAdd(page, wave(3, INK_HIGHLIGHTER, 0xFFE040, INK_PT(50), INK_PT(190), 40, 600), 3);
    pageAdd(page, wave(4, INK_PEN, 0x2040C0, INK_PT(300), INK_PT(320), 1, 300), 4);
    pageAdd(page, textItem(5, INK_PT(60), INK_PT(400), INK_PT(24), "Hola mundo\nOndas: λ = v / f, é"), 5);
}

static char *slurp(const char *path, size_t *size)
{
    return fileRead(path, PDF_MAX, size);
}

static bool has(const char *data, size_t size, const char *text)
{
    return data && memmem(data, size, text, strlen(text));
}

// Every object is where the cross-reference says; returns how many there are.
static int crossReferenced(const char *pdf, size_t size)
{
    const char *start = size > 64 ? memmem(pdf + size - 64, 64, "startxref\n", 10) : NULL;
    if (!start || strncmp(pdf + atol(start + 10), "xref\n0 ", 7))
        return 0;
    const char *table = pdf + atol(start + 10);
    int count = atoi(table + 7);
    const char *entry = strchr(table + 5, '\n') + 1 + 20;
    for (int i = 1; i < count; i++, entry += 20) {
        char expect[32];
        snprintf(expect, sizeof(expect), "%d 0 obj\n", i);
        if (entry[17] != 'n' || strncmp(pdf + atol(entry), expect, strlen(expect)))
            return 0;
    }
    return count - 1;
}

// The streams inflated and joined (the pages' drawing, the font's map), NUL-ended.
static char *inflated(const char *pdf, size_t size)
{
    size_t cap = 1 << 22, n = 0;
    char *all = calloc(cap + 1, 1);
    static const char MARK[] = "/FlateDecode >>\nstream\n";  // memmem: the font has NUL bytes.
    for (const char *s = pdf; (s = memmem(s, (size_t)(pdf + size - s), MARK, sizeof(MARK) - 1)); s++) {
        const char *len = s;
        while (len > pdf && strncmp(len, "/Length ", 8))
            len--;
        uLongf out = (uLongf)(cap - n);
        const char *data = s + 23;
        if (uncompress((Bytef *)all + n, &out, (const Bytef *)data, (uLong)atol(len + 8)) == Z_OK &&
            !memmem(len - 30 > pdf ? len - 30 : pdf, 30, "/Length1", 8))  // Not the font.
            n += out;
    }
    return all;
}

static void written(void)
{
    Page a, b;
    samplePage(&a, PAPER_RULED);
    samplePage(&b, PAPER_DOTS);
    cutClean(FOLDER);
    mkdir(FOLDER, 0777);
    PdfDoc *d = pdfBegin(FOLDER "/two.pdf", "Física: ondas 波");
    CHECK(d && pdfAddPage(d, &a) && pdfAddPage(d, &b) && pdfEnd(d));
    size_t size = 0;
    char *pdf = slurp(FOLDER "/two.pdf", &size);
    CHECK(pdf && !memcmp(pdf, "%PDF-1.7\n", 9) && !memcmp(pdf + size - 6, "%%EOF\n", 6));
    CHECK(pdf && crossReferenced(pdf, size) == 9 + 4 && !fileExists(FOLDER "/two.pdf.part"));
    CHECK(has(pdf, size, "/Count 2") && has(pdf, size, "/MediaBox [0 0 595.0000 842.0000]"));
    CHECK(has(pdf, size, "/Title <FEFF004600ED") && has(pdf, size, "6CE2>") && has(pdf, size, "/FontFile2 6 0 R"));
    char *drawn = pdf ? inflated(pdf, size) : NULL;
    CHECK(drawn && strstr(drawn, "BT /F1 1536.0 Tf") && strstr(drawn, "q /M gs") && strstr(drawn, "180 w 1 J 1 j"));
    CHECK(drawn && strstr(drawn, " c h\n") && strstr(drawn, "f Q\n") && strstr(drawn, "0 0 38080 53888 re f"));
    CHECK(drawn && strstr(drawn, "beginbfchar") && strstr(drawn, "> <03BB>"));
    free(drawn);
    free(pdf);
    // Kept for make pdfcheck: the PDF, and the same page as the PNG the CPU draws.
    cutClean(CHECKED);
    mkdir(CHECKED, 0777);
    d = pdfBegin(CHECKED "/sample.pdf", "Sample");
    CHECK(d && pdfAddPage(d, &a) && pdfEnd(d) && exportPage(&a, CHECKED "/sample.png"));
    pageFree(&a);
    pageFree(&b);
}

static void failures(void)
{
    Page a;
    samplePage(&a, PAPER_GRID);
    CHECK(!pdfEnd(NULL));
    pdfAbort(NULL);
    PdfDoc *d = pdfBegin(FOLDER "/none.pdf", NULL);
    CHECK(d && !pdfEnd(d) && !fileExists(FOLDER "/none.pdf") && !fileExists(FOLDER "/none.pdf.part"));
    CHECK(!pdfBegin(FOLDER "/no/such/folder/x.pdf", "x"));
    d = pdfBegin(FOLDER "/whole.pdf", "Full");
    CHECK(d && pdfAddPage(d, &a) && pdfEnd(d));
    size_t whole = 0;
    free(slurp(FOLDER "/whole.pdf", &whole));
    for (long room = 0; room < (long)whole; room += (long)whole / 7 + 1) {
        cutFullAfter(room);
        d = pdfBegin(FOLDER "/full.pdf", "Full");
        bool ok = d && pdfAddPage(d, &a);
        ok = pdfEnd(d) && ok;
        cutFullAfter(-1);
        CHECK(!ok && !fileExists(FOLDER "/full.pdf") && !fileExists(FOLDER "/full.pdf.part"));
    }
    d = pdfBegin(FOLDER "/left.pdf", "Left");
    CHECK(d && pdfAddPage(d, &a));
    pdfAbort(d);
    CHECK(!fileExists(FOLDER "/left.pdf") && !fileExists(FOLDER "/left.pdf.part"));
    char path[256];
    CHECK(exportPdfName(FOLDER, "Ondas", "nb-1", 0, path, sizeof(path)) && !strcmp(strrchr(path, '/'), "/Ondas.pdf"));
    CHECK(exportPdfName(FOLDER, "Ondas", "nb-1", 4, path, sizeof(path)) && !strcmp(strrchr(path, '/'), "/Ondas p4.pdf"));
    fileReplace(path, "x", 1);
    CHECK(exportPdfName(FOLDER, "Ondas", "nb-1", 4, path, sizeof(path)) &&
          !strcmp(strrchr(path, '/'), "/Ondas p4 (2).pdf"));
    pageFree(&a);
}

// The PNG has the texts too.
static void pictureHasText(void)
{
    Page page;
    pageInit(&page);
    page.w = INK_PT(200), page.h = INK_PT(100);
    size_t plain_size = 0, worded_size = 0;
    unsigned char *plain = exportPng(&page, &plain_size);
    pageAdd(&page, textItem(1, INK_PT(10), INK_PT(10), INK_PT(30), "Texto"), 1);
    unsigned char *worded = exportPng(&page, &worded_size);
    CHECK(plain && worded && (plain_size != worded_size || memcmp(plain, worded, plain_size)));
    free(plain);
    free(worded);
    pageFree(&page);
}

void testPdf(void)
{
    subset();
    written();
    failures();
    pictureHasText();
}
