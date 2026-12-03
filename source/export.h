// SPDX-License-Identifier: AGPL-3.0-or-later
// A page as a picture: drawn by the CPU (inkcpu.c, the same ink as on the
// screen) and written as a PNG into the "exports" folder beside the
// notebooks'. Runs on the saver's thread; pure enough to test on the PC.
#pragma once

#include <stdbool.h>
#include <stddef.h>

#include "page.h"

#define EXPORT_SCALE 2.0f          // Pixels per point: a 16:9 page is 1920 x 1080, an A4 one 1191 x 1684.
#define EXPORT_SIDE_MAX 2048       // No side of a picture is longer (about 32 MB while it is made).
#define EXPORT_NAME_MAX 96         // A picture's file name.
#define EXPORT_FOLDER "exports"

// The pictures' folder for the notebooks' ("<config>/notebooks" -> "<config>/exports"). False if it doesn't fit.
bool exportFolder(const char *notebooks, char *out, size_t size);
// A plain (ASCII) file name no file in folder has: "Waves p3.png", "Waves p3 (2).png", or with
// fallback ("nb-0A1B2C3D") when the title has nothing plain. False if there's none.
bool exportName(const char *folder, const char *title, const char *fallback, int page_number, char *out,
                size_t size);
// The same for a PDF: "Waves p3.pdf", or "Waves.pdf" for the whole notebook (page_number 0).
bool exportPdfName(const char *folder, const char *title, const char *fallback, int page_number, char *out,
                   size_t size);
// The page's size in pixels at EXPORT_SCALE, both sides at most EXPORT_SIDE_MAX.
void exportSize(const Page *page, int *w, int *h);
// The PNG's bytes (free them), or NULL if there's no memory.
unsigned char *exportPng(const Page *page, size_t *size);
// The page, written as a PNG at path (safely: see fileio.h). False if it couldn't be.
bool exportPage(const Page *page, const char *path);
// Pixel art: the page's cells at 1 pixel each, without the grid (false if it isn't a pixel paper).
unsigned char *exportPixelsPng(const Page *page, size_t *size);
bool exportPixels(const Page *page, const char *path);
// As exportName, "Title p2 pixels.png".
bool exportPixelName(const char *folder, const char *title, const char *fallback, int page_number,
                     char *out, size_t size);
