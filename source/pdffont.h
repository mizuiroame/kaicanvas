// SPDX-License-Identifier: AGPL-3.0-or-later
// The part of a TrueType font a PDF needs: only the glyphs it uses keep their
// outlines (and those their composites are made of); the others are empty, so
// glyph numbers stay the same. The name table (with the font's license) stays.
#pragma once

#include <stdbool.h>
#include <stddef.h>

// The length of a font we trust (ours, embedded): where its last table ends. 0 if it isn't one.
size_t pdfFontLength(const unsigned char *ttf);
// The font's glyph count (0 if it isn't a TrueType font with outlines that can be read).
int pdfFontGlyphs(const unsigned char *ttf, size_t size);
// The subset's bytes (free them), or NULL. used has pdfFontGlyphs entries; composites' parts are added to it.
unsigned char *pdfFontSubset(const unsigned char *ttf, size_t size, bool *used, size_t *out_size);
