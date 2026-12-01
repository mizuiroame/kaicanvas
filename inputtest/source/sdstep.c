// SPDX-License-Identifier: AGPL-3.0-or-later
// Step 3: how long write + fsync takes on the SD card, in a file of its own
// (sd-test.bin in this test's folder), deleted at the end.
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "inputtest.h"
#include "series.h"

#define SIZES 3
#define TIMES 100  // Writes of each size: about 8.4 MB in all.
#define LARGEST (64 * 1024)

// One write of size bytes at the file's end, flushed to the card. Microseconds, or -1.
static s64 writeOnce(int fd, const u8 *data, size_t size)
{
    u64 start = armGetSystemTick();
    size_t done = 0;
    while (done < size) {
        ssize_t n = write(fd, data + done, size - done);
        if (n <= 0)
            return -1;
        done += (size_t)n;
    }
    if (fsync(fd) != 0)
        return -1;
    return (s64)(armTicksToNs(armGetSystemTick() - start) / 1000);
}

static Key measureSize(int fd, const u8 *data, size_t size)
{
    Series s;
    if (!seriesInit(&s))
        return KEY_B;
    Key key = KEY_NONE;
    for (int i = 0; i < TIMES && key != KEY_B && key != KEY_EXIT; i++) {
        s64 us = writeOnce(fd, data, size);
        if (us < 0) {
            report("  write or fsync failed (errno %d) at %d\n", errno, i);
            key = KEY_B;
            break;
        }
        seriesAdd(&s, (u64)us);
        if (i % 10 == 0)
            say(".");
        key = nextFrame();
    }
    say("\n");
    report("  %2u KB x %llu: min %llu us, avg %llu us, p95 %llu us, max %llu us\n", (unsigned)(size / 1024),
           (unsigned long long)s.seen, (unsigned long long)s.min, (unsigned long long)seriesAverage(&s),
           (unsigned long long)seriesPercentile(&s, 95), (unsigned long long)s.max);
    seriesFree(&s);
    return key;
}

static Key measureAll(const char *path)
{
    static const size_t BYTES[SIZES] = {4 * 1024, 16 * 1024, LARGEST};
    u8 *data = malloc(LARGEST);
    int fd = data ? open(path, O_RDWR | O_CREAT | O_TRUNC, 0644) : -1;
    Key key = KEY_NONE;
    if (fd < 0) {
        report("  couldn't make %s (errno %d)\n", path, errno);
        key = KEY_B;
    } else {
        for (size_t i = 0; i < LARGEST; i++)
            data[i] = (u8)(i * 31 + i / 251);
        for (int i = 0; i < SIZES && key != KEY_B && key != KEY_EXIT; i++)
            key = measureSize(fd, data, BYTES[i]);
        close(fd);
        remove(path);
    }
    free(data);
    return key;
}

Key sdStep(void)
{
    static const char *const WHAT[] = {
        "This step makes the file sd-test.bin in this test's own folder, writes it with",
        "write + fsync (100 times 4 KB, 16 KB and 64 KB: about 8.4 MB), and deletes it.",
        "Every Kai app writes files this way, and KaiCards also flushes them. Risk: low.",
        "It takes less than a minute; don't take the card out meanwhile.",
    };
    Key key = confirmStep("3. writing time of the SD card", WHAT, 4);
    if (key != KEY_A)
        return key;
    char path[600];
    snprintf(path, sizeof(path), "%s/sd-test.bin", testFolder());
    report("\n[3 SD card]\n");
    key = measureAll(path);
    return key == KEY_EXIT ? key : waitForBack();
}
