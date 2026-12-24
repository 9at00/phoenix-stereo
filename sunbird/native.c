/*
 * Sunbird native library for phoenix-stereo.js.
 * Runs engine.c over a copy of discord_media_core.dll and writes the differences
 * into the loaded module. Discord's files on disk are not modified.
 *
 * Discord fixes the microphone's channel count when its engine starts, a quarter
 * second into the launch and before plugins run. So sunbird_native_early patches
 * the module as it is loaded, with the settings saved by the last stereo_apply.
 *
 * ponytail: threads are only checked for standing inside a patched byte range;
 * a proper instruction-boundary relocation is not attempted.
 */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/engine.h"

#define EXPORT __declspec(dllexport)
#define MODULE_NAME L"discord_media_core.dll"
#define MAX_PATCHES 512
#define MAX_RUN     64
#define MAX_THREADS 1024

typedef void (*reply_fn)(void *slot, const uint8_t *bytes, size_t len);

typedef struct { uint8_t *at; uint32_t len; uint8_t old[MAX_RUN], fresh[MAX_RUN]; } patch;

static SRWLOCK lock = SRWLOCK_INIT;      /* status_text, wanted, pending */
static SRWLOCK patching = SRWLOCK_INIT;  /* patches: the plugin and the loading thread can meet */
static patch patches[MAX_PATCHES];
static int patch_count;
static char status_text[200] = "off not applied yet";
static engine_options wanted;
static int pending;
static HANDLE worker;
static volatile LONG stopping;
static int started_early;     /* patched before the engine started, so the microphone is stereo */
static engine_options applied;
static void *load_watch;

static void set_status(const char *state, const char *text)
{
    AcquireSRWLockExclusive(&lock);
    snprintf(status_text, sizeof status_text, "%s %s", state, text);
    ReleaseSRWLockExclusive(&lock);
}

static int write_bytes(int revert)
{
    DWORD old[MAX_PATCHES];
    int opened = 0, ok = 0;
    while (opened < patch_count &&
           VirtualProtect(patches[opened].at, patches[opened].len, PAGE_EXECUTE_READWRITE, &old[opened]))
        opened++;
    if (opened == patch_count) {
        for (int p = 0; p < patch_count; p++)
            for (uint32_t k = 0; k < patches[p].len; k++)
                patches[p].at[k] = revert ? patches[p].old[k] : patches[p].fresh[k];
        ok = 1;
    }
    while (opened-- > 0) {
        DWORD unused;
        VirtualProtect(patches[opened].at, patches[opened].len, old[opened], &unused);
        FlushInstructionCache(GetCurrentProcess(), patches[opened].at, patches[opened].len);
    }
    return ok;
}

/* no allocation or CRT calls between suspend and resume: a suspended thread may own the heap lock */
static int write_patches(int revert)
{
    static HANDLE threads[MAX_THREADS];
    int count = 0, ok = 0;
    DWORD pid = GetCurrentProcessId(), self = GetCurrentThreadId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    THREADENTRY32 te = {.dwSize = sizeof te};
    for (BOOL more = Thread32First(snap, &te); more && count < MAX_THREADS; more = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == self) continue;
        HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, te.th32ThreadID);
        if (t) threads[count++] = t;
    }
    CloseHandle(snap);

    for (int attempt = 0; attempt < 50 && !ok; attempt++) {
        int busy = 0;
        for (int i = 0; i < count; i++) {
            if (SuspendThread(threads[i]) == (DWORD)-1) continue;
            CONTEXT c;
            c.ContextFlags = CONTEXT_CONTROL;
            if (!GetThreadContext(threads[i], &c)) continue;
            for (int p = 0; p < patch_count; p++) {
                uint8_t *ip = (uint8_t *)c.Rip;
                if (ip > patches[p].at && ip < patches[p].at + patches[p].len) busy = 1;
            }
        }
        if (!busy) ok = write_bytes(revert);
        for (int i = 0; i < count; i++) ResumeThread(threads[i]);
        if (!ok) Sleep(10);
    }
    for (int i = 0; i < count; i++) CloseHandle(threads[i]);
    return ok;
}

static int revert_all(void)
{
    if (patch_count && !write_patches(1)) return 0;
    patch_count = 0;
    return 1;
}

static uint8_t *read_all(const wchar_t *path, size_t *n)
{
    HANDLE f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE) return 0;
    DWORD size = GetFileSize(f, 0), got = 0;
    uint8_t *d = size != INVALID_FILE_SIZE ? malloc(size) : 0;
    if (d && (!ReadFile(f, d, size, &got, 0) || got != size)) { free(d); d = 0; }
    CloseHandle(f);
    *n = size;
    return d;
}

/* turns the differences between the two file images into patches of the loaded module */
static const char *collect(uint8_t *base, const uint8_t *before, const uint8_t *after)
{
    const IMAGE_NT_HEADERS64 *nt = (const void *)(before + ((const IMAGE_DOS_HEADER *)before)->e_lfanew);
    const IMAGE_SECTION_HEADER *s = IMAGE_FIRST_SECTION(nt);
    for (int i = 0; i < nt->FileHeader.NumberOfSections; i++, s++) {
        const uint8_t *a = before + s->PointerToRawData, *b = after + s->PointerToRawData;
        uint8_t *live = base + s->VirtualAddress;
        for (uint32_t k = 0; k < s->SizeOfRawData;) {
            if (a[k] == b[k]) { k++; continue; }
            if (patch_count == MAX_PATCHES) return "too many changes";
            patch *p = &patches[patch_count++];
            p->at = live + k;
            p->len = 0;
            while (k < s->SizeOfRawData && a[k] != b[k] && p->len < MAX_RUN) {
                if (live[k] != a[k]) return "Discord's audio engine is already modified in memory";
                p->old[p->len] = a[k];
                p->fresh[p->len++] = b[k++];
            }
        }
    }
    return 0;
}

/* `loading`: the module is just being mapped and nothing in it has run yet */
static void apply_now(uint8_t *module, const wchar_t *path, engine_options opt, int loading)
{
    size_t n = 0;
    uint8_t *before, *after;
    const char *error = 0;
    char detail[160];

    if (patch_count && !memcmp(&opt, &applied, sizeof opt)) goto done;
    if (!revert_all()) { set_status("failed", "could not undo the previous settings"); return; }
    if (!(before = read_all(path, &n))) { set_status("failed", "cannot read discord_media_core.dll"); return; }
    after = malloc(n);
    if (!after) { free(before); set_status("failed", "out of memory"); return; }
    memcpy(after, before, n);

    engine_result r = engine_patch(after, n, opt);
    if (r.code == ENGINE_ALREADY)
        error = "the file on disk is already patched: restore it in the Phoenix Stereo app";
    else if (r.code != ENGINE_OK) {
        snprintf(detail, sizeof detail, "this Discord build is not supported (%s)", r.detail);
        error = detail;
    } else
        error = collect(module, before, after);

    if (error) patch_count = 0;
    else if (!(loading ? write_bytes(0) : write_patches(0))) {
        patch_count = 0;
        error = "could not write to the audio engine";
    }
    free(before);
    free(after);
    if (error) { set_status("failed", error); return; }
    applied = opt;
    if (loading) started_early = 1;

done:
    if (!started_early) { set_status("restart", "the microphone turns stereo on the next start"); return; }
    snprintf(detail, sizeof detail, "%d kbps%s. Rejoin voice to use it",
             opt.bitrate / 1000, engine_is_raw(&opt) ? ", raw" : "");
    set_status("active", detail);
}

/* ---- starting before Discord ---- */

typedef struct { USHORT Length, MaximumLength; wchar_t *Buffer; } ustring;
typedef struct { ULONG Flags; const ustring *FullDllName, *BaseDllName; void *DllBase; ULONG SizeOfImage; } dll_loaded;
typedef void (CALLBACK *dll_notify)(ULONG reason, const dll_loaded *data, void *context);
typedef LONG (NTAPI *register_fn)(ULONG flags, dll_notify notify, void *context, void **cookie);

static int settings_path(wchar_t *path)
{
    HMODULE self;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            (const wchar_t *)&lock, &self)) return 0;
    DWORD n = GetModuleFileNameW(self, path, MAX_PATH);
    if (!n || n + 5 > MAX_PATH) return 0;
    wcscpy(path + n, L".cfg");
    return 1;
}

static void save_settings(const char *text)
{
    wchar_t path[MAX_PATH];
    if (!settings_path(path)) return;
    HANDLE f = CreateFileW(path, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, 0, 0);
    if (f == INVALID_HANDLE_VALUE) return;
    DWORD put;
    WriteFile(f, text, (DWORD)strlen(text), &put, 0);
    CloseHandle(f);
}

static engine_options read_options(const char *text)
{
    int bitrate = DEFAULT_BITRATE, raw = 1;
    sscanf(text, "%d %d", &bitrate, &raw);

    /* same defaults as the desktop app */
    engine_options o;
    memset(&o, 0, sizeof o);
    o.bitrate = bitrate;
    o.channels = 2;
    o.complexity = DEFAULT_COMPLEXITY;
    o.frame_ms = FRAME_MS_FIXED;
    o.vbr_constraint = 1;
    o.bandwidth = o.max_bandwidth = BW_FB_IDX;
    o.signal = SIG_MUSIC_IDX;
    o.lsb_depth = LSB_DEPTH_MAX;
    o.application = APP_VOIP_IDX;
    engine_set_raw(&o, raw);
    return o;
}

/* runs on the loading thread, after the module is mapped and before its own code */
static void CALLBACK on_dll(ULONG reason, const dll_loaded *data, void *context)
{
    (void)context;
    if (reason != 1 || started_early || stopping) return;
    const ustring *name = data->BaseDllName, *full = data->FullDllName;
    size_t len = sizeof MODULE_NAME / sizeof(wchar_t) - 1;
    wchar_t path[MAX_PATH];
    if (name->Length != len * sizeof(wchar_t) || _wcsnicmp(name->Buffer, MODULE_NAME, len)) return;
    if (full->Length >= sizeof path) return;
    memcpy(path, full->Buffer, full->Length);
    path[full->Length / sizeof(wchar_t)] = 0;
    AcquireSRWLockShared(&lock);
    engine_options opt = wanted;
    ReleaseSRWLockShared(&lock);
    AcquireSRWLockExclusive(&patching);
    apply_now(data->DllBase, path, opt, 1);
    ReleaseSRWLockExclusive(&patching);
}

EXPORT int sunbird_native_early(const void *api)
{
    (void)api;
    wchar_t path[MAX_PATH];
    char *text;
    size_t n = 0;
    if (!settings_path(path) || !(text = (char *)read_all(path, &n))) return 0;
    char line[32] = {0};
    memcpy(line, text, n < sizeof line - 1 ? n : sizeof line - 1);
    free(text);
    wanted = read_options(line);

    HMODULE module = GetModuleHandleW(MODULE_NAME);
    if (module) {
        if (GetModuleFileNameW(module, path, MAX_PATH)) apply_now((uint8_t *)module, path, wanted, 1);
        return 0;
    }
    register_fn watch = (register_fn)(void *)GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "LdrRegisterDllNotification");
    if (watch) watch(0, on_dll, 0, &load_watch);
    return 0;
}

/* ---- on the plugin's request ---- */

static DWORD WINAPI run(void *unused)
{
    (void)unused;
    for (int waited = 0; !stopping; waited++) {
        HMODULE module = GetModuleHandleW(MODULE_NAME);
        AcquireSRWLockExclusive(&lock);
        int todo = pending && module;
        engine_options opt = wanted;
        if (todo) pending = 0;
        ReleaseSRWLockExclusive(&lock);
        wchar_t path[MAX_PATH];
        if (todo && GetModuleFileNameW(module, path, MAX_PATH)) {
            AcquireSRWLockExclusive(&patching);
            apply_now((uint8_t *)module, path, opt, 0);
            ReleaseSRWLockExclusive(&patching);
        }
        else if (!module && waited == 100) set_status("waiting", "join a voice channel to load Discord's audio engine");
        Sleep(100);
    }
    return 0;
}

EXPORT void stereo_apply(const uint8_t *arg, size_t len, reply_fn reply, void *slot)
{
    (void)reply; (void)slot;
    char text[32] = {0};
    memcpy(text, arg, len < sizeof text - 1 ? len : sizeof text - 1);
    engine_options o = read_options(text);
    save_settings(text);

    AcquireSRWLockExclusive(&lock);
    wanted = o;
    pending = 1;
    snprintf(status_text, sizeof status_text, "busy applying");
    if (!worker) worker = CreateThread(0, 0, run, 0, 0, 0);
    if (!worker) snprintf(status_text, sizeof status_text, "failed cannot start a thread");
    ReleaseSRWLockExclusive(&lock);
}

EXPORT void stereo_status(const uint8_t *arg, size_t len, reply_fn reply, void *slot)
{
    (void)arg; (void)len;
    char copy[sizeof status_text];
    AcquireSRWLockShared(&lock);
    memcpy(copy, status_text, sizeof copy);
    ReleaseSRWLockShared(&lock);
    reply(slot, (const uint8_t *)copy, strlen(copy));
}

EXPORT int sunbird_native_init(const void *api)
{
    (void)api;
    stopping = 0;
    return 0;
}

EXPORT void sunbird_native_unload(void)
{
    stopping = 1;
    if (worker) {
        WaitForSingleObject(worker, 5000);
        CloseHandle(worker);
        worker = 0;
    }
    pending = 0;
    AcquireSRWLockExclusive(&patching);
    revert_all();
    ReleaseSRWLockExclusive(&patching);
    set_status("off", "unloaded");
}
