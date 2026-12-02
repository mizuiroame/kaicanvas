// SPDX-License-Identifier: AGPL-3.0-or-later
// Made fixtures/nb-456723C6.kcv: run on the v0.1.1 tag's sources (store, saver and their files),
//   gen_fixture <folder>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "helpers.h"
#include "saver.h"
#include "store.h"

int g_failures, g_checks;

static bool waitFor(SaverResultKind kind, SaverResult *out)
{
    for (int i = 0; i < 20000; i++) {
        while (saverPoll(out)) {
            if (out->kind == kind)
                return true;
            saverResultFree(out);
        }
        struct timespec t = {0, 2000000};
        nanosleep(&t, NULL);
    }
    return false;
}

int main(int argc, char **argv)
{
    const char *folder = argv[1];
    SaverResult r;
    if (!saverStart(folder))
        return 1;
    saverCreate("Física: ondas 波", SIZE_A4, PAPER_GRID, 1796083200);
    if (!waitFor(SAVER_OPENED, &r) || r.error != STORE_OK)
        return 2;
    char name[64];
    snprintf(name, sizeof(name), "%s", r.name);
    saverResultFree(&r);
    for (int i = 1; i <= 30; i++) {
        InkItem item = strokeItem(i, 25 + i);
        saverAdd(1, &item, i, 1796083300 + i);
        inkItemFree(&item);
    }
    const int64_t gone[3] = {4, 5, 6};
    saverErase(1, gone, 3, 31, 1796083400);
    saverUndo(1, 31, 1796083401);
    saverRedo(1, 31, 1796083402);
    const int64_t more[1] = {9};
    saverErase(1, more, 1, 32, 1796083403);
    saverUndo(1, 32, 1796083404);
    saverAddPage(2, 1, INK_PT(960), INK_PT(540), PAPER_DOTS, 1796083500);
    for (int i = 40; i < 52; i++) {
        InkItem item = strokeItem(i, 40);
        saverAdd(2, &item, 100 + i, 1796083600 + i);
        inkItemFree(&item);
    }
    saverSetPaper(1, PAPER_RULED, 1796083700);
    saverSetLastPage(2);
    saverClose();
    waitFor(SAVER_CLOSED, &r);
    saverStop();
    char path[600];
    snprintf(path, sizeof(path), "%s/%s.kcv", folder, name);
    StoreError e;
    Store *s = storeOpen(path, true, &e);
    NotebookInfo info;
    if (!s || !storeLoadInfo(s, &info))
        return 3;
    printf("name %s pages %d title %s last %lld\n", name, info.page_count, info.title, (long long)info.last_page);
    for (int i = 0; i < info.page_count; i++) {
        Page p;
        storeLoadPage(s, info.pages[i].id, &p);
        printf("page %lld items %d shown %d ops %d position %d digest %llu\n", (long long)p.id, p.item_count,
               pageShown(&p), p.op_count, p.op_position, (unsigned long long)pageDigest(&p));
        pageFree(&p);
    }
    notebookInfoFree(&info);
    storeClose(s);
    return 0;
}
