#include "app.h"
#include "update.h"
#include <winhttp.h>
#include <bcrypt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <stdarg.h>

#pragma comment(lib, "winhttp.lib")
#pragma comment(lib, "bcrypt.lib")

typedef struct {
    HINTERNET ses, con, req;
    DWORD     status;
} http_conn;

static void seterr(char *err, size_t cap, const char *fmt, ...)
{
    if (!err || !cap) return;
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, cap, fmt, ap);
    va_end(ap);
}

int update_parse_version(const char *s, int v[3])
{
    v[0] = v[1] = v[2] = 0;
    if (!s) return 0;
    while (*s == ' ' || *s == '\t') s++;
    if (*s == 'v' || *s == 'V') s++;
    int n = sscanf(s, "%d.%d.%d", &v[0], &v[1], &v[2]);
    if (n < 2) return 0;
    if (v[0] < 0 || v[1] < 0 || v[2] < 0) return 0;
    return 1;
}

int update_version_cmp(const int a[3], const int b[3])
{
    for (int i = 0; i < 3; i++) {
        if (a[i] != b[i]) return a[i] < b[i] ? -1 : 1;
    }
    return 0;
}

/* ---------- small JSON helpers ---------- */

static const char *j_ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r') p++;
    return p;
}

static const char *j_str_end(const char *p)
{
    if (*p != '"') return 0;
    p++;
    while (*p) {
        if (*p == '\\') {
            if (!p[1]) return 0;
            p += 2;
        } else if (*p == '"') {
            return p + 1;
        } else {
            p++;
        }
    }
    return 0;
}

static const char *j_skip(const char *p)
{
    p = j_ws(p);
    if (*p == '"') return j_str_end(p);
    if (*p == '{' || *p == '[') {
        const char *open = p;
        char oc = *p, cc = oc == '{' ? '}' : ']';
        int depth = 0;
        while (*p) {
            if (*p == '"') {
                p = j_str_end(p);
                if (!p) return 0;
                continue;
            }
            if (*p == oc) depth++;
            else if (*p == cc) {
                depth--;
                if (!depth) return p + 1;
            }
            p++;
        }
        (void)open;
        return 0;
    }
    while (*p && *p != ',' && *p != '}' && *p != ']' && *p != ' ' && *p != '\t' && *p != '\r' && *p != '\n') p++;
    return p;
}

static int j_parse_str(const char **pp, char *out, size_t cap)
{
    const char *p = j_ws(*pp);
    if (*p != '"') return 0;
    p++;
    size_t k = 0;
    while (*p && *p != '"') {
        char c = *p++;
        if (c == '\\' && *p) {
            char e = *p++;
            switch (e) {
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            default:  c = e; break;
            }
        }
        if (out && k + 1 < cap) out[k++] = c;
    }
    if (*p != '"') return 0;
    p++;
    if (out && cap) out[k] = 0;
    *pp = p;
    return 1;
}

/* find "key" : value inside a NUL-terminated JSON fragment, return the value pointer */
static const char *j_find(const char *obj, const char *key)
{
    if (!obj) return 0;
    char pat[64];
    if (snprintf(pat, sizeof pat, "\"%s\"", key) >= (int)sizeof pat) return 0;
    const char *p = obj;
    while ((p = strstr(p, pat))) {
        const char *q = j_ws(p + strlen(pat));
        if (*q == ':') return j_ws(q + 1);
        p += strlen(pat);
    }
    return 0;
}

static int j_get_str(const char *obj, const char *key, char *out, size_t cap)
{
    const char *v = j_find(obj, key);
    if (!v) return 0;
    const char *p = v;
    return j_parse_str(&p, out, cap);
}

static int j_get_ll(const char *obj, const char *key, long long *out)
{
    const char *v = j_find(obj, key);
    if (!v) return 0;
    if (*v != '-' && (*v < '0' || *v > '9')) return 0;
    char *end = 0;
    long long n = _strtoi64(v, &end, 10);
    if (end == v) return 0;
    *out = n;
    return 1;
}

/* ---------- HTTP over WinHTTP ---------- */

static void http_close(http_conn *h)
{
    if (h->req) WinHttpCloseHandle(h->req);
    if (h->con) WinHttpCloseHandle(h->con);
    if (h->ses) WinHttpCloseHandle(h->ses);
    memset(h, 0, sizeof *h);
}

static int classify_status(DWORD status, char *err, size_t errcap)
{
    if (status == 404 || status == 401 || status == 403) {
        seterr(err, errcap, "no release found or GitHub refused the request (HTTP %lu)", status);
        return UPDATE_ERR_AUTH;
    }
    seterr(err, errcap, "server returned HTTP %lu", status);
    return UPDATE_ERR_NET;
}

static int http_open(const wchar_t *url, const wchar_t *accept, int allow_404, http_conn *h, char *err, size_t errcap)
{
    memset(h, 0, sizeof *h);
    URL_COMPONENTS uc;
    memset(&uc, 0, sizeof uc);
    uc.dwStructSize = sizeof uc;
    wchar_t host[256] = {0}, path[2048] = {0}, extra[1024] = {0}, target[3072];
    uc.lpszHostName = host;     uc.dwHostNameLength = 255;
    uc.lpszUrlPath = path;      uc.dwUrlPathLength = 2047;
    uc.lpszExtraInfo = extra;   uc.dwExtraInfoLength = 1023;
    if (!WinHttpCrackUrl(url, 0, 0, &uc)) {
        seterr(err, errcap, "invalid URL");
        return UPDATE_ERR_NET;
    }
    _snwprintf(target, 3072, L"%ls%ls", path, extra);
    target[3071] = 0;

    wchar_t ua[64];
    _snwprintf(ua, 64, L"phoenix-stereo/%hs", APP_VERSION);
    ua[63] = 0;

    h->ses = WinHttpOpen(ua, WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!h->ses) {
        seterr(err, errcap, "cannot start HTTP session (%lu)", GetLastError());
        return UPDATE_ERR_NET;
    }
    WinHttpSetTimeouts(h->ses, 8000, 8000, 12000, 20000);

    h->con = WinHttpConnect(h->ses, host, uc.nPort, 0);
    if (!h->con) {
        seterr(err, errcap, "cannot connect to %ls (%lu)", host, GetLastError());
        http_close(h);
        return UPDATE_ERR_NET;
    }

    DWORD flags = uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
    h->req = WinHttpOpenRequest(h->con, L"GET", target, 0, WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
    if (!h->req) {
        seterr(err, errcap, "cannot create HTTP request (%lu)", GetLastError());
        http_close(h);
        return UPDATE_ERR_NET;
    }

    wchar_t headers[1024];
    _snwprintf(headers, 1024, L"User-Agent: %ls\r\nAccept: %ls\r\nX-GitHub-Api-Version: 2022-11-28\r\n",
               ua, accept);
    headers[1023] = 0;

    if (!WinHttpSendRequest(h->req, headers, (DWORD)-1L, WINHTTP_NO_REQUEST_DATA, 0, 0, 0) ||
        !WinHttpReceiveResponse(h->req, 0)) {
        seterr(err, errcap, "request failed (%lu)", GetLastError());
        http_close(h);
        return UPDATE_ERR_NET;
    }

    DWORD st = 0, stsz = sizeof st;
    if (!WinHttpQueryHeaders(h->req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             WINHTTP_HEADER_NAME_BY_INDEX, &st, &stsz, WINHTTP_NO_HEADER_INDEX)) {
        seterr(err, errcap, "cannot read HTTP status (%lu)", GetLastError());
        http_close(h);
        return UPDATE_ERR_NET;
    }
    h->status = st;
    if (st != 200 && !(allow_404 && st == 404)) {
        int rc = classify_status(st, err, errcap);
        http_close(h);
        return rc;
    }
    return 0;
}

static int http_read_all(http_conn *h, char **out, size_t *outlen, char *err, size_t errcap)
{
    size_t len = 0, cap = 0;
    char *buf = 0;
    for (;;) {
        DWORD got = 0;
        char tmp[8192];
        if (!WinHttpReadData(h->req, tmp, sizeof tmp, &got)) {
            seterr(err, errcap, "connection lost while reading response (%lu)", GetLastError());
            free(buf);
            return UPDATE_ERR_NET;
        }
        if (!got) break;
        if (len + got > 4u * 1024 * 1024) {
            seterr(err, errcap, "server response is too large");
            free(buf);
            return UPDATE_ERR_PARSE;
        }
        if (len + got + 1 > cap) {
            size_t ncap = cap ? cap : 16384;
            while (ncap < len + got + 1) ncap *= 2;
            char *nb = realloc(buf, ncap);
            if (!nb) {
                seterr(err, errcap, "out of memory");
                free(buf);
                return UPDATE_ERR_PARSE;
            }
            buf = nb;
            cap = ncap;
        }
        memcpy(buf + len, tmp, got);
        len += got;
    }
    if (!buf) {
        buf = malloc(1);
        if (!buf) return UPDATE_ERR_PARSE;
    }
    buf[len] = 0;
    *out = buf;
    *outlen = len;
    return 0;
}

static int http_get_text(const wchar_t *url, const wchar_t *accept, char **out, size_t *outlen,
                         char *err, size_t errcap, DWORD *status)
{
    *out = 0;
    *outlen = 0;
    http_conn h;
    int rc = http_open(url, accept, 0, &h, err, errcap);
    if (rc) return rc;
    if (status) *status = h.status;
    if (h.status != 200) {
        rc = classify_status(h.status, err, errcap);
        http_close(&h);
        return rc;
    }
    rc = http_read_all(&h, out, outlen, err, errcap);
    http_close(&h);
    return rc;
}

static int to_wide(const char *s, wchar_t *out, int cap)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, out, cap);
    return n > 0;
}

static void api_base(wchar_t *out, int cap)
{
    wchar_t env[512];
    DWORD n = GetEnvironmentVariableW(L"PHOENIX_UPDATE_API", env, 512);
    if (n && n < 512) {
        while (n > 0 && (env[n - 1] == L'/' || env[n - 1] == L'\\')) env[--n] = 0;
        if (n) {
            _snwprintf(out, cap, L"%ls", env);
            out[cap - 1] = 0;
            return;
        }
    }
    _snwprintf(out, cap, L"https://api.github.com");
    out[cap - 1] = 0;
}

/* ---------- release parsing ---------- */

typedef struct {
    char      name[64];
    char      url[1024];
    long long size;
} release_asset;

static int parse_release(const char *json, char *tag, size_t tagcap, release_asset *assets, int max, int *count)
{
    *count = 0;
    tag[0] = 0;
    if (!j_get_str(json, "tag_name", tag, tagcap)) return 0;

    const char *a = j_find(json, "assets");
    if (!a || *a != '[') return 0;
    const char *p = a + 1;
    for (;;) {
        p = j_ws(p);
        if (!*p || *p == ']') break;
        if (*p != '{') return 0;
        const char *end = j_skip(p);
        if (!end) return 0;
        size_t n = (size_t)(end - p);
        char *obj = malloc(n + 1);
        if (!obj) return 0;
        memcpy(obj, p, n);
        obj[n] = 0;
        release_asset ra;
        memset(&ra, 0, sizeof ra);
        if (j_get_str(obj, "name", ra.name, sizeof ra.name) &&
            j_get_str(obj, "url", ra.url, sizeof ra.url)) {
            long long sz = 0;
            if (j_get_ll(obj, "size", &sz) && sz > 0) ra.size = sz;
            if (*count < max) assets[(*count)++] = ra;
        }
        free(obj);
        p = j_ws(end);
        if (*p == ',') { p++; continue; }
        if (*p == ']') break;
        return 0;
    }
    return 1;
}

static int hex64_ok(const char *s)
{
    if (strlen(s) != 64) return 0;
    for (int i = 0; i < 64; i++) {
        char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F'))) return 0;
    }
    return 1;
}

int update_check(update_info *out, char *err, size_t errcap)
{
    if (err && errcap) err[0] = 0;
    memset(out, 0, sizeof *out);

    wchar_t base[512], url[1024];
    api_base(base, 512);
    _snwprintf(url, 1024, L"%ls/repos/%hs/%hs/releases/latest", base, UPDATE_REPO_OWNER, UPDATE_REPO_NAME);
    url[1023] = 0;

    char *body = 0;
    size_t blen = 0;
    DWORD status = 0;
    int rc = http_get_text(url, L"application/vnd.github+json", &body, &blen, err, errcap, &status);
    if (rc) return rc;

    char tag[64];
    release_asset assets[32];
    int na = 0;
    int ok = parse_release(body, tag, sizeof tag, assets, 32, &na);
    free(body);
    if (!ok) {
        seterr(err, errcap, "unexpected response from GitHub");
        return UPDATE_ERR_PARSE;
    }

    int lv[3], cv[3] = {VER_MAJOR, VER_MINOR, VER_PATCH};
    if (!update_parse_version(tag, lv)) {
        seterr(err, errcap, "release tag '%s' is not a version", tag);
        return UPDATE_ERR_PARSE;
    }
    snprintf(out->tag, sizeof out->tag, "%s", tag);
    snprintf(out->version, sizeof out->version, "%d.%d.%d", lv[0], lv[1], lv[2]);
    if (update_version_cmp(lv, cv) <= 0) return UPDATE_UP_TO_DATE;

    const release_asset *man = 0, *exe = 0;
    for (int i = 0; i < na; i++) {
        if (!strcmp(assets[i].name, "latest.json")) man = &assets[i];
        else if (!strcmp(assets[i].name, "phoenix-stereo.exe")) exe = &assets[i];
    }
    if (!man || !exe) {
        seterr(err, errcap, "release %s is missing %s", tag, !man ? "latest.json" : "phoenix-stereo.exe");
        return UPDATE_ERR_MANIFEST;
    }

    wchar_t murl[1024];
    if (!to_wide(man->url, murl, 1024)) {
        seterr(err, errcap, "bad manifest URL");
        return UPDATE_ERR_PARSE;
    }
    char *mb = 0;
    size_t mlen = 0;
    rc = http_get_text(murl, L"application/octet-stream", &mb, &mlen, err, errcap, &status);
    if (rc) return rc;

    char sha[80] = {0}, mver[32] = {0};
    long long msize = 0;
    int got_sha = j_get_str(mb, "sha256", sha, sizeof sha);
    int got_ver = j_get_str(mb, "version", mver, sizeof mver);
    int got_size = j_get_ll(mb, "size", &msize);
    free(mb);

    if (!got_sha || !hex64_ok(sha)) {
        seterr(err, errcap, "release manifest has no valid sha256");
        return UPDATE_ERR_MANIFEST;
    }
    if (got_ver) {
        int mv[3];
        if (!update_parse_version(mver, mv) || update_version_cmp(mv, lv) != 0) {
            seterr(err, errcap, "release manifest version does not match tag %s", tag);
            return UPDATE_ERR_MANIFEST;
        }
    }
    if (!got_size || msize <= 0) msize = exe->size;
    if (msize <= 0) {
        seterr(err, errcap, "release manifest has no file size");
        return UPDATE_ERR_MANIFEST;
    }
    if (exe->size > 0 && exe->size != msize) {
        seterr(err, errcap, "update asset size does not match manifest");
        return UPDATE_ERR_MANIFEST;
    }
    if (strlen(exe->url) >= sizeof out->exe_url) {
        seterr(err, errcap, "asset URL is too long");
        return UPDATE_ERR_MANIFEST;
    }
    snprintf(out->exe_url, sizeof out->exe_url, "%s", exe->url);
    out->exe_size = msize;
    for (int i = 0; i < 64; i++) out->sha256[i] = (char)(sha[i] >= 'A' && sha[i] <= 'F' ? sha[i] - 'A' + 'a' : sha[i]);
    out->sha256[64] = 0;
    return UPDATE_AVAILABLE;
}

/* ---------- SHA-256 + download ---------- */

static int sha256_file(const wchar_t *path, char out[65], char *err, size_t errcap)
{
    BCRYPT_ALG_HANDLE alg = 0;
    BCRYPT_HASH_HANDLE hash = 0;
    PUCHAR obj = 0;
    DWORD objLen = 0, cb = 0;
    HANDLE f = INVALID_HANDLE_VALUE;
    int ok = 0;

    if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_SHA256_ALGORITHM, 0, 0) < 0) goto done;
    if (BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH, (PUCHAR)&objLen, sizeof objLen, &cb, 0) < 0) goto done;
    obj = malloc(objLen);
    if (!obj || BCryptCreateHash(alg, &hash, obj, objLen, 0, 0, 0) < 0) goto done;
    f = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (f == INVALID_HANDLE_VALUE) goto done;
    for (;;) {
        BYTE buf[65536];
        DWORD got = 0;
        if (!ReadFile(f, buf, sizeof buf, &got, 0)) goto done;
        if (!got) break;
        if (BCryptHashData(hash, buf, got, 0) < 0) goto done;
    }
    BYTE digest[32];
    if (BCryptFinishHash(hash, digest, sizeof digest, 0) < 0) goto done;
    static const char HEX[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) {
        out[i * 2] = HEX[digest[i] >> 4];
        out[i * 2 + 1] = HEX[digest[i] & 15];
    }
    out[64] = 0;
    ok = 1;

done:
    if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
    if (hash) BCryptDestroyHash(hash);
    if (obj) free(obj);
    if (alg) BCryptCloseAlgorithmProvider(alg, 0);
    if (!ok) seterr(err, errcap, "cannot hash the update file");
    return ok;
}

int update_download(const update_info *info, const wchar_t *dst_path, update_progress_fn cb, char *err, size_t errcap)
{
    if (err && errcap) err[0] = 0;
    wchar_t part[MAX_PATH + 16];
    _snwprintf(part, MAX_PATH + 16, L"%ls.part", dst_path);
    part[MAX_PATH + 15] = 0;

    HANDLE f = CreateFileW(part, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (f == INVALID_HANDLE_VALUE) {
        seterr(err, errcap, "cannot write the update here (%lu) - move the app to a writable folder", GetLastError());
        return UPDATE_ERR_WRITE;
    }

    wchar_t url[1024];
    if (!to_wide(info->exe_url, url, 1024)) {
        CloseHandle(f); DeleteFileW(part);
        seterr(err, errcap, "bad download URL");
        return UPDATE_ERR_PARSE;
    }

    http_conn h;
    int rc = http_open(url, L"application/octet-stream", 0, &h, err, errcap);
    if (rc) {
        CloseHandle(f); DeleteFileW(part);
        return rc;
    }
    if (h.status != 200) {
        rc = classify_status(h.status, err, errcap);
        http_close(&h); CloseHandle(f); DeleteFileW(part);
        return rc;
    }

    long long total = info->exe_size > 0 ? info->exe_size : 0;
    long long got_total = 0;
    int last_pct = -1;
    DWORD last_tick = GetTickCount();
    if (cb) cb(0, total);

    for (;;) {
        BYTE buf[65536];
        DWORD got = 0;
        if (!WinHttpReadData(h.req, buf, sizeof buf, &got)) {
            seterr(err, errcap, "download interrupted (%lu)", GetLastError());
            rc = UPDATE_ERR_NET;
            break;
        }
        if (!got) break;
        DWORD wrote = 0;
        if (!WriteFile(f, buf, got, &wrote, 0) || wrote != got) {
            seterr(err, errcap, "cannot save the update file (%lu)", GetLastError());
            rc = UPDATE_ERR_WRITE;
            break;
        }
        got_total += got;
        if (total > 0 && got_total > total) {
            seterr(err, errcap, "server sent more data than expected");
            rc = UPDATE_ERR_NET;
            break;
        }
        if (cb) {
            DWORD now = GetTickCount();
            int pct = total > 0 ? (int)(got_total * 100 / total) : -1;
            if (pct != last_pct || now - last_tick >= 250) {
                last_pct = pct;
                last_tick = now;
                cb(got_total, total);
            }
        }
    }
    http_close(&h);
    FlushFileBuffers(f);
    CloseHandle(f);

    if (!rc && total > 0 && got_total != total) {
        seterr(err, errcap, "download incomplete (%lld of %lld bytes)", got_total, total);
        rc = UPDATE_ERR_NET;
    }
    if (!rc) {
        char hash[65];
        if (!sha256_file(part, hash, err, errcap)) rc = UPDATE_ERR_WRITE;
        else if (_stricmp(hash, info->sha256) != 0) {
            seterr(err, errcap, "update checksum mismatch");
            rc = UPDATE_ERR_HASH;
        }
    }
    if (!rc) {
        if (!MoveFileExW(part, dst_path, MOVEFILE_REPLACE_EXISTING)) {
            seterr(err, errcap, "cannot finalize the update file (%lu)", GetLastError());
            rc = UPDATE_ERR_WRITE;
        }
    }
    if (rc) DeleteFileW(part);
    else if (cb) cb(got_total, total > 0 ? total : got_total);
    return rc;
}
