// SPDX-License-Identifier: AGPL-3.0-or-later
// The page's history, the view, the gestures, the stick and the recorded input.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "gesture.h"
#include "ktrace.h"
#include "page.h"
#include "stickcursor.h"
#include "touchring.h"
#include "viewport.h"
#include "../inputtest/source/series.h"

static InkItem dotItem(int64_t id, int x, int y)
{
    InkItem item = {.id = id, .kind = INK_PEN, .color = 0x112233, .width = 64, .count = 1};
    item.points = malloc(sizeof(InkPoint));
    item.points[0] = (InkPoint){x, y, 32};
    item.box = inkBoxOf(item.points, 1);
    return item;
}

static void undoAndRedo(void)
{
    Page p;
    pageInit(&p);
    InkBox box;
    CHECK(!pageUndo(&p, &box) && !pageRedo(&p, &box) && !pageCanUndo(&p));
    for (int i = 1; i <= 3; i++)
        CHECK(pageAdd(&p, dotItem(i, i * 100, 0), i));
    CHECK(pageShown(&p) == 3 && pageUndo(&p, &box) && box.x0 == 300 - 32 && pageShown(&p) == 2);
    CHECK(pageCanRedo(&p) && pageRedo(&p, &box) && pageShown(&p) == 3);
    const int64_t two[2] = {1, 2};
    CHECK(pageErase(&p, two, 2, 4) && pageShown(&p) == 1);
    CHECK(!pageErase(&p, two, 2, 5));  // Already erased: nothing changed,
    CHECK(p.op_count == 4);            // not even the history.
    CHECK(pageUndo(&p, &box) && pageShown(&p) == 3 && pageUndo(&p, &box) && pageShown(&p) == 2);
    // A new stroke after undoing: what was undone is gone for good.
    CHECK(pageAdd(&p, dotItem(9, 0, 0), 9));
    CHECK(!pageCanRedo(&p) && pageShown(&p) == 3 && p.item_count == 3 && !pageFind(&p, 3));
    while (pageUndo(&p, &box)) {
    }
    CHECK(pageShown(&p) == 0 && p.op_position == 0);
    while (pageRedo(&p, &box)) {
    }
    CHECK(pageShown(&p) == 3);
    pageFree(&p);
}

static void eraserAndHidden(void)
{
    Page p;
    pageInit(&p);
    for (int i = 1; i <= 10; i++)
        pageAdd(&p, dotItem(i, i * 1000, 500), i);
    int64_t ids[16];
    CHECK(pageTouched(&p, 1000, 0, 1000, 1000, 10, ids, 16) == 1 && ids[0] == 1);
    CHECK(pageTouched(&p, 0, 500, 20000, 500, 10, ids, 16) == 10);
    CHECK(pageTouched(&p, 0, 500, 20000, 500, 10, ids, 4) == 4);
    pageFind(&p, 5)->hidden = true;  // Under the eraser now.
    CHECK(pageShown(&p) == 9 && pageTouched(&p, 5000, 0, 5000, 1000, 10, ids, 16) == 0);
    const int64_t five = 5, none = 99;
    CHECK(pageErase(&p, &five, 1, 11) && !pageFind(&p, 5)->hidden);
    CHECK(!pageErase(&p, &none, 1, 12) && !pageErase(&p, &none, 0, 12));
    InkBox box;
    CHECK(pageUndo(&p, &box) && pageShown(&p) == 10);
    pageFree(&p);
}

static void historyIsTrimmed(void)
{
    Page p;
    pageInit(&p);
    pageAdd(&p, dotItem(1, 0, 0), 1);
    const int64_t one = 1;
    pageErase(&p, &one, 1, 2);
    for (int i = 3; i < 3 + PAGE_HISTORY; i++)
        CHECK(pageAdd(&p, dotItem(i, 0, 0), i));
    CHECK(p.op_count == PAGE_HISTORY && p.ops[0].id == 3);
    CHECK(!pageFind(&p, 1));  // Its erasing can't be undone any more: it's gone.
    InkBox box;
    int undone = 0;
    while (pageUndo(&p, &box))
        undone++;
    CHECK(undone == PAGE_HISTORY && pageShown(&p) == 0);
    pageFree(&p);
}

static void pageLimits(void)
{
    Page p;
    pageInit(&p);
    InkItem a = dotItem(5, 0, 0), b = dotItem(5, 0, 0);
    CHECK(pageAdd(&p, a, 1));
    CHECK(!pageAdd(&p, b, 2) && p.item_count == 1);  // Ids must grow.
    CHECK(!pageLoadItem(&p, b));
    inkItemFree(&b);
    int64_t *ids = malloc(sizeof(*ids));
    ids[0] = 5;
    CHECK(!pageLoadOp(&p, (PageOp){.id = 1, .kind = OP_ADD, .items = ids, .count = 1}));
    free(ids);
    int w, h;
    for (int i = 0; i < SIZE_COUNT; i++) {
        pageDimensions((PageSize)i, &w, &h);
        CHECK(w >= PAGE_SIZE_MIN && w <= PAGE_SIZE_MAX && h >= PAGE_SIZE_MIN && h <= PAGE_SIZE_MAX);
    }
    pageDimensions((PageSize)99, &w, &h);
    CHECK(w * 9 == h * 16);
    pageFree(&p);
}

void testPage(void)
{
    undoAndRedo();
    eraserAndHidden();
    historyIsTrimmed();
    pageLimits();
}

// --- The view ---

void testViews(void)
{
    Viewport v;
    viewportSet(&v, 80, 0, 1200, 720, 61440, 34560);
    CHECK(viewportPercent(&v) == 100);
    float x, y, x2, y2;
    viewportToPage(&v, 640, 360, &x, &y);
    viewportToScreen(&v, x, y, &x2, &y2);
    CHECK(fabsf(x2 - 640) < 0.01f && fabsf(y2 - 360) < 0.01f);
    viewportZoom(&v, 4, 640, 360);
    CHECK(viewportPercent(&v) == 400);
    viewportToPage(&v, 640, 360, &x2, &y2);
    CHECK(fabsf(x2 - x) < 1 && fabsf(y2 - y) < 1);  // What's under the fingers stays there.
    viewportPan(&v, 100000, -100000);
    viewportToScreen(&v, 0, 0, &x, &y);
    viewportToScreen(&v, 61440, 34560, &x2, &y2);
    CHECK(x < 1280 && x2 > 80 && y < 720 && y2 > 0);  // It can't be lost.
    viewportZoom(&v, 1000, 640, 360);
    CHECK(viewportPercent(&v) == (int)(VIEW_ZOOM_MAX * 100));
    viewportZoom(&v, 0.00001f, 640, 360);
    CHECK(viewportPercent(&v) == (int)(VIEW_ZOOM_MIN * 100));
    viewportZoom(&v, -1, 640, 360);
    viewportZoom(&v, NAN, 640, 360);
    CHECK(viewportPercent(&v) == (int)(VIEW_ZOOM_MIN * 100));
    viewportFit(&v);
    CHECK(viewportPercent(&v) == 100);
    CHECK(viewportInArea(&v, 80, 0) && !viewportInArea(&v, 79, 0) && !viewportInArea(&v, 100, 720));
}

// --- Fingers, sticks and recorded input ---

static GestureEvent feed(Gesture *g, const GestureOptions *o, int ms, int count, float x1, float y1, float x2, float y2)
{
    GestureSample s = {.count = count, .time_ns = (uint64_t)ms * 1000000};
    s.touches[0] = (GestureTouch){1, x1, y1};
    s.touches[1] = (GestureTouch){2, x2, y2};
    return gestureFeed(g, o, &s);
}

static void oneFingerDraws(void)
{
    Gesture g;
    GestureOptions o = {0};
    gestureReset(&g);
    CHECK(feed(&g, &o, 0, 1, 100, 100, 0, 0).kind == GESTURE_BEGIN);
    CHECK(feed(&g, &o, 4, 1, 100, 100, 0, 0).kind == GESTURE_NONE);
    GestureEvent e = feed(&g, &o, 8, 1, 120, 100, 0, 0);
    CHECK(e.kind == GESTURE_MOVE && e.x == 120);
    CHECK(feed(&g, &o, 50, 2, 130, 100, 500, 500).kind == GESTURE_MOVE);  // It already moved: a palm, left out.
    CHECK(feed(&g, &o, 60, 2, 140, 100, 520, 500).kind == GESTURE_MOVE);
    e = feed(&g, &o, 70, 0, 0, 0, 0, 0);
    CHECK(e.kind == GESTURE_END && e.x == 140 && g.state == GESTURE_IDLE);
}

static void twoFingersZoom(void)
{
    Gesture g;
    GestureOptions o = {0};
    gestureReset(&g);
    feed(&g, &o, 0, 1, 100, 100, 0, 0);
    CHECK(feed(&g, &o, 100, 2, 105, 100, 305, 100).kind == GESTURE_CANCEL);
    GestureEvent e = feed(&g, &o, 110, 2, 55, 100, 355, 100);
    CHECK(e.kind == GESTURE_PAN && fabsf(e.zoom - 1.5f) < 0.001f && e.dx == 0 && e.x == 205);
    CHECK(feed(&g, &o, 120, 1, 60, 100, 0, 0).kind == GESTURE_NONE);  // One lifted: the other doesn't draw.
    CHECK(feed(&g, &o, 130, 1, 90, 100, 0, 0).kind == GESTURE_NONE);
    feed(&g, &o, 140, 0, 0, 0, 0, 0);
    CHECK(feed(&g, &o, 150, 1, 90, 100, 0, 0).kind == GESTURE_BEGIN);
    CHECK(feed(&g, &o, 400, 2, 92, 100, 300, 100).kind == GESTURE_MOVE);  // Too late for two fingers: it's the palm.
    feed(&g, &o, 410, 0, 0, 0, 0, 0);
    feed(&g, &o, 500, 2, 0, 0, 200, 0);  // Both at once.
    CHECK(g.state == GESTURE_TWO);
    feed(&g, &o, 510, 0, 0, 0, 0, 0);
    CHECK(g.state == GESTURE_IDLE);
}

static void fingerThatPansAndHand(void)
{
    Gesture g;
    GestureOptions pans = {.finger_pans = true}, hand = {.hand_top = 500};
    gestureReset(&g);
    CHECK(feed(&g, &pans, 0, 1, 10, 10, 0, 0).kind == GESTURE_NONE);
    GestureEvent e = feed(&g, &pans, 10, 1, 30, 15, 0, 0);
    CHECK(e.kind == GESTURE_PAN && e.dx == 20 && e.dy == 5 && e.zoom == 1);
    feed(&g, &pans, 20, 2, 30, 15, 130, 15);
    e = feed(&g, &pans, 30, 2, 30, 15, 230, 15);
    CHECK(e.kind == GESTURE_PAN && e.zoom == 2);
    gestureReset(&g);
    CHECK(feed(&g, &hand, 0, 1, 100, 600, 0, 0).kind == GESTURE_NONE);  // The hand rests,
    GestureSample s = {.count = 2, .time_ns = 5000000, .touches = {{1, 100, 600}, {2, 100, 300}}};
    CHECK(gestureFeed(&g, &hand, &s).kind == GESTURE_BEGIN && g.first == 2);  // and the pen still draws,
    s.touches[1].x = 101;
    s.time_ns = 10000000;
    CHECK(gestureFeed(&g, &hand, &s).kind == GESTURE_MOVE);  // without its hand making it a pinch.
    s.count = 1;
    CHECK(gestureFeed(&g, &hand, &s).kind == GESTURE_END);
}

static void sampleRings(void)
{
    SampleRing r;
    sampleRingReset(&r);
    const uint64_t a[4] = {10, 9, 8, 7}, b[4] = {13, 12, 11, 10}, c[4] = {20, 19, 18, 17}, d[2] = {3, 2},
                   torn[4] = {23, 22, 40, 21};
    CHECK(sampleRingNew(&r, a, 4) == 1 && sampleRingNew(&r, a, 4) == 0);
    CHECK(sampleRingNew(&r, b, 4) == 3 && r.lost == 0);
    CHECK(sampleRingNew(&r, c, 4) == 4 && r.lost == 3);  // 14 to 16 were never seen.
    CHECK(sampleRingNew(&r, torn, 4) == 2);
    CHECK(sampleRingNew(&r, d, 2) == 1 && r.last == 3);  // Numbers began again.
    CHECK(sampleRingNew(&r, d, 0) == 0);
}

static void sticks(void)
{
    float x, y;
    stickAxes(3000, -3000, &x, &y);
    CHECK(x == 0 && y == 0);
    stickAxes(STICK_MAX, 0, &x, &y);
    CHECK(x == 1 && y == 0);
    stickAxes(0, -STICK_MAX, &x, &y);
    CHECK(y == 1);
    StickCursor c = {100, 100, 0, 0}, d = c;
    const float area[4] = {0, 0, 1280, 720};
    for (int i = 0; i < 60; i++) {
        stickCursorMove(&c, STICK_MAX, 0, 1.0f / 60, 600, false, area);
        stickCursorMove(&d, STICK_MAX, 0, 1.0f / 60, 600, true, area);
    }
    CHECK(c.x > 500 && c.x < 720 && d.x < c.x && c.y == 100);
    for (int i = 0; i < 600; i++)
        stickCursorMove(&c, STICK_MAX, STICK_MAX, 1.0f / 60, 600, false, area);
    CHECK(c.x == 1280 && c.y == 0);
    for (int i = 0; i < 120; i++)
        stickCursorMove(&c, 0, 0, 1.0f / 60, 600, false, area);
    CHECK(!stickCursorMove(&c, 0, 0, 1.0f / 60, 600, false, area) && c.vx == 0);
}

static void seriesNumbers(void)
{
    Series s;
    CHECK(seriesInit(&s) && seriesPercentile(&s, 95) == 0 && seriesAverage(&s) == 0);
    for (int i = 100; i >= 1; i--)
        seriesAdd(&s, (uint64_t)i);
    CHECK(s.min == 1 && s.max == 100 && seriesAverage(&s) == 50 && seriesPercentile(&s, 95) == 95 &&
          seriesPercentile(&s, 0) == 1 && seriesPercentile(&s, 100) == 100);
    for (int i = 0; i < SERIES_MAX; i++)
        seriesAdd(&s, 7);
    CHECK(s.count == SERIES_MAX && s.seen == SERIES_MAX + 100);
    seriesFree(&s);
}

void testInput(void)
{
    oneFingerDraws();
    twoFingersZoom();
    fingerThatPansAndHand();
    sampleRings();
    sticks();
    seriesNumbers();
}

static bool parses(const char *text)
{
    KTrace t;
    bool ok = ktraceParse(text, strlen(text), &t);
    ktraceFree(&t);
    return ok;
}

void testTrace(void)
{
    static const char TEXT[] = "# a comment\nktrace 1\r\ntouch 0 1 7 1.5 2.25 3\ntouch 8000 2 7 4 5 6 8 9 10 11\n"
                               "touch 9000 0\nmouse 9500 -3 4 1 1 1\nstick 10000 100 -200 0 0 16\n";
    KTrace t;
    CHECK(ktraceParse(TEXT, sizeof(TEXT) - 1, &t) && t.count == 5);
    CHECK(t.events[0].touches[0].id == 7 && t.events[0].touches[0].y == 2.25f && t.events[1].count == 2 &&
          t.events[1].touches[1].diameter == 11);
    CHECK(t.events[3].kind == KTRACE_MOUSE && t.events[3].values[0] == -3 && t.events[3].tracking);
    CHECK(t.events[4].kind == KTRACE_STICK && t.events[4].values[1] == -200 && t.events[4].buttons == 16);
    char again[2048] = "ktrace 1\n", line[KTRACE_LINE_MAX];
    for (int i = 0; i < t.count; i++) {
        CHECK(ktraceLine(&t.events[i], line, sizeof(line)) > 0);
        strcat(again, line);
    }
    KTrace u;
    CHECK(ktraceParse(again, strlen(again), &u) && u.count == 5 &&
          !memcmp(u.events, t.events, 5 * sizeof(*t.events)));
    CHECK(ktraceLine(&t.events[1], line, 12) == 0);
    ktraceFree(&u);
    ktraceFree(&t);
    CHECK(!parses("") && !parses("ktrace 2\n") && !parses("ktrace 1\nnonsense 3\n"));
    CHECK(!parses("ktrace 1\ntouch 5 17\n") && !parses("ktrace 1\ntouch 5 2 1 1 1 1\n"));
    CHECK(!parses("ktrace 1\ntouch 5 0\ntouch 4 0\n"));  // Time going back.
    CHECK(parses("ktrace 1\n") && parses("ktrace 1\ntouch 5 0"));
}
