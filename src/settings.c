#include "app.h"
#include <stdio.h>
#include <wchar.h>

#define KEY   L"Software\\phoenix-stereo"
#define RUN   L"Software\\Microsoft\\Windows\\CurrentVersion\\Run"
#define EVENT L"Local\\phoenix-stereo-watch-stop"
#define MUTEX L"Local\\phoenix-stereo-watch"
#define WATCH_PERIOD 10000

static DWORD get_dword(const wchar_t *name, DWORD def)
{
    DWORD v, n = sizeof v;
    return RegGetValueW(HKEY_CURRENT_USER, KEY, name, RRF_RT_REG_DWORD, 0, &v, &n) ? def : v;
}

settings load_settings(void)
{
    settings s;
    s.opt.bitrate = (int)get_dword(L"bitrate", DEFAULT_BITRATE);
    s.opt.raw = get_dword(L"raw", 1) != 0;
    s.channels = get_dword(L"channels", 0);
    return s;
}

void save_settings(const settings *s)
{
    DWORD b = (DWORD)s->opt.bitrate, r = (DWORD)s->opt.raw, c = s->channels;
    RegSetKeyValueW(HKEY_CURRENT_USER, KEY, L"bitrate", REG_DWORD, &b, sizeof b);
    RegSetKeyValueW(HKEY_CURRENT_USER, KEY, L"raw", REG_DWORD, &r, sizeof r);
    RegSetKeyValueW(HKEY_CURRENT_USER, KEY, L"channels", REG_DWORD, &c, sizeof c);
}

static int app_dir(wchar_t *dir)
{
    wchar_t base[MAX_PATH];
    DWORD len = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (!len || len > MAX_PATH - 64) return 0;
    _snwprintf(dir, MAX_PATH, L"%ls\\" APP_NAME, base);
    return 1;
}

int auto_enabled(void)
{
    return RegGetValueW(HKEY_CURRENT_USER, RUN, APP_NAME, RRF_RT_REG_SZ, 0, 0, 0) == ERROR_SUCCESS;
}

static void stop_watcher(void)
{
    HANDLE e = OpenEventW(EVENT_MODIFY_STATE, FALSE, EVENT);
    if (e) { SetEvent(e); CloseHandle(e); }
    for (int i = 0; i < 50; i++) {
        HANDLE m = OpenMutexW(SYNCHRONIZE, FALSE, MUTEX);
        if (!m) break;
        CloseHandle(m);
        Sleep(100);
    }
    Sleep(100);
}

int auto_set(int on)
{
    wchar_t dir[MAX_PATH], exe[MAX_PATH], self[MAX_PATH], cmd[MAX_PATH + 16];
    if (!app_dir(dir)) return 0;
    _snwprintf(exe, MAX_PATH, L"%ls\\" APP_NAME L".exe", dir);
    GetModuleFileNameW(0, self, MAX_PATH);
    int from_copy = !_wcsicmp(self, exe);
    stop_watcher();

    if (!on) {
        wchar_t logf[MAX_PATH];
        RegDeleteKeyValueW(HKEY_CURRENT_USER, RUN, APP_NAME);
        _snwprintf(logf, MAX_PATH, L"%ls\\watch.log", dir);
        DeleteFileW(logf);
        if (!from_copy) { DeleteFileW(exe); RemoveDirectoryW(dir); }
        return 1;
    }
    CreateDirectoryW(dir, 0);
    if (!from_copy && !CopyFileW(self, exe, FALSE)) return 0;
    int n = _snwprintf(cmd, MAX_PATH + 16, L"\"%ls\" --watch", exe);
    if (RegSetKeyValueW(HKEY_CURRENT_USER, RUN, APP_NAME, REG_SZ, cmd, (DWORD)(n + 1) * sizeof *cmd)) return 0;
    STARTUPINFOW si = {.cb = sizeof si};
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(exe, cmd, 0, 0, FALSE, 0, 0, dir, &si, &pi)) return 0;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
}

static void watch_log(const char *line)
{
    wchar_t dir[MAX_PATH], path[MAX_PATH];
    if (!app_dir(dir)) return;
    _snwprintf(path, MAX_PATH, L"%ls\\watch.log", dir);
    FILE *f = _wfopen(path, L"a");
    if (!f) return;
    SYSTEMTIME t;
    GetLocalTime(&t);
    fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d  %s\n", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond, line);
    fclose(f);
}

static unsigned folders_hash(void)
{
    wchar_t base[MAX_PATH], mask[MAX_PATH];
    unsigned h = 2166136261u;
    if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) return 0;
    for (int c = 0; c < 4; c++) {
        WIN32_FIND_DATAW fd;
        _snwprintf(mask, MAX_PATH, L"%ls\\%ls\\phoenix-*", base, CHANNELS[c].dir);
        HANDLE f = FindFirstFileW(mask, &fd);
        if (f == INVALID_HANDLE_VALUE) continue;
        do {
            h = (h ^ (unsigned)c) * 16777619u;
            for (const wchar_t *p = fd.cFileName; *p; p++) h = (h ^ *p) * 16777619u;
        } while (FindNextFileW(f, &fd));
        FindClose(f);
    }
    return h;
}

int watch_main(void)
{
    HANDLE m = CreateMutexW(0, FALSE, MUTEX);
    if (GetLastError() == ERROR_ALREADY_EXISTS) { CloseHandle(m); return 0; }
    HANDLE stop = CreateEventW(0, TRUE, FALSE, EVENT);
    unsigned done = 0, last = 0;
    do {
        unsigned now = folders_hash();
        if (now != done && now == last) {
            target t[MAX_TARGETS];
            int n = scan_targets(t, MAX_TARGETS);
            settings s = load_settings();
            for (int i = 0; i < n; i++)
                if ((s.channels >> t[i].channel & 1) && t[i].state == ST_STOCK) patch_target(&t[i], s.opt, watch_log);
            done = now;
        }
        last = now;
    } while (WaitForSingleObject(stop, WATCH_PERIOD) == WAIT_TIMEOUT);
    CloseHandle(stop);
    CloseHandle(m);
    return 0;
}
