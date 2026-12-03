// SPDX-License-Identifier: AGPL-3.0-or-later
#include "export.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <zlib.h>

#include "fileio.h"
#include "inkcpu.h"
#include "pixel.h"
#include "plainname.h"

#define TITLE_PLAIN_MAX 48  // Of a picture's name, the title's part.
#define COPIES_MAX 999      // "Waves p3 (999).png" at most.

bool exportFolder(const char *notebooks, char *out, size_t size)
{
    const char *slash = strrchr(notebooks, '/');
    int keep = slash ? (int)(slash - notebooks) : 0;
    int n = slash ? snprintf(out, size, "%.*s/%s", keep, notebooks, EXPORT_FOLDER)
                  : snprintf(out, size, "%s", EXPORT_FOLDER);
    return n > 0 && (size_t)n < size;
}

// A file name in folder no file has: the plain title, " p<page>" (if page_number), the extension.
static bool freeName(const char *folder, const char *title, const char *fallback, int page_number, const char *tag,
                     const char *ext, char *out, size_t size)
{
    char plain[TITLE_PLAIN_MAX], page[16] = "";
    plainName(title ? title : "", fallback, plain, sizeof(plain));
    size_t n = strlen(plain);
    while (n > 0 && (plain[n - 1] == '_' || plain[n - 1] == ' '))  // "Física 波": "Fisica", not "Fisica _".
        plain[--n] = '\0';
    if (n == 0)
        snprintf(plain, sizeof(plain), "%s", fallback);
    if (page_number > 0)
        snprintf(page, sizeof(page), " p%d", page_number);
    for (int copy = 1; copy <= COPIES_MAX; copy++) {
        char name[EXPORT_NAME_MAX], number[16] = "";
        if (copy > 1)
            snprintf(number, sizeof(number), " (%d)", copy);
        snprintf(name, sizeof(name), "%s%s%s%s.%s", plain, page, tag, number, ext);
        int n = snprintf(out, size, "%s/%s", folder, name);
        if (n <= 0 || (size_t)n >= size)
            return false;
        if (!fileExists(out))
            return true;
    }
    return false;
}

bool exportName(const char *folder, const char *title, const char *fallback, int page_number, char *out,
                size_t size)
{
    return freeName(folder, title, fallback, page_number, "", "png", out, size);
}

bool exportPdfName(const char *folder, const char *title, const char *fallback, int page_number, char *out,
                   size_t size)
{
    return freeName(folder, title, fallback, page_number, "", "pdf", out, size);
}

bool exportPixelName(const char *folder, const char *title, const char *fallback, int page_number, char *out,
                     size_t size)
{
    return freeName(folder, title, fallback, page_number, " pixels", "png", out, size);
}

void exportSize(const Page *page, int *w, int *h)
{
    float scale = EXPORT_SCALE / INK_PT(1);
    float longest = (float)(page->w > page->h ? page->w : page->h) * scale;
    if (longest > EXPORT_SIDE_MAX)
        scale *= EXPORT_SIDE_MAX / longest;
    *w = (int)((float)page->w * scale + 0.5f);
    *h = (int)((float)page->h * scale + 0.5f);
    *w = *w < 1 ? 1 : *w > EXPORT_SIDE_MAX ? EXPORT_SIDE_MAX : *w;
    *h = *h < 1 ? 1 : *h > EXPORT_SIDE_MAX ? EXPORT_SIDE_MAX : *h;
}

static void put32(unsigned char *p, uint32_t v)
{
    p[0] = (unsigned char)(v >> 24);
    p[1] = (unsigned char)(v >> 16);
    p[2] = (unsigned char)(v >> 8);
    p[3] = (unsigned char)v;
}

// A chunk at out: its length, type, data and CRC. Returns its size.
static size_t chunk(unsigned char *out, const char *type, const unsigned char *data, size_t size)
{
    put32(out, (uint32_t)size);
    memcpy(out + 4, type, 4);
    if (size)
        memmove(out + 8, data, size);
    put32(out + 8 + size, (uint32_t)crc32(0, out + 4, (uInt)(size + 4)));
    return size + 12;
}

// The page's rows as PNG wants them before compressing: a filter byte (0, none) and RGB.
static unsigned char *drawRows(const Page *page, int w, int h, float scale, size_t *size)
{
    size_t count = (size_t)w * (size_t)h, row = 1 + (size_t)w * 3;
    uint32_t *pixels = malloc(count * sizeof(*pixels));
    uint8_t *mask = calloc(count, 1);
    unsigned char *rows = pixels && mask ? malloc(row * (size_t)h) : NULL;
    if (rows) {
        InkTarget target = {pixels, w, h, w, mask};
        inkCpuPage(&target, (InkView){0, 0, scale}, page);
        for (int y = 0; y < h; y++) {
            unsigned char *r = rows + row * (size_t)y;
            r[0] = 0;
            for (int x = 0; x < w; x++) {
                uint32_t p = pixels[(size_t)y * (size_t)w + (size_t)x];
                r[1 + x * 3] = (unsigned char)p;
                r[2 + x * 3] = (unsigned char)(p >> 8);
                r[3 + x * 3] = (unsigned char)(p >> 16);
            }
        }
        *size = row * (size_t)h;
    }
    free(pixels);
    free(mask);
    return rows;
}

static unsigned char *pngOf(const Page *page, int w, int h, float scale, size_t *size)
{
    static const unsigned char SIGNATURE[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    size_t raw_size = 0;
    unsigned char *raw = drawRows(page, w, h, scale, &raw_size);
    uLongf packed = raw ? compressBound((uLong)raw_size) : 0;
    unsigned char *png = raw ? malloc(sizeof(SIGNATURE) + 25 + 12 + packed + 12) : NULL;
    if (!png) {
        free(raw);
        return NULL;
    }
    unsigned char *idat = png + sizeof(SIGNATURE) + 25 + 8;  // Compressed right where IDAT's data goes.
    bool ok = compress2(idat, &packed, raw, (uLong)raw_size, 6) == Z_OK;
    free(raw);
    if (!ok) {
        free(png);
        return NULL;
    }
    unsigned char header[13] = {0};
    put32(header, (uint32_t)w);
    put32(header + 4, (uint32_t)h);
    header[8] = 8;  // 8 bits per channel,
    header[9] = 2;  // RGB.
    size_t n = sizeof(SIGNATURE);
    memcpy(png, SIGNATURE, n);
    n += chunk(png + n, "IHDR", header, sizeof(header));
    n += chunk(png + n, "IDAT", idat, packed);
    n += chunk(png + n, "IEND", NULL, 0);
    *size = n;
    return png;
}

unsigned char *exportPng(const Page *page, size_t *size)
{
    int w, h;
    exportSize(page, &w, &h);
    return pngOf(page, w, h, (float)w / (float)page->w, size);
}

unsigned char *exportPixelsPng(const Page *page, size_t *size)
{
    int side = pixelSide(page);
    if (!side || pixelRows(page) < 1)
        return NULL;
    Page bare = *page;
    bare.guides_hidden = true;
    return pngOf(&bare, pixelAcross(page->paper), pixelRows(page), 1.0f / (float)side, size);
}

bool exportPixels(const Page *page, const char *path)
{
    size_t size = 0;
    unsigned char *png = exportPixelsPng(page, &size);
    bool ok = png && fileReplace(path, png, size);
    free(png);
    return ok;
}

bool exportPage(const Page *page, const char *path)
{
    size_t size = 0;
    unsigned char *png = exportPng(page, &size);
    bool ok = png && fileReplace(path, png, size);
    free(png);
    return ok;
}
