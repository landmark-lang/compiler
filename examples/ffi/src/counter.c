#include "counter.h"
#include <stdlib.h>

void *counter_create(void) {
    return calloc(1, sizeof(uint64_t));
}

void counter_add(void *handle, const uint8_t *bytes, size_t length, uint8_t target) {
    uint64_t *count = handle;
    for (size_t i = 0; i < length; ++i)
        *count += bytes[i] == target;
}

void counter_read(void *handle, uint64_t *result) {
    *result = *(uint64_t *)handle;
}

void counter_destroy(void *handle) {
    free(handle);
}
