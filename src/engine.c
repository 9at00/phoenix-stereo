#include "engine.h"
#include <stdio.h>
#include <string.h>

typedef struct {
    uint32_t text_rva, text_off, text_len;
    uint32_t pdata_off, pdata_count;
} image;

static uint32_t rd32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
static uint16_t rd16(const uint8_t *p) { uint16_t v; memcpy(&v, p, 2); return v; }
static void wr32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); }

static int parse_pe(const uint8_t *d, size_t n, image *im)
{
    if (n < 0x400 || d[0] != 'M' || d[1] != 'Z') return 0;
    uint32_t pe = rd32(d + 0x3c);
    if (pe > 0x400 || (size_t)pe + 0x108 + 40 > n || memcmp(d + pe, "PE\0\0", 4)) return 0;
    if (rd16(d + pe + 4) != 0x8664 || rd16(d + pe + 24) != 0x20b) return 0;

    uint32_t exc_rva = rd32(d + pe + 24 + 112 + 3 * 8), exc_len = rd32(d + pe + 24 + 112 + 3 * 8 + 4);
    uint32_t sec = pe + 24 + rd16(d + pe + 20);
    int count = rd16(d + pe + 6);

    memset(im, 0, sizeof *im);
    for (int i = 0; i < count; i++, sec += 40) {
        if ((size_t)sec + 40 > n) return 0;
        uint32_t vsz = rd32(d + sec + 8), rva = rd32(d + sec + 12), rsz = rd32(d + sec + 16), off = rd32(d + sec + 20);
        if ((uint64_t)off + rsz > n) return 0;
        if (!memcmp(d + sec, ".text\0\0", 8)) {
            im->text_rva = rva; im->text_off = off; im->text_len = vsz < rsz ? vsz : rsz;
        }
        if (exc_rva >= rva && exc_rva - rva < rsz && exc_len <= rsz - (exc_rva - rva)) {
            im->pdata_off = off + (exc_rva - rva); im->pdata_count = exc_len / 12;
        }
    }
    return im->text_len && im->pdata_count;
}

#define MAX_SIG 64
typedef struct { uint8_t val[MAX_SIG], mask[MAX_SIG]; int len; } pattern;

static int nibble(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static pattern compile(const char *s)
{
    pattern p = {0};
    while (*s && p.len < MAX_SIG) {
        if (*s == ' ') { s++; continue; }
        int hi = nibble(s[0]), lo = nibble(s[1]);
        p.val[p.len]  = (uint8_t)((hi < 0 ? 0 : hi << 4) | (lo < 0 ? 0 : lo));
        p.mask[p.len] = (uint8_t)((hi < 0 ? 0 : 0xf0) | (lo < 0 ? 0 : 0x0f));
        p.len++;
        s += 2;
    }
    return p;
}

static int find(const uint8_t *d, uint32_t from, uint32_t to, const pattern *p, uint32_t *at)
{
    int hits = 0;
    if (to < from + (uint32_t)p->len) return 0;
    for (uint32_t i = from, end = to - p->len; i <= end; i++) {
        if ((d[i] & p->mask[0]) != p->val[0]) continue;
        int k = 1;
        while (k < p->len && (d[i + k] & p->mask[k]) == p->val[k]) k++;
        if (k < p->len) continue;
        if (!hits) *at = i;
        if (++hits == 2) break;
    }
    return hits;
}

enum {
    S_OPUS_CTL, S_CTOR_DTX, S_LIVE_DTX, S_FACTORY, S_MIC, S_DSP_CH, S_SRC_CH, S_CFG_EXPL, S_CFG_A, S_CFG_A2,
    S_CELT_COMB, S_CELT_CLIP,
    S_PRE_ECHO, S_KRISP_SIDE, S_CFG_B, S_CFG_AGC2, S_KRISP_NC, S_SIDECHAIN, S_DUCK_PREF, S_DUCK_CACHE,
    S_COUNT
};

static const struct { const char *name; int level; int skip; const char *sig, *alt; } SITES[S_COUNT] = {
    [S_OPUS_CTL]   = {"opus encoder control", 0, 0, "89542410 4c89442418 4c894c2420 53 56 57 4881ec???????? 488b05???????? 4833c4 48898424???????? 448b4170", 0},
    [S_CTOR_DTX]   = {"encoder dtx flag",     0, 0, "458a7e?? 488d4d?? 488d55?? 4589f8 e8", 0},
    [S_LIVE_DTX]   = {"live dtx flag",        0, 0, "89d3 4889ce 488d4c24?? 4889f2 4189d8 e8???????? 885e??", 0},
    [S_FACTORY]    = {"encoder channels",     0, 0, "440fb685???????? 488d4d?? 4489ca 4989c1 e8", 0},
    [S_MIC]        = {"microphone format",    0, 17, "c78?????????80bb0000 66c78?????????0100 c78?????????80bb0000 66c78?????????0200 48898?", 0},
    [S_DSP_CH]     = {"dsp channels",         0, 9, "4885c0 74?? 4839c7 48 0f42c7 4883f801 4883d000 4889c7 488d47f7", 0},
    [S_SRC_CH]     = {"source channels",      0, 0, "490f42c0 4883f801 4883d000 4989c0", 0},
    [S_CFG_EXPL]   = {"capture config 1",     0, 0, "4488766c 4180ff02 0f934670 0f93466e c6466f00", 0},
    [S_CFG_A]      = {"capture config 2",     0, 3, "c6466c01 c70600000000", 0},
    [S_CFG_A2]     = {"capture config 3",     0, 0, "c6466f00 66c746710000", 0},
    [S_CELT_COMB]  = {"celt prefilter",       0, 4, "837e1c05 0f8c????0000 85d2 0f85", 0},
    [S_CELT_CLIP]  = {"celt clipping",        0, 3, "c7431401000000 c7432cffffffff c7431c05000000", 0},
    [S_PRE_ECHO]   = {"echo canceller path",  1, 22, "4180bf??00000002 0f85????0000 4180bf??00000000 0f84????0000 488d8d", 0},
    [S_KRISP_SIDE] = {"krisp sidechain",      2, 0, "750f 48c70600000000 0f57c0 e9", 0},
    [S_CFG_B]      = {"capture config 4",     1, 0, "0fb68f??000000 884e70 0a8f??000000 884e6e 0fb68f??000000 884e77 80bf??00000000 74", 0},
    [S_CFG_AGC2]   = {"automatic gain",       1, 9, "0fb68f??000000 b202 80f902 74", 0},
    [S_KRISP_NC]   = {"krisp",                1, 7, "80b9??00000002 0f84????0000 4d89ce", 0},
    [S_SIDECHAIN]  = {"mixer sidechain",      2, 3, "4989c4 440fb6b5???????? 440fb6bd???????? f30f10b5",
                                                    "4989c7 0fb69d???????? 440fb6b5???????? f30f10b5"},
    [S_DUCK_PREF]  = {"windows ducking 1",    2, 0, "80f301 89da e8", 0},
    [S_DUCK_CACHE] = {"windows ducking 2",    2, 0, "448a4?02 4180f802 75", 0},
};

static const char *const LAYOUT[] = {
    "898b98000000 2bc1 894340",
    "89437c",
    "898b80000000",
    "898b84000000",
    "898b88000000",
    "c74314401f0000",
    "3dea030000 7e0e 3d18fcffff 7407 b8ffffffff eb53 89818c000000",
    "694374b0710b00",
    "f7ab94000000",
};
#define LAYOUT_MODE "c78398370000e9030000"

static const uint8_t HOOK[] = {
  0x83, 0x79, 0x74, 0x02, 0x0f, 0x85, 0xa4, 0x00, 0x00, 0x00, 0x81, 0xb9,
  0x94, 0x00, 0x00, 0x00, 0x80, 0xbb, 0x00, 0x00, 0x0f, 0x85, 0x94, 0x00,
  0x00, 0x00, 0x81, 0xfa, 0xa2, 0x0f, 0x00, 0x00, 0x74, 0x35, 0x81, 0xfa,
  0xaa, 0x0f, 0x00, 0x00, 0x74, 0x25, 0x81, 0xfa, 0xa6, 0x0f, 0x00, 0x00,
  0x74, 0x18, 0x81, 0xfa, 0xac, 0x0f, 0x00, 0x00, 0x74, 0x10, 0x81, 0xfa,
  0xae, 0x0f, 0x00, 0x00, 0x74, 0x08, 0x81, 0xfa, 0xb0, 0x0f, 0x00, 0x00,
  0x75, 0x64, 0x45, 0x31, 0xc0, 0xeb, 0x5f, 0x41, 0xb8, 0x0a, 0x00, 0x00,
  0x00, 0xeb, 0x57, 0xc7, 0x81, 0x98, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
  0x00, 0xc7, 0x41, 0x40, 0x01, 0x00, 0x00, 0x00, 0xc7, 0x41, 0x7c, 0x02,
  0x00, 0x00, 0x00, 0xc7, 0x81, 0x80, 0x00, 0x00, 0x00, 0xba, 0x0b, 0x00,
  0x00, 0xc7, 0x81, 0x84, 0x00, 0x00, 0x00, 0x51, 0x04, 0x00, 0x00, 0xc7,
  0x81, 0x88, 0x00, 0x00, 0x00, 0x51, 0x04, 0x00, 0x00, 0xc7, 0x41, 0x14,
  0x80, 0x3e, 0x00, 0x00, 0xc7, 0x81, 0x8c, 0x00, 0x00, 0x00, 0xea, 0x03,
  0x00, 0x00, 0xc7, 0x81, 0x98, 0x37, 0x00, 0x00, 0xea, 0x03, 0x00, 0x00,
  0x41, 0xb8, 0x44, 0x33, 0x22, 0x11, 0x89, 0x54, 0x24, 0x10, 0x4c, 0x89,
  0x44, 0x24, 0x18, 0xe9, 0x00, 0x00, 0x00, 0x00
};
#define HOOK_BITRATE (sizeof HOOK - 18)
#define HOOK_JUMP    (sizeof HOOK - 4)
#define HOOK_RESUME  9

static const uint8_t MAGIC[8] = {'Y','V','Q','+','F','Y','5',1};
#define BLOB_SIZE (sizeof HOOK + sizeof MAGIC + 5)

static uint32_t find_cave(const uint8_t *d, const image *im, uint32_t need)
{
    uint32_t end = im->text_off + im->text_len, run = 0;
    for (uint32_t i = im->text_off; i < end; i++) {
        run = d[i] == 0xcc ? run + 1 : 0;
        uint32_t start = (i + 1 - run + 15) & ~15u;
        if (run < need || start + need > i + 1) continue;
        uint32_t a = start - im->text_off + im->text_rva, b = a + need;
        int owned = 0;
        for (uint32_t k = 0; k < im->pdata_count && !owned; k++) {
            const uint8_t *f = d + im->pdata_off + k * 12;
            owned = rd32(f) < b && rd32(f + 4) > a;
        }
        if (!owned) return start;
        run = 0;
    }
    return 0;
}

static void fill(uint8_t *p, const uint8_t *src, int len, int total)
{
    memcpy(p, src, len);
    memset(p + len, 0x90, total - len);
}
#define SET(at, total, ...) do { const uint8_t b_[] = {__VA_ARGS__}; fill(d + (at), b_, sizeof b_, total); } while (0)

static void always_jump(uint8_t *p)
{
    uint32_t rel = rd32(p + 2);
    p[0] = 0xe9; wr32(p + 1, rel + 1); p[5] = 0x90;
}

static int64_t find_magic(const uint8_t *d, const image *im)
{
    uint32_t end = im->text_off + im->text_len - (uint32_t)sizeof MAGIC - 5;
    for (uint32_t i = im->text_off; i < end; i++)
        if (d[i] == 'Y' && !memcmp(d + i, MAGIC, sizeof MAGIC)) return i;
    return -1;
}

int engine_marker(const uint8_t *d, size_t n, engine_options *out)
{
    image im;
    if (!parse_pe(d, n, &im)) return 0;
    int64_t at = find_magic(d, &im);
    if (at < 0) return 0;
    if (out) { out->bitrate = (int)rd32(d + at + 8); out->raw = d[at + 12]; }
    return 1;
}

static engine_result fail(int code, const char *what)
{
    engine_result r = {code, "", 0, 0};
    snprintf(r.detail, sizeof r.detail, "%s", what);
    return r;
}

engine_result engine_patch(uint8_t *d, size_t n, engine_options opt)
{
    image im;
    uint32_t at[S_COUNT] = {0};

    if (!parse_pe(d, n, &im)) return fail(ENGINE_BAD_PE, "not a 64-bit dll");
    if (find_magic(d, &im) >= 0) return fail(ENGINE_ALREADY, "already patched");
    if (opt.bitrate < MIN_BITRATE) opt.bitrate = MIN_BITRATE;
    if (opt.bitrate > MAX_BITRATE) opt.bitrate = MAX_BITRATE;

    uint32_t end = im.text_off + im.text_len;
    int alt[S_COUNT] = {0};
    engine_result r = {ENGINE_OK, "", 0, 0};
    for (int s = 0; s < S_COUNT; s++) {
        if (SITES[s].level && !opt.raw) continue;
        pattern p = compile(SITES[s].sig);
        int hits = find(d, im.text_off, end, &p, &at[s]);
        if (!hits && SITES[s].alt) {
            p = compile(SITES[s].alt);
            hits = find(d, im.text_off, end, &p, &at[s]);
            alt[s] = 1;
        }
        if (hits == 1) {
            at[s] += SITES[s].skip;
            r.sites++;
        } else if (SITES[s].level == 2) {
            at[s] = 0;
            if (!r.skipped++) snprintf(r.detail, sizeof r.detail, "%s", SITES[s].name);
        } else {
            return fail(ENGINE_SIG, SITES[s].name);
        }
    }
    uint32_t ctl = at[S_OPUS_CTL], ctl_end = ctl + 0x800 < end ? ctl + 0x800 : end, tmp;
    for (size_t i = 0; i < sizeof LAYOUT / sizeof *LAYOUT; i++) {
        pattern p = compile(LAYOUT[i]);
        if (!find(d, ctl, ctl_end, &p, &tmp)) return fail(ENGINE_LAYOUT, "opus encoder layout");
    }
    pattern mode = compile(LAYOUT_MODE);
    if (ctl - im.text_off < 0x800 || !find(d, ctl - 0x800, ctl, &mode, &tmp)) return fail(ENGINE_LAYOUT, "opus encoder mode");
    uint32_t cave = find_cave(d, &im, BLOB_SIZE);
    if (!cave) return fail(ENGINE_NO_CAVE, "no room for the encoder hook");

    uint8_t *h = d + cave;
    memcpy(h, HOOK, sizeof HOOK);
    wr32(h + HOOK_BITRATE, (uint32_t)opt.bitrate);
    wr32(h + HOOK_JUMP, ctl + HOOK_RESUME - (cave + (uint32_t)sizeof HOOK));
    memcpy(h + sizeof HOOK, MAGIC, sizeof MAGIC);
    wr32(h + sizeof HOOK + 8, (uint32_t)opt.bitrate);
    h[sizeof HOOK + 12] = (uint8_t)!!opt.raw;

    SET(ctl, HOOK_RESUME, 0xe9, 0, 0, 0, 0);
    wr32(d + ctl + 1, cave - (ctl + 5));

    SET(at[S_CTOR_DTX], 4, 0x45,0x31,0xff);
    SET(at[S_LIVE_DTX], 2, 0x31,0xdb);
    SET(at[S_FACTORY], 8, 0x41,0xb8,0x01,0,0,0);
    d[at[S_MIC] + 0] = 2;
    SET(at[S_DSP_CH], 3, 0x89,0xf8);
    SET(at[S_SRC_CH], 4, 0x4c,0x89,0xc0);
    d[at[S_CFG_EXPL] + 19] = 1;
    d[at[S_CFG_A2] + 3] = 1;
    always_jump(d + at[S_CELT_COMB]);
    d[at[S_CELT_CLIP]] = 0;

    if (opt.raw) {
        always_jump(d + at[S_PRE_ECHO]);
        if (at[S_KRISP_SIDE]) SET(at[S_KRISP_SIDE], 2, 0x90);
        SET(at[S_CFG_EXPL], 16, 0xc6,0x46,0x6c,0, 0xc6,0x46,0x70,0, 0xc6,0x46,0x6e,0);
        d[at[S_CFG_A]] = 0;
        d[at[S_CFG_A2] + 8] = 0xff;
        uint8_t over = d[at[S_CFG_B] + 37];
        SET(at[S_CFG_B], 36, 0xc6,0x46,0x70,0, 0xc6,0x46,0x6e,0, 0xc6,0x46,0x77,0xff);
        d[at[S_CFG_B] + 36] = 0xeb;
        d[at[S_CFG_B] + 37] = over;
        SET(at[S_CFG_AGC2], 5, 0xeb, (uint8_t)(d[at[S_CFG_AGC2] + 4] + 3));
        always_jump(d + at[S_KRISP_NC]);
        if (at[S_SIDECHAIN]) {
            if (alt[S_SIDECHAIN]) SET(at[S_SIDECHAIN], 7, 0x31,0xdb);
            else                  SET(at[S_SIDECHAIN], 8, 0x45,0x31,0xf6);
        }
        if (at[S_DUCK_PREF]) SET(at[S_DUCK_PREF], 5, 0xba,0x01,0,0,0);
        if (at[S_DUCK_CACHE]) {
            uint8_t modrm = d[at[S_DUCK_CACHE] + 2], hop = d[at[S_DUCK_CACHE] + 9];
            SET(at[S_DUCK_CACHE], 10, 0xc6, modrm, 0x02, 0, 0x45,0x31,0xc0, 0xeb, (uint8_t)(hop + 1));
        }
    }
    return r;
}
