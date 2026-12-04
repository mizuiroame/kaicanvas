// SPDX-License-Identifier: AGPL-3.0-or-later
// The host tests: every group, or only the ones named as arguments.
#include <string.h>
#include <sys/stat.h>

#include "check.h"
#include "font_regular_ttf.h"
#include "inktext.h"

int g_failures;
int g_checks;

static const struct {
    const char *name;
    void (*run)(void);
} GROUPS[] = {
    {"ink", testInk},           {"stroke", testStroke},   {"page", testPage},       {"views", testViews},
    {"input", testInput},       {"trace", testTrace},     {"render", testRender},   {"tiles", testTiles},
    {"files", testFiles},       {"store", testStore},     {"hostile", testStoreHostile},
    {"library", testLibrary},   {"saver", testSaver},     {"cuts", testPowerCuts},  {"app", testApp},
    {"measure", testMeasure},
    {"mouse", testMouse},
    {"pacing", testPacing},
    {"update", testUpdate},
    {"export", testExport},
    {"compat", testCompat},
    {"text", testText},
    {"pdf", testPdf},
    {"shape", testShape},
    {"color", testColor},
    {"paper", testPaper},
    {"guides", testGuides},
    {"cut", testCut},
    {"pixel", testPixel},
    {"symmetry", testSymmetry},
    {"layers", testLayers},
    {"brush", testBrush},
    {"lasso", testLasso},
    {"pagesize", testPageSize},
    {"menus", testMenus},
};

static bool wanted(int argc, char **argv, const char *name)
{
    for (int i = 1; i < argc; i++)
        if (!strcmp(argv[i], name))
            return true;
    return argc < 2;
}

int main(int argc, char **argv)
{
    mkdir(TMP_ROOT, 0777);
    if (!inkTextInit(font_regular_ttf))  // As fontInit does on the console.
        g_failures++;
    for (size_t i = 0; i < sizeof(GROUPS) / sizeof(GROUPS[0]); i++) {
        if (!wanted(argc, argv, GROUPS[i].name))
            continue;
        int checks = g_checks, failures = g_failures;
        GROUPS[i].run();
        printf("%-8s %7d checks, %d failed\n", GROUPS[i].name, g_checks - checks, g_failures - failures);
        fflush(stdout);
    }
    printf("%d checks, %d failed\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
