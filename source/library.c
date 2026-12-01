// SPDX-License-Identifier: AGPL-3.0-or-later
#include "library.h"

#include <ctype.h>
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "applog.h"
#include "fileio.h"

#define PATH_LIMIT 640
#define BAD_MAX 99
#define NAME_LENGTH 11  // "nb-XXXXXXXX".

typedef struct {
    char text[PATH_LIMIT];
} Path;

static Path fileOf(const char *folder, const char *name, const char *extension)
{
    Path p;
    int n = snprintf(p.text, sizeof(p.text), "%s/%s%s", folder, name, extension);
    if (n < 0 || n >= (int)sizeof(p.text))
        p.text[0] = 0;
    return p;
}

static Path trashOf(const char *folder)
{
    return fileOf(folder, "trash", "");
}

bool libraryPath(const char *folder, const char *name, char *out, size_t size)
{
    int n = snprintf(out, size, "%s/%s.kcv", folder, name);
    return n > 0 && (size_t)n < size;
}

bool libraryMakeFolders(const char *folder)
{
    mkdir(folder, 0777);
    mkdir(trashOf(folder).text, 0777);
    struct stat st;
    return stat(folder, &st) == 0 && S_ISDIR(st.st_mode);
}

// True for "nb-XXXXXXXX<extension>": its name into out.
static bool nameOf(const char *file, const char *extension, char *out)
{
    if (strlen(file) != NAME_LENGTH + strlen(extension) || strncmp(file, "nb-", 3) ||
        strcmp(file + NAME_LENGTH, extension))
        return false;
    for (int i = 3; i < NAME_LENGTH; i++)
        if (!isxdigit((unsigned char)file[i]))
            return false;
    snprintf(out, LIBRARY_NAME_MAX, "%.*s", NAME_LENGTH, file);
    return true;
}

// --- Listing ---

// False for what isn't to be shown: a file left empty by a power cut while it was made.
static bool readEntry(const char *folder, LibraryEntry *e)
{
    struct stat st;
    Path path = fileOf(folder, e->name, ".kcv");
    if (stat(path.text, &st) != 0 || st.st_size == 0)
        return false;
    e->has_backup = libraryHasBackup(folder, e->name);
    Store *s = storeOpen(path.text, false, &e->error);
    if (!s)
        return true;
    NotebookInfo info;
    if (storeLoadInfo(s, &info)) {
        snprintf(e->title, sizeof(e->title), "%s", info.title);
        e->modified = info.modified;
        e->page_count = info.page_count;
        notebookInfoFree(&info);
        storeLoadThumb(s, &e->thumb);
    } else {
        e->error = storeLastError(s);
    }
    storeClose(s);
    return true;
}

void libraryScan(const char *folder, LibraryList *out)
{
    *out = (LibraryList){0};
    DIR *d = opendir(folder);
    out->entries = d ? calloc(LIBRARY_MAX, sizeof(*out->entries)) : NULL;
    // The names first: no file is opened while the folder is being read.
    for (struct dirent *f; out->entries && out->count < LIBRARY_MAX && (f = readdir(d)) != NULL;)
        out->count += nameOf(f->d_name, ".kcv", out->entries[out->count].name);
    if (d)
        closedir(d);
    int kept = 0;
    for (int i = 0; i < out->count; i++) {
        LibraryEntry e = out->entries[i];
        if (readEntry(folder, &e))
            out->entries[kept++] = e;
    }
    out->count = kept;
}

void libraryListFree(LibraryList *list)
{
    for (int i = 0; i < list->count; i++)
        free(list->entries[i].thumb.pixels);
    free(list->entries);
    *list = (LibraryList){0};
}

bool libraryNewName(const char *folder, char *out)
{
    for (int tries = 0; tries < 100; tries++) {
        unsigned v = ((unsigned)rand() & 0xFFFF) << 16 | ((unsigned)rand() & 0xFFFF);
        snprintf(out, LIBRARY_NAME_MAX, "nb-%08X", v);
        if (!fileExists(fileOf(folder, out, ".kcv").text) &&
            !fileExists(fileOf(trashOf(folder).text, out, ".kcv").text))
            return true;
    }
    return false;
}

// --- Moving ---

static const char *const EXTRAS[] = {".kcv-journal", ".bak1", ".bak2", ".bak3"};
#define EXTRA_COUNT ((int)(sizeof(EXTRAS) / sizeof(EXTRAS[0])))

// The notebook first or last: a hot journal must never be left without its notebook, nor beside another.
static bool moveBetween(const char *from, const char *to, const char *name)
{
    if (fileExists(fileOf(to, name, ".kcv").text))
        return false;
    for (int i = 0; i < EXTRA_COUNT; i++) {
        Path a = fileOf(from, name, EXTRAS[i]), b = fileOf(to, name, EXTRAS[i]);
        if (!fileExists(a.text))
            continue;
        fileRemove(b.text);
        if (rename(a.text, b.text) != 0)
            appLog("library: couldn't move %s", a.text);
    }
    return rename(fileOf(from, name, ".kcv").text, fileOf(to, name, ".kcv").text) == 0;
}

bool libraryTrash(const char *folder, const char *name)
{
    libraryMakeFolders(folder);
    return moveBetween(folder, trashOf(folder).text, name);
}

bool libraryUntrash(const char *folder, const char *name)
{
    return moveBetween(trashOf(folder).text, folder, name);
}

bool libraryDelete(const char *folder, const char *name)
{
    Path trash = trashOf(folder);
    for (int i = 0; i < EXTRA_COUNT; i++)
        fileRemove(fileOf(trash.text, name, EXTRAS[i]).text);
    return fileRemove(fileOf(trash.text, name, ".kcv").text);
}

// --- Backups ---

static Path backupOf(const char *folder, const char *name, int n)
{
    char extension[8];
    snprintf(extension, sizeof(extension), ".bak%d", n);
    return fileOf(folder, name, extension);
}

bool libraryHasBackup(const char *folder, const char *name)
{
    for (int i = 1; i <= LIBRARY_BACKUPS; i++)
        if (fileExists(backupOf(folder, name, i).text))
            return true;
    return false;
}

bool libraryBackupIfDue(Store *s, const char *folder, const char *name, int64_t now)
{
    NotebookInfo info;
    if (!storeLoadInfo(s, &info))
        return false;
    int64_t last = info.backed_up;
    notebookInfoFree(&info);
    bool has = fileExists(backupOf(folder, name, 1).text);
    if (has && now >= last && now - last < LIBRARY_BACKUP_SECONDS)
        return true;
    Path fresh = fileOf(folder, name, ".bak0");
    if (!storeBackup(s, fresh.text))
        return false;
    for (int i = LIBRARY_BACKUPS; i >= 1; i--) {  // .bak0 becomes .bak1, and so on: the oldest goes.
        Path a = backupOf(folder, name, i - 1), b = backupOf(folder, name, i);
        if (!fileExists(a.text))
            continue;
        if (!fileRemove(b.text) || rename(a.text, b.text) != 0)
            return false;
    }
    return storeSetNumber(s, "backed_up", now);
}

static bool opensWell(const char *path)
{
    StoreError error;
    Store *s = storeOpen(path, true, &error);
    storeClose(s);
    return s != NULL;
}

// Where a damaged notebook is kept: the first .badN not used.
static bool setAside(const char *folder, const char *name)
{
    for (int i = 1; i <= BAD_MAX; i++) {
        char extension[24];
        snprintf(extension, sizeof(extension), ".bad%d", i);
        Path bad = fileOf(folder, name, extension), journal = fileOf(folder, name, ".kcv-journal");
        if (fileExists(bad.text))
            continue;
        strcat(extension, "-journal");
        if (fileExists(journal.text) && rename(journal.text, fileOf(folder, name, extension).text) != 0)
            return false;  // Left there it would be played back onto the backup.
        return rename(fileOf(folder, name, ".kcv").text, bad.text) == 0;
    }
    return false;
}

bool libraryRestore(const char *folder, const char *name)
{
    for (int i = 1; i <= LIBRARY_BACKUPS; i++) {
        Path backup = backupOf(folder, name, i);
        Path journal = {{0}};
        snprintf(journal.text, sizeof(journal.text), "%.600s-journal", backup.text);
        bool good = fileExists(backup.text) && opensWell(backup.text);
        fileRemove(journal.text);
        if (good)
            return setAside(folder, name) && fileCopy(backup.text, fileOf(folder, name, ".kcv").text);
    }
    return false;
}

void libraryRecover(const char *folder)
{
    static char names[64][LIBRARY_NAME_MAX];
    int count = 0;
    DIR *d = opendir(folder);
    for (struct dirent *f; d && count < 64 && (f = readdir(d)) != NULL;)
        count += nameOf(f->d_name, ".kcv.part", names[count]);
    if (d)
        closedir(d);
    for (int i = 0; i < count; i++) {
        Path part = fileOf(folder, names[i], ".kcv.part"), path = fileOf(folder, names[i], ".kcv");
        Path journal = fileOf(folder, names[i], ".kcv.part-journal");
        if (!fileExists(path.text) && opensWell(part.text)) {
            if (rename(part.text, path.text) != 0)
                appLog("library: couldn't recover %s", part.text);
        } else if (fileExists(path.text)) {
            fileRemove(part.text);
        }
        fileRemove(journal.text);
    }
}
