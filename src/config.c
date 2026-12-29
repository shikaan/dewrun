#include "config.h"
#include "cli.h"
#include "log.h"
#include <assert.h>
#include <src/array.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <wordexp.h>

#define CONFIG_VALUE_SEPARATOR '='
#define CONFIG_NAMESPACE_SEPARATOR '.'
#define CONFIG_COMMENT '#'
#define CONFIG_BANG_MAX_LENGTH 1024

#define CONFIG_NAMESPACE_FONT "font"
#define CONFIG_FONT_TEXT "text"
#define CONFIG_FONT_STATUS "status"
#define CONFIG_FONT_SIZE "size"

#define CONFIG_NAMESPACE_COLOR "color"
#define CONFIG_COLOR_OVERLAY "overlay"
#define CONFIG_COLOR_TEXT "text"
#define CONFIG_COLOR_BAR "bar"
#define CONFIG_COLOR_STATUS "status"
#define CONFIG_COLOR_SELECTED "selected"
#define CONFIG_COLOR_ERROR "error"

#define CONFIG_NAMESPACE_BANG "bang"

#ifndef SYSCONFDIR
#define SYSCONFDIR "/etc"
#endif

const char *DEFAULT_FONT_TEXT = "sans-serif";
const char *DEFAULT_FONT_STATUS = "monospace";

static bool is_valid_template(const char *tpl) {
  for (size_t i = 0; tpl[i] != 0 && i < CONFIG_BANG_MAX_LENGTH; i++) {
    if (tpl[i] == '%') {
      // only accept %% and %s as sequences
      if (tpl[i + 1] != '%' && tpl[i + 1] != 's')
        return false;
      i++;
    }
  }
  return true;
}

static bool file_exists(const char *path) {
  return path && access(path, R_OK) != -1;
}

// Most strings in this config can be distinguished by the first char
static inline bool streql(const char *a, const char *b) {
  return a[0] == b[0] && strcmp(a, b) == 0;
}

static inline void bufwrite(font_name_t *self, const char *val) {
  self->len = (uint32_t)snprintf(self->buf, sizeof(self->buf), "%s", val);
}

static inline void cfg_init(config_t *self) {
  assert(self && "self must be defined");

  bufwrite(&self->font.text, DEFAULT_FONT_TEXT);
  bufwrite(&self->font.status, DEFAULT_FONT_STATUS);
  self->font.size = 16;

  self->color.overlay = 0x00000066;
  self->color.text = 0xeaeaeaff;
  self->color.bar = 0x000000ff;
  self->color.status = 0xc4c8c6ff;
  self->color.selected = 0x82a2beff;
  self->color.error = 0xff6b6bff;

  self->bangs.keys = NULL;
  self->bangs.vals = NULL;
  self->bangs.len = 0;
}

char *cfg_path(void) {
  static const char *config_paths[] = {
      "$XDG_CONFIG_HOME/" NAME "/config",
      "$HOME/.config/" NAME "/config",
      SYSCONFDIR "/" NAME "/config",
  };

  wordexp_t p;
  char *path;
  for (size_t i = 0; i < ArraySize(config_paths); ++i) {
    if (wordexp(config_paths[i], &p, 0) == 0) {
      path = strdup(p.we_wordv[0]);
      wordfree(&p);
      if (file_exists(path))
        return path;
      free(path);
    }
  }

  return NULL;
}

void cfg_frompath(config_t *self, const char *path) {
#define readstr(Buf, Key, Default)                                             \
  if (streql(key, Key)) {                                                      \
    int n = snprintf((Buf).buf, sizeof((Buf).buf), "%s", value);               \
                                                                               \
    if (n < 0) {                                                               \
      log_warn("invalid font name %s, skipping", value);                       \
      continue;                                                                \
    } else if ((uint64_t)n >= sizeof((Buf).buf)) {                             \
      log_warn("font name too long %s, skipping", value);                      \
      bufwrite(&(Buf), Default);                                               \
      continue;                                                                \
    }                                                                          \
                                                                               \
    (Buf).len = (uint32_t)n;                                                   \
  }
#define readcol(Prop, Value)                                                   \
  if (streql(key, Value)) {                                                    \
    (Prop) = color_from_string(value, Prop);                                   \
    continue;                                                                  \
  }

  cfg_init(self);

  if (!path) {
    log_info("no configuration file, using defaults", NULL);
    return;
  }

  FILE *config_file = fopen(path, "r");
  if (!config_file) {
    log_warn("failed to load config at '%s', using defaults", path);
    return;
  }

  char *line = NULL;
  size_t line_size = 0;
  ssize_t nread;
  int line_number = 0;
  log_debug("config file:", NULL);
  while ((nread = getline(&line, &line_size, config_file)) != -1) {
    line_number++;

    if (line[nread - 1] == '\n') {
      line[--nread] = '\0';
    }

    log_debug("  %d | %s", line_number, line);
    if (!*line || line[0] == CONFIG_COMMENT) {
      continue;
    }

    char *separator = strchr(line, CONFIG_VALUE_SEPARATOR);
    if (!separator) {
      log_warn("invalid line (missing %s), skipping", CONFIG_VALUE_SEPARATOR);
      continue;
    }

    *separator = '\0';
    char *value = separator + 1;

    char *dot = strchr(line, CONFIG_NAMESPACE_SEPARATOR);
    if (!dot) {
      log_warn("invalid line (missing %s), skipping",
               CONFIG_NAMESPACE_SEPARATOR);
      continue;
    }
    *dot = '\0';
    char *key = dot + 1;
    char *namespace = line;

    if (streql(namespace, CONFIG_NAMESPACE_FONT)) {
      readstr(self->font.text, CONFIG_FONT_TEXT, DEFAULT_FONT_TEXT);
      readstr(self->font.status, CONFIG_FONT_STATUS, DEFAULT_FONT_STATUS);

      if (streql(key, CONFIG_FONT_SIZE)) {
        // FIXME: this feels unsafe
        self->font.size = (uint32_t)atol(value);
        continue;
      }
    }

    if (streql(namespace, CONFIG_NAMESPACE_COLOR)) {
      readcol(self->color.overlay, CONFIG_COLOR_OVERLAY);
      readcol(self->color.text, CONFIG_COLOR_TEXT);
      readcol(self->color.error, CONFIG_COLOR_ERROR);
      readcol(self->color.selected, CONFIG_COLOR_SELECTED);
      readcol(self->color.status, CONFIG_COLOR_STATUS);
      readcol(self->color.bar, CONFIG_COLOR_BAR);
      continue;
    }

    if (streql(namespace, CONFIG_NAMESPACE_BANG)) {
      if (!is_valid_template(value)) {
        log_warn("invalid sequences in bang value, skipping", NULL);
        continue;
      }

      uint64_t keylen = strlen(key);
      if (keylen > BANG_KEY_MAX_LEN) {
        log_warn("key %s longer than max (%d), skipping", key,
                 BANG_KEY_MAX_LEN);
        continue;
      }

      uint64_t vallen = strlen(value);
      if (vallen > BANG_VAL_MAX_LEN) {
        log_warn("value %s longer than max (%d), skipping", value,
                 BANG_VAL_MAX_LEN);
        continue;
      }

      uint32_t sz = sizeof(string_t) * (self->bangs.len + 1);

      string_t *keys = realloc(self->bangs.keys, sz);
      if (!keys) {
        log_error("cannot allocate bangs buffer memory", NULL);
        continue;
      }
      self->bangs.keys = keys;

      string_t *vals = realloc(self->bangs.vals, sz);
      if (!vals) {
        log_error("cannot allocate bangs buffer memory", NULL);
        continue;
      }
      self->bangs.vals = vals;

      string_t k = {strdup(key), (uint32_t)keylen};
      if (!k.buf) {
        log_error("cannot allocate bangs buffer memory", NULL);
        continue;
      }

      string_t v = {strdup(value), (uint32_t)vallen};
      if (!v.buf) {
        free(k.buf);
        log_error("cannot allocate bangs buffer memory", NULL);
        continue;
      }

      self->bangs.keys[self->bangs.len] = k;
      self->bangs.vals[self->bangs.len] = v;
      self->bangs.len++;
    }
  }

  free(line);
  fclose(config_file);
#undef readcol
#undef readstr
}

void cfg_deinit(config_t *self) {
  if (!self)
    return;

  for (uint32_t i = 0; i < self->bangs.len; i++) {
    free(self->bangs.keys[i].buf);
    self->bangs.keys[i].buf = NULL;
    self->bangs.keys[i].len = 0;
    free(self->bangs.vals[i].buf);
    self->bangs.vals[i].buf = NULL;
    self->bangs.vals[i].len = 0;
  }

  free(self->bangs.keys);
  self->bangs.keys = NULL;
  free(self->bangs.vals);
  self->bangs.vals = NULL;
  self->bangs.len = 0;
}

void cfg_debug(config_t *self) {
  log_debug("configuration:", NULL);
  log_debug("  font.text=%s", self->font.text.buf);
  log_debug("  font.status=%s", self->font.status.buf);
  log_debug("  font.size=%u", self->font.size);

  log_debug("  color.overlay=0x%08X", self->color.overlay);
  log_debug("  color.text=0x%08X", self->color.text);
  log_debug("  color.status=0x%08X", self->color.status);
  log_debug("  color.error=0x%08X", self->color.error);
  log_debug("  color.selected=0x%08X", self->color.selected);
  log_debug("  color.bar=0x%08X", self->color.bar);

  for (size_t i = 0; i < self->bangs.len; i++) {
    log_debug("  bang.%s=%s", self->bangs.keys[i].buf, self->bangs.vals[i].buf);
  }
}
