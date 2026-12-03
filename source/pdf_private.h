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

// The page's drawing, in PDF operators.
// Layers under opacity are form XObjects /X<index>, drawn with ExtGState /L<index> (pdf.c makes both).
void pdfPageContent(Buf *b, PdfGlyphs *glyphs, const Page *page);
// True if the layer at index is drawn as such a group.
bool pdfLayerFaded(const Page *page, int index);
// The layer's items alone: a group's drawing.
void pdfLayerContent(Buf *b, PdfGlyphs *glyphs, const Page *page, int index);
