#include "hashset.h"
#include "utils.h"
#include <assert.h>
#include <src/array.h>
#include <src/log.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline uint32_t hash(literal_t key, uint32_t len) {
  uint32_t hash = 2166136261U;
  const uint32_t prime = 16777619U;

  for (uint32_t i = 0; i < key.len; i++) {
    hash ^= (uint32_t)(unsigned char)key.buf[i];
    hash *= (uint32_t)(hash * prime);
  }

  return hash % len;
}

static inline result_t find(const set_t *self, literal_t key,
                            uint32_t *result) {
  assert(self && "set cannot be null");
  const uint32_t index = hash(key, self->cap);

  for (uint32_t i = 0; i < self->cap; i++) {
    uint32_t probed_idx = (index + i) % self->cap;
    const literal_t probed_key = self->buf[probed_idx];

    if (probed_key.len == 0) {
      return ERR_SET_NOT_FOUND;
    }

    if (streql(probed_key, key)) {
      *result = probed_idx;
      return OK;
    }
  }

  return ERR_SET_NOT_FOUND;
}

static result_t grow(set_t *self) {
  panicif(self->cap >= (UINT32_MAX / 2), "out of bounds");

  const uint32_t new_cap = self->cap * 2;
  literal_t *new_buf = calloc(new_cap, sizeof(literal_t));
  if (!new_buf) {
    return ERR_SET;
  }

  for (size_t i = 0; i < self->cap; i++) {
    const literal_t key = self->buf[i];
    if (key.len == 0)
      continue;

    size_t index = hash(key, new_cap);
    while (new_buf[index].len > 0) {
      index = (index + 1) % new_cap;
    }

    new_buf[index] = key;
  }

  free(self->buf);
  self->buf = new_buf;
  self->cap = new_cap;
  return OK;
}

result_t set_init(set_t *self, uint32_t size) {
  assert(size != 0 && "size cannot be null");
  assert(self && "set cannot be null");

  self->buf = calloc(size, sizeof(literal_t));
  if (!self->buf) {
    return ERR_SET;
  }

  self->cap = size;
  self->len = 0;
  return OK;
}

result_t set_add(set_t *self, literal_t key) {
  assert(self && "set cannot be null");

  size_t index = hash(key, self->cap);
  literal_t old_key = self->buf[index];

  if (old_key.len > 0 && streql(key, old_key))
    return OK;

  if (old_key.len > 0) {
    for (size_t i = 0; i < self->cap; i++) {
      size_t probed_idx = (index + i) % self->cap;
      const literal_t probed_key = self->buf[probed_idx];

      if (probed_key.len == 0) {
        index = probed_idx;
        goto set;
      }

      if (streql(probed_key, key)) {
        return OK;
      }
    }
  }

set:
  if ((float)self->len >= (float)self->cap * 0.75) {
    result_t res = grow(self);
    if (res != OK)
      return res;
    return set_add(self, key);
  }

  self->buf[index].buf = key.buf;
  self->buf[index].len = key.len;
  self->len++;
  return OK;
}

bool set_has(const set_t *self, literal_t key) {
  assert(self && "set cannot be null");
  uint32_t index;
  return find(self, key, &index) == OK;
}

void set_deinit(set_t *self) {
  if (!self)
    return;

  free(self->buf);
  self->buf = NULL;
  self->cap = 0;
  self->len = 0;
}
