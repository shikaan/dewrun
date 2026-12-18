#include "hashmap.h"
#include "utils.h"
#include <assert.h>
#include <src/result.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static inline size_t hash(literal_t key, size_t len) {
  uint64_t hash = 14695981039346656037U;
  const uint64_t prime = 1099511628211U;

  for (size_t i = 0; i < key.len; i++) {
    hash ^= (uint64_t)(unsigned char)key.buf[i];
    hash *= prime;
  }

  return hash % len;
}

static inline result_t find(const map_t *self, literal_t key, size_t *result) {
  assert(self && "map cannot be null");
  const size_t index = hash(key, self->cap);

  for (size_t i = 0; i < self->cap; i++) {
    size_t probed_idx = (index + i) % self->cap;
    const literal_t probed_key = self->keys[probed_idx];

    if (probed_key.len == 0) {
      return ERR_MAP_NOT_FOUND;
    }

    if (streql(probed_key, key)) {
      *result = probed_idx;
      return OK;
    }
  }

  return ERR_MAP_NOT_FOUND;
}

static result_t grow(map_t *self) {
  const size_t new_cap = self->cap * 2;
  literal_t *new_keys = calloc(new_cap, sizeof(string_t));
  if (!new_keys) {
    return ERR_MAP;
  }

  void **new_vals = calloc(new_cap, sizeof(void *));
  if (!new_vals) {
    return ERR_MAP;
  }

  for (size_t i = 0; i < self->cap; i++) {
    const literal_t key = self->keys[i];
    void *val = self->vals[i];
    if (key.len == 0)
      continue;

    size_t index = hash(key, new_cap);
    while (new_keys[index].len > 0) {
      index = (index + 1) % new_cap;
    }

    new_keys[index] = key;
    new_vals[index] = val;
  }

  free(self->keys);
  free(self->vals);
  self->keys = new_keys;
  self->vals = new_vals;
  self->cap = new_cap;
  return OK;
}

result_t map_init(map_t *self, size_t size) {
  assert(size != 0 && "size cannot be null");
  assert(self && "set cannot be null");

  self->keys = calloc(size, sizeof(string_t));
  if (!self->keys) {
    return ERR_MAP;
  }
  self->vals = calloc(size, sizeof(void *));
  if (!self->vals) {
    return ERR_MAP;
  }

  self->cap = size;
  self->len = 0;
  return OK;
}

result_t map_put(map_t *self, literal_t key, void *val) {
  assert(self && "map cannot be null");

  size_t index = hash(key, self->cap);
  literal_t old_key = self->keys[index];

  if (old_key.len > 0 && streql(key, old_key))
    return OK;

  if (old_key.len > 0) {
    for (size_t i = 0; i < self->cap; i++) {
      size_t probed_idx = (index + i) % self->cap;
      const literal_t probed_key = self->keys[probed_idx];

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
    return map_put(self, key, val);
  }

  self->keys[index].buf = key.buf;
  self->keys[index].len = key.len;
  self->vals[index] = val;
  self->len++;
  return OK;
}

bool map_has(const map_t *self, literal_t key) {
  assert(self && "map cannot be null");
  size_t index;
  return find(self, key, &index) == OK;
}

result_t map_get(const map_t *self, literal_t key, void **val) {
  assert(self && "map cannot be null");
  size_t index;
  if (find(self, key, &index) != OK)
    return ERR_MAP_NOT_FOUND;

  (*val) = self->vals[index];
  return OK;
}

void map_deinit(map_t *self) {
  if (!self)
    return;

  for (size_t i = 0; i < self->cap; i++) {
    if (self->keys[i].len > 0) {
      // free(self->keys[i].buf);
      self->keys[i].len = 0;
    }
    free(self->vals[i]);
  }

  free(self->keys);
  free(self->vals);
  self->keys = NULL;
  self->vals = NULL;
  self->cap = 0;
  self->len = 0;
}
