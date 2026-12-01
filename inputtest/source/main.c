// SPDX-License-Identifier: AGPL-3.0-or-later
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>

#include "inputtest.h"

#define STEPS 3

static PadState g_pad;
static char g_folder[512] = "sdmc:/switch/kaicanvas-input-test";

void say(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
}

void report(const char *format, ...)
{
    va_list args;
    va_start(args, format);
    vprintf(format, args);
    va_end(args);
    char path[600];
    snprintf(path, sizeof(path), "%s/results.txt", g_folder);
    FILE *f = fopen(path, "a");
    if (!f) {
        printf("  (results.txt couldn't be written)\n");
        return;
    }
    va_start(args, format);
    vfprintf(f, format, args);
    va_end(args);
    fclose(f);
}

Key nextFrame(void)
{
    consoleUpdate(NULL);
    if (!appletMainLoop())
        return KEY_EXIT;
    padUpdate(&g_pad);
    u64 down = padGetButtonsDown(&g_pad);
    if (down & HidNpadButton_Plus)
        return KEY_EXIT;
    if (down & HidNpadButton_B)
        return KEY_B;
    return down & HidNpadButton_A ? KEY_A : KEY_NONE;
}

void goToLine(int line)
{
    printf("\x1b[%d;1H\x1b[J", line);
}

void clearScreen(const char *title)
{
    consoleClear();
    printf("\n  KaiCanvas input test  -  %s\n\n", title);
}

Key waitForBack(void)
{
    say("\n  Saved. Press B for the menu.\n");
    for (;;) {
        Key key = nextFrame();
        if (key == KEY_B || key == KEY_EXIT)
            return key;
    }
}

const char *testFolder(void)
{
    return g_folder;
}

double nowSeconds(void)
{
    return (double)armTicksToNs(armGetSystemTick()) / 1e9;
}

Key confirmStep(const char *title, const char *const *lines, int count)
{
    clearScreen(title);
    for (int i = 0; i < count; i++)
        printf("  %s\n", lines[i]);
    printf("\n  A: start this step     B: go back, nothing is called\n");
    for (;;) {
        Key key = nextFrame();
        if (key != KEY_NONE)
            return key;
    }
}

// The folder of this .nro (argv[0]), so the test never writes anywhere else.
static void findFolder(int argc, char **argv)
{
    const char *end = argc > 0 && argv[0] ? strrchr(argv[0], '/') : NULL;
    if (end && !strncmp(argv[0], "sdmc:/", 6) && end - argv[0] > 6 && (size_t)(end - argv[0]) < sizeof(g_folder))
        snprintf(g_folder, sizeof(g_folder), "%.*s", (int)(end - argv[0]), argv[0]);
    else
        mkdir(g_folder, 0777);
}

static void drawMenu(int cursor)
{
    static const char *const NAMES[STEPS] = {"1. Touch: finger, stylus and palm", "2. Joy-Con 2 as a mouse",
                                             "3. Writing time of the SD card"};
    clearScreen("menu");
    printf("  Each step says what it will call before it starts; nothing is called until then.\n\n");
    for (int i = 0; i < STEPS; i++)
        printf("  %s %s\n", i == cursor ? ">" : " ", NAMES[i]);
    printf("\n  Up/Down: choose    A: open    +: exit\n\n");
    printf("  Results are added to %s/results.txt\n", g_folder);
}

static void menuLoop(void)
{
    Key (*const steps[STEPS])(void) = {touchStep, mouseStep, sdStep};
    int cursor = 0;
    bool redraw = true;
    for (;;) {
        if (redraw)
            drawMenu(cursor);
        Key key = nextFrame();
        u64 down = key == KEY_EXIT ? 0 : padGetButtonsDown(&g_pad);
        redraw = (down & (HidNpadButton_AnyUp | HidNpadButton_AnyDown)) != 0;
        if (down & HidNpadButton_AnyUp)
            cursor = (cursor + STEPS - 1) % STEPS;
        else if (down & HidNpadButton_AnyDown)
            cursor = (cursor + 1) % STEPS;
        if (key == KEY_A) {
            key = steps[cursor]();
            redraw = true;
        }
        if (key == KEY_EXIT)
            return;
    }
}

int main(int argc, char **argv)
{
    consoleInit(NULL);
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    padInitializeDefault(&g_pad);
    findFolder(argc, argv);
    menuLoop();
    consoleExit(NULL);
    return 0;
}
