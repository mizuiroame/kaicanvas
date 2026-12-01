// SPDX-License-Identifier: AGPL-3.0-or-later
// Strokes: the codec, the builder, the eraser's reach.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "check.h"
#include "idlist.h"
#include "ink.h"
#include "stroke.h"

static InkPoint *randomPoints(int count)
{
    InkPoint *p = malloc((size_t)count * sizeof(*p));
    for (int i = 0; i < count; i++)
        p[i] = (InkPoint){rand() % (2 * INK_COORD_MAX) - INK_COORD_MAX, rand() % 100000 - 50000,
                          (uint16_t)(rand() % (INK_RADIUS_MAX + 1))};
    return p;
}

static void codecRoundTrips(void)
{
    static const int COUNTS[] = {1, 2, 3, 60, 1000, INK_POINTS_MAX};
    for (int c = 0; c < 6; c++) {
        InkPoint *points = randomPoints(COUNTS[c]);
        uint8_t *data = malloc((size_t)INK_ENCODED_MAX(COUNTS[c]));
        int size = inkEncode(points, COUNTS[c], data), count = 0;
        CHECK(size > 0 && size <= INK_ENCODED_MAX(COUNTS[c]));
        InkPoint *back = inkDecode(data, size, &count);
        CHECK(back && count == COUNTS[c]);
        bool same = back != NULL;
        for (int i = 0; same && i < count; i++)
            same = back[i].x == points[i].x && back[i].y == points[i].y && back[i].r == points[i].r;
        CHECK(same);
        free(back);
        free(points);
        free(data);
    }
}

static void codecRefuses(void)
{
    InkPoint two[2] = {{0, 0, 10}, {100, -100, 12}}, far[1] = {{INK_COORD_MAX + 1, 0, 1}};
    uint8_t data[64];
    int count;
    CHECK(inkEncode(two, 0, data) == 0);
    CHECK(inkEncode(far, 1, data) == 0);
    int size = inkEncode(two, 2, data);
    for (int n = 0; n < size; n++)
        CHECK(inkDecode(data, n, &count) == NULL);  // Cut short.
    CHECK(inkDecode(NULL, 10, &count) == NULL);
    uint8_t longer[64];
    memcpy(longer, data, sizeof(data));
    longer[size] = 0;
    CHECK(inkDecode(longer, size + 1, &count) == NULL);  // More than there should be.
    data[0] = 2;
    CHECK(inkDecode(data, size, &count) == NULL);  // Another version.
    const uint8_t huge[] = {1, 0xFF, 0xFF, 0xFF, 0xFF, 0x0F, 0, 0, 0};
    CHECK(inkDecode(huge, sizeof(huge), &count) == NULL);  // It says 4 billion points.
    const uint8_t endless[] = {1, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x80};
    CHECK(inkDecode(endless, sizeof(endless), &count) == NULL);
}

// Random damage: never a crash (the sanitizers watch), and what's accepted is within limits.
static void codecFuzz(void)
{
    InkPoint *points = randomPoints(40);
    uint8_t good[INK_ENCODED_MAX(40)], bad[INK_ENCODED_MAX(40)];
    int size = inkEncode(points, 40, good);
    for (int i = 0; i < 20000; i++) {
        memcpy(bad, good, (size_t)size);
        for (int k = rand() % 6; k >= 0; k--)
            bad[rand() % size] = (uint8_t)rand();
        int count = 0;
        uint8_t *exact = malloc((size_t)size);  // So that reading past its end is seen.
        memcpy(exact, bad, (size_t)size);
        InkPoint *p = inkDecode(exact, size - rand() % 3, &count);
        bool ok = true;
        for (int k = 0; p && k < count; k++)
            ok = ok && abs(p[k].x) <= INK_COORD_MAX && abs(p[k].y) <= INK_COORD_MAX && p[k].r <= INK_RADIUS_MAX;
        if (!ok)
            CHECK(ok);
        free(p);
        free(exact);
    }
    free(points);
}

static void idLists(void)
{
    const int64_t ids[3] = {1, 77, INT64_MAX};
    uint8_t data[ID_LIST_ENCODED_MAX(3)];
    int size = idListEncode(ids, 3, data), count = 0;
    int64_t *back = idListDecode(data, size, &count);
    CHECK(back && count == 3 && !memcmp(back, ids, sizeof(ids)));
    free(back);
    CHECK(idListDecode(data, size - 1, &count) == NULL);
    CHECK(idListDecode(NULL, 0, &count) == NULL);
    const int64_t zero[1] = {0};
    size = idListEncode(zero, 1, data);
    CHECK(idListDecode(data, size, &count) == NULL);
    const uint8_t none[4] = {0}, many[8] = {0xFF, 0xFF, 0xFF, 0xFF};
    CHECK(idListDecode(none, 4, &count) == NULL);
    CHECK(idListDecode(many, 8, &count) == NULL);
}

static void eraserReach(void)
{
    InkPoint line[2] = {{0, 0, 10}, {1000, 0, 10}};
    InkItem item = {.points = line, .count = 2};
    item.box = inkBoxOf(line, 2);
    CHECK(item.box.x0 == -10 && item.box.x1 == 1010 && item.box.y0 == -10 && item.box.y1 == 10);
    CHECK(inkTouches(&item, 500, -100, 500, 100, 5));   // Across.
    CHECK(inkTouches(&item, 500, 14, 600, 14, 5));      // Along, within reach (10 + 5).
    CHECK(!inkTouches(&item, 500, 16, 600, 16, 5));
    CHECK(!inkTouches(&item, 1200, 0, 1300, 0, 5));
    CHECK(inkTouches(&item, 1012, 0, 1300, 0, 5));
    InkPoint dot[1] = {{50, 50, 20}};
    InkItem spot = {.points = dot, .count = 1, .box = inkBoxOf(dot, 1)};
    CHECK(inkTouches(&spot, 50, 50, 50, 50, 1));
    CHECK(!inkTouches(&spot, 90, 50, 90, 50, 10));
    InkBox none = inkBoxEmpty();
    CHECK(!inkBoxMeets(none, item.box));
    CHECK(inkBoxMeets(inkBoxJoin(none, item.box), spot.box) == inkBoxMeets(item.box, spot.box));
}

static void itemCopies(void)
{
    InkPoint dot[1] = {{5, 6, 7}};
    InkItem item = {.id = 3, .kind = INK_PEN, .points = dot, .count = 1}, copy;
    CHECK(inkItemCopy(&copy, &item) && copy.points != dot && copy.points[0].y == 6 && copy.id == 3);
    inkItemFree(&copy);
    CHECK(copy.points == NULL && copy.count == 0);
}

void testInk(void)
{
    codecRoundTrips();
    codecRefuses();
    codecFuzz();
    idLists();
    eraserReach();
    itemCopies();
}

// --- The builder ---

static const StrokeStyle PEN = {INK_PT(2), 50, false};

static void circle(StrokeBuilder *s, int samples, float radius)
{
    for (int i = 0; i <= samples; i++) {
        float a = (float)i / (float)samples * 6.2831853f, x = 10000 + radius * cosf(a), y = 10000 + radius * sinf(a);
        if (i == 0)
            strokeBegin(s, &PEN, x, y);
        else
            strokeAdd(s, x, y);
    }
}

static void tapMakesADot(void)
{
    StrokeBuilder s;
    strokeInit(&s);
    CHECK(strokeBegin(&s, &PEN, 100, 200));
    strokeEnd(&s);
    CHECK(s.count == 1 && s.points[0].x == 100 && s.points[0].y == 200 && s.points[0].r == INK_PT(1));
    CHECK(!strokeAdd(&s, 300, 300));  // Not being drawn.
    strokeFree(&s);
}

static void endsWhereTheFingerWas(void)
{
    StrokeBuilder s;
    strokeInit(&s);
    strokeBegin(&s, &PEN, 0, 0);
    for (int i = 1; i <= 50; i++)
        CHECK(strokeAdd(&s, (float)i * 100, (float)(i % 5) * 20));
    strokeEnd(&s);
    CHECK(s.points[0].x == 0 && s.points[0].y == 0);
    CHECK(s.points[s.count - 1].x == 5000 && s.points[s.count - 1].y == 0);
    float longest = 0;
    for (int i = 1; i < s.count; i++)
        longest = fmaxf(longest, hypotf((float)(s.points[i].x - s.points[i - 1].x),
                                        (float)(s.points[i].y - s.points[i - 1].y)));
    CHECK(longest < INK_PT(2));  // Even pieces, though samples were further apart.
    strokeFree(&s);
}

static void curvesAreRound(void)
{
    StrokeBuilder s;
    strokeInit(&s);
    circle(&s, 24, 6000);  // Few samples, as of a fast hand.
    strokeEnd(&s);
    float worst = 0;
    for (int i = s.count / 3; i < s.count * 2 / 3; i++)
        worst = fmaxf(worst, fabsf(hypotf((float)s.points[i].x - 10000, (float)s.points[i].y - 10000) - 6000));
    CHECK(worst < 300);  // Within 5% of the circle: a polygon's sides would be 1 - cos(pi / 24) away at least too, plus lag.
    strokeFree(&s);
}

static bool samePoints(const InkPoint *a, int a_count, const InkPoint *b, int b_count)
{
    bool same = a_count == b_count;
    for (int i = 0; same && i < a_count; i++)
        same = a[i].x == b[i].x && a[i].y == b[i].y && a[i].r == b[i].r;
    return same;
}

// However many samples come per frame (the tail is asked for after each group), the stroke is the same.
static void framesDontMatter(void)
{
    static const int PER_FRAME[3] = {8, 4, 2};  // 30, 60 and 120 frames of a 240 Hz panel.
    InkPoint *first = NULL;
    int first_count = 0;
    for (int f = 0; f < 3; f++) {
        StrokeBuilder s;
        strokeInit(&s);
        strokeBegin(&s, &PEN, 0, 0);
        InkPoint tail[STROKE_TAIL_MAX];
        for (int i = 1; i < 500; i++) {
            strokeAdd(&s, (float)i * 37, sinf((float)i / 15) * 4000);
            if (i % PER_FRAME[f] == 0) {
                int n = strokeTail(&s, tail);
                if (n < 1 || n > STROKE_TAIL_MAX)
                    CHECK(false);
            }
        }
        strokeEnd(&s);
        if (f == 0) {
            first = s.points;
            first_count = s.count;
        } else {
            CHECK(samePoints(s.points, s.count, first, first_count));
            strokeFree(&s);
        }
    }
    free(first);
}

static void speedThins(void)
{
    StrokeStyle style = {INK_PT(4), 30, true};
    StrokeBuilder s;
    strokeInit(&s);
    strokeBegin(&s, &style, 0, 0);
    for (int i = 1; i < 100; i++)
        strokeAdd(&s, (float)i * 400, 0);
    strokeEnd(&s);
    int fast = s.points[s.count / 2].r;
    strokeBegin(&s, &style, 0, 0);
    for (int i = 1; i < 400; i++)
        strokeAdd(&s, (float)i * 20, 0);
    strokeEnd(&s);
    int slow = s.points[s.count - 2].r;
    CHECK(fast < slow && fast >= 8 && slow <= INK_PT(4));
    strokeFree(&s);
}

static void noiseIsLeftOut(void)
{
    StrokeBuilder s;
    strokeInit(&s);
    strokeBegin(&s, &PEN, 1000, 1000);
    for (int i = 0; i < 300; i++)
        strokeAdd(&s, 1000 + (float)(i % 2) * 5, 1000 - (float)(i % 3) * 3);
    strokeEnd(&s);
    CHECK(s.count <= 2);  // A still finger's tremble is a dot.
    strokeBegin(&s, &PEN, NAN, INFINITY);
    CHECK(strokeAdd(&s, -INFINITY, NAN));
    CHECK(strokeAdd(&s, 500, 500));
    strokeEnd(&s);
    uint8_t *data = malloc((size_t)INK_ENCODED_MAX(s.count));
    CHECK(inkEncode(s.points, s.count, data) > 0);  // Whatever came in, it can be saved.
    free(data);
    strokeFree(&s);
}

static void fullStrokes(void)
{
    StrokeBuilder s;
    strokeInit(&s);
    strokeBegin(&s, &PEN, 0, 0);
    int i = 1;
    while (i < 100000 && strokeAdd(&s, (float)(i * 600 % 60000), (float)(i * 37 % 30000)))
        i++;
    CHECK(i < 100000);
    strokeEnd(&s);
    CHECK(s.count == INK_POINTS_MAX);
    strokeFree(&s);
}

static void straightLines(void)
{
    StrokeBuilder s;
    strokeInit(&s);
    circle(&s, 30, 3000);
    strokeAdd(&s, 20000, 10000);
    strokeMakeStraight(&s);
    strokeEnd(&s);
    CHECK(s.count == 2 && s.points[0].x == 13000 && s.points[1].x == 20000 && s.points[0].r == s.points[1].r);
    strokeMakeStraight(&s);  // Not being drawn: nothing.
    circle(&s, 30, 3000);
    strokeCancel(&s);
    CHECK(s.count == 0 && !s.active);
    strokeEnd(&s);
    CHECK(s.count == 0);
    strokeFree(&s);
}

void testStroke(void)
{
    tapMakesADot();
    endsWhereTheFingerWas();
    curvesAreRound();
    framesDontMatter();
    speedThins();
    noiseIsLeftOut();
    fullStrokes();
    straightLines();
}
