#ifndef UPDATE_H
#define UPDATE_H
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/* GitHub repository that hosts the releases */
#define UPDATE_REPO_OWNER "9at00"
#define UPDATE_REPO_NAME  "phoenix-stereo"

enum {
    UPDATE_UP_TO_DATE = 0,
    UPDATE_AVAILABLE = 1,
    UPDATE_ERR_NET = -1,       /* network / HTTP failure */
    UPDATE_ERR_PARSE = -2,     /* unexpected API response */
    UPDATE_ERR_MANIFEST = -3,  /* release is missing its manifest / exe */
    UPDATE_ERR_AUTH = -4,      /* HTTP 401/403/404 (no release, or rate limited) */
    UPDATE_ERR_WRITE = -5,     /* cannot write the downloaded file */
    UPDATE_ERR_HASH = -6       /* downloaded file failed verification */
};

typedef struct {
    char      version[32];   /* normalized "1.2.3" */
    char      tag[64];       /* release tag, e.g. "v1.2.3" */
    char      exe_url[1024]; /* API asset URL of phoenix-stereo.exe */
    long long exe_size;      /* bytes */
    char      sha256[65];    /* lowercase hex */
} update_info;

typedef void (*update_progress_fn)(long long got, long long total);

int update_parse_version(const char *s, int v[3]);
int update_version_cmp(const int a[3], const int b[3]);

/* Blocking. Safe to call from a worker thread. */
int update_check(update_info *out, char *err, size_t errcap);

/* Blocking. Writes and verifies the exe at dst_path; cb receives progress. */
int update_download(const update_info *info, const wchar_t *dst_path,
                    update_progress_fn cb, char *err, size_t errcap);

#ifdef __cplusplus
}
#endif

#endif
