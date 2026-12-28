/* Private ABI for a static Linux AArch64 image. No hosted runtime headers.
 * Trap exit 101 is distinct from a successful main returning normally. */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

static _Noreturn void lm_exit(int status) {
  register long code __asm__("x0") = status;
  register long syscall_number __asm__("x8") = 93;
  __asm__ volatile("svc #0" : : "r"(code), "r"(syscall_number) : "memory");
  __builtin_unreachable();
}
static _Noreturn void lm_fail(const char *reason) {
  (void)reason;
  lm_exit(101);
}

/* Large by-value records and zero initialization can lower to these
 * routines even with builtins disabled. Volatile stores prevent recursion. */
void *memcpy(void *dst, const void *src, size_t n) {
  volatile unsigned char *out = dst;
  const unsigned char *in = src;
  for (size_t i = 0; i < n; ++i)
    out[i] = in[i];
  return dst;
}
void *memset(void *dst, int value, size_t n) {
  volatile unsigned char *out = dst;
  for (size_t i = 0; i < n; ++i)
    out[i] = (unsigned char)value;
  return dst;
}

/* Literal text lives in the image. No mutating text operations are exposed. */
typedef struct {
  size_t capacity, length;
  const uint8_t *data;
} lmk_String;
static lmk_String lm_text(const char *text, size_t length) {
  return (lmk_String){length + 1, length, (const uint8_t *)text};
}
static _Noreturn void lm_panic(lmk_String message) {
  (void)message;
  lm_exit(101);
}
static bool lm_equal(lmk_String a, lmk_String b) {
  if (a.length != b.length)
    return false;
  for (size_t i = 0; i < a.length; ++i)
    if (a.data[i] != b.data[i])
      return false;
  return true;
}

/* Each accepted array literal has one statically typed backing store.
 * The standard Slice implementation shares the normal descriptor layout. */
typedef struct {
  void *data;
  size_t length, width;
} lmk_Array;
static int64_t lm_count(const lmk_Array *a) { return (int64_t)a->length; }
static void *lm_at(lmk_Array a, int64_t index, size_t width) {
  if (index < 0 || (uint64_t)index >= a.length || width != a.width)
    lm_fail("Array index out of bounds");
  return (uint8_t *)a.data + (size_t)index * width;
}
