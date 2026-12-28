#pragma once

#include "array.h"
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>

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

static inline void __panicif(int condition, const char msg[], const char file[],
                             int line) {
  if (condition) {
    fprintf(stderr, "panic: %s\n  at %s:%d\n", msg, file, line);
    abort();
  }
}

#define panicif(Condition, Msg) __panicif(Condition, Msg, __FILE__, __LINE__)
