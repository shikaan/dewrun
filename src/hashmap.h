#pragma once

#include "array.h"
#include "result.h"
#include <stdbool.h>

typedef struct {
  size_t cap;
  size_t len;
  literal_t *keys;
  void **vals;
} map_t;

// The map borrows keys: it never copies or frees them, so a key has to outlive
// the map. map_deinit only releases the table.
result_t map_init(map_t *self, size_t size);
result_t map_put(map_t *self, literal_t key, void *val);
result_t map_get(const map_t *self, literal_t key, void **val);
bool map_has(const map_t *self, literal_t key);
void map_deinit(map_t *self);
