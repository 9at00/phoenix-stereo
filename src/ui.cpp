#include "app.h"
#include "update.h"
#include <windowsx.h>
#include <objidl.h>
#include <gdiplus.h>
#include <shellapi.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include <math.h>
#pragma comment(lib, "gdiplus.lib")

using namespace Gdiplus;

#define TITLE       L"Phoenix Stereo"
#define FONT_RES    100
#define FONT_NAME   L"Tajawal"
#define CREDIT_URL  L"https://discord.com/users/815634782419025920"

enum {
    HOT_TARGET = 100,
    HOT_TAB_BASIC = 108, HOT_TAB_ADV,
    HOT_CH_STEREO = 110, HOT_CH_MONO,
    HOT_DTX, HOT_AEC, HOT_KRISP, HOT_AGC, HOT_DUCK, HOT_AUTO,
    HOT_VBR, HOT_VBRC, HOT_FEC, HOT_PRED,
    HOT_BIT, HOT_CX, HOT_PL, HOT_LSB,
    HOT_BW_0 = 128,
    HOT_MBW_0 = 136,
    HOT_SIG_0 = 144,
    HOT_APP_0 = 148,
    HOT_PATCH = 152, HOT_RESTORE, HOT_QUIT, HOT_EXIT, HOT_MIN, HOT_CLOSE,
    HOT_LANG, HOT_CREDIT, HOT_UPDATE,
    HOT_LAST
};
enum { WM_DONE = WM_APP + 2, WM_UPD = WM_APP + 3 };
#define HOT_N 168

enum { TV_DTX, TV_AEC, TV_KRISP, TV_AGC, TV_DUCK, TV_AUTO,
       TV_VBR, TV_VBRC, TV_FEC, TV_PRED, TV_COUNT };

static const wchar_t *const CHANNEL_LABEL[4] = {
    L"Discord", L"Discord PTB", L"Discord Canary", L"Discord Development"
};

struct Str {
    const wchar_t *langBtn, *subtitle, *builds, *options;
    const wchar_t *tabBasic, *tabAdv;
    const wchar_t *emptyTitle, *emptyDesc;
    const wchar_t *stock, *patchedWord, *rawWord, *monoWord, *modified, *unreadable;
    const wchar_t *bitTitle, *bitDesc;
    const wchar_t *chTitle, *chDesc, *stereo, *mono;
    const wchar_t *cxTitle, *cxDesc;
    const wchar_t *dtxTitle, *dtxDesc;
    const wchar_t *frameTitle, *frameDesc, *frameValue;
    const wchar_t *vbrTitle, *vbrDesc;
    const wchar_t *vbrcTitle, *vbrcDesc;
    const wchar_t *fecTitle, *fecDesc;
    const wchar_t *plTitle, *plDesc;
    const wchar_t *bwTitle, *bwDesc;
    const wchar_t *mbwTitle, *mbwDesc;
    const wchar_t *sigTitle, *sigDesc;
    const wchar_t *lsbTitle, *lsbDesc;
    const wchar_t *predTitle, *predDesc;
    const wchar_t *appTitle, *appDesc;
    const wchar_t *procTitle;
    const wchar_t *aecTitle, *aecDesc, *krispTitle, *krispDesc;
    const wchar_t *agcTitle, *agcDesc, *duckTitle, *duckDesc;
    const wchar_t *autoTitle, *autoDesc;
    const wchar_t *btnPatch, *btnRestore, *btnQuit, *btnExit;
    const wchar_t *updCheck, *updChecking, *updTo, *updLoading, *updReady, *updRetry;
    const wchar_t *bitUnit;
};

static const Str STR_EN = {
    L"العربية", L"Discord voice patcher", L"BUILDS", L"VOICE OPTIONS",
    L"Basic", L"Advanced",
    L"No Phoenix build found", L"In Discord: Settings \u2192 Voice & Video \u2192 switch to Phoenix",
    L"stock", L"patched", L"raw", L"mono", L"modified", L"unreadable",
    L"Bitrate", L"Opus network bitrate (64\u2013510 kbps)",
    L"Channels", L"Mono or stereo output",
    L"Stereo", L"Mono",
    L"Encoder complexity", L"0\u201310 \u00b7 higher is better quality and heavier",
    L"DTX / VAD", L"Stop sending packets during silence",
    L"Frame time", L"Fixed at 20 ms \u2014 Discord's engine doesn't expose it", L"20 ms",
    L"VBR", L"Variable bitrate mode (off = hard CBR)",
    L"Constrained VBR", L"Limit VBR peak swings around target bitrate",
    L"In-band FEC", L"Forward error correction inside Opus packets",
    L"Packet loss", L"Expected packet loss % (0\u2013100)",
    L"Bandwidth", L"Target audio bandwidth (NB\u2013FB)",
    L"Max bandwidth", L"Upper limit for encoder bandwidth",
    L"Signal type", L"Hint encoder for voice or music",
    L"LSB depth", L"Signal quantization depth (8\u201324 bit)",
    L"Prediction off", L"Disable inter-frame prediction",
    L"Application", L"Opus coding mode (VoIP / Audio / Low delay)",
    L"VOICE PROCESSING",
    L"Echo cancellation", L"AEC", L"Noise suppression", L"Krisp",
    L"Auto gain control", L"AGC", L"Audio ducking", L"When other apps play audio",
    L"Auto patch", L"Re-patch after Discord updates",
    L"Patch", L"Restore", L"Close Discord", L"Exit",
    L"Check for updates", L"Checking\u2026", L"Update to", L"Downloading",
    L"Restart to update", L"Retry update",
    L"bit"
};

static const Str STR_AR = {
    L"English", L"مُعدِّل صوت ديسكورد", L"إصدارات ديسكورد", L"إعدادات الصوت",
    L"أساسي", L"متقدم",
    L"لا يوجد إصدار Phoenix", L"في ديسكورد: الإعدادات \u2190 الصوت والفيديو \u2190 اختر Phoenix",
    L"أصلي", L"مُعدَّل", L"خام", L"مونو", L"مُعدَّل خارجيًا", L"غير مقروء",
    L"معدل البت", L"جودة الصوت عبر الشبكة \u00b7 64\u2013510 kbps",
    L"عدد القنوات", L"مونو أو ستيريو",
    L"ستيريو", L"مونو",
    L"تعقيد الترميز", L"0\u201310 \u00b7 أعلى = جودة أفضل واستهلاك أعلى",
    L"DTX / VAD", L"إيقاف الإرسال وقت السكوت",
    L"زمن الإطار", L"ثابت 20 ms \u2014 التغيير غير مدعوم في محرك ديسكورد", L"20 ms",
    L"معدل بت متغير (VBR)", L"إيقاف = CBR ثابت \u00b7 تشغيل = VBR متغير",
    L"VBR مقيّد", L"تقييد تقلبات معدل البت في وضع VBR",
    L"تصحيح الأخطاء (FEC)", L"تصحيح أخطاء مدمج داخل تدفق Opus",
    L"فقدان الحزم المتوقع", L"نسبة فقدان الحزم المتوقعة \u00b7 0\u2013100%",
    L"النطاق الترددي", L"تحديد نطاق التردد الصوتي \u00b7 NB\u2013FB",
    L"أقصى نطاق ترددي", L"الحد الأقصى للنطاق الترددي للمُرمِّز",
    L"نوع الإشارة", L"توجيه المُرمِّز للصوت أو الموسيقى",
    L"عمق البت (LSB)", L"دقة التكميم للإشارة \u00b7 8\u201324 بت",
    L"تعطيل التوقع", L"إيقاف التوقع بين الإطارات الصوتية",
    L"وضع التطبيق", L"نمط ترميز Opus \u00b7 مكالمات / صوت / تأخير منخفض",
    L"معالجة الصوت",
    L"إلغاء الصدى", L"AEC", L"كتم الضوضاء", L"Krisp",
    L"ضبط الصوت التلقائي", L"AGC", L"خفض الصوت", L"عند تشغيل تطبيقات أخرى",
    L"التعديل التلقائي", L"إعادة التعديل بعد تحديثات ديسكورد",
    L"تعديل", L"استعادة", L"إغلاق ديسكورد", L"خروج",
    L"فحص التحديثات", L"جاري الفحص\u2026", L"تحديث إلى", L"جاري التحميل",
    L"إعادة التشغيل للتحديث", L"إعادة المحاولة",
    L"بت"
};

static HWND      wnd;
static float     dpiScale = 1.0f, curScale;
static int       rtl, busy, hover = -1, dragging, placed;
static int       activeTab = 0; /* 0 = Basic, 1 = Advanced */
static int       dragSlider = -1;
static POINT     dragOff;
static target    targets[MAX_TARGETS];
static int       n_targets, is_auto;
static settings  cfg;
static ULONG_PTR gdipToken;
static FontFamily *uiFam;
static PrivateFontCollection *pfc;
static StringFormat *fmts[3];
static StringFormat *fmtsRtl[3];
static const Str *U = &STR_AR;

/* animation state */
static float     hv[HOT_N], tog[TV_COUNT], fade;
static UINT_PTR  animTimer;
static ULONGLONG lastTick;

/* updater state (worker threads talk to the UI thread through WM_UPD) */
enum { US_IDLE = 0, US_CHECKING, US_LATEST, US_AVAILABLE, US_DOWNLOADING, US_READY, US_ERROR };
static volatile LONG upd_state = US_IDLE;
static volatile LONG upd_progress;
static update_info   upd_info;
static int           upd_fail_dl;
static wchar_t       upd_new_path[MAX_PATH + 16];

/* caches */
struct FontEntry { float px; Font *font; };
static FontEntry fcache[64];
static int       nfcache;
static Bitmap   *bgCache;
static int       bgW, bgH;
static HBITMAP   gDib;
static HGDIOBJ   gOld;
static void     *gBits;
static HDC       gMem;
static int       gW, gH;

struct Hot { int id; RectF r; };
static Hot hots[128];
static int nhots;

struct Layout {
    float S, W, H, M, P, PW, PH;
    RectF panel, logo, title, subtitle, langBtn, minBtn, closeBtn, buildsLabel;
    RectF rows[5];
    int   nrows;
    RectF empty, optLabel, tabBox, tabSeg[2], optCard;
    RectF rowBit, rowChan, rowCx, rowDtx, rowFrame;
    RectF rowVbr, rowVbrc, rowFec, rowPl, rowBw, rowMbw, rowSig, rowLsb, rowPred, rowApp;
    RectF rowAuto;
    RectF procHead, procRow[2], procCell[4];
    RectF bitTrack, bitVal, cxTrack, cxVal, plTrack, plVal, lsbTrack, lsbVal;
    RectF chanBox, chanSeg[2];
    RectF bwBox, bwSeg[6];
    RectF mbwBox, mbwSeg[6];
    RectF sigBox, sigSeg[3];
    RectF appBox, appSeg[3];
    RectF frameBox, frameValue;
    RectF togDtx, togAuto;
    RectF togVbr, togVbrc, togFec, togPred;
    RectF btnPatch, btnRestore, btnQuit, btnExit;
    RectF footer, credit, updateBtn, verText;
};
static Layout L;

static inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static inline Color WG(int a) { return Color((BYTE)a, 255, 255, 255); }
static inline Color BK(int a) { return Color((BYTE)a, 0, 0, 0); }
static inline RectF inset(const RectF &r, float d) { return RectF(r.X + d, r.Y + d, r.Width - 2 * d, r.Height - 2 * d); }
static inline int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static void toWide(const char *s, wchar_t *out, int cap)
{
    if (!s || !*s) { out[0] = 0; return; }
    if (!MultiByteToWideChar(CP_ACP, 0, s, -1, out, cap)) out[0] = 0;
}

/* ---------- cached GDI+ resources ---------- */

static Font *getFont(float px, int style)
{
    (void)style; /* Tajawal Bold is the only face we ship, so every size is bold */
    for (int i = 0; i < nfcache; i++)
        if (fabsf(fcache[i].px - px) < 0.02f) return fcache[i].font;
    const FontFamily *f = (uiFam && uiFam->GetLastStatus() == Ok) ? uiFam : FontFamily::GenericSansSerif();
    Font *ft = new Font(f, px, FontStyleBold, UnitPixel);
    if (ft->GetLastStatus() != Ok) { delete ft; ft = new Font(FontFamily::GenericSansSerif(), px, FontStyleBold, UnitPixel); }
    if (nfcache < 64) { fcache[nfcache].px = px; fcache[nfcache].font = ft; nfcache++; }
    return ft;
}

static void clearCaches(void)
{
    for (int i = 0; i < nfcache; i++) delete fcache[i].font;
    nfcache = 0;
    if (bgCache) { delete bgCache; bgCache = 0; bgW = bgH = 0; }
}

/* ---------- drawing primitives ---------- */

static void roundPath(GraphicsPath &p, const RectF &r, float rad)
{
    float d = rad * 2;
    if (d > r.Width) d = r.Width;
    if (d > r.Height) d = r.Height;
    p.AddArc(r.X, r.Y, d, d, 180, 90);
    p.AddArc(r.GetRight() - d, r.Y, d, d, 270, 90);
    p.AddArc(r.GetRight() - d, r.GetBottom() - d, d, d, 0, 90);
    p.AddArc(r.X, r.GetBottom() - d, d, d, 90, 90);
    p.CloseFigure();
}

static void fillRound(Graphics &g, const RectF &r, float rad, Color c)
{
    if (c.GetA() == 0 || r.Width <= 0 || r.Height <= 0) return;
    GraphicsPath p;
    roundPath(p, r, rad);
    SolidBrush b(c);
    g.FillPath(&b, &p);
}

static void strokeRound(Graphics &g, const RectF &r, float rad, Color c, float w)
{
    if (c.GetA() == 0 || r.Width <= 0 || r.Height <= 0) return;
    GraphicsPath p;
    roundPath(p, r, rad);
    Pen pen(c, w);
    g.DrawPath(&pen, &p);
}

static int hasArabic(const wchar_t *s)
{
    for (; *s; s++)
        if (*s >= 0x0600 && *s <= 0x06FF) return 1;
    return 0;
}

/* alignments are given in logical (LTR) order and mirrored automatically for Arabic */
static void drawText(Graphics &g, const wchar_t *s, const RectF &r, float px, int style,
                     Color c, StringAlignment align)
{
    if (!s || !*s) return;
    Font *font = getFont(px, style);
    SolidBrush brush(c);
    if (rtl && hasArabic(s) && fmtsRtl[(int)align]) {
        g.DrawString(s, (INT)wcslen(s), font, r, fmtsRtl[(int)align], &brush);
        return;
    }
    if (rtl) {
        if (align == StringAlignmentNear) align = StringAlignmentFar;
        else if (align == StringAlignmentFar) align = StringAlignmentNear;
    }
    g.DrawString(s, (INT)wcslen(s), font, r, fmts[(int)align], &brush);
}

/* ---------- layout ---------- */

static void mirrorRect(RectF &r)
{
    r.X = 2 * L.M + L.PW - (r.X + r.Width);
}

static void seg_rects(RectF &box, RectF seg[], int n, const RectF &row, float cw, float bh, float s)
{
    box = RectF(row.X + row.Width - cw - 16 * s, row.Y + (row.Height - bh) / 2, cw, bh);
    float pad = 2.5f * s;
    float gap = 2.0f * s;
    RectF in(box.X + pad, box.Y + pad, box.Width - 2 * pad, box.Height - 2 * pad);
    float sw = (in.Width - gap * (float)(n - 1)) / (float)n;
    for (int i = 0; i < n; i++) seg[i] = RectF(in.X + i * (sw + gap), in.Y, sw, in.Height);
}

static void slider_rects(RectF &track, RectF &val, const RectF &row, float tw, float vw, float bh, float s)
{
    float gap = 10 * s;
    float rx = row.X + row.Width - 16 * s;
    val = RectF(rx - vw, row.Y + (row.Height - bh) / 2, vw, bh);
    track = RectF(val.X - gap - tw, row.Y + (row.Height - bh) / 2, tw, bh);
}

static void layout(float s)
{
    rtl = cfg.lang ? 1 : 0;
    U = rtl ? &STR_AR : &STR_EN;

    const float M = 14 * s, PW = 580 * s, P = 24 * s, rowH = 48 * s, gap = 6 * s;
    const float oRow = 50 * s, aRow = 44 * s, cellH = 50 * s, procHeadH = 26 * s;
    const float cardH = 440 * s; /* identical height on Basic (426) & Advanced (440) -> no window jump */
    const float x = M + P, w = PW - 2 * P, R = x + w;
    float y = M + 22 * s;
    Layout &q = L;

    q = Layout();
    q.S = s; q.M = M; q.P = P; q.PW = PW;

    q.logo     = RectF(x, y + 4 * s, 36 * s, 36 * s);
    q.title    = RectF(x + 48 * s, y + 1 * s, w - 48 * s - 168 * s, 24 * s);
    q.subtitle = RectF(x + 48 * s, y + 24 * s, w - 48 * s - 168 * s, 17 * s);
    q.langBtn  = RectF(R - 160 * s, y + 8 * s, 82 * s, 28 * s);
    q.minBtn   = RectF(R - 70 * s, y + 6 * s, 32 * s, 32 * s);
    q.closeBtn = RectF(R - 34 * s, y + 6 * s, 32 * s, 32 * s);
    y += 36 * s + 22 * s;

    q.buildsLabel = RectF(x, y, w, 16 * s);
    y += 20 * s;
    q.nrows = n_targets > 5 ? 5 : n_targets;
    if (q.nrows == 0) {
        q.empty = RectF(x, y, w, 54 * s);
        y += 54 * s;
    } else {
        for (int i = 0; i < q.nrows; i++) {
            q.rows[i] = RectF(x, y, w, rowH);
            y += rowH + gap;
        }
        y -= gap;
    }
    y += 16 * s;

    /* options header + tab switcher on the same row */
    q.optLabel = RectF(x, y + 5 * s, w - 180 * s, 18 * s);
    q.tabBox   = RectF(R - 166 * s, y, 166 * s, 28 * s);
    {
        RectF in = inset(q.tabBox, 2.5f * s);
        float sw = in.Width / 2;
        q.tabSeg[0] = RectF(in.X, in.Y, sw, in.Height);
        q.tabSeg[1] = RectF(in.X + sw, in.Y, sw, in.Height);
    }
    y += 36 * s;

    q.optCard = RectF(x, y, w, cardH);

    /* Basic tab rows (centered vertically inside cardH with comfortable spacing) */
    {
        float basicUsed = oRow * 6 + procHeadH + cellH * 2; /* 426 */
        float cy = y + (cardH - basicUsed) / 2;
        q.rowBit   = RectF(x, cy, w, oRow); cy += oRow;
        q.rowChan  = RectF(x, cy, w, oRow); cy += oRow;
        q.rowCx    = RectF(x, cy, w, oRow); cy += oRow;
        q.rowDtx   = RectF(x, cy, w, oRow); cy += oRow;
        q.rowFrame = RectF(x, cy, w, oRow); cy += oRow;
        q.procHead = RectF(x, cy, w, procHeadH); cy += procHeadH;
        q.procRow[0] = RectF(x, cy, w, cellH);
        q.procCell[0] = RectF(x, cy, w / 2, cellH);
        q.procCell[1] = RectF(x + w / 2, cy, w / 2, cellH);
        cy += cellH;
        q.procRow[1] = RectF(x, cy, w, cellH);
        q.procCell[2] = RectF(x, cy, w / 2, cellH);
        q.procCell[3] = RectF(x + w / 2, cy, w / 2, cellH);
        cy += cellH;
        q.rowAuto = RectF(x, cy, w, oRow);
    }

    /* Advanced tab rows (10 * 44 = 440 == cardH) */
    {
        float cy = y;
        q.rowVbr   = RectF(x, cy, w, aRow); cy += aRow;
        q.rowVbrc  = RectF(x, cy, w, aRow); cy += aRow;
        q.rowFec   = RectF(x, cy, w, aRow); cy += aRow;
        q.rowPred  = RectF(x, cy, w, aRow); cy += aRow;
        q.rowPl    = RectF(x, cy, w, aRow); cy += aRow;
        q.rowLsb   = RectF(x, cy, w, aRow); cy += aRow;
        q.rowBw    = RectF(x, cy, w, aRow); cy += aRow;
        q.rowMbw   = RectF(x, cy, w, aRow); cy += aRow;
        q.rowSig   = RectF(x, cy, w, aRow); cy += aRow;
        q.rowApp   = RectF(x, cy, w, aRow);
    }

    /* controls */
    {
        float bh = 30 * s;
        float bw = 144 * s;
        float bx = R - 16 * s - bw;
        /* sliders with separate value pill */
        slider_rects(q.bitTrack, q.bitVal, q.rowBit, 146 * s, 72 * s, bh, s);
        slider_rects(q.cxTrack,  q.cxVal,  q.rowCx,  146 * s, 48 * s, bh, s);
        slider_rects(q.plTrack,  q.plVal,  q.rowPl,  146 * s, 56 * s, 28 * s, s);
        slider_rects(q.lsbTrack, q.lsbVal, q.rowLsb, 146 * s, 56 * s, 28 * s, s);
        /* channels segmented */
        {
            float by = q.rowChan.Y + (q.rowChan.Height - bh) / 2;
            q.chanBox = RectF(bx, by, bw, bh);
            RectF in = inset(q.chanBox, 2.5f * s);
            float sw = in.Width / 2;
            q.chanSeg[0] = RectF(in.X, in.Y, sw, in.Height);
            q.chanSeg[1] = RectF(in.X + sw, in.Y, sw, in.Height);
        }
        /* bandwidth segmented (generous width so NB/MB/WB/SWB/FB never clip) */
        seg_rects(q.bwBox,  q.bwSeg,  6, q.rowBw,  264 * s, 28 * s, s);
        seg_rects(q.mbwBox, q.mbwSeg, 6, q.rowMbw, 264 * s, 28 * s, s);
        /* signal & application segmented */
        seg_rects(q.sigBox, q.sigSeg, 3, q.rowSig, 222 * s, 28 * s, s);
        seg_rects(q.appBox, q.appSeg, 3, q.rowApp, 222 * s, 28 * s, s);
        /* fixed frame box */
        {
            float by = q.rowFrame.Y + (q.rowFrame.Height - bh) / 2;
            q.frameBox = RectF(R - 16 * s - 82 * s, by, 82 * s, bh);
            q.frameValue = q.frameBox;
        }
        /* toggles */
        {
            float tw = 44 * s, th = 23 * s;
            float tx = R - 16 * s - tw;
            q.togDtx  = RectF(tx, q.rowDtx.Y + (q.rowDtx.Height - th) / 2, tw, th);
            q.togAuto = RectF(tx, q.rowAuto.Y + (q.rowAuto.Height - th) / 2, tw, th);
            q.togVbr  = RectF(tx, q.rowVbr.Y + (q.rowVbr.Height - th) / 2, tw, th);
            q.togVbrc = RectF(tx, q.rowVbrc.Y + (q.rowVbrc.Height - th) / 2, tw, th);
            q.togFec  = RectF(tx, q.rowFec.Y + (q.rowFec.Height - th) / 2, tw, th);
            q.togPred = RectF(tx, q.rowPred.Y + (q.rowPred.Height - th) / 2, tw, th);
        }
    }

    y = q.optCard.Y + q.optCard.Height + 18 * s;
    const float bh2 = 42 * s;
    q.btnPatch   = RectF(x, y, 122 * s, bh2);
    q.btnRestore = RectF(x + 132 * s, y, 112 * s, bh2);
    q.btnQuit    = RectF(x + 254 * s, y, 154 * s, bh2);
    q.btnExit    = RectF(R - 102 * s, y, 102 * s, bh2);
    y += bh2 + 12 * s;

    q.footer    = RectF(x, y, w, 24 * s);
    q.updateBtn = RectF(x, y, 176 * s, 24 * s);
    q.verText   = RectF(R - 158 * s, y, 52 * s, 24 * s);
    q.credit    = RectF(R - 100 * s, y, 100 * s, 24 * s);
    y += 24 * s + 12 * s;

    q.PH = y - M;
    q.panel = RectF(M, M, PW, q.PH);
    q.W = PW + 2 * M;
    q.H = q.PH + 2 * M;

    if (rtl) {
        mirrorRect(q.logo); mirrorRect(q.title); mirrorRect(q.subtitle);
        mirrorRect(q.langBtn); mirrorRect(q.minBtn); mirrorRect(q.closeBtn);
        mirrorRect(q.buildsLabel); mirrorRect(q.empty); mirrorRect(q.optLabel);
        mirrorRect(q.tabBox); mirrorRect(q.tabSeg[0]); mirrorRect(q.tabSeg[1]);
        mirrorRect(q.optCard);
        for (int i = 0; i < q.nrows; i++) mirrorRect(q.rows[i]);
        mirrorRect(q.rowBit); mirrorRect(q.rowChan); mirrorRect(q.rowCx);
        mirrorRect(q.rowDtx); mirrorRect(q.rowFrame);
        mirrorRect(q.rowVbr); mirrorRect(q.rowVbrc); mirrorRect(q.rowFec);
        mirrorRect(q.rowPl); mirrorRect(q.rowBw); mirrorRect(q.rowMbw);
        mirrorRect(q.rowSig); mirrorRect(q.rowLsb); mirrorRect(q.rowPred); mirrorRect(q.rowApp);
        mirrorRect(q.rowAuto);
        mirrorRect(q.procHead); mirrorRect(q.procRow[0]); mirrorRect(q.procRow[1]);
        for (int i = 0; i < 4; i++) mirrorRect(q.procCell[i]);
        mirrorRect(q.bitTrack); mirrorRect(q.bitVal);
        mirrorRect(q.cxTrack);  mirrorRect(q.cxVal);
        mirrorRect(q.plTrack);  mirrorRect(q.plVal);
        mirrorRect(q.lsbTrack); mirrorRect(q.lsbVal);
        mirrorRect(q.chanBox); mirrorRect(q.chanSeg[0]); mirrorRect(q.chanSeg[1]);
        mirrorRect(q.bwBox); for (int i = 0; i < 6; i++) mirrorRect(q.bwSeg[i]);
        mirrorRect(q.mbwBox); for (int i = 0; i < 6; i++) mirrorRect(q.mbwSeg[i]);
        mirrorRect(q.sigBox); for (int i = 0; i < 3; i++) mirrorRect(q.sigSeg[i]);
        mirrorRect(q.appBox); for (int i = 0; i < 3; i++) mirrorRect(q.appSeg[i]);
        mirrorRect(q.frameBox); mirrorRect(q.frameValue);
        mirrorRect(q.togDtx); mirrorRect(q.togAuto);
        mirrorRect(q.togVbr); mirrorRect(q.togVbrc); mirrorRect(q.togFec); mirrorRect(q.togPred);
        mirrorRect(q.btnPatch); mirrorRect(q.btnRestore); mirrorRect(q.btnQuit); mirrorRect(q.btnExit);
        mirrorRect(q.footer); mirrorRect(q.credit);
        mirrorRect(q.updateBtn); mirrorRect(q.verText);
    }
}

static void addHot(int id, const RectF &r)
{
    if (nhots < (int)(sizeof hots / sizeof *hots)) { hots[nhots].id = id; hots[nhots].r = r; nhots++; }
}

static int hitTest(int x, int y)
{
    for (int i = 0; i < nhots; i++) {
        const RectF &r = hots[i].r;
        if (x >= r.X && x <= r.X + r.Width && y >= r.Y && y <= r.Y + r.Height) return hots[i].id;
    }
    return -1;
}

/* ---------- widgets ---------- */

static void drawIconButton(Graphics &g, const RectF &r, int id, int close)
{
    const float s = L.S;
    float t = hv[id];
    if (t > 0.01f) fillRound(g, r, 10 * s, WG((int)(24 * t)));
    addHot(id, r);
    Pen pen(WG((int)lerpf(185, 255, t)), 1.5f * s);
    pen.SetStartCap(LineCapRound);
    pen.SetEndCap(LineCapRound);
    float cx = r.X + r.Width / 2, cy = r.Y + r.Height / 2, d = 4.8f * s;
    if (!close) {
        g.DrawLine(&pen, cx - d, cy, cx + d, cy);
    } else {
        g.DrawLine(&pen, cx - d, cy - d, cx + d, cy + d);
        g.DrawLine(&pen, cx - d, cy + d, cx + d, cy - d);
    }
}

static void appendW(wchar_t *dst, int cap, const wchar_t *s)
{
    int len = (int)wcslen(dst);
    if (len >= cap - 1) return;
    _snwprintf(dst + len, (size_t)(cap - len), L"%ls", s);
    dst[cap - 1] = 0;
}

static void drawStatusPill(Graphics &g, const target &t, const RectF &row)
{
    const float s = L.S;
    wchar_t txt[128];
    int kind = 0;
    switch (t.state) {
    case ST_STOCK:
        _snwprintf(txt, 128, L"%ls", U->stock);
        kind = 0;
        break;
    case ST_PATCHED:
        if (rtl) _snwprintf(txt, 128, L"%ls \u00b7 \u202a%d kbps\u202c", U->patchedWord, t.applied.bitrate / 1000);
        else     _snwprintf(txt, 128, L"%ls \u00b7 %d kbps", U->patchedWord, t.applied.bitrate / 1000);
        if (t.applied.channels == 1) { appendW(txt, 128, L" \u00b7 "); appendW(txt, 128, U->monoWord); }
        if (t.applied.raw)           { appendW(txt, 128, L" \u00b7 "); appendW(txt, 128, U->rawWord); }
        kind = 1;
        break;
    case ST_MODIFIED:
        _snwprintf(txt, 128, L"%ls", U->modified);
        kind = 0;
        break;
    default:
        _snwprintf(txt, 128, L"%ls", U->unreadable);
        kind = 2;
        break;
    }

    float pw = 58 * s;
    {
        RectF range(0, 0, 2000, 200), bound;
        StringFormat *mf = (rtl && hasArabic(txt) && fmtsRtl[0]) ? fmtsRtl[0] : fmts[0];
        g.MeasureString(txt, -1, getFont(10.2f * s, 1), range, mf, &bound);
        float w = bound.Width + 22 * s;
        if (w > pw) pw = w;
    }
    float ph = 23 * s;
    float px = rtl ? row.X + 14 * s : row.X + row.Width - 14 * s - pw;
    RectF pill(px, row.Y + (row.Height - ph) / 2, pw, ph);

    if (kind == 1) {
        fillRound(g, pill, ph / 2, WG(255));
        drawText(g, txt, pill, 10.2f * s, 1, BK(255), StringAlignmentCenter);
    } else if (kind == 0) {
        fillRound(g, pill, ph / 2, WG(6));
        strokeRound(g, inset(pill, 0.5f * s), ph / 2 - 0.5f * s, WG(52), 1.0f * s);
        drawText(g, txt, pill, 10.2f * s, 1, WG(180), StringAlignmentCenter);
    } else {
        drawText(g, txt, pill, 10.2f * s, 0, WG(110), StringAlignmentCenter);
    }
}

static void drawTargetRow(Graphics &g, int i)
{
    const float s = L.S;
    const RectF &r = L.rows[i];
    const target &t = targets[i];
    int id = HOT_TARGET + i;
    float hvT = hv[id];

    addHot(id, r);
    fillRound(g, r, 14 * s, WG((int)lerpf(16, 28, hvT)));
    strokeRound(g, inset(r, 0.5f * s), 13.5f * s, WG((int)lerpf(34, 56, hvT)), 1.0f * s);

    float cb = 20 * s;
    float cbX = rtl ? r.X + r.Width - 14 * s - cb : r.X + 14 * s;
    RectF box(cbX, r.Y + (r.Height - cb) / 2, cb, cb);
    if (t.checked) {
        fillRound(g, box, 6 * s, WG(255));
        Pen pen(BK(255), 2.2f * s);
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapRound);
        pen.SetLineJoin(LineJoinRound);
        PointF pts[3] = {
            PointF(box.X + 5.0f * s, box.Y + 10.4f * s),
            PointF(box.X + 8.5f * s, box.Y + 13.8f * s),
            PointF(box.X + 15.0f * s, box.Y + 6.4f * s)
        };
        g.DrawLines(&pen, pts, 3);
    } else {
        fillRound(g, box, 6 * s, WG((int)lerpf(8, 16, hvT)));
        strokeRound(g, inset(box, 0.5f * s), 5.5f * s, WG((int)lerpf(75, 130, hvT)), 1.2f * s);
    }

    float tx = rtl ? r.X + 190 * s : r.X + 46 * s;
    float tw = r.Width - 46 * s - 190 * s;
    drawText(g, CHANNEL_LABEL[t.channel & 3], RectF(tx, r.Y + 5 * s, tw, 20 * s), 13.2f * s, 1, WG(255), StringAlignmentNear);
    wchar_t ver[64];
    toWide(t.version, ver, 64);
    drawText(g, ver, RectF(tx, r.Y + 24 * s, tw, 16 * s), 10.8f * s, 0, WG(130), StringAlignmentNear);

    drawStatusPill(g, t, r);
}

static void drawEmpty(Graphics &g)
{
    const float s = L.S;
    const RectF &r = L.empty;
    fillRound(g, r, 14 * s, WG(10));
    strokeRound(g, inset(r, 0.5f * s), 13.5f * s, WG(26), 1.0f * s);
    drawText(g, U->emptyTitle, RectF(r.X + 18 * s, r.Y + 7 * s, r.Width - 36 * s, 20 * s), 13.2f * s, 1, WG(220), StringAlignmentNear);
    drawText(g, U->emptyDesc, RectF(r.X + 18 * s, r.Y + 27 * s, r.Width - 36 * s, 17 * s), 10.8f * s, 0, WG(130), StringAlignmentNear);
}

static void drawOptionLabel(Graphics &g, const RectF &row, const wchar_t *title, const wchar_t *desc, float ctrlSpace, int dim = 0)
{
    const float s = L.S;
    float pad = 16 * s;
    float lx = rtl ? row.X + pad + ctrlSpace : row.X + pad;
    float lw = row.Width - 2 * pad - ctrlSpace;
    float ty = (row.Height - 36 * s) / 2;
    if (ty < 3 * s) ty = 3 * s;
    drawText(g, title, RectF(lx, row.Y + ty, lw, 19 * s), 12.8f * s, 1, WG(dim ? 140 : 255), StringAlignmentNear);
    drawText(g, desc, RectF(lx, row.Y + ty + 18 * s, lw, 16 * s), 10.2f * s, 0, WG(dim ? 85 : 120), StringAlignmentNear);
}

static void drawToggle(Graphics &g, const RectF &r, float v, float hov)
{
    const float s = L.S;
    float rad = r.Height / 2;
    int trackA = (int)lerpf(lerpf(12, 20, hov), 255, v);
    fillRound(g, r, rad, WG(trackA));
    float strokeA = lerpf(lerpf(48, 70, hov), 0, v);
    if (strokeA > 0.5f) strokeRound(g, inset(r, 0.5f * s), rad - 0.5f * s, WG((int)strokeA), 1.0f * s);
    float kd = r.Height - 6 * s;
    float offX = rtl ? r.X + r.Width - 3 * s - kd : r.X + 3 * s;
    float onX  = rtl ? r.X + 3 * s : r.X + r.Width - 3 * s - kd;
    float kx = lerpf(offX, onX, v);
    int c = (int)lerpf(255, 10, v);
    fillRound(g, RectF(kx, r.Y + 3 * s, kd, kd), kd / 2, Color(255, (BYTE)c, (BYTE)c, (BYTE)c));
}

static void drawGhost(Graphics &g, const RectF &r, int id, const wchar_t *label, int subtle)
{
    const float s = L.S;
    float t = busy ? 0.0f : hv[id];
    int aFill   = busy ? 6 : (int)lerpf((float)(subtle ? 8 : 13), (float)(subtle ? 18 : 24), t);
    int aStroke = busy ? 20 : (int)lerpf((float)(subtle ? 26 : 38), 62.0f, t);
    int aText   = busy ? 110 : (int)lerpf((float)(subtle ? 185 : 240), (float)(subtle ? 225 : 255), t);
    fillRound(g, r, r.Height / 2, WG(aFill));
    strokeRound(g, inset(r, 0.5f * s), r.Height / 2 - 0.5f * s, WG(aStroke), 1.0f * s);
    drawText(g, label, r, 12.8f * s, 1, WG(aText), StringAlignmentCenter);
    addHot(id, r);
}

/* ---------- slider / segmented control helpers ---------- */

static float slider_frac(int id, int v)
{
    switch (id) {
    case HOT_BIT: return (float)(clampi(v, MIN_BITRATE, MAX_BITRATE) - MIN_BITRATE) / (float)(MAX_BITRATE - MIN_BITRATE);
    case HOT_CX:  return (float)clampi(v, 0, 10) / 10.0f;
    case HOT_PL:  return (float)clampi(v, 0, 100) / 100.0f;
    case HOT_LSB: return (float)(clampi(v, LSB_DEPTH_MIN, LSB_DEPTH_MAX) - LSB_DEPTH_MIN) / (float)(LSB_DEPTH_MAX - LSB_DEPTH_MIN);
    default: return 0.0f;
    }
}

static void drawSliderCtl(Graphics &g, const RectF &track, const RectF &valBox,
                          int hot, float frac, const wchar_t *valText)
{
    const float s = L.S;
    float t = (dragSlider == hot) ? 1.0f : hv[hot];
    if (frac < 0.0f) frac = 0.0f;
    if (frac > 1.0f) frac = 1.0f;

    /* track geometry */
    float padX = 7 * s;
    float barH = 4.5f * s;
    float cy = track.Y + track.Height / 2;
    float tx = track.X + padX;
    float tw = track.Width - 2 * padX;
    if (tw < 10 * s) tw = 10 * s;

    /* background track */
    RectF bg(tx, cy - barH / 2, tw, barH);
    fillRound(g, bg, barH / 2, WG((int)lerpf(28, 46, t)));

    /* active fill */
    float kx = tx + tw * frac;
    float fw = kx - tx;
    if (fw > 1.0f) fillRound(g, RectF(tx, cy - barH / 2, fw, barH), barH / 2, WG((int)lerpf(225, 255, t)));

    /* thumb */
    float kd = lerpf(13.0f, 15.0f, t) * s;
    RectF kr(kx - kd / 2, cy - kd / 2, kd, kd);
    fillRound(g, RectF(kr.X - 1.5f * s, kr.Y - 0.5f * s, kr.Width + 3 * s, kr.Height + 3 * s), (kd + 3 * s) / 2, BK(65));
    fillRound(g, kr, kd / 2, WG(255));
    if (t > 0.01f) strokeRound(g, inset(kr, -2.0f * s), (kd + 4 * s) / 2, WG((int)(46 * t)), 2.0f * s);

    /* value pill beside track (never overlaps slider) */
    fillRound(g, valBox, valBox.Height / 2, WG((int)lerpf(10, 18, t)));
    strokeRound(g, inset(valBox, 0.5f * s), valBox.Height / 2 - 0.5f * s, WG((int)lerpf(30, 52, t)), 1.0f * s);
    drawText(g, valText, valBox, 11.2f * s, 1, WG(255), StringAlignmentCenter);

    addHot(hot, track);
}

static const wchar_t *const BW_LABELS[6]  = { L"Auto", L"NB", L"MB", L"WB", L"SWB", L"FB" };
static const wchar_t *const SIG_LABELS[3] = { L"Auto", L"Voice", L"Music" };
static const wchar_t *const APP_LABELS[3] = { L"VoIP", L"Audio", L"Low" };

static void drawSegCtl(Graphics &g, const RectF &box, const RectF *seg, int n,
                       const wchar_t *const *labels, int hotBase, int selected, float fontPx)
{
    const float s = L.S;
    fillRound(g, box, box.Height / 2, WG(10));
    strokeRound(g, inset(box, 0.5f * s), box.Height / 2 - 0.5f * s, WG(32), 1.0f * s);
    for (int i = 0; i < n; i++) {
        const RectF &r = seg[i];
        int id = hotBase + i;
        float t = hv[id];
        if (i == selected) {
            fillRound(g, r, r.Height / 2, WG(255));
            drawText(g, labels[i], r, fontPx * s, 1, BK(255), StringAlignmentCenter);
        } else {
            if (t > 0.01f) fillRound(g, r, r.Height / 2, WG((int)(20 * t)));
            drawText(g, labels[i], r, fontPx * s, 1, WG((int)lerpf(168, 255, t)), StringAlignmentCenter);
        }
        addHot(id, r);
    }
}

static int slider_value_from_x(int id, int x)
{
    const float s = L.S;
    const RectF *r = 0;
    int lo = 0, hi = 0;
    switch (id) {
    case HOT_BIT: r = &L.bitTrack; lo = MIN_BITRATE; hi = MAX_BITRATE; break;
    case HOT_CX:  r = &L.cxTrack;  lo = 0; hi = 10; break;
    case HOT_PL:  r = &L.plTrack;  lo = 0; hi = 100; break;
    case HOT_LSB: r = &L.lsbTrack; lo = LSB_DEPTH_MIN; hi = LSB_DEPTH_MAX; break;
    default: return -1;
    }
    float padX = 7 * s;
    float tw = r->Width - 2 * padX;
    if (tw < 1.0f) tw = 1.0f;
    float t = ((float)x - (r->X + padX)) / tw;
    if (t < 0.0f) t = 0.0f;
    if (t > 1.0f) t = 1.0f;
    if (id == HOT_BIT) {
        int kbps = (int)floorf((MIN_BITRATE / 1000.0f) + t * ((MAX_BITRATE - MIN_BITRATE) / 1000.0f) + 0.5f);
        return clampi(kbps * 1000, MIN_BITRATE, MAX_BITRATE);
    }
    return clampi(lo + (int)floorf(t * (float)(hi - lo) + 0.5f), lo, hi);
}

static void render(void);

static int apply_slider(int id, int x)
{
    int v = slider_value_from_x(id, x);
    if (v < 0) return 0;
    int changed = 0;
    if (id == HOT_BIT && v != cfg.opt.bitrate)         { cfg.opt.bitrate = v; changed = 1; }
    else if (id == HOT_CX && v != cfg.opt.complexity)  { cfg.opt.complexity = v; changed = 1; }
    else if (id == HOT_PL && v != cfg.opt.packet_loss) { cfg.opt.packet_loss = v; changed = 1; }
    else if (id == HOT_LSB && v != cfg.opt.lsb_depth)  { cfg.opt.lsb_depth = v; changed = 1; }
    if (changed) render();
    return changed;
}

/* ---------- static glass background cache ---------- */

static void buildBg(int W, int H)
{
    if (bgCache) { delete bgCache; bgCache = 0; }
    bgCache = new Bitmap(W, H, PixelFormat32bppPARGB);
    if (bgCache->GetLastStatus() != Ok) { delete bgCache; bgCache = 0; return; }
    bgW = W; bgH = H;
    Graphics g(bgCache);
    g.SetSmoothingMode(SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(PixelOffsetModeHalf);
    g.SetCompositingQuality(CompositingQualityHighQuality);
    g.Clear(Color(0, 0, 0, 0));
    const float s = L.S;

    for (int i = 10; i >= 1; i--) {
        float e = i * 0.6f * s;
        fillRound(g, RectF(L.panel.X - e, L.panel.Y + 3 * s + e * 0.5f, L.panel.Width + 2 * e, L.panel.Height + e * 0.8f),
                  20 * s + e, BK(7));
    }

    GraphicsPath pp;
    roundPath(pp, L.panel, 20 * s);
    LinearGradientBrush base(PointF(0, L.panel.Y), PointF(0, L.panel.GetBottom()), Color(244, 18, 18, 21), Color(250, 7, 7, 9));
    g.FillPath(&base, &pp);
    LinearGradientBrush sheen(PointF(0, L.panel.Y), PointF(0, L.panel.GetBottom()), WG(16), WG(0));
    g.FillPath(&sheen, &pp);
    strokeRound(g, inset(L.panel, 0.5f * s), 19.5f * s, WG(56), 1.0f * s);
}

static void drawProcCell(Graphics &g, int i, int hotId, int tvId, const wchar_t *title, const wchar_t *desc)
{
    const float s = L.S;
    const RectF &r = L.procCell[i];
    float hov = hv[hotId];
    addHot(hotId, r);

    float tw = 40 * s, th = 21 * s;
    float tx = rtl ? r.X + 14 * s : r.X + r.Width - 14 * s - tw;
    float ty = r.Y + (r.Height - th) / 2;
    float edge = 14 * s + tw + 8 * s;
    float lx = rtl ? r.X + edge : r.X + 16 * s;
    float lw = r.Width - 16 * s - edge;
    drawText(g, title, RectF(lx, r.Y + 7 * s, lw, 19 * s), 12.6f * s, 1, WG(250), StringAlignmentNear);
    drawText(g, desc, RectF(lx, r.Y + 26 * s, lw, 15 * s), 10.2f * s, 0, WG(118), StringAlignmentNear);
    drawToggle(g, RectF(tx, ty, tw, th), tog[tvId], hov);
}

static void drawUpdateButton(Graphics &g)
{
    const float s = L.S;
    const RectF &r = L.updateBtn;
    int st = (int)upd_state;
    float t = hv[HOT_UPDATE];
    wchar_t label[112];
    int clickable = 1, white = 0;

    switch (st) {
    case US_AVAILABLE:
        _snwprintf(label, 112, L"%ls %hs", U->updTo, upd_info.version);
        white = 1;
        break;
    case US_CHECKING:
        _snwprintf(label, 112, L"%ls", U->updChecking);
        clickable = 0;
        break;
    case US_DOWNLOADING:
        _snwprintf(label, 112, L"%ls %d%%", U->updLoading, clampi((int)upd_progress, 0, 100));
        clickable = 0;
        break;
    case US_READY:
        _snwprintf(label, 112, L"%ls", U->updReady);
        white = 1;
        break;
    case US_ERROR:
        _snwprintf(label, 112, L"%ls", U->updRetry);
        break;
    case US_LATEST:
    case US_IDLE:
    default:
        _snwprintf(label, 112, L"%ls", U->updCheck);
        break;
    }
    label[111] = 0;
    const float rad = r.Height / 2;

    if (st == US_DOWNLOADING) {
        fillRound(g, r, rad, WG(10));
        strokeRound(g, inset(r, 0.5f * s), rad - 0.5f * s, WG(40), 1.0f * s);
        float pw = (r.Width - 4 * s) * (float)clampi((int)upd_progress, 0, 100) / 100.0f;
        if (pw > 6 * s) {
            RectF pr(rtl ? r.X + r.Width - 2 * s - pw : r.X + 2 * s, r.Y + 2 * s, pw, r.Height - 4 * s);
            fillRound(g, pr, (r.Height - 4 * s) / 2, WG(58));
        }
        drawText(g, label, r, 10.8f * s, 1, WG(238), StringAlignmentCenter);
        return;
    }
    if (white) {
        int c = (int)lerpf(255, 232, t);
        fillRound(g, r, rad, WG(c));
        drawText(g, label, r, 11.0f * s, 1, BK(255), StringAlignmentCenter);
    } else {
        int aFill = (int)lerpf(8, 20, t);
        int aStroke = (int)lerpf(28, 64, t);
        int aText = clickable ? (int)lerpf(160, 250, t) : 120;
        fillRound(g, r, rad, WG(aFill));
        strokeRound(g, inset(r, 0.5f * s), rad - 0.5f * s, WG(aStroke), 1.0f * s);
        drawText(g, label, r, 10.8f * s, 1, WG(aText), StringAlignmentCenter);
    }
    if (clickable) addHot(HOT_UPDATE, r);
}

static void drawAll(Graphics &g)
{
    const float s = L.S;
    int W = (int)floorf(L.W + 0.5f), H = (int)floorf(L.H + 0.5f);

    if (!bgCache || bgW != W || bgH != H) buildBg(W, H);
    if (bgCache) g.DrawImage(bgCache, 0, 0, W, H);

    /* header */
    fillRound(g, L.logo, 11 * s, WG(255));
    {
        float bw = 3.6f * s, bgap = 2.6f * s, fullW = 4 * bw + 3 * bgap;
        float bx = L.logo.X + (L.logo.Width - fullW) / 2;
        float cy = L.logo.Y + L.logo.Height / 2;
        float hs[4] = {0.40f, 1.0f, 0.70f, 0.34f};
        for (int i = 0; i < 4; i++) {
            float bh = 20 * s * hs[i];
            fillRound(g, RectF(bx + i * (bw + bgap), cy - bh / 2, bw, bh), bw / 2, Color(255, 10, 10, 12));
        }
    }
    drawText(g, TITLE, L.title, 19.0f * s, 1, WG(255), StringAlignmentNear);
    drawText(g, U->subtitle, L.subtitle, 11.0f * s, 0, WG(145), StringAlignmentNear);
    {
        float t = hv[HOT_LANG];
        fillRound(g, L.langBtn, L.langBtn.Height / 2, WG((int)lerpf(9, 24, t)));
        strokeRound(g, inset(L.langBtn, 0.5f * s), L.langBtn.Height / 2 - 0.5f * s, WG((int)lerpf(34, 68, t)), 1.0f * s);
        drawText(g, U->langBtn, L.langBtn, 11.0f * s, 1, WG((int)lerpf(185, 255, t)), StringAlignmentCenter);
        addHot(HOT_LANG, L.langBtn);
    }
    drawIconButton(g, L.minBtn, HOT_MIN, 0);
    drawIconButton(g, L.closeBtn, HOT_CLOSE, 1);

    /* builds */
    drawText(g, U->builds, L.buildsLabel, 10.6f * s, 1, WG(116), StringAlignmentNear);
    if (L.nrows == 0) drawEmpty(g);
    else for (int i = 0; i < L.nrows; i++) drawTargetRow(g, i);

    /* options header + tab switcher */
    drawText(g, U->options, L.optLabel, 10.6f * s, 1, WG(116), StringAlignmentNear);
    {
        const wchar_t *tabLabels[2] = { U->tabBasic, U->tabAdv };
        drawSegCtl(g, L.tabBox, L.tabSeg, 2, tabLabels, HOT_TAB_BASIC, activeTab, 11.0f);
    }

    fillRound(g, L.optCard, 16 * s, WG(14));
    strokeRound(g, inset(L.optCard, 0.5f * s), 15.5f * s, WG(32), 1.0f * s);

    if (activeTab == 0) {
        if (hv[HOT_DTX] > 0.01f)  fillRound(g, inset(L.rowDtx, 5 * s), 12 * s, WG((int)(12 * hv[HOT_DTX])));
        if (hv[HOT_AUTO] > 0.01f) fillRound(g, inset(L.rowAuto, 5 * s), 12 * s, WG((int)(12 * hv[HOT_AUTO])));
        {
            static const int procHot[4] = {HOT_AEC, HOT_KRISP, HOT_AGC, HOT_DUCK};
            for (int i = 0; i < 4; i++)
                if (hv[procHot[i]] > 0.01f) fillRound(g, inset(L.procCell[i], 4 * s), 12 * s, WG((int)(12 * hv[procHot[i]])));
        }

        {
            Pen div(WG(18), 1.0f * s);
            float lx = L.optCard.X + 16 * s, rx = L.optCard.GetRight() - 16 * s;
            float lines[] = {L.rowChan.Y, L.rowCx.Y, L.rowDtx.Y, L.rowFrame.Y, L.procHead.Y, L.rowAuto.Y};
            for (int i = 0; i < 6; i++) g.DrawLine(&div, lx, lines[i], rx, lines[i]);
            float midX = L.optCard.X + L.optCard.Width / 2;
            g.DrawLine(&div, midX, L.procHead.GetBottom() + 6 * s, midX, L.rowAuto.Y - 6 * s);
        }

        const float ctrlSlider = 240 * s;
        const float ctrlStd = 156 * s;

        /* bitrate (slider 64..510 kbps) */
        drawOptionLabel(g, L.rowBit, U->bitTitle, U->bitDesc, ctrlSlider);
        {
            wchar_t bv[24];
            _snwprintf(bv, 24, L"%d kbps", cfg.opt.bitrate / 1000);
            drawSliderCtl(g, L.bitTrack, L.bitVal, HOT_BIT, slider_frac(HOT_BIT, cfg.opt.bitrate), bv);
        }

        /* channels: stereo / mono */
        drawOptionLabel(g, L.rowChan, U->chTitle, U->chDesc, ctrlStd);
        fillRound(g, L.chanBox, L.chanBox.Height / 2, WG(10));
        strokeRound(g, inset(L.chanBox, 0.5f * s), L.chanBox.Height / 2 - 0.5f * s, WG(32), 1.0f * s);
        {
            static const int segHot[2] = {HOT_CH_STEREO, HOT_CH_MONO};
            static const int segVal[2] = {2, 1};
            const wchar_t *segText[2] = {U->stereo, U->mono};
            for (int i = 0; i < 2; i++) {
                const RectF &r = L.chanSeg[i];
                int sel = cfg.opt.channels == segVal[i];
                float t = hv[segHot[i]];
                if (sel) {
                    fillRound(g, r, r.Height / 2, WG(255));
                    drawText(g, segText[i], r, 11.2f * s, 1, BK(255), StringAlignmentCenter);
                } else {
                    if (t > 0.01f) fillRound(g, r, r.Height / 2, WG((int)(16 * t)));
                    drawText(g, segText[i], r, 11.2f * s, 1, WG((int)lerpf(170, 255, t)), StringAlignmentCenter);
                }
                addHot(segHot[i], r);
            }
        }

        /* complexity (slider 0..10) */
        drawOptionLabel(g, L.rowCx, U->cxTitle, U->cxDesc, ctrlSlider);
        {
            wchar_t cv[16];
            _snwprintf(cv, 16, L"%d", clampi(cfg.opt.complexity, 0, 10));
            drawSliderCtl(g, L.cxTrack, L.cxVal, HOT_CX, slider_frac(HOT_CX, cfg.opt.complexity), cv);
        }

        /* DTX / VAD */
        drawOptionLabel(g, L.rowDtx, U->dtxTitle, U->dtxDesc, 66 * s);
        addHot(HOT_DTX, L.rowDtx);
        drawToggle(g, L.togDtx, tog[TV_DTX], hv[HOT_DTX]);

        /* frame time (fixed at 20 ms) */
        drawOptionLabel(g, L.rowFrame, U->frameTitle, U->frameDesc, 94 * s);
        fillRound(g, L.frameBox, L.frameBox.Height / 2, WG(6));
        strokeRound(g, inset(L.frameBox, 0.5f * s), L.frameBox.Height / 2 - 0.5f * s, WG(22), 1.0f * s);
        drawText(g, U->frameValue, L.frameValue, 11.5f * s, 1, WG(130), StringAlignmentCenter);

        /* voice processing 2x2 */
        {
            RectF hr(L.procHead.X + 16 * s, L.procHead.Y, L.procHead.Width - 32 * s, L.procHead.Height);
            drawText(g, U->procTitle, hr, 10.6f * s, 1, WG(150), StringAlignmentNear);
            drawProcCell(g, 0, HOT_AEC,   TV_AEC,   U->aecTitle,   U->aecDesc);
            drawProcCell(g, 1, HOT_KRISP, TV_KRISP, U->krispTitle, U->krispDesc);
            drawProcCell(g, 2, HOT_AGC,   TV_AGC,   U->agcTitle,   U->agcDesc);
            drawProcCell(g, 3, HOT_DUCK,  TV_DUCK,  U->duckTitle,  U->duckDesc);
        }

        /* auto patch */
        drawOptionLabel(g, L.rowAuto, U->autoTitle, U->autoDesc, 66 * s);
        addHot(HOT_AUTO, L.rowAuto);
        drawToggle(g, L.togAuto, tog[TV_AUTO], hv[HOT_AUTO]);
    } else {
        /* Advanced Opus encoder options */
        if (hv[HOT_VBR] > 0.01f)  fillRound(g, inset(L.rowVbr, 4 * s), 11 * s, WG((int)(12 * hv[HOT_VBR])));
        if (hv[HOT_VBRC] > 0.01f) fillRound(g, inset(L.rowVbrc, 4 * s), 11 * s, WG((int)(12 * hv[HOT_VBRC])));
        if (hv[HOT_FEC] > 0.01f)  fillRound(g, inset(L.rowFec, 4 * s), 11 * s, WG((int)(12 * hv[HOT_FEC])));
        if (hv[HOT_PRED] > 0.01f) fillRound(g, inset(L.rowPred, 4 * s), 11 * s, WG((int)(12 * hv[HOT_PRED])));

        {
            Pen div(WG(18), 1.0f * s);
            float lx = L.optCard.X + 16 * s, rx = L.optCard.GetRight() - 16 * s;
            float lines[] = {L.rowVbrc.Y, L.rowFec.Y, L.rowPred.Y, L.rowPl.Y,
                             L.rowLsb.Y, L.rowBw.Y, L.rowMbw.Y, L.rowSig.Y, L.rowApp.Y};
            for (int i = 0; i < 9; i++) g.DrawLine(&div, lx, lines[i], rx, lines[i]);
        }

        const float ctrlTog    = 66 * s;
        const float ctrlSlider = 224 * s;
        const float ctrlBw     = 274 * s;
        const float ctrlSeg3   = 232 * s;

        /* VBR toggle */
        drawOptionLabel(g, L.rowVbr, U->vbrTitle, U->vbrDesc, ctrlTog);
        addHot(HOT_VBR, L.rowVbr);
        drawToggle(g, L.togVbr, tog[TV_VBR], hv[HOT_VBR]);

        /* constrained VBR toggle (visually dimmed when VBR is off) */
        drawOptionLabel(g, L.rowVbrc, U->vbrcTitle, U->vbrcDesc, ctrlTog, !cfg.opt.vbr);
        addHot(HOT_VBRC, L.rowVbrc);
        drawToggle(g, L.togVbrc, tog[TV_VBRC], hv[HOT_VBRC]);

        /* in-band FEC toggle */
        drawOptionLabel(g, L.rowFec, U->fecTitle, U->fecDesc, ctrlTog);
        addHot(HOT_FEC, L.rowFec);
        drawToggle(g, L.togFec, tog[TV_FEC], hv[HOT_FEC]);

        /* prediction off toggle */
        drawOptionLabel(g, L.rowPred, U->predTitle, U->predDesc, ctrlTog);
        addHot(HOT_PRED, L.rowPred);
        drawToggle(g, L.togPred, tog[TV_PRED], hv[HOT_PRED]);

        /* packet loss slider */
        drawOptionLabel(g, L.rowPl, U->plTitle, U->plDesc, ctrlSlider);
        {
            wchar_t pv[16];
            _snwprintf(pv, 16, L"%d%%", clampi(cfg.opt.packet_loss, 0, 100));
            drawSliderCtl(g, L.plTrack, L.plVal, HOT_PL, slider_frac(HOT_PL, cfg.opt.packet_loss), pv);
        }

        /* LSB depth slider */
        drawOptionLabel(g, L.rowLsb, U->lsbTitle, U->lsbDesc, ctrlSlider);
        {
            wchar_t lv[24];
            _snwprintf(lv, 24, L"%d %ls", clampi(cfg.opt.lsb_depth, LSB_DEPTH_MIN, LSB_DEPTH_MAX), U->bitUnit);
            drawSliderCtl(g, L.lsbTrack, L.lsbVal, HOT_LSB, slider_frac(HOT_LSB, cfg.opt.lsb_depth), lv);
        }

        /* bandwidth segmented */
        drawOptionLabel(g, L.rowBw, U->bwTitle, U->bwDesc, ctrlBw);
        drawSegCtl(g, L.bwBox, L.bwSeg, 6, BW_LABELS, HOT_BW_0, cfg.opt.bandwidth, 10.2f);

        /* max bandwidth segmented */
        drawOptionLabel(g, L.rowMbw, U->mbwTitle, U->mbwDesc, ctrlBw);
        drawSegCtl(g, L.mbwBox, L.mbwSeg, 6, BW_LABELS, HOT_MBW_0, cfg.opt.max_bandwidth, 10.2f);

        /* signal type segmented */
        drawOptionLabel(g, L.rowSig, U->sigTitle, U->sigDesc, ctrlSeg3);
        drawSegCtl(g, L.sigBox, L.sigSeg, 3, SIG_LABELS, HOT_SIG_0, cfg.opt.signal, 10.8f);

        /* application segmented */
        drawOptionLabel(g, L.rowApp, U->appTitle, U->appDesc, ctrlSeg3);
        drawSegCtl(g, L.appBox, L.appSeg, 3, APP_LABELS, HOT_APP_0, cfg.opt.application, 10.8f);
    }

    /* buttons */
    {
        float t = busy ? 0.0f : hv[HOT_PATCH];
        int c = (int)lerpf(255, 230, t);
        Color fill = busy ? WG(60) : Color(255, (BYTE)c, (BYTE)c, (BYTE)c);
        fillRound(g, L.btnPatch, L.btnPatch.Height / 2, fill);
        drawText(g, U->btnPatch, L.btnPatch, 13.2f * s, 1, busy ? WG(150) : BK(255), StringAlignmentCenter);
        addHot(HOT_PATCH, L.btnPatch);
    }
    drawGhost(g, L.btnRestore, HOT_RESTORE, U->btnRestore, 0);
    drawGhost(g, L.btnQuit, HOT_QUIT, U->btnQuit, 0);
    drawGhost(g, L.btnExit, HOT_EXIT, U->btnExit, 1);

    /* version + clickable credit */
    drawText(g, L"v" VER_STR, L.verText, 10.2f * s, 1, WG(95), StringAlignmentFar);
    {
        float t = hv[HOT_CREDIT];
        drawText(g, L"made by 9at", L.credit, 10.5f * s, 1, WG((int)lerpf(132, 255, t)), StringAlignmentFar);
        Pen pen(WG((int)lerpf(34, 120, t)), 1.0f * s);
        pen.SetStartCap(LineCapRound);
        pen.SetEndCap(LineCapRound);
        float ly = L.credit.Y + L.credit.Height - 4.5f * s;
        float uw = 74 * s;
        if (rtl) {
            float ux = L.credit.X;
            g.DrawLine(&pen, ux, ly, ux + uw, ly);
        } else {
            float ux = L.credit.GetRight();
            g.DrawLine(&pen, ux - uw, ly, ux, ly);
        }
        addHot(HOT_CREDIT, L.credit);
    }

    /* update control */
    drawUpdateButton(g);
}

/* ---------- surface + present ---------- */

static void ensureSurface(int W, int H)
{
    if (gDib && gW == W && gH == H) return;
    if (gDib) {
        SelectObject(gMem, gOld);
        DeleteDC(gMem);
        DeleteObject(gDib);
        gDib = 0; gMem = 0;
    }
    BITMAPINFO bmi;
    memset(&bmi, 0, sizeof bmi);
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = W;
    bmi.bmiHeader.biHeight = -H;
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    gDib = CreateDIBSection(0, &bmi, DIB_RGB_COLORS, &gBits, 0, 0);
    if (!gDib) return;
    gW = W; gH = H;
    gMem = CreateCompatibleDC(0);
    gOld = SelectObject(gMem, gDib);
}

static void render(void)
{
    int W = (int)floorf(L.W + 0.5f), H = (int)floorf(L.H + 0.5f);
    ensureSurface(W, H);
    if (!gDib || !gMem) return;
    memset(gBits, 0, (size_t)W * H * 4);
    nhots = 0;
    {
        Bitmap bmp(W, H, W * 4, PixelFormat32bppPARGB, (BYTE *)gBits);
        Graphics g(&bmp);
        g.SetSmoothingMode(SmoothingModeAntiAlias);
        g.SetPixelOffsetMode(PixelOffsetModeHalf);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        g.SetCompositingQuality(CompositingQualityHighQuality);
        drawAll(g);
    }
    RECT wr;
    GetWindowRect(wnd, &wr);
    POINT src = {0, 0};
    SIZE sz = {W, H};
    POINT dst = {wr.left, wr.top};
    float f = fade;
    if (f < 0) f = 0;
    if (f > 1) f = 1;
    float e = 1.0f - (1.0f - f) * (1.0f - f) * (1.0f - f);
    int a = (int)(255.0f * e + 0.5f);
    if (a < 1) a = 1;
    if (a > 255) a = 255;
    BLENDFUNCTION bf = {AC_SRC_OVER, 0, (BYTE)a, AC_SRC_ALPHA};
    UpdateLayeredWindow(wnd, 0, &dst, &sz, gMem, &src, 0, &bf, ULW_ALPHA);
}

/* ---------- animation ---------- */

static void ensureTimer(void)
{
    if (!animTimer) {
        lastTick = GetTickCount64();
        animTimer = SetTimer(wnd, 1, 15, 0);
    }
}

static int toggle_target(int i)
{
    switch (i) {
    case TV_DTX:   return cfg.opt.dtx;
    case TV_AEC:   return cfg.opt.aec;
    case TV_KRISP: return cfg.opt.krisp;
    case TV_AGC:   return cfg.opt.agc;
    case TV_DUCK:  return cfg.opt.duck;
    case TV_AUTO:  return is_auto;
    case TV_VBR:   return cfg.opt.vbr;
    case TV_VBRC:  return cfg.opt.vbr_constraint;
    case TV_FEC:   return cfg.opt.fec;
    case TV_PRED:  return cfg.opt.prediction_disabled;
    default:       return 0;
    }
}

static void syncToggles(void)
{
    for (int i = 0; i < TV_COUNT; i++) tog[i] = toggle_target(i) ? 1.0f : 0.0f;
}

static void animTick(void)
{
    ULONGLONG now = GetTickCount64();
    float dt = (float)(now - lastTick) / 1000.0f;
    lastTick = now;
    if (dt > 0.08f) dt = 0.08f;
    if (dt <= 0.0f) dt = 0.004f;
    const float k = 1.0f - expf(-dt / 0.065f);
    int moving = 0;

    for (int id = HOT_TARGET; id < HOT_LAST && id < HOT_N; id++) {
        float target = (hover == id && !dragging) ? 1.0f : 0.0f;
        float d = target - hv[id];
        if (fabsf(d) > 0.003f) { hv[id] += d * k; moving = 1; }
        else hv[id] = target;
    }
    for (int i = 0; i < TV_COUNT; i++) {
        float target = toggle_target(i) ? 1.0f : 0.0f;
        float d = target - tog[i];
        if (fabsf(d) > 0.003f) { tog[i] += d * k; moving = 1; }
        else tog[i] = target;
    }
    if (fade < 1.0f) {
        fade += dt / 0.22f;
        if (fade > 1.0f) fade = 1.0f;
        moving = 1;
    }

    render();
    if (!moving && animTimer) { KillTimer(wnd, 1); animTimer = 0; }
}

/* ---------- state / actions ---------- */

static void quiet_log(const char *line)
{
    (void)line;
}

static void open_credit(void)
{
    ShellExecuteW(wnd, L"open", CREDIT_URL, 0, 0, SW_SHOWNORMAL);
}

/* ---------- updater ---------- */

static void upd_progress_cb(long long got, long long total)
{
    int pct = total > 0 ? (int)(got * 100 / total) : 0;
    pct = clampi(pct, 0, 100);
    InterlockedExchange(&upd_progress, pct);
    PostMessageW(wnd, WM_UPD, 1, 0);
}

static DWORD WINAPI upd_check_thread(LPVOID arg)
{
    (void)arg;
    update_info info;
    char err[160] = "";
    int rc = update_check(&info, err, sizeof err);
    if (rc == UPDATE_AVAILABLE) {
        upd_info = info;
        upd_fail_dl = 0;
        InterlockedExchange(&upd_state, US_AVAILABLE);
    } else if (rc == UPDATE_UP_TO_DATE) {
        upd_fail_dl = 0;
        InterlockedExchange(&upd_state, US_LATEST);
    } else {
        upd_fail_dl = 0;
        InterlockedExchange(&upd_state, US_ERROR);
    }
    PostMessageW(wnd, WM_UPD, 0, 0);
    return 0;
}

static DWORD WINAPI upd_download_thread(LPVOID arg)
{
    (void)arg;
    char err[160] = "";
    InterlockedExchange(&upd_progress, 0);
    int rc = update_download(&upd_info, upd_new_path, upd_progress_cb, err, sizeof err);
    if (rc == 0) {
        upd_fail_dl = 0;
        InterlockedExchange(&upd_progress, 100);
        InterlockedExchange(&upd_state, US_READY);
    } else {
        upd_fail_dl = 1;
        InterlockedExchange(&upd_state, US_ERROR);
    }
    PostMessageW(wnd, WM_UPD, 2, 0);
    return 0;
}

static void start_update_check(void)
{
    int st = (int)upd_state;
    if (st == US_CHECKING || st == US_DOWNLOADING || st == US_READY) return;
    upd_fail_dl = 0;
    InterlockedExchange(&upd_progress, 0);
    InterlockedExchange(&upd_state, US_CHECKING);
    render();
    HANDLE t = CreateThread(0, 0, upd_check_thread, 0, 0, 0);
    if (t) CloseHandle(t);
    else InterlockedExchange(&upd_state, US_ERROR);
}

static void start_update_download(void)
{
    int st = (int)upd_state;
    if (st != US_AVAILABLE && st != US_ERROR) return;
    upd_fail_dl = 0;
    InterlockedExchange(&upd_progress, 0);
    InterlockedExchange(&upd_state, US_DOWNLOADING);
    render();
    HANDLE t = CreateThread(0, 0, upd_download_thread, 0, 0, 0);
    if (t) CloseHandle(t);
    else { upd_fail_dl = 1; InterlockedExchange(&upd_state, US_ERROR); render(); }
}

static void apply_update(void)
{
    if ((int)upd_state != US_READY) return;
    wchar_t exe[MAX_PATH], oldp[MAX_PATH + 16], cmd[MAX_PATH + 8];
    DWORD n = GetModuleFileNameW(0, exe, MAX_PATH);
    if (!n || n >= MAX_PATH) return;
    if (GetFileAttributesW(upd_new_path) == INVALID_FILE_ATTRIBUTES) {
        upd_fail_dl = 0;
        InterlockedExchange(&upd_state, US_ERROR);
        render();
        return;
    }
    _snwprintf(oldp, MAX_PATH + 16, L"%ls.old", exe);
    oldp[MAX_PATH + 15] = 0;

    DeleteFileW(oldp);
    if (!MoveFileExW(exe, oldp, MOVEFILE_REPLACE_EXISTING)) {
        upd_fail_dl = 0;
        InterlockedExchange(&upd_state, US_ERROR);
        render();
        return;
    }
    if (!MoveFileExW(upd_new_path, exe, MOVEFILE_REPLACE_EXISTING)) {
        MoveFileExW(oldp, exe, 0);
        upd_fail_dl = 0;
        InterlockedExchange(&upd_state, US_ERROR);
        render();
        return;
    }
    _snwprintf(cmd, MAX_PATH + 8, L"\"%ls\"", exe);
    cmd[MAX_PATH + 7] = 0;
    STARTUPINFOW si = { sizeof si };
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(exe, cmd, 0, 0, FALSE, 0, 0, 0, &si, &pi)) {
        DeleteFileW(exe);
        MoveFileExW(oldp, exe, 0);
        upd_fail_dl = 0;
        InterlockedExchange(&upd_state, US_ERROR);
        render();
        return;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    DestroyWindow(wnd);
}

static DWORD WINAPI worker(LPVOID arg)
{
    int id = (int)(INT_PTR)arg;
    for (int i = 0; i < n_targets; i++) {
        target *t = &targets[i];
        if (!t->checked) continue;
        DWORD bit = 1u << t->channel;
        if (id == HOT_PATCH && patch_target(t, cfg.opt, quiet_log)) cfg.channels |= bit;
        if (id == HOT_RESTORE && restore_target(t, quiet_log)) cfg.channels &= ~bit;
        if (id == HOT_QUIT) quit_discord(t);
    }
    if (id != HOT_QUIT) save_settings(&cfg);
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

static void relayout(void)
{
    RECT wa;
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    int aw = wa.right - wa.left, ah = wa.bottom - wa.top;
    if (aw < 200) aw = 200;
    if (ah < 200) ah = 200;

    float s = dpiScale;
    layout(s);
    if (L.W > aw - 8 || L.H > ah - 8) {
        float fw = (aw - 8) / L.W, fh = (ah - 8) / L.H;
        float f = fw < fh ? fw : fh;
        if (f < 0.5f) f = 0.5f;
        s = dpiScale * f;
        layout(s);
    }
    if (fabsf(s - curScale) > 0.002f) {
        curScale = s;
        clearCaches();
    }

    int W = (int)floorf(L.W + 0.5f), H = (int)floorf(L.H + 0.5f);
    RECT wr;
    GetWindowRect(wnd, &wr);
    int x = wr.left, y = wr.top;
    if (!placed) {
        x = wa.left + ((wa.right - wa.left) - W) / 2;
        y = wa.top + ((wa.bottom - wa.top) - H) / 2;
        placed = 1;
    }
    if (x + W > wa.right) x = wa.right - W;
    if (y + H > wa.bottom) y = wa.bottom - H;
    if (x < wa.left) x = wa.left;
    if (y < wa.top) y = wa.top;
    if (wr.left != x || wr.top != y || (wr.right - wr.left) != W || (wr.bottom - wr.top) != H)
        SetWindowPos(wnd, 0, x, y, W, H, SWP_NOZORDER | SWP_NOACTIVATE);
    render();
}

static void toggle_cfg(int *flag)
{
    *flag = !*flag;
    cfg.opt.raw = engine_is_raw(&cfg.opt);
    save_settings(&cfg);
    ensureTimer();
}

static void activate(int id, int px, int py)
{
    (void)py;
    if (id == HOT_EXIT || id == HOT_CLOSE) { DestroyWindow(wnd); return; }
    if (id == HOT_MIN) { ShowWindow(wnd, SW_MINIMIZE); return; }
    if (id == HOT_CREDIT) { open_credit(); return; }
    if (id == HOT_UPDATE) {
        int st = (int)upd_state;
        if (st == US_AVAILABLE) start_update_download();
        else if (st == US_READY) apply_update();
        else if (st == US_ERROR && upd_fail_dl) start_update_download();
        else if (st == US_IDLE || st == US_LATEST || st == US_ERROR) start_update_check();
        return;
    }
    if (id == HOT_LANG) {
        if (busy) return;
        cfg.lang = !cfg.lang;
        save_settings(&cfg);
        hover = -1;
        SetCursor(LoadCursorW(0, IDC_ARROW));
        relayout();
        ensureTimer();
        return;
    }
    if (id == HOT_TAB_BASIC || id == HOT_TAB_ADV) {
        int nextTab = (id == HOT_TAB_ADV) ? 1 : 0;
        if (activeTab != nextTab) {
            activeTab = nextTab;
            hover = -1;
            render();
            ensureTimer();
        }
        return;
    }
    if (id >= HOT_TARGET && id < HOT_TARGET + 5) {
        int i = id - HOT_TARGET;
        if (i < n_targets && !busy) { targets[i].checked ^= 1; render(); }
        return;
    }
    if (busy) return;
    if (id == HOT_BIT || id == HOT_CX || id == HOT_PL || id == HOT_LSB) {
        dragSlider = id;
        apply_slider(id, px);
        SetCapture(wnd);
        return;
    }
    if (id >= HOT_BW_0 && id < HOT_BW_0 + 6) {
        int idx = id - HOT_BW_0;
        if (cfg.opt.bandwidth != idx) { cfg.opt.bandwidth = idx; save_settings(&cfg); render(); }
        return;
    }
    if (id >= HOT_MBW_0 && id < HOT_MBW_0 + 6) {
        int idx = id - HOT_MBW_0;
        if (cfg.opt.max_bandwidth != idx) { cfg.opt.max_bandwidth = idx; save_settings(&cfg); render(); }
        return;
    }
    if (id >= HOT_SIG_0 && id < HOT_SIG_0 + 3) {
        int idx = id - HOT_SIG_0;
        if (cfg.opt.signal != idx) { cfg.opt.signal = idx; save_settings(&cfg); render(); }
        return;
    }
    if (id >= HOT_APP_0 && id < HOT_APP_0 + 3) {
        int idx = id - HOT_APP_0;
        if (cfg.opt.application != idx) { cfg.opt.application = idx; save_settings(&cfg); render(); }
        return;
    }
    if (id == HOT_CH_STEREO || id == HOT_CH_MONO) {
        int want = id == HOT_CH_STEREO ? 2 : 1;
        if (cfg.opt.channels != want) { cfg.opt.channels = want; save_settings(&cfg); render(); }
    } else if (id == HOT_DTX) { toggle_cfg(&cfg.opt.dtx); }
    else if (id == HOT_VBR) { toggle_cfg(&cfg.opt.vbr); }
    else if (id == HOT_VBRC) { toggle_cfg(&cfg.opt.vbr_constraint); }
    else if (id == HOT_FEC) { toggle_cfg(&cfg.opt.fec); }
    else if (id == HOT_PRED) { toggle_cfg(&cfg.opt.prediction_disabled); }
    else if (id == HOT_AEC) { toggle_cfg(&cfg.opt.aec); }
    else if (id == HOT_KRISP) { toggle_cfg(&cfg.opt.krisp); }
    else if (id == HOT_AGC) { toggle_cfg(&cfg.opt.agc); }
    else if (id == HOT_DUCK) { toggle_cfg(&cfg.opt.duck); }
    else if (id == HOT_AUTO) {
        auto_set(!is_auto);
        is_auto = auto_enabled();
        ensureTimer();
    } else if (id == HOT_PATCH || id == HOT_RESTORE || id == HOT_QUIT) {
        HANDLE t = CreateThread(0, 0, worker, (void *)(INT_PTR)id, 0, 0);
        if (t) { busy = 1; CloseHandle(t); render(); }
    }
}

/* ---------- window ---------- */

static LRESULT CALLBACK wndProc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_TIMER:
        if (w == 1) animTick();
        return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps;
        BeginPaint(h, &ps);
        EndPaint(h, &ps);
        render();
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_MOUSELEAVE:
        if (hover >= 0) { hover = -1; ensureTimer(); }
        return 0;
    case WM_MOUSEMOVE: {
        if (dragSlider >= 0) {
            apply_slider(dragSlider, GET_X_LPARAM(l));
            return 0;
        }
        if (dragging) {
            POINT pt;
            GetCursorPos(&pt);
            SetWindowPos(h, 0, pt.x - dragOff.x, pt.y - dragOff.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            return 0;
        }
        POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        int id = hitTest(pt.x, pt.y);
        if (id != hover) {
            hover = id;
            SetCursor(LoadCursorW(0, hover >= 0 ? IDC_HAND : IDC_ARROW));
            ensureTimer();
        }
        TRACKMOUSEEVENT tme = {sizeof tme, TME_LEAVE, h, 0};
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_LBUTTONDOWN: {
        POINT pt = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        int id = hitTest(pt.x, pt.y);
        if (id >= 0) { activate(id, pt.x, pt.y); return 0; }
        POINT cur;
        GetCursorPos(&cur);
        RECT wr;
        GetWindowRect(h, &wr);
        dragOff.x = cur.x - wr.left;
        dragOff.y = cur.y - wr.top;
        dragging = 1;
        SetCapture(h);
        return 0;
    }
    case WM_LBUTTONUP:
        if (dragSlider >= 0) {
            dragSlider = -1;
            save_settings(&cfg);
            ReleaseCapture();
            ensureTimer();
            return 0;
        }
        if (dragging) { dragging = 0; ReleaseCapture(); ensureTimer(); }
        return 0;
    case WM_CAPTURECHANGED:
        if (dragSlider >= 0) {
            dragSlider = -1;
            save_settings(&cfg);
            ensureTimer();
        }
        dragging = 0;
        return 0;
    case WM_DONE:
        busy = 0;
        hover = -1;
        rescan();
        relayout();
        ensureTimer();
        return 0;
    case WM_UPD:
        render();
        return 0;
    case WM_ACTIVATE:
        if (LOWORD(w) && !busy) { rescan(); relayout(); }
        return 0;
    case WM_DPICHANGED:
        dpiScale = (float)HIWORD(w) / 96.0f;
        clearCaches();
        relayout();
        return 0;
    case WM_KEYDOWN:
        if (w == VK_ESCAPE) { DestroyWindow(h); return 0; }
        break;
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        if (animTimer) { KillTimer(h, 1); animTimer = 0; }
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static void load_ui_font(HINSTANCE inst)
{
    HRSRC res = FindResourceW(inst, MAKEINTRESOURCEW(FONT_RES), RT_RCDATA);
    if (res) {
        HGLOBAL h = LoadResource(inst, res);
        const void *data = h ? LockResource(h) : 0;
        DWORD size = SizeofResource(inst, res);
        if (data && size) {
            pfc = new PrivateFontCollection();
            if (pfc->AddMemoryFont(data, (INT)size) == Ok) {
                uiFam = new FontFamily(FONT_NAME, pfc);
                if (!uiFam || uiFam->GetLastStatus() != Ok) { delete uiFam; uiFam = 0; }
            }
        }
    }
    if (!uiFam) {
        uiFam = new FontFamily(L"Segoe UI");
        if (uiFam->GetLastStatus() != Ok) { delete uiFam; uiFam = 0; }
    }
}

int ui_main(HINSTANCE inst)
{
    GdiplusStartupInput gsi;
    if (GdiplusStartup(&gdipToken, &gsi, 0) != Ok) return 1;

    load_ui_font(inst);
    for (int i = 0; i < 3; i++) {
        fmts[i] = new StringFormat();
        fmts[i]->SetAlignment((StringAlignment)i);
        fmts[i]->SetLineAlignment(StringAlignmentCenter);
        fmts[i]->SetTrimming(StringTrimmingEllipsisCharacter);
        fmts[i]->SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip);

        fmtsRtl[i] = new StringFormat();
        fmtsRtl[i]->SetAlignment((StringAlignment)i);
        fmtsRtl[i]->SetLineAlignment(StringAlignmentCenter);
        fmtsRtl[i]->SetTrimming(StringTrimmingEllipsisCharacter);
        fmtsRtl[i]->SetFormatFlags(StringFormatFlagsNoWrap | StringFormatFlagsNoClip | StringFormatFlagsDirectionRightToLeft);
    }

    WNDCLASSW wc = {};
    wc.lpfnWndProc = wndProc;
    wc.hInstance = inst;
    wc.lpszClassName = APP_NAME;
    wc.hIcon = LoadIconW(inst, MAKEINTRESOURCEW(1));
    wc.hCursor = LoadCursorW(0, IDC_ARROW);
    RegisterClassW(&wc);

    cfg = load_settings();
    rtl = cfg.lang ? 1 : 0;
    U = rtl ? &STR_AR : &STR_EN;

    wnd = CreateWindowExW(WS_EX_LAYERED | WS_EX_APPWINDOW, APP_NAME, TITLE, WS_POPUP,
                          0, 0, 600, 900, 0, 0, inst, 0);
    if (!wnd) {
        for (int i = 0; i < 3; i++) { delete fmts[i]; delete fmtsRtl[i]; }
        delete uiFam;
        if (pfc) delete pfc;
        GdiplusShutdown(gdipToken);
        return 1;
    }

    /* GetDpiForWindow is Windows 10 1607+: look it up so older systems still start */
    typedef UINT (WINAPI *dpi_fn)(HWND);
    HMODULE u32 = GetModuleHandleW(L"user32.dll");
    dpi_fn getDpi = u32 ? (dpi_fn)(void *)GetProcAddress(u32, "GetDpiForWindow") : 0;
    UINT dpi = getDpi ? getDpi(wnd) : 0;
    if (dpi) dpiScale = (float)dpi / 96.0f;
    else {
        HDC sdc = GetDC(0);
        dpiScale = (float)GetDeviceCaps(sdc, LOGPIXELSX) / 96.0f;
        ReleaseDC(0, sdc);
    }

    rescan();
    syncToggles();
    fade = 0.0f;

    /* prepare the self-update paths and clean leftovers from a previous update */
    {
        wchar_t self[MAX_PATH], oldp[MAX_PATH + 16];
        DWORD n = GetModuleFileNameW(0, self, MAX_PATH);
        if (n && n < MAX_PATH) {
            _snwprintf(upd_new_path, MAX_PATH + 16, L"%ls.new", self);
            upd_new_path[MAX_PATH + 15] = 0;
            _snwprintf(oldp, MAX_PATH + 16, L"%ls.old", self);
            oldp[MAX_PATH + 15] = 0;
            DeleteFileW(oldp);
            DeleteFileW(upd_new_path);
        }
    }

    relayout();
    ShowWindow(wnd, SW_SHOW);
    ensureTimer();
    auto_refresh();
    start_update_check();

    MSG msg;
    while (GetMessageW(&msg, 0, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    clearCaches();
    if (gDib) {
        SelectObject(gMem, gOld);
        DeleteDC(gMem);
        DeleteObject(gDib);
        gDib = 0; gMem = 0;
    }
    for (int i = 0; i < 3; i++) { delete fmts[i]; delete fmtsRtl[i]; }
    delete uiFam;
    if (pfc) delete pfc;
    GdiplusShutdown(gdipToken);
    return 0;
}
