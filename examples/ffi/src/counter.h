#pragma once
#include <stddef.h>
#include <stdint.h>

// The caller owns the returned handle. A null handle indicates failure.
void *counter_create(void);
// Count occurrences in a length-delimited buffer, including embedded zeros.
// The buffer is borrowed only for this call.
void counter_add(void *handle, const uint8_t *bytes, size_t length, uint8_t target);
// Copy the count into caller-owned writable storage.
void counter_read(void *handle, uint64_t *result);
// Release the handle exactly once after the last use.
void counter_destroy(void *handle);
