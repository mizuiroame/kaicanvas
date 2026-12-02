// SPDX-License-Identifier: AGPL-3.0-or-later
// Pages as pictures (export.c): the PNG is the same picture the CPU draws, its
// file has a plain name that no other picture has, and the saver makes them
// from the open notebook after the changes before.
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "cutdisk.h"
#include "export.h"
#include "fileio.h"
#include "helpers.h"
#include "inkcpu.h"
#include "plainname.h"
#include "saver.h"
#include "stb_image.h"

#define FOLDER TMP_ROOT "/export"
#define NOTEBOOKS FOLDER "/notebooks"
#define PICTURES FOLDER "/exports"

static void folders(void)
{
    char out[64];
    CHECK(exportFolder("sdmc:/switch/kaicanvas/config/notebooks", out, sizeof(out)) &&
          !strcmp(out, "sdmc:/switch/kaicanvas/config/exports"));
    CHECK(exportFolder("notebooks", out, sizeof(out)) && !strcmp(out, "exports"));
    CHECK(!exportFolder("sdmc:/a/very/long/folder/name/that/does/not/fit/notebooks", out, 20));
}

static const char *fileName(const char *path)
{
    return strrchr(path, '/') + 1;
}

static void names(void)
{
    char path[256];
    cutClean(PICTURES);
    mkdir(PICTURES, 0777);
    CHECK(exportName(PICTURES, "Waves", "nb-1", 3, path, sizeof(path)) && !strcmp(fileName(path), "Waves p3.png"));
    CHECK(fileReplace(path, "x", 1));
    CHECK(exportName(PICTURES, "Waves", "nb-1", 3, path, sizeof(path)) && !strcmp(fileName(path), "Waves p3 (2).png"));
    CHECK(exportName(PICTURES, "Física: ondas", "nb-1", 1, path, sizeof(path)) && plainNameIs(fileName(path)) &&
          !strcmp(fileName(path), "Fisica_ ondas p1.png"));
    CHECK(exportName(PICTURES, "Ondas 波", "nb-1", 2, path, sizeof(path)) && !strcmp(fileName(path), "Ondas p2.png"));
    CHECK(exportName(PICTURES, "架空のノート", "nb-0A1B2C3D", 12, path, sizeof(path)) &&
          !strcmp(fileName(path), "nb-0A1B2C3D p12.png"));
    CHECK(exportName(PICTURES, "../../etc/x", "nb-1", 1, path, sizeof(path)) && !strchr(fileName(path), '/') &&
          !strncmp(path, PICTURES "/", sizeof(PICTURES)));
    CHECK(!exportName(PICTURES, "Waves", "nb-1", 3, path, 16));
}

static void sizes(void)
{
    Page p;
    pageInit(&p);
    int w, h;
    pageDimensions(SIZE_SCREEN, &p.w, &p.h);
    exportSize(&p, &w, &h);
    CHECK(w == 1920 && h == 1080);
    pageDimensions(SIZE_A4, &p.w, &p.h);
    exportSize(&p, &w, &h);
    CHECK(w == 1191 && h == 1684);
    p.w = PAGE_SIZE_MAX * 2, p.h = PAGE_SIZE_MIN;
    exportSize(&p, &w, &h);
    CHECK(w == EXPORT_SIDE_MAX && h >= 1 && h < 100);
}

// The PNG, read back, is the CPU's picture of the page, pixel for pixel.
static void sameAsDrawn(void)
{
    Page p;
    pageInit(&p);
    pageDimensions(SIZE_A4, &p.w, &p.h);
    p.paper = PAPER_GRID;
    for (int i = 1; i <= 40; i++)
        CHECK(pageAdd(&p, strokeItem(i, 40), i));
    size_t size = 0;
    unsigned char *png = exportPng(&p, &size);
    int w = 0, h = 0, channels = 0;
    unsigned char *read = png ? stbi_load_from_memory(png, (int)size, &w, &h, &channels, 3) : NULL;
    int ew, eh;
    exportSize(&p, &ew, &eh);
    CHECK(read && w == ew && h == eh && channels == 3);
    uint32_t *pixels = malloc((size_t)ew * eh * sizeof(*pixels));
    uint8_t *mask = calloc((size_t)ew * eh, 1);
    InkTarget target = {pixels, ew, eh, ew, mask};
    inkCpuPage(&target, (InkView){0, 0, (float)ew / (float)p.w}, &p);
    size_t differ = 0, inked = 0;
    for (size_t i = 0; read && i < (size_t)ew * eh; i++) {
        uint32_t want = pixels[i] & 0xFFFFFF;
        uint32_t got = read[i * 3] | (uint32_t)read[i * 3 + 1] << 8 | (uint32_t)read[i * 3 + 2] << 16;
        differ += want != got;
        inked += want != 0xFFFFFF;
    }
    CHECK(read && differ == 0 && inked > 10000);
    stbi_image_free(read);
    free(png);
    free(pixels);
    free(mask);
    pageFree(&p);
}

static void sleepMs(int ms)
{
    struct timespec t = {ms / 1000, (ms % 1000) * 1000000L};
    nanosleep(&t, NULL);
}

static bool waitFor(SaverResultKind kind, SaverResult *out)
{
    for (int i = 0; i < 2000; i++) {
        while (saverPoll(out)) {
            if (out->kind == kind)
                return true;
            saverResultFree(out);
        }
        sleepMs(5);
    }
    return false;
}

static bool decodes(const char *path)
{
    int w = 0, h = 0, channels;
    size_t size = 0;
    char *png = fileRead(path, 64 * 1024 * 1024, &size);
    unsigned char *pixels = png ? stbi_load_from_memory((unsigned char *)png, (int)size, &w, &h, &channels, 3) : NULL;
    stbi_image_free(pixels);
    free(png);
    return pixels && w == 1920 && h == 1080;
}

// From the saver: the strokes just drawn are in the picture, and a full card says so.
static void fromSaver(void)
{
    SaverResult r;
    cutClean(FOLDER);
    mkdir(FOLDER, 0777);
    CHECK(saverStart(NOTEBOOKS));
    saverCreate("Física", SIZE_SCREEN, PAPER_RULED, 50);
    CHECK(waitFor(SAVER_OPENED, &r) && r.error == STORE_OK);
    saverResultFree(&r);
    InkItem item = strokeItem(1, 30);
    CHECK(saverAdd(1, &item, 1, 100));
    inkItemFree(&item);
    CHECK(saverAddPage(2, 1, INK_PT(960), INK_PT(540), PAPER_PLAIN, 101));
    saverExport(1);  // Right after: the changes before it are saved first.
    CHECK(waitFor(SAVER_EXPORTED, &r) && r.error == STORE_OK && r.count == 1 && !strcmp(r.file, "Fisica p1.png"));
    CHECK(decodes(PICTURES "/Fisica p1.png"));
    saverExport(0);
    CHECK(waitFor(SAVER_EXPORTED, &r) && r.error == STORE_OK && r.count == 2 && !strcmp(r.file, "Fisica p1 (2).png"));
    CHECK(decodes(PICTURES "/Fisica p2.png"));
    saverExport(999);
    CHECK(waitFor(SAVER_EXPORTED, &r) && r.error == STORE_MISSING && r.count == 0);
    cutFullAfter(100);
    saverExport(0);
    CHECK(waitFor(SAVER_EXPORTED, &r) && r.error == STORE_IO && r.count == 0);
    cutFullAfter(-1);
    CHECK(!fileExists(PICTURES "/Fisica p1 (3).png") && !fileExists(PICTURES "/Fisica p1 (3).png.part"));
    saverClose();
    CHECK(waitFor(SAVER_CLOSED, &r));
    saverExport(0);  // No notebook open.
    CHECK(waitFor(SAVER_EXPORTED, &r) && r.error == STORE_MISSING && r.count == 0);
    CHECK(saverStop());
    CHECK(cutDoubleOpens() == 0);
}

void testExport(void)
{
    cutClean(FOLDER);
    mkdir(FOLDER, 0777);
    folders();
    names();
    sizes();
    sameAsDrawn();
    fromSaver();
}
