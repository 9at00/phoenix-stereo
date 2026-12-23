#include "app.h"
#include <stdio.h>
#include <string.h>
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
    settings s = {0};
    s.opt.bitrate = (int)get_dword(L"bitrate", DEFAULT_BITRATE);
    if (s.opt.bitrate < MIN_BITRATE) s.opt.bitrate = MIN_BITRATE;
    if (s.opt.bitrate > MAX_BITRATE) s.opt.bitrate = MAX_BITRATE;

    /* raw is the legacy master switch; the per-stage keys migrate from it */
    int raw = get_dword(L"raw", 1) != 0;
    s.opt.channels = (int)get_dword(L"audio_channels", 2);
    if (s.opt.channels != 1) s.opt.channels = 2;
    s.opt.complexity = (int)get_dword(L"complexity", DEFAULT_COMPLEXITY);
    if (s.opt.complexity < 0) s.opt.complexity = 0;
    if (s.opt.complexity > 10) s.opt.complexity = 10;
    s.opt.dtx = get_dword(L"dtx", 0) != 0;
    s.opt.frame_ms = FRAME_MS_FIXED;
    s.opt.aec   = get_dword(L"aec",   raw ? 0 : 1) != 0;
    s.opt.krisp = get_dword(L"krisp", raw ? 0 : 1) != 0;
    s.opt.agc   = get_dword(L"agc",   raw ? 0 : 1) != 0;
    s.opt.duck  = get_dword(L"duck",  raw ? 0 : 1) != 0;
    s.opt.vbr = get_dword(L"vbr", 0) != 0;
    s.opt.vbr_constraint = get_dword(L"vbr_constraint", 1) != 0;
    s.opt.fec = get_dword(L"fec", 0) != 0;
    s.opt.packet_loss = (int)get_dword(L"packet_loss", 0);
    if (s.opt.packet_loss < 0) s.opt.packet_loss = 0;
    if (s.opt.packet_loss > 100) s.opt.packet_loss = 100;
    s.opt.bandwidth = (int)get_dword(L"bandwidth", BW_FB_IDX);
    if (s.opt.bandwidth < BW_AUTO_IDX || s.opt.bandwidth > BW_FB_IDX) s.opt.bandwidth = BW_FB_IDX;
    s.opt.max_bandwidth = (int)get_dword(L"max_bandwidth", BW_FB_IDX);
    if (s.opt.max_bandwidth < BW_AUTO_IDX || s.opt.max_bandwidth > BW_FB_IDX) s.opt.max_bandwidth = BW_FB_IDX;
    s.opt.signal = (int)get_dword(L"signal", SIG_MUSIC_IDX);
    if (s.opt.signal < SIG_AUTO_IDX || s.opt.signal > SIG_MUSIC_IDX) s.opt.signal = SIG_MUSIC_IDX;
    s.opt.lsb_depth = (int)get_dword(L"lsb_depth", LSB_DEPTH_MAX);
    if (s.opt.lsb_depth < LSB_DEPTH_MIN) s.opt.lsb_depth = LSB_DEPTH_MIN;
    if (s.opt.lsb_depth > LSB_DEPTH_MAX) s.opt.lsb_depth = LSB_DEPTH_MAX;
    s.opt.prediction_disabled = get_dword(L"prediction_disabled", 0) != 0;
    s.opt.application = (int)get_dword(L"application", APP_VOIP_IDX);
    if (s.opt.application < APP_VOIP_IDX || s.opt.application > APP_LOWDELAY_IDX) s.opt.application = APP_VOIP_IDX;
    s.opt.raw   = engine_is_raw(&s.opt);

    s.channels = get_dword(L"channels", 0);
    s.lang = get_dword(L"lang", 1) ? 1 : 0;   /* 1 = Arabic (default), 0 = English */
    return s;
}

void save_settings(const settings *s)
{
    DWORD vals[] = {
        (DWORD)s->opt.bitrate,
        (DWORD)engine_is_raw(&s->opt),
        (DWORD)s->channels,
        (DWORD)(s->lang ? 1 : 0),
        (DWORD)s->opt.channels,
        (DWORD)s->opt.complexity,
        (DWORD)(s->opt.dtx ? 1 : 0),
        (DWORD)(s->opt.aec ? 1 : 0),
        (DWORD)(s->opt.krisp ? 1 : 0),
        (DWORD)(s->opt.agc ? 1 : 0),
        (DWORD)(s->opt.duck ? 1 : 0),
        (DWORD)(s->opt.vbr ? 1 : 0),
        (DWORD)(s->opt.vbr_constraint ? 1 : 0),
        (DWORD)(s->opt.fec ? 1 : 0),
        (DWORD)s->opt.packet_loss,
        (DWORD)s->opt.bandwidth,
        (DWORD)s->opt.max_bandwidth,
        (DWORD)s->opt.signal,
        (DWORD)s->opt.lsb_depth,
        (DWORD)(s->opt.prediction_disabled ? 1 : 0),
        (DWORD)s->opt.application,
    };
    static const wchar_t *const NAMES[] = {
        L"bitrate", L"raw", L"channels", L"lang", L"audio_channels", L"complexity",
        L"dtx", L"aec", L"krisp", L"agc", L"duck",
        L"vbr", L"vbr_constraint", L"fec", L"packet_loss",
        L"bandwidth", L"max_bandwidth", L"signal", L"lsb_depth",
        L"prediction_disabled", L"application",
    };
    for (size_t i = 0; i < sizeof vals / sizeof *vals; i++)
        RegSetKeyValueW(HKEY_CURRENT_USER, KEY, NAMES[i], REG_DWORD, &vals[i], sizeof vals[i]);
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

static int same_file(const wchar_t *a, const wchar_t *b)
{
    int same = 0;
    HANDLE fa = CreateFileW(a, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
    HANDLE fb = CreateFileW(b, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
    LARGE_INTEGER sa, sb;
    if (fa != INVALID_HANDLE_VALUE && fb != INVALID_HANDLE_VALUE &&
        GetFileSizeEx(fa, &sa) && GetFileSizeEx(fb, &sb) && sa.QuadPart == sb.QuadPart) {
        static BYTE ba[65536], bb[65536];
        same = 1;
        for (;;) {
            DWORD na = 0, nb = 0;
            if (!ReadFile(fa, ba, sizeof ba, &na, 0) || !ReadFile(fb, bb, sizeof bb, &nb, 0) ||
                na != nb || memcmp(ba, bb, na)) { same = 0; break; }
            if (!na) break;
        }
    }
    if (fa != INVALID_HANDLE_VALUE) CloseHandle(fa);
    if (fb != INVALID_HANDLE_VALUE) CloseHandle(fb);
    return same;
}

/* after the app updates itself, the auto-patch copy is still the old build: refresh it */
void auto_refresh(void)
{
    wchar_t dir[MAX_PATH], exe[MAX_PATH], self[MAX_PATH];
    if (!auto_enabled() || !app_dir(dir)) return;
    _snwprintf(exe, MAX_PATH, L"%ls\\" APP_NAME L".exe", dir);
    DWORD n = GetModuleFileNameW(0, self, MAX_PATH);
    if (!n || n >= MAX_PATH || !_wcsicmp(self, exe) || same_file(self, exe)) return;
    auto_set(1);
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
