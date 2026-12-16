#include "app.h"
#include "sunbird.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>

#define EXPORT __declspec(dllexport)

static SunbirdApi api;
static SRWLOCK    work = SRWLOCK_INIT;
static SRWLOCK    note = SRWLOCK_INIT;
static char       status[200] = "idle";
static char       last_line[160];
static int        booted = -1;
static volatile LONG live;

static void log_line(const char *line)
{
    snprintf(last_line, sizeof last_line, "%s", line);
    if (api.log) api.log(api.context, 2, (const uint8_t *)line, strlen(line));
}

static void set_status(const char *state, const char *text)
{
    AcquireSRWLockExclusive(&note);
    snprintf(status, sizeof status, "%s %s", state, text);
    ReleaseSRWLockExclusive(&note);
}

static int own_target(target *t)
{
    memset(t, 0, sizeof *t);
    DWORD n = GetModuleFileNameW(0, t->dir, MAX_PATH);
    if (!n || n >= MAX_PATH) return 0;
    wchar_t *slash = wcsrchr(t->dir, L'\\');
    if (!slash) return 0;
    *slash = 0;
    wchar_t *folder = wcsrchr(t->dir, L'\\');
    if (!folder) return 0;
    snprintf(t->version, sizeof t->version, "%ls", wcsncmp(folder + 1, L"phoenix-", 8) ? folder + 1 : folder + 9);
    *folder = 0;
    const wchar_t *root = wcsrchr(t->dir, L'\\');
    for (int c = 0; root && c < 4; c++) if (!_wcsicmp(root + 1, CHANNELS[c].dir)) t->channel = c;
    *folder = L'\\';
    read_state(t);
    return 1;
}

static int options_id(engine_options o) { return o.bitrate * 2 + (o.raw != 0); }

static void apply(int starting)
{
    char text[64];
    target t;
    engine_options want = load_settings().opt;
    AcquireSRWLockExclusive(&work);
    int found = own_target(&t) && t.state != ST_UNREADABLE;
    if (found && booted < 0 && !starting) booted = t.state == ST_PATCHED ? options_id(t.applied) : 0;
    if (!found) {
        set_status("failed", "discord_media_core.dll not found");
    } else if (t.state == ST_PATCHED && t.applied.bitrate == want.bitrate && t.applied.raw == want.raw) {
        snprintf(text, sizeof text, "stereo %d kbps%s", want.bitrate / 1000, want.raw ? " + raw audio" : "");
        if (starting) booted = options_id(want);
        set_status(booted == options_id(want) ? "active" : "restart", text);
    } else if (patch_target(&t, want, log_line)) {
        if (starting) booted = options_id(want);
        set_status(booted == options_id(want) ? "active" : "restart", last_line);
    } else {
        set_status("failed", last_line);
    }
    ReleaseSRWLockExclusive(&work);
}

static DWORD WINAPI worker(void *arg)
{
    (void)arg;
    if (live) apply(0);
    return 0;
}

EXPORT int sunbird_native_early(const SunbirdApi *a)
{
    api = *a;
    apply(1);
    return 0;
}

EXPORT int sunbird_native_init(const SunbirdApi *a)
{
    if (a->version != 1) return 1;
    api = *a;
    live = 1;
    return 0;
}

EXPORT void sunbird_native_unload(void)
{
    target t;
    live = 0;
    AcquireSRWLockExclusive(&work);
    if (own_target(&t) && t.state == ST_PATCHED) restore_target(&t, log_line);
    set_status("idle", "off");
    ReleaseSRWLockExclusive(&work);
}

EXPORT void stereo_apply(const uint8_t *arg, size_t len, sunbird_reply reply, void *slot)
{
    char b[32] = "";
    settings s = load_settings();
    int raw;
    (void)reply; (void)slot;
    memcpy(b, arg, len < sizeof b ? len : sizeof b - 1);
    if (sscanf(b, "%d %d", &s.opt.bitrate, &raw) != 2 || s.opt.bitrate < MIN_BITRATE || s.opt.bitrate > MAX_BITRATE) {
        set_status("failed", "bad options");
        return;
    }
    s.opt.raw = raw != 0;
    save_settings(&s);
    set_status("busy", "patching");
    HANDLE t = CreateThread(0, 0, worker, 0, 0, 0);
    if (t) CloseHandle(t);
    else set_status("failed", "cannot start a thread");
}

EXPORT void stereo_status(const uint8_t *arg, size_t len, sunbird_reply reply, void *slot)
{
    char b[sizeof status];
    (void)arg; (void)len;
    AcquireSRWLockShared(&note);
    memcpy(b, status, sizeof b);
    ReleaseSRWLockShared(&note);
    reply(slot, (const uint8_t *)b, strlen(b));
}
