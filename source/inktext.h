// SPDX-License-Identifier: AGPL-3.0-or-later
// Texts on a page: their saved form, how their words are laid out with the
// embedded Noto Sans (and the console's fonts for what it lacks), and their
// coverage as pixels: the same for the screen (CPU and GPU), the pictures and
// the thumbnails. The fonts are set before any thread uses them, then only read.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "inkview.h"

#define INK_TEXT_FACES_MAX 8
#define INK_TEXT_ENCODED_MAX (9 + INK_TEXT_BYTES_MAX)

// The fonts: Noto Sans Regular first (its data must outlive them), then others for what it lacks.
bool inkTextInit(const unsigned char *ttf);
void inkTextAddFallback(const unsigned char *ttf);
void inkTextExit(void);
bool inkTextReady(void);

// The words as a text keeps them: whole UTF-8 characters, lines split by "\n" (a "\r" is one too), no other
// control characters, at most INK_TEXT_BYTES_MAX bytes (cut where a character begins). Returns their length.
size_t inkTextClean(const char *in, char *out, size_t size);

// The saved form of a text's place and words. Returns the bytes written (INK_TEXT_ENCODED_MAX at most), 0 if
// the item isn't a text that can be kept.
int inkTextEncode(const InkItem *item, uint8_t *out);
// Sets the item's point and words from data (free them with inkItemFree). False if it isn't a text's.
bool inkTextDecode(const uint8_t *data, int size, InkItem *item);

// The box of a text's words, as laid out (its kind, width, point and text set).
InkBox inkTextBox(const InkItem *item);
// The text's coverage as view shows it, kept where larger than the mask's (w x h); box: the pixels touched.
void inkTextMask(uint8_t *mask, int w, int h, InkView view, const InkItem *item, InkBox *box);

// Each glyph of a text in order: its font (0 Noto Sans), its index there, the character, where its baseline
// begins (units) and units per font unit. For the PDF.
typedef void (*InkGlyphFn)(void *context, int face, int glyph, uint32_t character, float x, float y, float scale);
void inkTextGlyphs(const InkItem *item, InkGlyphFn fn, void *context);
// The font data of a face (NULL if there's none).
const unsigned char *inkTextFaceData(int face);
