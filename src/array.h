#pragma once
#include <stdint.h>

#define Slice(Type)                                                            \
  struct {                                                                     \
    Type *buf;                                                                 \
    uint32_t len;                                                              \
  }

#define Buffer(Type, Len)                                                      \
  struct {                                                                     \
    Type buf[Len];                                                             \
    uint32_t len;                                                              \
  }

#define ArraySize(Array) sizeof(Array) / sizeof(Array[0])
#define ToSlice(Type, Array) ((Type){(Array).buf, (Array).len})
#define ToSliceN(Type, Array, N) ((Type){(Array).buf + N, (Array).len - N})
#define IsEmpty(ArrayPtr) ((!ArrayPtr) || (ArrayPtr)->len == 0)

// Borrowed/view over a char array
typedef Slice(const char) literal_t;
// Owned char array with its length
typedef Slice(char) string_t;
// Collection of non-owned char arrays
typedef Slice(literal_t) literals_t;

// Collection of non-owned char arrays
typedef Slice(string_t) strings_t;

typedef Slice(uint32_t) indices_t;
