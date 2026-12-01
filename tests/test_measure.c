// SPDX-License-Identifier: AGPL-3.0-or-later
// The test copy's measurements: off by default, numbers only, and right.
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "cutdisk.h"
#include "fileio.h"
#include "measure.h"

#define FOLDER TMP_ROOT "/measure"
#define RESULTS FOLDER "/measure-results-01.txt"
#define SECOND FOLDER "/measure-results-02.txt"

void testMeasure(void)
{
    MeasureFrame f = {512, 1, 1080, 16000, 3000, 2, 1, 12, 12288};
    cutClean(FOLDER);
    measureStart(FOLDER);
    measureFrame(&f);
    measureSync(5);
    measureWrite();
    CHECK(!measureOn() && !fileExists(RESULTS));
    fileReplace(FOLDER "/" MEASURE_SWITCH, "1", 1);
    measureStart(FOLDER);
    CHECK(measureOn());
    measureFrame(&f);
    f.between_us = 22000, f.work_us = 17000, f.tiles_kept = 20;
    measureFrame(&f);
    f.doing = 2;
    for (int i = 0; i < 60; i++) {  // More kinds of frame than are kept: the rest are left out.
        f.strokes = i * 100;
        measureFrame(&f);
    }
    measureSync(2000);
    measureSync(120000);
    measureCommit(9000);
    measureWrite();
    size_t size = 0;
    char *text = fileRead(RESULTS, 1 << 16, &size);
    CHECK(text && !strncmp(text, "1 5 1 1080 2 19000 22000 1 1 10000 17000 1 4 1 20 12288\n", 56));
    CHECK(text && strstr(text, "\n2 2 61000 120000 1 1\n3 1 9000 9000 0 0\n"));
    CHECK(text && strspn(text, "0123456789 \n") == size);
    free(text);
    f.strokes = 100, f.between_us = 900000;
    measureFrame(&f);  // Right after writing: not counted.
    measureWrite();
    text = fileRead(RESULTS, 1 << 16, &size);
    CHECK(text && !strstr(text, "900000"));
    free(text);
    measureStart(FOLDER);
    measureWrite();
    CHECK(fileExists(RESULTS) && fileExists(SECOND));  // A run never writes over another.
    cutClean(FOLDER);
    measureStart(FOLDER);
    CHECK(!measureOn());
}
