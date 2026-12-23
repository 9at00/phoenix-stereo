#include "app.h"
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

#define DLL L"discord_media_core.dll"

const channel_info CHANNELS[4] = {
    {L"Discord", "stable"}, {L"DiscordPTB", "ptb"}, {L"DiscordCanary", "canary"}, {L"DiscordDevelopment", "development"},
};

static void join(wchar_t *out, const wchar_t *dir, const wchar_t *name) { _snwprintf(out, MAX_PATH, L"%ls\\%ls", dir, name); out[MAX_PATH - 1] = 0; }
static int exists(const wchar_t *p) { return GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES; }

static uint8_t *read_file(const wchar_t *path, size_t *n)
{
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE) return 0;
    LARGE_INTEGER size;
    uint8_t *d = 0;
    DWORD got = 0;
    if (GetFileSizeEx(f, &size) && size.QuadPart > 0 && size.QuadPart < (1 << 30)) d = malloc((size_t)size.QuadPart);
    if (d && (!ReadFile(f, d, (DWORD)size.QuadPart, &got, 0) || got != (DWORD)size.QuadPart)) { free(d); d = 0; }
    CloseHandle(f);
    *n = got;
    return d;
}

static int write_file(const wchar_t *path, const uint8_t *d, size_t n)
{
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD put = 0;
    int ok = WriteFile(f, d, (DWORD)n, &put, 0) && put == (DWORD)n && FlushFileBuffers(f);
    CloseHandle(f);
    if (!ok) DeleteFileW(path);
    return ok;
}

static void clean_old(const wchar_t *dir)
{
    wchar_t mask[MAX_PATH], p[MAX_PATH];
    WIN32_FIND_DATAW fd;
    join(mask, dir, DLL L".old*");
    HANDLE h = FindFirstFileW(mask, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do { join(p, dir, fd.cFileName); DeleteFileW(p); } while (FindNextFileW(h, &fd));
    FindClose(h);
}

static int swap_dll(const wchar_t *dir, const uint8_t *d, size_t n)
{
    wchar_t dll[MAX_PATH], tmp[MAX_PATH], old[MAX_PATH], name[64];
    join(dll, dir, DLL);
    join(tmp, dir, DLL L".new");
    clean_old(dir);
    _snwprintf(name, 64, DLL L".old%lu", GetTickCount());
    join(old, dir, name);
    if (!write_file(tmp, d, n)) return 0;
    if (!MoveFileExW(dll, old, 0)) { DeleteFileW(tmp); return 0; }
    if (!MoveFileExW(tmp, dll, MOVEFILE_WRITE_THROUGH)) { MoveFileExW(old, dll, 0); DeleteFileW(tmp); return 0; }
    DeleteFileW(old);
    return 1;
}

void read_state(target *t)
{
    wchar_t dll[MAX_PATH], bak[MAX_PATH];
    size_t n;
    join(dll, t->dir, DLL);
    join(bak, t->dir, DLL L".stock.bak");
    uint8_t *d = read_file(dll, &n);
    if (!d) { t->state = ST_UNREADABLE; return; }
    if (engine_marker(d, n, &t->applied)) t->state = ST_PATCHED;
    else t->state = exists(bak) ? ST_MODIFIED : ST_STOCK;
    free(d);
}

int scan_targets(target *out, int max)
{
    wchar_t base[MAX_PATH], root[MAX_PATH], mask[MAX_PATH], dll[MAX_PATH];
    int count = 0;
    DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (!len || len >= MAX_PATH) return 0;
    for (int c = 0; c < 4; c++) {
        WIN32_FIND_DATAW fd;
        join(root, base, CHANNELS[c].dir);
        join(mask, root, L"phoenix-*");
        HANDLE h = FindFirstFileW(mask, &fd);
        if (h == INVALID_HANDLE_VALUE) continue;
        do {
            if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || count == max) continue;
            target *t = &out[count];
            memset(t, 0, sizeof *t);
            join(t->dir, root, fd.cFileName);
            join(dll, t->dir, DLL);
            if (!exists(dll)) continue;
            t->channel = c;
            t->checked = 1;
            snprintf(t->version, sizeof t->version, "%ls", fd.cFileName + 8);
            read_state(t);
            count++;
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    return count;
}

int patch_target(const target *t, engine_options opt, log_fn log)
{
    wchar_t dll[MAX_PATH], bak[MAX_PATH], tmp[MAX_PATH];
    char line[160];
    const char *name = CHANNELS[t->channel].name;
    size_t n = 0;
    int ok = 0, from_bak = 0;
    join(dll, t->dir, DLL);
    join(bak, t->dir, DLL L".stock.bak");
    join(tmp, t->dir, DLL L".stock.tmp");

    uint8_t *d = read_file(dll, &n);
    if (!d) { snprintf(line, sizeof line, "%s: cannot read the dll", name); log(line); return 0; }

    engine_result r = {ENGINE_ALREADY, "", 0, 0};
    uint8_t *stock = 0;
    size_t stock_n = n;
    if (!engine_marker(d, n, 0)) {
        stock = malloc(n);
        if (stock) { memcpy(stock, d, n); r = engine_patch(d, n, opt); }
    }
    if (r.code != ENGINE_OK && exists(bak)) {
        free(d); free(stock); stock = 0;
        d = read_file(bak, &n);
        from_bak = 1;
        if (!d) { snprintf(line, sizeof line, "%s: cannot read the backup", name); log(line); return 0; }
        r = engine_patch(d, n, opt);
    }

    if (r.code == ENGINE_ALREADY) {
        snprintf(line, sizeof line, "%s: patched but the backup is missing, reinstall discord", name);
    } else if (r.code != ENGINE_OK) {
        snprintf(line, sizeof line, "%s: %s not supported (%s). nothing changed", name, t->version, r.detail);
    } else if (!from_bak && !(write_file(tmp, stock, stock_n) && MoveFileExW(tmp, bak, MOVEFILE_REPLACE_EXISTING))) {
        snprintf(line, sizeof line, "%s: cannot write the backup. nothing changed", name);
    } else if (!swap_dll(t->dir, d, n)) {
        snprintf(line, sizeof line, "%s: cannot replace the dll (error %lu). nothing changed", name, GetLastError());
        if (!from_bak) DeleteFileW(bak);
    } else {
        ok = 1;
        if (r.skipped) snprintf(line, sizeof line, "%s: patched, %d optional voice fix(es) missing in this build", name, r.skipped);
        else snprintf(line, sizeof line, "%s: patched, %s %d kbps cx%d%s", name, opt.channels == 1 ? "mono" : "stereo",
                      opt.bitrate / 1000, opt.complexity, engine_is_raw(&opt) ? " + raw audio" : "");
    }
    log(line);
    free(d);
    free(stock);
    return ok;
}

int restore_target(const target *t, log_fn log)
{
    wchar_t bak[MAX_PATH];
    char line[160];
    const char *name = CHANNELS[t->channel].name;
    size_t n;
    int ok = 0;
    join(bak, t->dir, DLL L".stock.bak");
    uint8_t *d = read_file(bak, &n);
    if (!d) {
        snprintf(line, sizeof line, t->state == ST_STOCK ? "%s: already stock" : "%s: no backup found, reinstall discord", name);
        ok = t->state == ST_STOCK;
    } else if (!swap_dll(t->dir, d, n)) {
        snprintf(line, sizeof line, "%s: cannot replace the dll (error %lu)", name, GetLastError());
    } else {
        DeleteFileW(bak);
        snprintf(line, sizeof line, "%s: stock dll restored", name);
        ok = 1;
    }
    log(line);
    free(d);
    return ok;
}

static int for_each_process(const target *t, int kill)
{
    int count = 0;
    size_t len = wcslen(t->dir);
    PROCESSENTRY32W pe = {.dwSize = sizeof pe};
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    for (BOOL more = Process32FirstW(snap, &pe); more; more = Process32NextW(snap, &pe)) {
        wchar_t path[MAX_PATH];
        DWORD n = MAX_PATH;
        HANDLE p = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | (kill ? PROCESS_TERMINATE : 0), FALSE, pe.th32ProcessID);
        if (!p) continue;
        if (QueryFullProcessImageNameW(p, 0, path, &n) && n > len && !_wcsnicmp(path, t->dir, len) && path[len] == L'\\')
            count += kill ? TerminateProcess(p, 0) != 0 : 1;
        CloseHandle(p);
    }
    CloseHandle(snap);
    return count;
}

int running_count(const target *t) { return for_each_process(t, 0); }
int quit_discord(const target *t) { return for_each_process(t, 1); }
