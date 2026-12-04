// SPDX-License-Identifier: AGPL-3.0-or-later
// A minimal check macro shared by the host test files.
#pragma once

#include <stdbool.h>
#include <stdio.h>

extern int g_failures;
extern int g_checks;

#define CHECK(cond)                                                                  \
    do {                                                                             \
        g_checks++;                                                                  \
        if (!(cond)) {                                                               \
            g_failures++;                                                            \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
        }                                                                            \
    } while (0)

#define TMP_ROOT "/tmp/kaicanvas_test"

void testInk(void);
void testText(void);
void testPdf(void);
void testShape(void);
void testColor(void);
void testPaper(void);
void testGuides(void);
void testCut(void);
void testPixel(void);
void testLasso(void);
void testPageSize(void);
void testMenus(void);
void testSymmetry(void);
void testLayers(void);
void testBrush(void);
void testUpdate(void);
void testExport(void);
void testCompat(void);
void testStroke(void);
void testPage(void);
void testViews(void);
void testInput(void);
void testTrace(void);
void testRender(void);
void testTiles(void);
void testStore(void);
void testStoreHostile(void);
void testLibrary(void);
void testSaver(void);
void testFiles(void);
void testPowerCuts(void);
void testApp(void);
void testMeasure(void);
void testMouse(void);
void testPacing(void);
