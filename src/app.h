#ifndef APP_H
#define APP_H
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#ifdef __cplusplus
extern "C" {
#endif
#include "engine.h"
#include "version.h"

#define APP_NAME    L"phoenix-stereo"
#define APP_VERSION VER_STR
#define MAX_TARGETS 8

typedef enum { ST_STOCK, ST_PATCHED, ST_MODIFIED, ST_UNREADABLE } target_state;

typedef struct {
    int            channel;
    wchar_t        dir[MAX_PATH];
    char           version[32];
    target_state   state;
    engine_options applied;
    int            checked;
} target;

typedef struct { const wchar_t *dir; const char *name; } channel_info;
extern const channel_info CHANNELS[4];

typedef void (*log_fn)(const char *line);

int  scan_targets(target *out, int max);
void read_state(target *t);
int  patch_target(const target *t, engine_options opt, log_fn log);
int  restore_target(const target *t, log_fn log);
int  running_count(const target *t);
int  quit_discord(const target *t);

typedef struct { engine_options opt; DWORD channels; int lang; } settings;
settings load_settings(void);
void     save_settings(const settings *s);
int      auto_enabled(void);
int      auto_set(int on);
void     auto_refresh(void);
int      watch_main(void);

int  cli_main(int argc, wchar_t **argv);
int  ui_main(HINSTANCE inst);
#ifdef __cplusplus
}
#endif
#endif
