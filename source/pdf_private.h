// SPDX-License-Identifier: AGPL-3.0-or-later
// Shared by pdf.c (the file) and pdf_content.c (each page's drawing).
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "page.h"

typedef struct {
    unsigned char *data;
    size_t size, cap;
    bool ok;  // False once memory ran out: what's in it isn't whole.
} Buf;

void bufAdd(Buf *b, const void *data, size_t size);
void bufPrintf(Buf *b, const char *format, ...) __attribute__((format(printf, 2, 3)));

// The embedded font's glyphs the pages use, and the character each one stands for (for copying the text).
typedef struct {
    bool *used;
    uint32_t *chars;
    int count;
} PdfGlyphs;

// The brushes' inks (pdf_content.c's stroke; /ca for fills, /CA for lines of one width): /B1 a marker's, /B2 a
// pencil's (its grain as its mean coverage), /S1 to /S4 a soft brush's four rings, outside in, that pile up to its
// edge's smoothstep (brush.c's brushSoft).
#define PDF_BRUSH_STATES                                                                   \
    "/B1 << /ca 0.75 /CA 0.75 >> /B2 << /ca 0.72 /CA 0.72 >> /S1 << /ca 0.04 /CA 0.04 >> " \
    "/S2 << /ca 0.22 /CA 0.22 >> /S3 << /ca 0.65 /CA 0.65 >> /S4 << /ca 0.83 /CA 0.83 >>"

// The page's drawing, in PDF operators.
// Layers under opacity are form XObjects /X<index>, drawn with ExtGState /L<index> (pdf.c makes both).
void pdfPageContent(Buf *b, PdfGlyphs *glyphs, const Page *page);
// True if the layer at index is drawn as such a group.
bool pdfLayerFaded(const Page *page, int index);
// The layer's items alone: a group's drawing.
void pdfLayerContent(Buf *b, PdfGlyphs *glyphs, const Page *page, int index);
