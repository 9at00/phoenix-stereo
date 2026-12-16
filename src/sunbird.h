#ifndef SUNBIRD_H
#define SUNBIRD_H
#include <stddef.h>
#include <stdint.h>

typedef struct {
    uint32_t  version;
    uintptr_t context;
    void (*log)(uintptr_t context, uint32_t level, const uint8_t *text, size_t len);
} SunbirdApi;

typedef void (*sunbird_reply)(void *slot, const uint8_t *bytes, size_t len);
#endif
