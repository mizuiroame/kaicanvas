// SPDX-License-Identifier: AGPL-3.0-or-later
// Power cuts: a drawing session is recorded operation by operation, and the
// card as a cut would leave it, at every one of them and in several ways, is
// opened again. The notebook must be whole, and must be what it was after some
// step between the last one confirmed (its commit returned) and the last one begun.
#include <stdlib.h>
#include <string.h>

#include "cutdisk.h"
#include "fileio.h"
#include "helpers.h"
#include "library.h"

#define FOLDER TMP_ROOT "/cuts"
#define AFTER TMP_ROOT "/cuts_after"
#define NAME "nb-0000CAFE"
#define STEPS_MAX 200
#define SEEDS 2  // Of the random variants.

typedef struct {
    int begun_at, confirmed_at;  // In recorded operations.
    uint64_t digest;             // The page after it.
} Step;

static Step g_steps[STEPS_MAX];
static int g_step_count;

typedef struct {
    Store *store;
    Page page;
    int64_t next_item, next_op;
} Session;

static void randomChange(Session *s)
{
    int what = rand() % 10;
    InkBox box;
    if (what >= 8 && pageCanRedo(&s->page)) {
        CHECK(storeRedo(s->store, 1, s->page.ops[s->page.op_position].id) && pageRedo(&s->page, &box));
    } else if (what >= 6 && pageCanUndo(&s->page)) {
        CHECK(storeUndo(s->store, 1, s->page.ops[s->page.op_position - 1].id) && pageUndo(&s->page, &box));
    } else if (what >= 5 && s->page.item_count > 2 && pageShows(&s->page.items[1])) {
        int64_t id = s->page.items[1].id;
        CHECK(storeErase(s->store, 1, &id, 1, s->next_op) && pageErase(&s->page, &id, 1, s->next_op));
        s->next_op++;
    } else {
        InkItem item = strokeItem(s->next_item++, 10 + rand() % 120);
        CHECK(storeAdd(s->store, 1, &item, s->next_op) && pageAdd(&s->page, item, s->next_op));
        s->next_op++;
    }
}

// One commit with a few changes, as the saver makes them.
static void step(Session *s, int changes)
{
    Step *k = &g_steps[g_step_count++];
    k->begun_at = cutCount();
    CHECK(storeBegin(s->store));
    for (int i = 0; i < changes; i++)
        randomChange(s);
    CHECK(storeCommit(s->store));
    k->confirmed_at = cutCount();
    k->digest = pageDigest(&s->page);
}

static void record(int steps)
{
    StoreError error;
    Session s = {.next_item = 1, .next_op = 1};
    char path[LIBRARY_PATH_MAX];
    libraryMakeFolders(FOLDER);
    cutRecord(FOLDER);
    g_step_count = 0;
    libraryPath(FOLDER, NAME, path, sizeof(path));
    s.store = storeCreate(path, "Cuts", SIZE_SCREEN, PAPER_PLAIN, 1, &error);
    CHECK(s.store && storeLoadPage(s.store, 1, &s.page));
    g_steps[g_step_count++] = (Step){0, cutCount(), pageDigest(&s.page)};
    for (int i = 0; i < steps; i++) {
        step(&s, 1 + rand() % 3);
        if (i == steps / 2) {  // Closed and opened again in the middle, with a backup made.
            storeClose(s.store);
            s.store = storeOpen(path, true, &error);
            CHECK(s.store && libraryBackupIfDue(s.store, FOLDER, NAME, 1000000));
        }
    }
    storeClose(s.store);
    cutStop();
    pageFree(&s.page);
}

// The steps that a cut before operation n may show: the last confirmed one, to the last begun.
static void allowed(int n, int *first, int *last)
{
    *first = *last = -1;
    for (int i = 0; i < g_step_count; i++) {
        if (g_steps[i].confirmed_at <= n)
            *first = i;
        if (g_steps[i].begun_at < n || i == 0)
            *last = i;
    }
}

static bool isAllowed(uint64_t digest, int first, int last)
{
    for (int i = first < 0 ? 0 : first; i <= last; i++)
        if (g_steps[i].digest == digest)
            return true;
    return false;
}

// Opens the notebook as the app would. Empty (not made yet) only before its creation was confirmed.
static bool survives(int n)
{
    int first, last;
    char path[LIBRARY_PATH_MAX];
    StoreError error;
    Page page;
    allowed(n, &first, &last);
    libraryPath(AFTER, NAME, path, sizeof(path));
    libraryRecover(AFTER);
    Store *s = storeOpen(path, true, &error);
    if (!s)
        return first < 0 && (error == STORE_MISSING || error == STORE_FOREIGN);
    bool ok = storeLoadPage(s, 1, &page);
    if (ok) {
        ok = isAllowed(pageDigest(&page), first, last);
        InkItem item = strokeItem(100000, 5);  // And it can be drawn on.
        ok = ok && storeBegin(s) && storeAdd(s, 1, &item, 100000) && storeCommit(s);
        inkItemFree(&item);
        pageFree(&page);
    } else {
        ok = first < 0;
    }
    storeClose(s);
    return ok;
}

static int g_cuts, g_bad;

static void cutAt(int n, CutVariant variant, unsigned seed)
{
    cutReplay(n, variant, seed, AFTER);
    g_cuts++;
    if (survives(n))
        return;
    if (g_bad++ < 5)
        printf("cut: at operation %d of %d, variant %d, seed %u: not what it should be\n", n, cutCount(), (int)variant,
               seed);
}

static void everyCut(void)
{
    for (int n = 0; n <= cutCount(); n++)
        for (int v = 0; v < CUT_VARIANTS; v++)
            for (unsigned seed = 0; seed < (v == CUT_RANDOM || v == CUT_NEW_LOST ? SEEDS : 1); seed++)
                cutAt(n, (CutVariant)v, seed * 1000 + (unsigned)n);
}

// The test must be able to fail: with a card that loses what it said it flushed, it has to notice.
static void wouldNotice(void)
{
    int bad = 0;
    for (int n = cutCount() / 2; n < cutCount() && bad == 0; n++) {
        cutReplay(n - 40, CUT_ALL, 0, AFTER);
        bad += !survives(n);
    }
    CHECK(bad > 0);
}

// A card that fills up at any byte while a step is saved: the step fails, and the last confirmed one is there.
static void fullAtAnyMoment(void)
{
    StoreError error;
    for (long room = 0; room < 30000; room += 700) {
        Session s = {.next_item = 1, .next_op = 1};
        char path[LIBRARY_PATH_MAX];
        cutClean(FOLDER);
        libraryMakeFolders(FOLDER);
        libraryPath(FOLDER, NAME, path, sizeof(path));
        s.store = storeCreate(path, "Full", SIZE_SCREEN, PAPER_PLAIN, 1, &error);
        CHECK(s.store && storeLoadPage(s.store, 1, &s.page));
        uint64_t saved = pageDigest(&s.page);
        cutFullAfter(room);
        bool failed = false;
        for (int i = 1; i <= 8 && !failed; i++) {
            InkItem item = strokeItem(i, 200);
            failed = !(storeBegin(s.store) && storeAdd(s.store, 1, &item, i) && storeCommit(s.store));
            if (failed) {
                storeRollback(s.store);
                inkItemFree(&item);
            } else {
                CHECK(pageAdd(&s.page, item, i));
                saved = pageDigest(&s.page);
            }
        }
        cutFullAfter(-1);
        storeClose(s.store);
        Page again;
        s.store = storeOpen(path, true, &error);
        CHECK(s.store && storeLoadPage(s.store, 1, &again) && pageDigest(&again) == saved);
        if (s.store)
            pageFree(&again);
        storeClose(s.store);
        pageFree(&s.page);
    }
}

void testPowerCuts(void)
{
    cutClean(FOLDER);
    srand(99);
    record(30);
    everyCut();
    CHECK(g_bad == 0);
    wouldNotice();
    printf("cuts: %d recorded operations, %d cuts opened again, %d bad\n", cutCount(), g_cuts, g_bad);
    cutForget();
    fullAtAnyMoment();
}
