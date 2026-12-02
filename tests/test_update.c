// SPDX-License-Identifier: AGPL-3.0-or-later
// The update check's decisions (update.c, updaterelease.c, as KaiCards'), and
// what KaiCanvas says and does with what it finds (app_update.c), against the
// host's stand-in for the network (preview/update_host.c).
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "app.h"
#include "check.h"
#include "cutdisk.h"
#include "fileio.h"
#include "lang.h"
#include "preview/update_host.h"
#include "updaterelease.h"

#define FOLDER TMP_ROOT "/update"
#define SHA "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"
#define RELEASE(tag, name, url, digest)                                                            \
    "{\"tag_name\":\"" tag "\",\"assets\":[{\"name\":\"" name "\",\"size\":1234,\"digest\":\"" digest \
    "\",\"browser_download_url\":\"" url "\"}]}"
#define GOOD_URL "https://github.com/mizuiroame/kaicanvas/releases/download/v0.2.0/KaiCanvas.nro"
#define LOOSE_NRO "sdmc:/switch/kaicanvas/KaiCanvas.nro"
#define STORE_NRO "sdmc:/brewstore/apps/kaicanvas/KaiCanvas.nro"

static bool readRelease(const char *json, UpdateRelease *out)
{
    return updateReadRelease(json, "kaicanvas", "KaiCanvas.nro", out);
}

// Only KaiCanvas' own NRO, in sdmc:/switch/, is ever replaced.
static void places(void)
{
    CHECK(updatePlaceOf(LOOSE_NRO) == UPDATE_PLACE_LOOSE);
    CHECK(updatePlaceOf("sdmc:/switch/KaiCanvas.nro") == UPDATE_PLACE_LOOSE);
    CHECK(updatePlaceOf("sdmc:/switch/kaicanvas-test/kaicanvas.NRO") == UPDATE_PLACE_LOOSE);
    CHECK(updatePlaceOf(STORE_NRO) == UPDATE_PLACE_BREWSTORE);
    CHECK(updatePlaceOf("sdmc:/hbmenu.nro") == UPDATE_PLACE_UNKNOWN);
    CHECK(updatePlaceOf("sdmc:/switch/hbmenu.nro") == UPDATE_PLACE_UNKNOWN);
    CHECK(updatePlaceOf("sdmc:/switch/kaicards/KaiCards.nro") == UPDATE_PLACE_UNKNOWN);
    CHECK(updatePlaceOf("sdmc:/switch/../hbmenu.nro") == UPDATE_PLACE_UNKNOWN);
    CHECK(updatePlaceOf("sdmc:/switch/./KaiCanvas.nro") == UPDATE_PLACE_UNKNOWN);
    CHECK(updatePlaceOf("sdmc:/KaiCanvas.nro") == UPDATE_PLACE_UNKNOWN && updatePlaceOf(NULL) == UPDATE_PLACE_UNKNOWN);
    CHECK(updatePlaceOf("romfs:/switch/KaiCanvas.nro") == UPDATE_PLACE_UNKNOWN);
}

static void versions(void)
{
    CHECK(updateIsNewer("v0.2.0", "0.1.1") && updateIsNewer("0.10.0", "0.9.9") && updateIsNewer("v1.0.0", "0.1.1"));
    CHECK(!updateIsNewer("v0.1.1", "0.1.1") && !updateIsNewer("v0.1.0", "0.1.1"));
    CHECK(!updateIsNewer("v0.2.0-rc1", "0.1.1") && !updateIsNewer("", "0.1.1") && !updateIsNewer(NULL, "0.1.1"));
    CHECK(!updateIsNewer("v0.2", "0.1.1") && !updateIsNewer("v0.2.0.1", "0.1.1") && !updateIsNewer("v9999999.0.0", "0.1.1"));
    CHECK(updateDue(0, 1000000) && !updateDue(999999, 1000000) && updateDue(1000000 - UPDATE_EVERY_S, 1000000));
    CHECK(updateDue(2000000, 1000000));  // The clock went back.
}

static void releases(void)
{
    UpdateRelease r;
    CHECK(readRelease(RELEASE("v0.2.0", "KaiCanvas.nro", GOOD_URL, "sha256:" SHA), &r) && r.size == 1234 &&
          !strcmp(r.sha256, SHA) && !strcmp(r.tag, "v0.2.0") && !strcmp(r.url, GOOD_URL));
    CHECK(readRelease(RELEASE("v0.2.0", "KaiCanvas.nro", GOOD_URL,
                              "sha256:0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF0123456789ABCDEF"), &r) &&
          !strcmp(r.sha256, SHA));
    CHECK(!readRelease(RELEASE("v0.2.0", "KaiCanvas.nro", "https://evil.example/KaiCanvas.nro", "sha256:" SHA), &r));
    CHECK(!readRelease(RELEASE("v0.2.0", "KaiCanvas.nro",
                               "https://github.com/mizuiroame/kaicards/releases/download/v0.2.0/KaiCanvas.nro",
                               "sha256:" SHA), &r));
    CHECK(!readRelease(RELEASE("v0.3.0", "KaiCanvas.nro", GOOD_URL, "sha256:" SHA), &r));  // Another tag's file.
    CHECK(!readRelease(RELEASE("v0.2.0", "hbmenu.nro", GOOD_URL, "sha256:" SHA), &r));
    CHECK(!readRelease(RELEASE("v0.2.0", "KaiCanvas.nro", GOOD_URL, "md5:" SHA), &r));
    CHECK(!readRelease(RELEASE("v0.2.0", "KaiCanvas.nro", GOOD_URL, "sha256:" SHA "00"), &r));
    CHECK(!readRelease("{\"tag_name\":\"v0.2.0\",\"prerelease\":true,\"assets\":[]}", &r));
    CHECK(!readRelease("[]", &r) && !readRelease("{", &r) && !readRelease(NULL, &r) && !r.tag[0]);
}

static char *readAll(const char *path)
{
    size_t size = 0;
    return fileRead(path, 1024, &size);
}

static void swap(void)
{
    const char *nro = FOLDER "/KaiCanvas.nro", *fresh = FOLDER "/KaiCanvas.nro.new";
    char path[UPDATE_PATH_MAX];
    CHECK(fileReplace(nro, "old", 3) && fileReplace(fresh, "newer", 5) && updateSwap(nro, fresh));
    char *data = readAll(nro);
    CHECK(data && !strcmp(data, "newer") && !fileExists(fresh) && !fileExists(FOLDER "/KaiCanvas.nro.old"));
    free(data);
    CHECK(!updateSwap(nro, fresh));  // Nothing to put in place: the one there stays.
    data = readAll(nro);
    CHECK(data && !strcmp(data, "newer"));
    free(data);
    CHECK(updateNewPath(nro, path, sizeof(path)) && !strcmp(path, fresh));
    CHECK(updateOldPath(nro, path, sizeof(path)) && !strcmp(path, FOLDER "/KaiCanvas.nro.old"));
    char small[8];
    CHECK(!updateNewPath(nro, small, sizeof(small)));
}

static App g_app;

static void freshApp(bool check, long long checked, const char *nro)
{
    memset(&g_app, 0, sizeof(g_app));
    snprintf(g_app.folder, sizeof(g_app.folder), "%s", FOLDER);
    prefsDefaults(&g_app.prefs);
    g_app.prefs.update_check = check;
    g_app.prefs.update_checked = checked;
    appStartUpdates(&g_app, nro);
}

static const char *lastNotice(void)
{
    return g_app.notices.count ? g_app.notices.items[0].text : "";
}

static int asked(void)
{
    int checks, installs;
    updateHostAsked(&checks, &installs);
    return checks * 100 + installs;
}

// When KaiCanvas starts: a look only if it's on and a day has passed.
static void atStart(void)
{
    freshApp(true, 0, LOOSE_NRO);
    CHECK(asked() == 100);
    freshApp(true, appNow() - 3600, LOOSE_NRO);
    CHECK(asked() == 0);
    freshApp(true, appNow() - UPDATE_EVERY_S - 1, LOOSE_NRO);
    CHECK(asked() == 100);
    freshApp(false, 0, LOOSE_NRO);
    CHECK(asked() == 0);  // Off: the network is never started.
    char value[200];
    appUpdatesValue(&g_app, value, sizeof(value));
    CHECK(!strcmp(value, "This is " KAICANVAS_VERSION ": A looks now"));
}

// What a quiet look says: only a new version, and in words that fit where KaiCanvas runs.
static void quietLook(void)
{
    freshApp(true, 0, STORE_NRO);
    updateHostSet(UPDATE_CURRENT, UPDATE_PLACE_BREWSTORE, "", "", 0);
    appUpdatesTick(&g_app);
    CHECK(g_app.notices.count == 0 && g_app.prefs.update_checked > 0);
    updateHostSet(UPDATE_CHECK_FAILED, UPDATE_PLACE_BREWSTORE, "", "No network", 0);
    appUpdatesTick(&g_app);
    CHECK(g_app.notices.count == 0);  // Failures are said only when asked for.
    updateHostSet(UPDATE_FOUND, UPDATE_PLACE_BREWSTORE, "v9.0.0", "", 0);
    appUpdatesTick(&g_app);
    CHECK(!strcmp(lastNotice(), "KaiCanvas 9.0.0 is out: update it in Brewstore.") &&
          !strcmp(g_app.prefs.update_tag, "v9.0.0"));
    appUpdatesTick(&g_app);
    CHECK(g_app.notices.count == 1);  // Said once.
    char value[200];
    appUpdatesValue(&g_app, value, sizeof(value));
    CHECK(!strcmp(value, "9.0.0 is out, in Brewstore"));
    appUpdatesActivate(&g_app);
    CHECK(!strcmp(lastNotice(), "Update it in Brewstore.") && asked() == 100);  // Brewstore's: never installed here.
    // Kept for the next start, while it's still newer.
    Prefs saved;
    prefsDefaults(&saved);
    CHECK(prefsLoad(&saved, FOLDER "/settings.txt") && !strcmp(saved.update_tag, "v9.0.0") &&
          saved.update_checked == g_app.prefs.update_checked);
    freshApp(true, appNow(), STORE_NRO);
    snprintf(g_app.prefs.update_tag, sizeof(g_app.prefs.update_tag), "v9.0.0");
    appUpdatesValue(&g_app, value, sizeof(value));
    CHECK(!strcmp(value, "9.0.0 is out: A looks again"));
}

// Asked from Settings > About, in sdmc:/switch/: A looks, then A installs, then it says to open it again.
static void askedLook(void)
{
    char value[200];
    freshApp(false, 0, LOOSE_NRO);
    appUpdatesActivate(&g_app);
    CHECK(asked() == 100);
    appUpdatesValue(&g_app, value, sizeof(value));
    CHECK(!strcmp(value, "Looking..."));
    appUpdatesActivate(&g_app);
    CHECK(!strcmp(lastNotice(), "Already on it.") && asked() == 100);
    updateHostSet(UPDATE_CURRENT, UPDATE_PLACE_LOOSE, "", "", 0);
    appUpdatesTick(&g_app);
    CHECK(!strcmp(lastNotice(), "KaiCanvas is up to date."));
    appUpdatesActivate(&g_app);
    updateHostSet(UPDATE_CHECK_FAILED, UPDATE_PLACE_LOOSE, "", "GitHub couldn't be reached.", 0);
    appUpdatesTick(&g_app);
    CHECK(!strcmp(lastNotice(), "GitHub couldn't be reached."));
    appUpdatesValue(&g_app, value, sizeof(value));
    CHECK(!strcmp(value, "Couldn't look: A tries again"));
    updateHostSet(UPDATE_FOUND, UPDATE_PLACE_LOOSE, "v0.9.0", "", 0);
    appUpdatesTick(&g_app);
    CHECK(!strcmp(lastNotice(), "KaiCanvas 0.9.0 is out: Settings > About installs it."));
    appUpdatesValue(&g_app, value, sizeof(value));
    CHECK(!strcmp(value, "0.9.0 is out: A installs it"));
    appUpdatesActivate(&g_app);
    CHECK(asked() == 201);
    updateHostSet(UPDATE_DOWNLOADING, UPDATE_PLACE_LOOSE, "v0.9.0", "", 0.42f);
    appUpdatesValue(&g_app, value, sizeof(value));
    CHECK(!strcmp(value, "Downloading 0.9.0... 42%"));
    updateHostSet(UPDATE_INSTALL_FAILED, UPDATE_PLACE_LOOSE, "v0.9.0",
                  "The download didn't match GitHub's checksum: nothing was changed.", 0);
    appUpdatesTick(&g_app);
    CHECK(!strcmp(lastNotice(), "The download didn't match GitHub's checksum: nothing was changed."));
    updateHostSet(UPDATE_INSTALLED, UPDATE_PLACE_LOOSE, "v0.9.0", "", 1);
    appUpdatesTick(&g_app);
    CHECK(!strcmp(lastNotice(), "KaiCanvas 0.9.0 is installed: it runs from the next start.") &&
          !g_app.prefs.update_tag[0]);
    appUpdatesActivate(&g_app);
    CHECK(!strcmp(lastNotice(), "Close KaiCanvas and open it again to use the new version."));
}

// From anywhere else (hbmenu.nro, say): found, but never installed.
static void unknownPlace(void)
{
    freshApp(true, 0, "sdmc:/hbmenu.nro");
    updateHostSet(UPDATE_FOUND, UPDATE_PLACE_UNKNOWN, "v0.9.0", "", 0);
    appUpdatesTick(&g_app);
    CHECK(!strcmp(lastNotice(), "KaiCanvas 0.9.0 is out, on its GitHub page."));
    CHECK(!updateFetchInstall());
    appUpdatesActivate(&g_app);
    CHECK(asked() == 200);  // A looks again; nothing is installed.
}

void testUpdate(void)
{
    cutClean(FOLDER);
    mkdir(FOLDER, 0777);
    langUseEnglish();
    places();
    versions();
    releases();
    swap();
    atStart();
    quietLook();
    askedLook();
    unknownPlace();
}
