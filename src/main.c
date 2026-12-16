#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>
#include <shellapi.h>

static HANDLE out;

static void say(const char *line)
{
    DWORD n;
    WriteFile(out, line, (DWORD)strlen(line), &n, 0);
    WriteFile(out, "\r\n", 2, &n, 0);
}

static int usage(void)
{
    say("phoenix-stereo " APP_VERSION " - made by yvq & fy5\r\n"
        "  --status\r\n"
        "  --patch   [--channel stable|ptb|canary|development] [--bitrate 64..510] [--raw 0|1]\r\n"
        "  --restore [--channel ...]\r\n"
        "  --auto 0|1");
    return 2;
}

int cli_main(int argc, wchar_t **argv)
{
    enum { NONE, STATUS, PATCH, RESTORE, AUTO } action = NONE;
    settings s = load_settings();
    int only = -1, on = 0, ok = 1;

    out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (!out || out == INVALID_HANDLE_VALUE) { AttachConsole(ATTACH_PARENT_PROCESS); out = GetStdHandle(STD_OUTPUT_HANDLE); }

    for (int i = 1; i < argc; i++) {
        const wchar_t *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : 0;
        if (!wcscmp(a, L"--status")) action = STATUS;
        else if (!wcscmp(a, L"--patch")) action = PATCH;
        else if (!wcscmp(a, L"--restore")) action = RESTORE;
        else if (!v) return usage();
        else if (!wcscmp(a, L"--auto")) { action = AUTO; on = _wtoi(v); i++; }
        else if (!wcscmp(a, L"--raw")) { s.opt.raw = _wtoi(v) != 0; i++; }
        else if (!wcscmp(a, L"--bitrate")) {
            s.opt.bitrate = _wtoi(v) * 1000; i++;
            if (s.opt.bitrate < MIN_BITRATE || s.opt.bitrate > MAX_BITRATE) return usage();
        } else if (!wcscmp(a, L"--channel")) {
            char name[32];
            snprintf(name, sizeof name, "%ls", v); i++;
            for (int c = 0; c < 4; c++) if (!strcmp(name, CHANNELS[c].name)) only = c;
            if (only < 0) return usage();
        } else return usage();
    }
    if (action == NONE) return usage();
    if (action == AUTO) { ok = auto_set(on); say(ok ? (on ? "auto patch on" : "auto patch off") : "auto patch: failed"); return !ok; }

    target t[MAX_TARGETS];
    int n = scan_targets(t, MAX_TARGETS), seen = 0;
    for (int i = 0; i < n; i++) {
        if (only >= 0 && t[i].channel != only) continue;
        seen++;
        if (action == STATUS) {
            static const char *const NAMES[] = {"stock", "patched", "modified by another patcher", "unreadable"};
            char line[160];
            int k = snprintf(line, sizeof line, "%-12s %-12s %s", CHANNELS[t[i].channel].name, t[i].version, NAMES[t[i].state]);
            if (t[i].state == ST_PATCHED) k += snprintf(line + k, sizeof line - k, " %d kbps%s", t[i].applied.bitrate / 1000, t[i].applied.raw ? " raw" : "");
            if (running_count(&t[i])) snprintf(line + k, sizeof line - k, " (running)");
            say(line);
        } else if (action == PATCH) {
            if (patch_target(&t[i], s.opt, say)) s.channels |= 1u << t[i].channel; else ok = 0;
        } else {
            if (restore_target(&t[i], say)) s.channels &= ~(1u << t[i].channel); else ok = 0;
        }
    }
    if (!seen) { say("no phoenix build found"); return 1; }
    if (action != STATUS) save_settings(&s);
    return !ok;
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR line, int show)
{
    (void)prev; (void)line; (void)show;
    int argc;
    wchar_t **argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (argv && argc > 1) return wcscmp(argv[1], L"--watch") ? cli_main(argc, argv) : watch_main();
    return ui_main(inst);
}
