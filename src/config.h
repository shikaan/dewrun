#pragma once

#include "array.h"
#include "color.h"
#include <stddef.h>
#include <stdint.h>

enum {
  BANG_KEY_MAX_LEN = 16,
  BANG_VAL_MAX_LEN = 512,
};

typedef Buffer(char, 256) font_name_t;

typedef struct {
  struct {
    font_name_t text;
    font_name_t status;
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
    string_t *keys;
    string_t *vals;
    uint32_t len;
  } bangs;
} config_t;

char *cfg_path(void);
void cfg_frompath(config_t *cfg, const char *path);
void cfg_deinit(config_t *cfg);
void cfg_debug(config_t* cfg);
