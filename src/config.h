#pragma once

#include "color.h"
#include "array.h"
#include <stddef.h>
#include <stdint.h>

enum {
  BANG_KEY_MAX_LEN = 16,
  BANG_VAL_MAX_LEN = 512,
};

typedef struct {
  struct {
    const char *text;
    const char *status;
    uint32_t size;
  } font;
  struct {
    color_t overlay;
    color_t text;
    color_t status;
    color_t error;
    color_t selected;
    color_t bar;
  } color;
  struct {
    literal_t *keys;
    literal_t *vals;
    size_t len;
  } bangs;
} config_t;

char *cfg_path(void);
void cfg_read(const char *path, config_t **cfg);
void cfg_debug(void);
