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

void engine_set_raw(engine_options *o, int raw)
{
    o->raw = raw != 0;
    o->aec = o->krisp = o->agc = o->duck = raw ? 0 : 1;
}

int engine_is_raw(const engine_options *o)
{
    return !(o->aec || o->krisp || o->agc || o->duck);
}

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

/*
 * The encoder hook is generated per patch from the chosen options. It runs in
 * front of opus_encoder_ctl(st=rcx, request=edx, value=r8):
 *
 *         cmp  dword [rcx+0x74], <channels>   ; only our voice encoder
 *         jne  out
 *         cmp  dword [rcx+0x94], 48000
 *         jne  out
 *         cmp  edx, <request> / jne next / mov r8d, <value> / jmp out   (per ctl)
 *         cmp  edx, OPUS_SET_BITRATE / jne out
 *         mov  dword [rcx+field], <value> ...                            (encoder state)
 *         mov  r8d, <bitrate>
 *   out:  mov  [rsp+0x10], edx              ; the 9 prologue bytes we replaced
 *         mov  [rsp+0x18], r8
 *         jmp  opus_encoder_ctl+9
 *
 * Current discord_media_core.dll builds have no single int3 gap big enough for
 * the whole hook, so it is built as small self-contained units that are spread
 * over several gaps and chained with jmp.
 */
#define HOOK_RESUME 9
#define HOOK_UNITS  48
#define UNIT_MAX    24
#define CAVE_MIN    32   /* biggest unit (19) + chaining jmp (5), rounded up */

#define CTL_SET_APPLICATION     4000
#define CTL_SET_BITRATE         4002
#define CTL_SET_MAX_BANDWIDTH   4004
#define CTL_SET_VBR             4006
#define CTL_SET_BANDWIDTH       4008
#define CTL_SET_COMPLEXITY      4010
#define CTL_SET_INBAND_FEC      4012
#define CTL_SET_PACKET_LOSS     4014
#define CTL_SET_DTX             4016
#define CTL_SET_VBR_CONSTRAINT  4020
#define CTL_SET_SIGNAL          4024
#define CTL_SET_LSB_DEPTH       4036
#define CTL_SET_PREDICTION_OFF  4042
#define OPUS_MODE_CELT_ONLY     1002

enum { FIX_NONE, FIX_OUT, FIX_RESUME };
typedef struct { uint8_t b[UNIT_MAX]; uint8_t n, fix_at, fix; } hook_unit;
typedef struct { hook_unit u[HOOK_UNITS]; int n, out; } hook_code;

static hook_unit *u_new(hook_code *h) { hook_unit *u = &h->u[h->n++]; memset(u, 0, sizeof *u); return u; }
static void u8(hook_unit *u, uint8_t v) { u->b[u->n++] = v; }
static void u32le(hook_unit *u, uint32_t v) { wr32(u->b + u->n, v); u->n += 4; }
static void u_rel(hook_unit *u, int kind) { u->fix = (uint8_t)kind; u->fix_at = u->n; u32le(u, 0); }
static void u_jne_out(hook_unit *u) { u8(u, 0x0f); u8(u, 0x85); u_rel(u, FIX_OUT); }
static void u_cmp_edx(hook_unit *u, uint32_t v) { u8(u, 0x81); u8(u, 0xfa); u32le(u, v); }
static void u_mov_r8d(hook_unit *u, uint32_t v) { u8(u, 0x41); u8(u, 0xb8); u32le(u, v); }

static void h_override(hook_code *h, uint32_t request, uint32_t value)
{
    hook_unit *u = u_new(h);
    u_cmp_edx(u, request);
    u8(u, 0x75); u8(u, 11);          /* jne over the next 11 bytes */
    u_mov_r8d(u, value);
    u8(u, 0xe9); u_rel(u, FIX_OUT);
}

static void h_field(hook_code *h, uint32_t off, uint32_t v)
{
    hook_unit *u = u_new(h);
    u8(u, 0xc7); u8(u, 0x81); u32le(u, off); u32le(u, v);
}

static int max_bw_code(int idx)
{
    /* OPUS_SET_MAX_BANDWIDTH has no "auto": auto means no cap */
    return idx == BW_AUTO_IDX ? OPUSCTL_BW_FULLBAND : engine_opt_bw_code(idx);
}

static void build_hook(hook_code *h, const engine_options *o)
{
    const uint32_t bw = (uint32_t)engine_opt_bw_code(o->bandwidth);
    const uint32_t mbw = (uint32_t)max_bw_code(o->max_bandwidth);
    const uint32_t sig = (uint32_t)engine_opt_sig_code(o->signal);
    const uint32_t app = (uint32_t)engine_opt_app_code(o->application);
    hook_unit *u;

    memset(h, 0, sizeof *h);
    u = u_new(h);
    u8(u, 0x83); u8(u, 0x79); u8(u, 0x74); u8(u, (uint8_t)o->channels);
    u_jne_out(u);
    u = u_new(h);
    u8(u, 0x81); u8(u, 0xb9); u32le(u, 0x94); u32le(u, 48000);
    u_jne_out(u);

    h_override(h, CTL_SET_COMPLEXITY, (uint32_t)o->complexity);
    h_override(h, CTL_SET_VBR, (uint32_t)o->vbr);
    h_override(h, CTL_SET_INBAND_FEC, (uint32_t)o->fec);
    h_override(h, CTL_SET_PACKET_LOSS, (uint32_t)o->packet_loss);
    if (!o->dtx) h_override(h, CTL_SET_DTX, 0);
    h_override(h, CTL_SET_VBR_CONSTRAINT, (uint32_t)o->vbr_constraint);
    h_override(h, CTL_SET_MAX_BANDWIDTH, mbw);
    h_override(h, CTL_SET_BANDWIDTH, bw);
    h_override(h, CTL_SET_SIGNAL, sig);
    h_override(h, CTL_SET_LSB_DEPTH, (uint32_t)o->lsb_depth);
    h_override(h, CTL_SET_PREDICTION_OFF, (uint32_t)o->prediction_disabled);
    h_override(h, CTL_SET_APPLICATION, app);

    /* on every bitrate change, pin the encoder state too */
    u = u_new(h);
    u_cmp_edx(u, CTL_SET_BITRATE);
    u_jne_out(u);
    h_field(h, 0x98, (uint32_t)o->vbr);              /* use_vbr */
    h_field(h, 0x40, (uint32_t)!o->vbr);             /* silk useCBR */
    h_field(h, 0x7c, (uint32_t)o->channels);         /* force_channels */
    h_field(h, 0x80, sig);                           /* signal_type */
    h_field(h, 0x84, bw);                            /* user_bandwidth */
    h_field(h, 0x88, mbw);                           /* max_bandwidth */
    h_field(h, 0x14, 16000);                         /* silk maxInternalSampleRate */
    h_field(h, 0x8c, OPUS_MODE_CELT_ONLY);           /* user_forced_mode */
    h_field(h, 0x3798, OPUS_MODE_CELT_ONLY);         /* mode */
    h_field(h, 0x9c, (uint32_t)o->vbr_constraint);   /* vbr_constraint */
    h_field(h, 0xc0, 0);                             /* fec_config */
    h_field(h, 0x30, (uint32_t)o->fec);              /* silk useInBandFEC */
    h_field(h, 0x28, (uint32_t)o->packet_loss);      /* silk packetLossPercentage */
    h_field(h, 0xac, (uint32_t)o->lsb_depth);        /* lsb_depth */
    h_field(h, 0x50, (uint32_t)o->prediction_disabled); /* silk reducedDependency */
    h_field(h, 0x70, app);                           /* application */
    h_field(h, 0xc8, app);
    u = u_new(h);
    u_mov_r8d(u, (uint32_t)o->bitrate);

    /* out: replay the replaced prologue and resume the original function */
    h->out = h->n;
    u = u_new(h);
    static const uint8_t PROLOGUE[HOOK_RESUME] = {0x89,0x54,0x24,0x10, 0x4c,0x89,0x44,0x24,0x18};
    memcpy(u->b, PROLOGUE, sizeof PROLOGUE);
    u->n = sizeof PROLOGUE;
    u8(u, 0xe9); u_rel(u, FIX_RESUME);
}

/* version 4: first marker written by a hook that actually applies the options */
static const uint8_t MAGIC[8] = {'Y','V','Q','+','F','Y','5',4};
#define MAGIC_LEN 8
#define MAGIC_VERSION_MAX 4
#define MARKER_DATA 40

/* where each option sits after MAGIC */
#define MK_BITRATE   8
#define MK_RAW      12
#define MK_CHANNELS 13
#define MK_COMPLEX  14
#define MK_DTX      15
#define MK_FRAME    16
#define MK_AEC      17
#define MK_KRISP    18
#define MK_AGC      19
#define MK_DUCK     20
#define MK_VBR      21
#define MK_VBRC     22
#define MK_FEC      23
#define MK_PACKET_LOSS 24
#define MK_BANDWIDTH 28
#define MK_MAX_BANDWIDTH 29
#define MK_SIGNAL   30
#define MK_LSB_DEPTH 31
#define MK_PRED     32
#define MK_APP      33

/* does any function in .pdata overlap [a, b) (RVAs)? the table is sorted by start */
static int owned(const uint8_t *d, const image *im, uint32_t a, uint32_t b)
{
    uint32_t lo = 0, hi = im->pdata_count;
    while (lo < hi) {   /* first entry that starts at or after b */
        uint32_t mid = lo + (hi - lo) / 2;
        if (rd32(d + im->pdata_off + mid * 12) < b) lo = mid + 1; else hi = mid;
    }
    for (uint32_t k = lo; k-- > 0;) {
        const uint8_t *f = d + im->pdata_off + k * 12;
        if (rd32(f + 4) > a) return 1;
        if (lo - k > 64) break;   /* entries do not overlap; a few steps back is plenty */
    }
    return 0;
}

/* next 16-aligned run of int3 padding at or after `from` that no function owns */
static uint32_t next_cave(const uint8_t *d, const image *im, uint32_t from, uint32_t min, uint32_t *cap)
{
    uint32_t end = im->text_off + im->text_len, i = from;
    while (i < end) {
        if (d[i] != 0xcc) { i++; continue; }
        uint32_t s = i;
        while (i < end && d[i] == 0xcc) i++;
        uint32_t start = (s + 15) & ~15u;
        if (start >= i || i - start < min) continue;
        uint32_t a = start - im->text_off + im->text_rva;
        if (owned(d, im, a, a + (i - start))) continue;
        *cap = i - start;
        return start;
    }
    return 0;
}

/* writes the hook units into int3 gaps; pos receives each unit's file offset */
static int place_hook(uint8_t *d, const image *im, const hook_code *h, uint32_t ctl, uint32_t *pos)
{
    uint32_t cap = 0, cur = next_cave(d, im, im->text_off, CAVE_MIN, &cap), left = cap;
    if (!cur) return 0;
    for (int i = 0; i < h->n; i++) {
        const hook_unit *u = &h->u[i];
        uint32_t need = u->n + (i + 1 < h->n ? 5u : 0u);   /* keep room to chain on */
        if (need > left) {
            uint32_t next = next_cave(d, im, cur + left, CAVE_MIN, &cap);
            if (!next) return 0;
            d[cur] = 0xe9;
            wr32(d + cur + 1, next - (cur + 5));
            cur = next;
            left = cap;
        }
        pos[i] = cur;
        memcpy(d + cur, u->b, u->n);
        cur += u->n;
        left -= u->n;
    }
    for (int i = 0; i < h->n; i++) {
        const hook_unit *u = &h->u[i];
        if (u->fix == FIX_NONE) continue;
        uint32_t at = pos[i] + u->fix_at, to = u->fix == FIX_OUT ? pos[h->out] : ctl + HOOK_RESUME;
        wr32(d + at, to - (at + 4));
    }
    return 1;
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
    uint32_t end = im->text_off + im->text_len - MAGIC_LEN - MARKER_DATA;
    for (uint32_t i = im->text_off; i < end; i++) {
        if (d[i] == 'Y' && !memcmp(d + i, MAGIC, MAGIC_LEN - 1) && (d[i + 7] <= MAGIC_VERSION_MAX)) return i;
    }
    return -1;
}

static void normalize_options(engine_options *o)
{
    if (o->bitrate < MIN_BITRATE) o->bitrate = MIN_BITRATE;
    if (o->bitrate > MAX_BITRATE) o->bitrate = MAX_BITRATE;
    if (o->channels != 1) o->channels = 2;
    if (o->complexity < 0) o->complexity = 0;
    if (o->complexity > 10) o->complexity = 10;
    o->dtx = !!o->dtx;
    o->frame_ms = FRAME_MS_FIXED;
    o->aec = !!o->aec;
    o->krisp = !!o->krisp;
    o->agc = !!o->agc;
    o->duck = !!o->duck;
    o->vbr = !!o->vbr;
    o->vbr_constraint = !!o->vbr_constraint;
    o->fec = !!o->fec;
    if (o->packet_loss < 0) o->packet_loss = 0;
    if (o->packet_loss > 100) o->packet_loss = 100;
    if (o->bandwidth < BW_AUTO_IDX || o->bandwidth > BW_FB_IDX) o->bandwidth = BW_FB_IDX;
    if (o->max_bandwidth < BW_AUTO_IDX || o->max_bandwidth > BW_FB_IDX) o->max_bandwidth = BW_FB_IDX;
    if (o->signal < SIG_AUTO_IDX || o->signal > SIG_MUSIC_IDX) o->signal = SIG_MUSIC_IDX;
    if (o->lsb_depth < LSB_DEPTH_MIN) o->lsb_depth = LSB_DEPTH_MIN;
    if (o->lsb_depth > LSB_DEPTH_MAX) o->lsb_depth = LSB_DEPTH_MAX;
    o->prediction_disabled = !!o->prediction_disabled;
    if (o->application < APP_VOIP_IDX || o->application > APP_LOWDELAY_IDX) o->application = APP_VOIP_IDX;
    o->raw = engine_is_raw(o);
}

int engine_opt_bw_code(int idx)
{
    switch (idx) {
    case BW_NARROW_IDX: return OPUSCTL_BW_NARROWBAND;
    case BW_MED_IDX:   return OPUSCTL_BW_MEDIUMBAND;
    case BW_WIDE_IDX:  return OPUSCTL_BW_WIDEBAND;
    case BW_SWB_IDX:   return OPUSCTL_BW_SUPERWIDEBAND;
    case BW_FB_IDX:    return OPUSCTL_BW_FULLBAND;
    default:           return OPUSCTL_AUTO;
    }
}

int engine_opt_sig_code(int idx)
{
    switch (idx) {
    case SIG_VOICE_IDX: return OPUSCTL_SIG_VOICE;
    case SIG_MUSIC_IDX: return OPUSCTL_SIG_MUSIC;
    default:           return OPUSCTL_AUTO;
    }
}

int engine_opt_app_code(int idx)
{
    switch (idx) {
    case APP_AUDIO_IDX:   return OPUSCTL_APP_AUDIO;
    case APP_LOWDELAY_IDX: return OPUSCTL_APP_LOWDELAY;
    default:             return OPUSCTL_APP_VOIP;
    }
}

int engine_marker(const uint8_t *d, size_t n, engine_options *out)
{
    image im;
    if (!parse_pe(d, n, &im)) return 0;
    int64_t at = find_magic(d, &im);
    if (at < 0) return 0;
    if (out) {
        const uint8_t *m = d + at;
        engine_options o = {0};
        o.bitrate = (int)rd32(m + MK_BITRATE);
        o.raw = m[MK_RAW] != 0;
        if (m[7] >= 2) {
            o.channels = m[MK_CHANNELS];
            o.complexity = m[MK_COMPLEX];
            o.dtx = m[MK_DTX];
            o.frame_ms = m[MK_FRAME];
            o.aec = m[MK_AEC];
            o.krisp = m[MK_KRISP];
            o.agc = m[MK_AGC];
            o.duck = m[MK_DUCK];
        } else {
            /* version 1 only stored bitrate + raw */
            o.channels = 2;
            o.complexity = DEFAULT_COMPLEXITY;
            o.dtx = 0;
            o.frame_ms = FRAME_MS_FIXED;
            o.aec = o.krisp = o.agc = o.duck = o.raw ? 0 : 1;
        }
        if (m[7] >= 3) {
            o.vbr = m[MK_VBR] != 0;
            o.vbr_constraint = m[MK_VBRC] != 0;
            o.fec = m[MK_FEC] != 0;
            o.packet_loss = (int)rd32(m + MK_PACKET_LOSS);
            o.bandwidth = m[MK_BANDWIDTH];
            o.max_bandwidth = m[MK_MAX_BANDWIDTH];
            o.signal = m[MK_SIGNAL];
            o.lsb_depth = m[MK_LSB_DEPTH];
            o.prediction_disabled = m[MK_PRED] != 0;
            o.application = m[MK_APP];
        }
        normalize_options(&o);
        *out = o;
    }
    return 1;
}

static engine_result fail(int code, const char *what)
{
    engine_result r = {code, "", 0, 0};
    snprintf(r.detail, sizeof r.detail, "%s", what);
    return r;
}

static int need_site(int s, const engine_options *o, int all_off)
{
    switch (s) {
    case S_PRE_ECHO:   return !o->aec;
    case S_KRISP_SIDE:
    case S_KRISP_NC:
    case S_SIDECHAIN:  return !o->krisp;
    case S_CFG_B:      return all_off;
    case S_CFG_AGC2:   return !o->agc;
    case S_DUCK_PREF:
    case S_DUCK_CACHE: return !o->duck;
    default:           return 1;
    }
}

engine_result engine_patch(uint8_t *d, size_t n, engine_options opt)
{
    image im;
    uint32_t at[S_COUNT] = {0};

    if (!parse_pe(d, n, &im)) return fail(ENGINE_BAD_PE, "not a 64-bit dll");
    if (find_magic(d, &im) >= 0) return fail(ENGINE_ALREADY, "already patched");
    normalize_options(&opt);
    const int all_off = engine_is_raw(&opt);

    uint32_t end = im.text_off + im.text_len;
    int alt[S_COUNT] = {0};
    engine_result r = {ENGINE_OK, "", 0, 0};
    for (int s = 0; s < S_COUNT; s++) {
        if (!need_site(s, &opt, all_off)) continue;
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
    hook_code hook;
    uint32_t pos[HOOK_UNITS], cap;
    build_hook(&hook, &opt);
    if (!place_hook(d, &im, &hook, ctl, pos)) return fail(ENGINE_NO_CAVE, "no room for the encoder hook");
    uint32_t mark = next_cave(d, &im, im.text_off, MAGIC_LEN + MARKER_DATA, &cap);
    if (!mark) return fail(ENGINE_NO_CAVE, "no room for the patch marker");

    uint8_t *m = d + mark;
    memcpy(m, MAGIC, MAGIC_LEN);
    wr32(m + MK_BITRATE, (uint32_t)opt.bitrate);
    m[MK_RAW]      = (uint8_t)opt.raw;
    m[MK_CHANNELS] = (uint8_t)opt.channels;
    m[MK_COMPLEX]  = (uint8_t)opt.complexity;
    m[MK_DTX]      = (uint8_t)opt.dtx;
    m[MK_FRAME]    = (uint8_t)opt.frame_ms;
    m[MK_AEC]      = (uint8_t)opt.aec;
    m[MK_KRISP]    = (uint8_t)opt.krisp;
    m[MK_AGC]      = (uint8_t)opt.agc;
    m[MK_DUCK]     = (uint8_t)opt.duck;
    m[MK_VBR]      = (uint8_t)opt.vbr;
    m[MK_VBRC]     = (uint8_t)opt.vbr_constraint;
    m[MK_FEC]      = (uint8_t)opt.fec;
    wr32(m + MK_PACKET_LOSS, (uint32_t)opt.packet_loss);
    m[MK_BANDWIDTH] = (uint8_t)opt.bandwidth;
    m[MK_MAX_BANDWIDTH] = (uint8_t)opt.max_bandwidth;
    m[MK_SIGNAL]   = (uint8_t)opt.signal;
    m[MK_LSB_DEPTH] = (uint8_t)opt.lsb_depth;
    m[MK_PRED]     = (uint8_t)opt.prediction_disabled;
    m[MK_APP]      = (uint8_t)opt.application;

    SET(ctl, HOOK_RESUME, 0xe9, 0, 0, 0, 0);
    wr32(d + ctl + 1, pos[0] - (ctl + 5));

    if (!opt.dtx) {
        SET(at[S_CTOR_DTX], 4, 0x45,0x31,0xff);
        SET(at[S_LIVE_DTX], 2, 0x31,0xdb);
    }

    /* force the capture/encoder pipeline to the requested channel count */
    if (opt.channels == 2) {
        d[at[S_MIC] + 0] = 2;
        SET(at[S_FACTORY], 8, 0x41,0xb8,0x01,0,0,0);
        SET(at[S_DSP_CH], 3, 0x89,0xf8);
        SET(at[S_SRC_CH], 4, 0x4c,0x89,0xc0);
        d[at[S_CFG_EXPL] + 19] = 1;
        d[at[S_CFG_A2] + 3] = 1;
    }
    always_jump(d + at[S_CELT_COMB]);
    d[at[S_CELT_CLIP]] = 0;

    /* per-stage voice processing toggles */
    if (!opt.aec) always_jump(d + at[S_PRE_ECHO]);
    if (!opt.krisp) {
        if (at[S_KRISP_SIDE]) SET(at[S_KRISP_SIDE], 2, 0x90);
        always_jump(d + at[S_KRISP_NC]);
        if (at[S_SIDECHAIN]) {
            if (alt[S_SIDECHAIN]) SET(at[S_SIDECHAIN], 7, 0x31,0xdb);
            else                  SET(at[S_SIDECHAIN], 8, 0x45,0x31,0xf6);
        }
    }
    if (!opt.agc)
        SET(at[S_CFG_AGC2], 5, 0xeb, (uint8_t)(d[at[S_CFG_AGC2] + 4] + 3));
    if (!opt.duck) {
        if (at[S_DUCK_PREF]) SET(at[S_DUCK_PREF], 5, 0xba,0x01,0,0,0);
        if (at[S_DUCK_CACHE]) {
            uint8_t modrm = d[at[S_DUCK_CACHE] + 2], hop = d[at[S_DUCK_CACHE] + 9];
            SET(at[S_DUCK_CACHE], 10, 0xc6, modrm, 0x02, 0, 0x45,0x31,0xc0, 0xeb, (uint8_t)(hop + 1));
        }
    }

    /* the old "raw audio" configuration bypass is kept for the all-off case */
    if (all_off) {
        SET(at[S_CFG_EXPL], 16, 0xc6,0x46,0x6c,0, 0xc6,0x46,0x70,0, 0xc6,0x46,0x6e,0);
        d[at[S_CFG_A]] = 0;
        d[at[S_CFG_A2] + 8] = 0xff;
        uint8_t over = d[at[S_CFG_B] + 37];
        SET(at[S_CFG_B], 36, 0xc6,0x46,0x70,0, 0xc6,0x46,0x6e,0, 0xc6,0x46,0x77,0xff);
        d[at[S_CFG_B] + 36] = 0xeb;
        d[at[S_CFG_B] + 37] = over;
    }
    return r;
}
