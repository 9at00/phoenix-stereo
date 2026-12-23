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
    say("phoenix-stereo " APP_VERSION " - made by 9at\r\n"
        "  --status\r\n"
        "  --patch   [--channel stable|ptb|canary|development] [--bitrate 64..510] [--complexity 0..10]\r\n"
        "            [--vbr 0|1] [--vbrc 0|1] [--fec 0|1] [--pred 0|1]\r\n"
        "            [--packet-loss 0..100] [--lsb-depth 8..24]\r\n"
        "            [--bandwidth 0..5] [--max-bandwidth 0..5] [--signal 0..2] [--app 0..2]\r\n"
        "            [--channels 1|2] [--dtx 0|1] [--frame 20]\r\n"
        "            [--raw 0|1] [--aec 0|1] [--krisp 0|1] [--agc 0|1] [--duck 0|1]\r\n"
        "  --restore [--channel ...]\r\n"
        "  --auto 0|1");
    return 2;
}

static void add_proc(char *line, int cap, int *k, const engine_options *o)
{
    static const char *const NAMES[] = {"aec", "krisp", "agc", "duck"};
    const int flags[] = {o->aec, o->krisp, o->agc, o->duck};
    int any = 0;
    for (int i = 0; i < 4; i++) {
        if (!flags[i]) continue;
        *k += snprintf(line + *k, cap - *k, "%s%s", any ? "+" : " proc:", NAMES[i]);
        any = 1;
    }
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
        else if (!wcscmp(a, L"--raw")) { engine_set_raw(&s.opt, _wtoi(v) != 0); i++; }
        else if (!wcscmp(a, L"--bitrate")) {
            s.opt.bitrate = _wtoi(v) * 1000; i++;
            if (s.opt.bitrate < MIN_BITRATE || s.opt.bitrate > MAX_BITRATE) return usage();
        } else if (!wcscmp(a, L"--channels")) {
            s.opt.channels = _wtoi(v); i++;
            if (s.opt.channels != 1 && s.opt.channels != 2) return usage();
        } else if (!wcscmp(a, L"--complexity")) {
            s.opt.complexity = _wtoi(v); i++;
            if (s.opt.complexity < 0 || s.opt.complexity > 10) return usage();
        } else if (!wcscmp(a, L"--dtx")) {
            s.opt.dtx = _wtoi(v) != 0; i++;
        } else if (!wcscmp(a, L"--vbr")) { s.opt.vbr = _wtoi(v) != 0; i++; }
        else if (!wcscmp(a, L"--vbrc")) { s.opt.vbr_constraint = _wtoi(v) != 0; i++; }
        else if (!wcscmp(a, L"--fec")) { s.opt.fec = _wtoi(v) != 0; i++; }
        else if (!wcscmp(a, L"--pred")) { s.opt.prediction_disabled = _wtoi(v) != 0; i++; }
        else if (!wcscmp(a, L"--packet-loss")) {
            s.opt.packet_loss = _wtoi(v);
            if (s.opt.packet_loss < 0 || s.opt.packet_loss > 100) return usage();
            i++;
        } else if (!wcscmp(a, L"--lsb-depth")) {
            s.opt.lsb_depth = _wtoi(v);
            if (s.opt.lsb_depth < LSB_DEPTH_MIN || s.opt.lsb_depth > LSB_DEPTH_MAX) return usage();
            i++;
        } else if (!wcscmp(a, L"--bandwidth")) {
            s.opt.bandwidth = _wtoi(v);
            if (s.opt.bandwidth < BW_AUTO_IDX || s.opt.bandwidth > BW_FB_IDX) return usage();
            i++;
        } else if (!wcscmp(a, L"--max-bandwidth")) {
            s.opt.max_bandwidth = _wtoi(v);
            if (s.opt.max_bandwidth < BW_AUTO_IDX || s.opt.max_bandwidth > BW_FB_IDX) return usage();
            i++;
        } else if (!wcscmp(a, L"--signal")) {
            s.opt.signal = _wtoi(v);
            if (s.opt.signal < SIG_AUTO_IDX || s.opt.signal > SIG_MUSIC_IDX) return usage();
            i++;
        } else if (!wcscmp(a, L"--app")) {
            s.opt.application = _wtoi(v);
            if (s.opt.application < APP_VOIP_IDX || s.opt.application > APP_LOWDELAY_IDX) return usage();
            i++;
        } else if (!wcscmp(a, L"--frame")) {
            if (_wtoi(v) != FRAME_MS_FIXED) return usage();
            s.opt.frame_ms = FRAME_MS_FIXED; i++;
        } else if (!wcscmp(a, L"--aec")) {
            s.opt.aec = _wtoi(v) != 0; i++;
        } else if (!wcscmp(a, L"--krisp")) {
            s.opt.krisp = _wtoi(v) != 0; i++;
        } else if (!wcscmp(a, L"--agc")) {
            s.opt.agc = _wtoi(v) != 0; i++;
        } else if (!wcscmp(a, L"--duck")) {
            s.opt.duck = _wtoi(v) != 0; i++;
        } else if (!wcscmp(a, L"--channel")) {
            char name[32];
            snprintf(name, sizeof name, "%ls", v); i++;
            for (int c = 0; c < 4; c++) if (!strcmp(name, CHANNELS[c].name)) only = c;
            if (only < 0) return usage();
        } else return usage();
    }
    if (action == NONE) return usage();
    if (action == AUTO) { ok = auto_set(on); say(ok ? (on ? "auto patch on" : "auto patch off") : "auto patch: failed"); return !ok; }

    s.opt.frame_ms = FRAME_MS_FIXED;
    s.opt.raw = engine_is_raw(&s.opt);

    target t[MAX_TARGETS];
    int n = scan_targets(t, MAX_TARGETS), seen = 0;
    for (int i = 0; i < n; i++) {
        if (only >= 0 && t[i].channel != only) continue;
        seen++;
        if (action == STATUS) {
            static const char *const NAMES[] = {"stock", "patched", "modified by another patcher", "unreadable"};
            const engine_options *o = &t[i].applied;
            char line[320];
            int k = snprintf(line, sizeof line, "%-12s %-12s %s", CHANNELS[t[i].channel].name, t[i].version, NAMES[t[i].state]);
            if (t[i].state == ST_PATCHED) {
                k += snprintf(line + k, sizeof line - k, " %d kbps %s cx%d", o->bitrate / 1000, o->channels == 1 ? "mono" : "stereo", o->complexity);
                if (o->dtx) k += snprintf(line + k, sizeof line - k, " +dtx");
                if (o->raw) k += snprintf(line + k, sizeof line - k, " raw");
                else add_proc(line, sizeof line, &k, o);
            }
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
