#pragma once

#include "array.h"
#include <stdbool.h>
#include <stddef.h>

static inline bool streql(literal_t a, literal_t b) {
  if (a.len != b.len)
    return false;

  for (size_t i = 0; i < a.len; i++) {
    if (a.buf[i] != b.buf[i])
      return false;
  }

  return true;
}

#define min(A, B) (A < B ? A : B)
