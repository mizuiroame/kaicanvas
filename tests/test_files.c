// SPDX-License-Identifier: AGPL-3.0-or-later
// Small files: replaced, recovered and copied, also through a power cut or a full card.
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "cutdisk.h"
#include "fileio.h"

#define FOLDER TMP_ROOT "/files"
#define AFTER TMP_ROOT "/files_after"
#define PATH FOLDER "/settings.txt"
#define MARKER "# end\n"

static bool holds(const char *path, const char *text)
{
    size_t size = 0;
    char *data = fileRead(path, 1 << 20, &size);
    bool same = data && size == strlen(text) && !memcmp(data, text, size);
    free(data);
    return same;
}

static void replaceAndRecover(void)
{
    cutClean(FOLDER);
    CHECK(fileReplace(PATH, "one\n" MARKER, 10) && holds(PATH, "one\n" MARKER));
    CHECK(fileReplace(PATH, "two\n" MARKER, 10) && holds(PATH, "two\n" MARKER) && !fileExists(PATH ".part"));
    CHECK(fileCopy(PATH, PATH ".part"));
    CHECK(fileRecover(PATH, MARKER) && !fileExists(PATH ".part"));  // Not needed: gone.
    CHECK(fileCopy(PATH, PATH ".part") && fileRemove(PATH));
    CHECK(fileRecover(PATH, MARKER) && holds(PATH, "two\n" MARKER));
    CHECK(fileReplace(PATH ".part", "half", 4) && fileRemove(PATH));
    CHECK(!fileRecover(PATH, MARKER) && !fileExists(PATH));  // Not whole: not trusted.
    CHECK(!fileRecover(FOLDER "/nothing", MARKER));
    CHECK(!fileReplace(FOLDER "/no/folder", "x", 1));
    CHECK(!fileCopy(FOLDER "/nothing", PATH) && fileRemove(FOLDER "/nothing"));
    size_t size;
    CHECK(fileReplace(PATH, "0123456789", 10) && fileRead(PATH, 9, &size) == NULL && fileRead("/nope", 9, &size) == NULL);
}

static void fullCard(void)
{
    cutClean(FOLDER);
    fileReplace(PATH, "old\n" MARKER, 10);
    for (long room = 0; room < 10; room++) {
        cutFullAfter(room);
        CHECK(!fileReplace(PATH, "new\n" MARKER, 10));
        cutFullAfter(-1);
        CHECK(holds(PATH, "old\n" MARKER) && !fileExists(PATH ".part"));
    }
    cutFailSync(true);
    CHECK(!fileReplace(PATH, "new\n" MARKER, 10) && !fileCopy(PATH, PATH "2"));
    cutFailSync(false);
    CHECK(holds(PATH, "old\n" MARKER));
}

// A cut at any moment leaves the old file or the new one; never neither.
static void cutsWhileReplacing(void)
{
    cutClean(FOLDER);
    cutRecord(FOLDER);
    fileReplace(PATH, "one\n" MARKER, 10);
    int first = cutCount();
    fileReplace(PATH, "two\n" MARKER, 10);
    cutStop();
    for (int n = first; n <= cutCount(); n++) {
        for (int v = 0; v < CUT_VARIANTS; v++) {
            cutReplay(n, (CutVariant)v, (unsigned)n, AFTER);
            CHECK(fileRecover(AFTER "/settings.txt", MARKER));
            CHECK(holds(AFTER "/settings.txt", "one\n" MARKER) || holds(AFTER "/settings.txt", "two\n" MARKER));
        }
    }
    cutForget();
}

void testFiles(void)
{
    replaceAndRecover();
    fullCard();
    cutsWhileReplacing();
}
