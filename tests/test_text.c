// SPDX-License-Identifier: AGPL-3.0-or-later
// Texts on pages and the operations that replace items (format 2): their
// saved form, their layout and pixels, the history, and notebooks of format 1
// that become 2 only when they get one.
#include <stdlib.h>
#include <string.h>

#include "cutdisk.h"
#include "helpers.h"
#include "inkcpu.h"
#include "inktext.h"
#include "sqlite3.h"
#include "store.h"

#define FOLDER TMP_ROOT "/text"
#define PATH FOLDER "/nb-0000000A.kcv"
#define W 400
#define H 200

static uint32_t g_pixels[W * H];
static uint8_t g_mask[W * H];

static void cleaned(void)
{
    char out[INK_TEXT_BYTES_MAX + 1];
    CHECK(inkTextClean("a\r\nb\rc\nd", out, sizeof(out)) == 7 && !strcmp(out, "a\nb\nc\nd"));
    CHECK(inkTextClean("x\x01y\x7F\xC2\x85z\tñ 波", out, sizeof(out)) && !strcmp(out, "xyzñ 波"));
    CHECK(inkTextClean("ok\xFF\xC0\x80\xED\xA0\x80!", out, sizeof(out)) && !strcmp(out, "ok!"));  // Not UTF-8.
    CHECK(inkTextClean(NULL, out, sizeof(out)) == 0 && inkTextClean("abc", out, 3) == 2 && !strcmp(out, "ab"));
    char longer[3000];
    memset(longer, 'a', sizeof(longer));
    memcpy(longer + INK_TEXT_BYTES_MAX - 1, "é", 2);  // Would be cut in the middle: left out whole.
    longer[2999] = 0;
    CHECK(inkTextClean(longer, out, sizeof(out)) == INK_TEXT_BYTES_MAX - 1);
}

static InkItem textItem(int64_t id, int x, int y, int size, const char *words)
{
    InkItem item = {.id = id, .kind = INK_TEXT, .color = 0x204080, .width = (uint16_t)size, .count = 1};
    item.points = malloc(sizeof(InkPoint));
    item.points[0] = (InkPoint){x, y, 0};
    item.text = strdup(words);
    item.box = inkTextBox(&item);
    return item;
}

static void savedForm(void)
{
    uint8_t data[INK_TEXT_ENCODED_MAX];
    InkItem item = textItem(1, -300, 7000, INK_PT(12), "Línea uno\nline 2 波"), back = {0};
    int size = inkTextEncode(&item, data);
    CHECK(size > 9 && inkTextDecode(data, size, &back));
    CHECK(back.count == 1 && back.points[0].x == -300 && back.points[0].y == 7000 && !strcmp(back.text, item.text));
    inkItemFree(&back);
    data[0] = 2;  // A version it doesn't know.
    CHECK(!inkTextDecode(data, size, &back) && !inkTextDecode(data, 9, &back) && !inkTextDecode(NULL, 0, &back));
    data[0] = 1;
    data[12] = 0x01;  // A control character.
    CHECK(!inkTextDecode(data, size, &back));
    data[12] = 0;     // A zero inside.
    CHECK(!inkTextDecode(data, size, &back));
    data[12] = 0xFF;  // Not UTF-8.
    CHECK(!inkTextDecode(data, size, &back));
    data[12] = 'n';
    data[4] = 0x7F;   // x far out.
    CHECK(!inkTextDecode(data, size, &back) && back.text == NULL && back.points == NULL);
    free(item.text);
    item.text = strdup("bad\x01");  // Only clean words are kept.
    CHECK(inkTextEncode(&item, data) == 0);
    item.kind = INK_PEN;
    CHECK(inkTextEncode(&item, data) == 0);
    inkItemFree(&item);
}

static void laidOut(void)
{
    InkItem one = textItem(1, 640, 640, INK_PT(20), "Hi"), two = textItem(2, 640, 640, INK_PT(20), "Hi\nHi");
    InkItem wide = textItem(3, 640, 640, INK_PT(20), "Hi there"), big = textItem(4, 640, 640, INK_PT(40), "Hi");
    InkBox a = one.box, b = two.box, c = wide.box, d = big.box;
    CHECK(a.x0 == 640 && a.y0 == 640 && a.x1 > a.x0 && a.y1 - a.y0 > INK_PT(20) && a.y1 - a.y0 < INK_PT(30));
    CHECK(b.x1 == a.x1 && abs((b.y1 - b.y0) - 2 * (a.y1 - a.y0)) <= 2 && c.x1 > a.x1);
    CHECK(abs((d.x1 - d.x0) - 2 * (a.x1 - a.x0)) <= 2 && abs((d.y1 - d.y0) - 2 * (a.y1 - a.y0)) <= 2);
    InkItem empty_line = textItem(5, 0, 0, INK_PT(20), "\n\nx");
    CHECK(empty_line.box.y1 - empty_line.box.y0 > 2 * (a.y1 - a.y0));
    int64_t ids[4];
    Page p;
    pageInit(&p);
    CHECK(pageAdd(&p, one, 1));
    CHECK(pageTouched(&p, a.x0 + 10, a.y0 + 10, a.x0 + 11, a.y0 + 11, 1, ids, 4) == 1);   // Inside its box.
    CHECK(pageTouched(&p, a.x0 - 500, a.y0 - 500, a.x1 + 500, a.y1 + 500, 1, ids, 4) == 1);  // Across it.
    CHECK(pageTouched(&p, a.x1 + 100, a.y0, a.x1 + 100, a.y1, 50, ids, 4) == 0);  // Beside it.
    pageFree(&p);
    inkItemFree(&two);
    inkItemFree(&wide);
    inkItemFree(&big);
    inkItemFree(&empty_line);
}

static void drawn(void)
{
    InkTarget t = {g_pixels, W, H, W, g_mask};
    InkView one = {0, 0, 1.0f / 64};
    Page page;
    pageInit(&page);
    page.w = W * 64, page.h = H * 64;
    InkItem item = textItem(1, INK_PT(20), INK_PT(20), INK_PT(40), "Kai\nCanvas");
    InkBox box = item.box;
    CHECK(pageAdd(&page, item, 1));
    inkCpuPage(&t, one, &page);
    int inked = 0, outside = 0, darkest = 255 * 3;
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint32_t p = g_pixels[y * W + x] & 0xFFFFFF;
            bool in = x * 64 >= box.x0 - 64 && x * 64 <= box.x1 + 64 && y * 64 >= box.y0 - 64 && y * 64 <= box.y1 + 64;
            inked += p != PAPER_COLOR;
            outside += p != PAPER_COLOR && !in;
            int sum = (int)(p & 0xFF) + (int)(p >> 8 & 0xFF) + (int)(p >> 16 & 0xFF);
            darkest = sum < darkest ? sum : darkest;
            if (sum == darkest && sum == 0x20 + 0x40 + 0x80)
                CHECK(p == 0x804020);  // Its color (0xAABBGGRR) where it covers whole.
        }
    }
    CHECK(inked > 1500 && outside == 0 && darkest == 0x20 + 0x40 + 0x80);
    for (int i = 0; i < W * H; i++)
        if (g_mask[i]) {
            CHECK(g_mask[i] == 0);  // Left clean.
            break;
        }
    pageFree(&page);
}

// --- The history ---

static InkItem penItem(int64_t id)
{
    return strokeItem(id, 5);
}

static void replaced(void)
{
    Page p;
    pageInit(&p);
    InkBox box;
    for (int i = 1; i <= 3; i++)
        CHECK(pageAdd(&p, penItem(i), i));
    const int64_t gone[2] = {1, 3}, none[1] = {7};
    InkItem add[2] = {penItem(4), textItem(5, 100, 100, INK_PT(12), "moved")};
    CHECK(!pageReplace(&p, none, 1, add, 2, 4) && p.op_count == 3);  // Nothing of it there: the items still ours.
    InkItem old[1] = {penItem(2)};
    CHECK(!pageReplace(&p, gone, 2, old, 1, 4));  // An id that isn't new.
    inkItemFree(&old[0]);
    CHECK(pageReplace(&p, gone, 2, add, 2, 4) && pageShown(&p) == 3 && p.ops[3].kind == OP_REPLACE);
    CHECK(pageFind(&p, 1)->deleted_op == 4 && pageFind(&p, 5)->deleted_op == 0 && !strcmp(pageFind(&p, 5)->text, "moved"));
    CHECK(pageUndo(&p, &box) && pageFind(&p, 1)->deleted_op == 0 && pageFind(&p, 4)->deleted_op == -4 && pageShown(&p) == 3);
    CHECK(pageRedo(&p, &box) && pageFind(&p, 3)->deleted_op == 4 && pageFind(&p, 5)->deleted_op == 0);
    CHECK(pageUndo(&p, &box) && pageAdd(&p, penItem(6), 5));  // The undone replacement's items go for good.
    CHECK(!pageFind(&p, 4) && !pageFind(&p, 5) && pageShown(&p) == 4 && p.op_count == 4);
    for (int i = 0; i < PAGE_HISTORY + 5; i++) {  // Trimmed: what it erased goes with it.
        InkItem a[1] = {penItem(100 + 2 * i)};
        int64_t prev = i == 0 ? 6 : 100 + 2 * (i - 1);
        CHECK(pageReplace(&p, &prev, 1, a, 1, 10 + i));
    }
    CHECK(p.op_count == PAGE_HISTORY && !pageFind(&p, 6) && pageShown(&p) == 4);
    pageFree(&p);
}

// --- Saved ---

static Store *fresh(void)
{
    StoreError error;
    cutClean(FOLDER);
    Store *s = storeCreate(PATH, "Texts", SIZE_SCREEN, PAPER_PLAIN, 1000, &error);
    CHECK(s && error == STORE_OK && storeFormat(s) == 1);
    return s;
}

static Store *reopen(Store *s)
{
    StoreError error;
    storeClose(s);
    s = storeOpen(PATH, true, &error);
    CHECK(s && error == STORE_OK);
    return s;
}

static void formatGrows(void)
{
    Store *s = fresh();
    InkItem pen = penItem(1);
    CHECK(storeAdd(s, 1, &pen, 1) && storeErase(s, 1, &pen.id, 1, 2) && storeUndo(s, 1, 2));
    s = reopen(s);
    CHECK(storeFormat(s) == 1);  // Strokes only: as 0.2.0 wrote them, and 0.2.0 still opens it.
    InkItem text = textItem(2, 1000, 2000, INK_PT(18), "Hola\nmundo");
    CHECK(storeBegin(s) && storeAdd(s, 1, &text, 3));
    storeRollback(s);  // Taken back: still format 1.
    CHECK(storeFormat(s) == 1);
    s = reopen(s);
    CHECK(storeFormat(s) == 1 && storeBegin(s) && storeAdd(s, 1, &text, 3) && storeCommit(s) && storeFormat(s) == 2);
    s = reopen(s);
    Page page;
    CHECK(storeFormat(s) == 2 && storeLoadPage(s, 1, &page) && page.item_count == 2);
    InkItem *back = pageFind(&page, 2);
    CHECK(back && back->kind == INK_TEXT && !strcmp(back->text, "Hola\nmundo") && back->width == INK_PT(18));
    CHECK(back && back->box.x0 == text.box.x0 && back->box.x1 == text.box.x1 && back->box.y1 == text.box.y1);
    pageFree(&page);
    storeClose(s);
    inkItemFree(&pen);
    inkItemFree(&text);
}

static void replacementSaved(void)
{
    Store *s = fresh();
    Page page;
    CHECK(storeLoadPage(s, 1, &page));
    int64_t next_item = 1, next_op = 1;
    srand(7);
    for (int i = 0; i < 900; i++) {
        int what = rand() % 10, shown = pageShown(&page);
        InkBox box;
        if (what < 4 || shown == 0) {
            InkItem item = rand() % 3 ? penItem(next_item++) : textItem(next_item++, rand() % 9000, rand() % 9000,
                                                                     INK_PT(8 + rand() % 30), "a\nbc");
            CHECK(storeAdd(s, 1, &item, next_op) && pageAdd(&page, item, next_op));
            next_op++;
        } else if (what < 7) {
            int64_t erase[2];
            int n = 0;
            for (int k = 0; k < page.item_count && n < 2; k++)
                if (pageShows(&page.items[k]) && rand() % 3 == 0)
                    erase[n++] = page.items[k].id;
            InkItem add[3];
            int m = 1 + rand() % 3;
            for (int k = 0; k < m; k++)
                add[k] = k == 1 ? textItem(next_item++, 50, 60, INK_PT(10), "cut") : penItem(next_item++);
            bool ok = n > 0 && storeReplace(s, 1, erase, n, add, m, next_op);
            CHECK(n == 0 || (ok && pageReplace(&page, erase, n, add, m, next_op)));
            if (n == 0)
                for (int k = 0; k < m; k++)
                    inkItemFree(&add[k]);
            next_op += n > 0;
        } else if (what < 9 && pageCanUndo(&page)) {
            CHECK(storeUndo(s, 1, page.ops[page.op_position - 1].id) && pageUndo(&page, &box));
        } else if (pageCanRedo(&page)) {
            CHECK(storeRedo(s, 1, page.ops[page.op_position].id) && pageRedo(&page, &box));
        }
        if (i % 100 == 99) {
            s = reopen(s);
            Page again;
            CHECK(storeLoadPage(s, 1, &again) && pageDigest(&again) == pageDigest(&page) && storeFormat(s) == 2);
            pageFree(&again);
        }
    }
    storeClose(s);
    pageFree(&page);
}

// A file whose texts or replacements were tampered with: damaged, never harmful.
static void tampered(const char *sql)
{
    Store *s = fresh();
    InkItem pen = penItem(1), text = textItem(2, 0, 0, INK_PT(10), "x"), add[1] = {penItem(3)};
    CHECK(storeAdd(s, 1, &pen, 1) && storeAdd(s, 1, &text, 2) && storeReplace(s, 1, &pen.id, 1, add, 1, 3));
    storeClose(s);
    sqlite3 *db;
    CHECK(sqlite3_open(PATH, &db) == SQLITE_OK && sqlite3_exec(db, sql, NULL, NULL, NULL) == SQLITE_OK);
    sqlite3_close(db);
    StoreError error;
    s = storeOpen(PATH, true, &error);
    Page page;
    CHECK(s && !storeLoadPage(s, 1, &page) && storeLastError(s) == STORE_DAMAGED);
    storeClose(s);
    inkItemFree(&pen);
    inkItemFree(&text);
    inkItemFree(&add[0]);
}

static void hostileTexts(void)
{
    tampered("UPDATE items SET data=x'0100000000000000000141' WHERE id=2");    // A zero in its words.
    tampered("UPDATE items SET data=x'01000000000000000041FF' WHERE id=2");    // Not UTF-8.
    tampered("UPDATE items SET width=1 WHERE id=2");                           // Too small to be.
    tampered("UPDATE items SET width=99999999 WHERE id=2");
    tampered("UPDATE items SET kind=9 WHERE id=2");
    tampered("UPDATE ops SET items_after=x'00' WHERE kind=3");                 // Its list of added.
    tampered("UPDATE ops SET items_after=NULL WHERE kind=3");
    tampered("UPDATE ops SET kind=4 WHERE kind=3");
}

// What KaiCanvas 0.2.0 does with a notebook of format 2: it says it's from a newer version (its check, as it is
// in the v0.2.0 tag's store.c: application_id, then user_version up to 1).
static void olderVersionsRefuse(void)
{
    Store *s = fresh();
    InkItem text = textItem(1, 0, 0, INK_PT(10), "new");
    CHECK(storeAdd(s, 1, &text, 1));
    storeClose(s);
    sqlite3 *db;
    sqlite3_stmt *st;
    CHECK(sqlite3_open(PATH, &db) == SQLITE_OK && sqlite3_prepare_v2(db, "PRAGMA user_version", -1, &st, NULL) == SQLITE_OK);
    CHECK(sqlite3_step(st) == SQLITE_ROW && sqlite3_column_int(st, 0) == 2);  // 0.2.0: "version <= 1", else NEWER.
    sqlite3_finalize(st);
    CHECK(sqlite3_exec(db, "PRAGMA user_version=6", NULL, NULL, NULL) == SQLITE_OK);
    sqlite3_close(db);
    StoreError error;
    CHECK(storeOpen(PATH, true, &error) == NULL && error == STORE_NEWER);  // And this one with a later format.
    inkItemFree(&text);
}

void testText(void)
{
    cleaned();
    savedForm();
    laidOut();
    drawn();
    replaced();
    formatGrows();
    replacementSaved();
    hostileTexts();
    olderVersionsRefuse();
}
