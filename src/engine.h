#ifndef ENGINE_H
#define ENGINE_H
#include <stdint.h>
#include <stddef.h>

#define DEFAULT_BITRATE 448000
#define MIN_BITRATE     64000
#define MAX_BITRATE     510000

enum { ENGINE_OK = 0, ENGINE_BAD_PE, ENGINE_SIG, ENGINE_LAYOUT, ENGINE_NO_CAVE, ENGINE_ALREADY };

typedef struct {
    int  code;
    char detail[96];
    int  sites;
    int  skipped;
} engine_result;

typedef struct {
    int bitrate;
    int raw;
} engine_options;

int engine_marker(const uint8_t *d, size_t n, engine_options *out);

engine_result engine_patch(uint8_t *d, size_t n, engine_options opt);

#endif
