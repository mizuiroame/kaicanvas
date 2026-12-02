// SPDX-License-Identifier: AGPL-3.0-or-later
// Pages as a vector PDF: the paper and its lines, strokes as curves (the
// marker multiplied with what's under it), texts in the embedded Noto Sans
// (only its glyphs used; its license goes in the font's name table) and the
// console's fonts' glyphs as outlines. Written safely, as fileio.h does.
#pragma once

#include <stdbool.h>

#include "page.h"

typedef struct PdfDoc PdfDoc;

// A PDF to be written at path, with a title (UTF-8; may be NULL). NULL if it can't be begun.
PdfDoc *pdfBegin(const char *path, const char *title);
bool pdfAddPage(PdfDoc *d, const Page *page);
// Puts the PDF in place; false (and nothing there) if anything failed or there's no page. Frees d.
bool pdfEnd(PdfDoc *d);
void pdfAbort(PdfDoc *d);
