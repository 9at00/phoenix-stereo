#include "app.h"
#include <windowsx.h>
#include <stdio.h>
#include <stdarg.h>

#define COLS 70
#define ROWS 33
#define PAD  1
#define WM_LOG  (WM_APP + 1)
#define WM_DONE (WM_APP + 2)

#define BLACK RGB(0, 0, 0)
#define WHITE RGB(255, 255, 255)
#define GREY  RGB(150, 150, 150)

static const char *const LOGO[] = {
    "     _                    ",
    " ___| |_ ___ _ __ ___  ___ ",
    "/ __| __/ _ \\ '__/ _ \\/ _ \\",
    "\\__ \\ ||  __/ | |  __/ (_) |",
    "|___/\\__\\___|_|  \\___|\\___/",
};
static const int BITRATES[] = {128, 256, 384, 448, 510};
enum { N_BITRATES = sizeof BITRATES / sizeof *BITRATES, LOG_LINES = 6 };

enum { ID_TARGET, ID_BITRATE = 100, ID_RAW, ID_AUTO, ID_PATCH, ID_RESTORE, ID_QUIT, ID_EXIT };
typedef struct { int id, col, row, len; } item;

static HWND   wnd;
static HFONT  font;
static int    cw, ch;
static HDC    dc;
static item   items[32];
static int    n_items, sel, busy;
static target targets[MAX_TARGETS];
static int    n_targets, is_auto;
static settings cfg;
static char   logs[LOG_LINES][COLS + 1];

static void add_log(const char *s)
{
    memmove(logs[0], logs[1], sizeof logs - sizeof logs[0]);
    snprintf(logs[LOG_LINES - 1], sizeof logs[0], "%s", s);
    InvalidateRect(wnd, 0, FALSE);
}

static void post_log(const char *s)
{
    size_t n = strlen(s) + 1;
    char *copy = HeapAlloc(GetProcessHeap(), 0, n);
    if (!copy) return;
    memcpy(copy, s, n);
    if (!PostMessageW(wnd, WM_LOG, 0, (LPARAM)copy)) HeapFree(GetProcessHeap(), 0, copy);
}

static DWORD WINAPI worker(void *arg)
{
    int id = (int)(INT_PTR)arg, any = 0, running = 0;
    for (int i = 0; i < n_targets; i++) {
        target *t = &targets[i];
        if (!t->checked) continue;
        any = 1;
        DWORD bit = 1u << t->channel;
        if (id == ID_PATCH && patch_target(t, cfg.opt, post_log)) { cfg.channels |= bit; running += running_count(t); }
        if (id == ID_RESTORE && restore_target(t, post_log)) { cfg.channels &= ~bit; running += running_count(t); }
        if (id == ID_QUIT) running += quit_discord(t);
    }
    if (!any) post_log("nothing selected");
    else if (id == ID_QUIT) post_log(running ? "discord closed" : "discord phoenix is not running");
    else if (running) post_log("restart discord to apply");
    if (id != ID_QUIT) save_settings(&cfg);
    PostMessageW(wnd, WM_DONE, 0, 0);
    return 0;
}

static void rescan(void)
{
    target next[MAX_TARGETS];
    int n = scan_targets(next, MAX_TARGETS);
    for (int i = 0; i < n; i++)
        for (int k = 0; k < n_targets; k++)
            if (!wcscmp(next[i].dir, targets[k].dir)) next[i].checked = targets[k].checked;
    memcpy(targets, next, sizeof targets);
    n_targets = n;
    is_auto = auto_enabled();
}

static int bitrate_index(void)
{
    for (int i = 0; i < N_BITRATES; i++) if (BITRATES[i] * 1000 >= cfg.opt.bitrate) return i;
    return N_BITRATES - 1;
}

static void step_bitrate(int by)
{
    cfg.opt.bitrate = BITRATES[(bitrate_index() + by + N_BITRATES) % N_BITRATES] * 1000;
    save_settings(&cfg);
}

static void activate(int id)
{
    if (id == ID_EXIT) { DestroyWindow(wnd); return; }
    if (busy) return;
    if (id < ID_BITRATE) targets[id].checked ^= 1;
    else if (id == ID_BITRATE) step_bitrate(1);
    else if (id == ID_RAW) {
        cfg.opt.raw ^= 1;
        save_settings(&cfg);
        add_log(cfg.opt.raw ? "raw audio on: use headphones" : "raw audio off: also turn krisp off in discord for true stereo");
    } else if (id == ID_AUTO) {
        int want = !is_auto, ok = auto_set(want);
        is_auto = auto_enabled();
        add_log(!ok ? "auto patch: failed" : want ? "auto patch on: starts with windows, follows discord updates" : "auto patch off");
    } else {
        HANDLE t = CreateThread(0, 0, worker, (void *)(INT_PTR)id, 0, 0);
        if (t) { busy = 1; CloseHandle(t); }
    }
    InvalidateRect(wnd, 0, FALSE);
}

static void text(int col, int row, COLORREF color, const char *fmt, ...)
{
    char b[COLS + 1];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    INT dx[COLS];
    int n = (int)strlen(b);
    for (int i = 0; i < n; i++) dx[i] = cw;
    SetTextColor(dc, color);
    SetBkColor(dc, BLACK);
    ExtTextOutA(dc, (col + PAD) * cw, (row + PAD) * ch, 0, 0, b, n, dx);
}

static void control(int id, int col, int row, const char *fmt, ...)
{
    char b[COLS + 1];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    int n = (int)strlen(b), me = n_items;
    items[n_items++] = (item){id, col, row, n};
    INT dx[COLS];
    for (int i = 0; i < n; i++) dx[i] = cw;
    SetTextColor(dc, me == sel ? BLACK : WHITE);
    SetBkColor(dc, me == sel ? WHITE : BLACK);
    ExtTextOutA(dc, (col + PAD) * cw, (row + PAD) * ch, 0, 0, b, n, dx);
}

static void rule(int row, const char *title)
{
    char b[COLS + 1];
    memset(b, '-', COLS);
    b[0] = b[COLS - 1] = '+';
    b[COLS] = 0;
    if (title) { int n = (int)strlen(title); b[2] = ' '; memcpy(b + 3, title, n); b[3 + n] = ' '; }
    text(0, row, WHITE, "%s", b);
}

static void draw(void)
{
    int row = 0;
    n_items = 0;
    for (int i = 1; i < ROWS - 1; i++) { text(0, i, WHITE, "|"); text(COLS - 1, i, WHITE, "|"); }

    rule(row++, 0);
    row++;
    for (int i = 0; i < 5; i++) text(21, row++, WHITE, "%s", LOGO[i]);
    row++;
    text(16, row++, GREY, "discord phoenix stereo patcher  v" APP_VERSION);
    row++;

    rule(row++, "builds");
    for (int i = 0; i < n_targets && i < 5; i++) {
        target *t = &targets[i];
        char st[40];
        switch (t->state) {
        case ST_STOCK:    snprintf(st, sizeof st, "stock"); break;
        case ST_PATCHED:  snprintf(st, sizeof st, "patched %d kbps%s", t->applied.bitrate / 1000, t->applied.raw ? " raw" : ""); break;
        case ST_MODIFIED: snprintf(st, sizeof st, "patched by another tool"); break;
        default:          snprintf(st, sizeof st, "unreadable");
        }
        control(ID_TARGET + i, 3, row++, "[%c] %-13s%-13s%-24s", t->checked ? 'x' : ' ', CHANNELS[t->channel].name, t->version, st);
    }
    if (!n_targets) {
        text(3, row++, WHITE, "no phoenix build found");
        text(3, row++, GREY, "in discord: settings > phoenix > switch to phoenix");
    }
    row = 16;
    rule(row++, "options");
    int kbps = BITRATES[bitrate_index()];
    control(ID_BITRATE, 3, row, "bitrate  < %d kbps >", kbps);
    if (kbps * 1000 == DEFAULT_BITRATE) text(25, row, GREY, "(recommended)");
    row++;
    control(ID_RAW, 3, row, "[%c] raw audio ", cfg.opt.raw ? 'x' : ' ');
    text(20, row++, GREY, "no echo cancel, noise suppression, auto gain");
    control(ID_AUTO, 3, row, "[%c] auto patch", is_auto ? 'x' : ' ');
    text(20, row++, GREY, "patch again after each discord update");
    row++;
    control(ID_PATCH, 3, row, "[ patch ]");
    control(ID_RESTORE, 15, row, "[ restore ]");
    control(ID_QUIT, 29, row, "[ close discord ]");
    control(ID_EXIT, 59, row++, "[ exit ]");
    row++;

    rule(row++, busy ? "working..." : "log");
    for (int i = 0; i < LOG_LINES; i++) text(3, row++, i == LOG_LINES - 1 ? WHITE : GREY, "%.64s", logs[i]);
    row = ROWS - 2;
    text(3, row, GREY, "unofficial, use at your own risk");
    text(COLS - 22, row++, WHITE, "made by yvq & fy5");
    rule(row, 0);
}

static void paint(void)
{
    PAINTSTRUCT ps;
    RECT r;
    HDC screen = BeginPaint(wnd, &ps);
    GetClientRect(wnd, &r);
    dc = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, r.right, r.bottom);
    HGDIOBJ old_bmp = SelectObject(dc, bmp), old_font = SelectObject(dc, font);
    FillRect(dc, &r, GetStockObject(BLACK_BRUSH));
    draw();
    BitBlt(screen, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old_font);
    SelectObject(dc, old_bmp);
    DeleteObject(bmp);
    DeleteDC(dc);
    EndPaint(wnd, &ps);
}

static void make_font(int dpi)
{
    if (font) DeleteObject(font);
    font = CreateFontW(-MulDiv(11, dpi, 72), 0, 0, 0, FW_NORMAL, 0, 0, 0, ANSI_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH | FF_MODERN, L"Consolas");
    HDC h = GetDC(0);
    HGDIOBJ old = SelectObject(h, font);
    TEXTMETRICW tm;
    GetTextMetricsW(h, &tm);
    cw = tm.tmAveCharWidth;
    ch = tm.tmHeight;
    SelectObject(h, old);
    ReleaseDC(0, h);
}

static int hit(int x, int y)
{
    int col = x / cw - PAD, row = y / ch - PAD;
    for (int i = 0; i < n_items; i++)
        if (row == items[i].row && col >= items[i].col && col < items[i].col + items[i].len) return i;
    return -1;
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_PAINT: paint(); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_NCHITTEST: {
        POINT p = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        ScreenToClient(h, &p);
        return hit(p.x, p.y) < 0 ? HTCAPTION : HTCLIENT;
    }
    case WM_SETCURSOR:
        SetCursor(LoadCursorW(0, (LPCWSTR)(LOWORD(l) == HTCLIENT ? IDC_HAND : IDC_ARROW)));
        return TRUE;
    case WM_MOUSEMOVE: {
        int i = hit(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        if (i >= 0 && i != sel) { sel = i; InvalidateRect(h, 0, FALSE); }
        return 0;
    }
    case WM_LBUTTONDOWN: {
        int i = hit(GET_X_LPARAM(l), GET_Y_LPARAM(l));
        if (i >= 0) { sel = i; activate(items[i].id); }
        return 0;
    }
    case WM_KEYDOWN: {
        int on_bitrate = sel < n_items && items[sel].id == ID_BITRATE && !busy;
        if (w == VK_ESCAPE) { DestroyWindow(h); return 0; }
        if (w == VK_RETURN || w == VK_SPACE) { if (sel < n_items) activate(items[sel].id); return 0; }
        if (on_bitrate && (w == VK_LEFT || w == VK_RIGHT)) step_bitrate(w == VK_LEFT ? -1 : 1);
        else if (n_items && (w == VK_DOWN || w == VK_RIGHT || (w == VK_TAB && GetKeyState(VK_SHIFT) >= 0))) sel = (sel + 1) % n_items;
        else if (n_items && (w == VK_UP || w == VK_LEFT || w == VK_TAB)) sel = (sel + n_items - 1) % n_items;
        InvalidateRect(h, 0, FALSE);
        return 0;
    }
    case WM_LOG: add_log((char *)l); HeapFree(GetProcessHeap(), 0, (void *)l); return 0;
    case WM_DONE: busy = 0; rescan(); InvalidateRect(h, 0, FALSE); return 0;
    case WM_ACTIVATE: if (LOWORD(w) && !busy) { rescan(); InvalidateRect(h, 0, FALSE); } return 0;
    case WM_DPICHANGED:
        make_font(HIWORD(w));
        SetWindowPos(h, 0, ((RECT *)l)->left, ((RECT *)l)->top, (COLS + 2 * PAD) * cw, (ROWS + 2 * PAD) * ch, SWP_NOZORDER | SWP_NOACTIVATE);
        InvalidateRect(h, 0, FALSE);
        return 0;
    case WM_CLOSE: DestroyWindow(h); return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int ui_main(HINSTANCE inst)
{
    cfg = load_settings();
    make_font((int)GetDpiForSystem());
    WNDCLASSW wc = {.lpfnWndProc = proc, .hInstance = inst, .lpszClassName = APP_NAME, .hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1))};
    RegisterClassW(&wc);
    int w = (COLS + 2 * PAD) * cw, h = (ROWS + 2 * PAD) * ch;
    wnd = CreateWindowExW(WS_EX_APPWINDOW, APP_NAME, L"phoenix stereo patcher", WS_POPUP | WS_SYSMENU | WS_MINIMIZEBOX,
                          (GetSystemMetrics(SM_CXSCREEN) - w) / 2, (GetSystemMetrics(SM_CYSCREEN) - h) / 2, w, h, 0, 0, inst, 0);
    if (!wnd) return 1;
    rescan();
    add_log(n_targets ? "ready" : "waiting for a phoenix build");
    ShowWindow(wnd, SW_SHOW);
    MSG msg;
    while (GetMessageW(&msg, 0, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
