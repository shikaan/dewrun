#include "run.h"
#include "array.h"
#include "hashset.h"
#include "log.h"
#include "result.h"
#include <dirent.h>
#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static int cmp(const void *a, const void *b) {
  const string_t *s = (const string_t *)a;
  const string_t *t = (const string_t *)b;

  if (s->len == 0 || t->len == 0)
    return (s->len == 0) - (t->len == 0);

  return strcmp(s->buf, t->buf);
}

static result_t binspush(strings_t *bins, string_t str) {
  uint32_t len = bins->len + 1;
  string_t *newbuf = realloc(bins->buf, len * sizeof(bins->buf[0]));
  if (!newbuf) {
    log_error("cannot allocate bin list memory", NULL);
    return ERR_RUN_ALLOC;
  }

  bins->buf = newbuf;
  bins->buf[bins->len] = str;
  bins->len = len;
  return OK;
}

static void binsfree(strings_t *bins) {
  for (uint32_t i = 0; i < bins->len; i++) {
    free(bins->buf[i].buf);
    bins->buf[i].buf = NULL;
    bins->buf[i].len = 0;
  }
  free(bins->buf);
  bins->buf = NULL;
  bins->len = 0;
}

result_t run_init(strings_t *bins) {
  result_t result = OK;
  set_t items = {0};
  set_t paths = {0};
  DIR *dir = NULL;

  const char *envpath = getenv("PATH");
  if (!envpath) {
    log_error("cannot read PATH env variable", NULL);
    return ERR_RUN_LIST;
  }

  // touching directly the path env breaks the environment
  char *path = strdup(envpath);
  if (!path) {
    log_error("cannot allocate path buffer", NULL);
    result = ERR_RUN_ALLOC;
    goto done;
  }

  result = set_init(&items, 32);
  if (result != OK)
    goto done;

  result = set_init(&paths, 8);
  if (result != OK)
    goto done;

  char *cursor = path;
  while (cursor && *cursor) {
    char *separator = strchr(cursor, ':');

    literal_t key = {cursor, 0};

    if (separator)
      *separator = 0;

    uint64_t cursorlen = strlen(cursor);
    if (cursorlen > UINT32_MAX) {
      log_error("path name too long %*.s... (%l)", 64, cursor, cursorlen);
      result = ERR_RUN;
      goto done;
    }
    key.len = (uint32_t)cursorlen;

    cursor = separator ? separator + 1 : NULL;

    if (set_has(&paths, key))
      continue;
    set_add(&paths, key);

    log_debug("listing files in %s", key.buf);
    dir = opendir(key.buf);
    if (!dir) {
      log_warn("cannot open path %s: %s; skipping", key.buf, strerror(errno));
      continue;
    }

    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL) {
      if (entry->d_name[0] != '.') {
        uint64_t len = strlen(entry->d_name);
        if (len >= UINT32_MAX) {
          log_warn("bin name too long %*.s... (%lu), skipping", 64,
                   entry->d_name, len);
          continue;
        }

        literal_t item = {entry->d_name, (uint32_t)len};
        if (!set_has(&items, item)) {
          char *name = strdup(entry->d_name);
          if (!name) {
            log_error("cannot allocate memory for binary entry", NULL);
            result = ERR_RUN_ALLOC;
            binsfree(bins);
            goto done;
          }

          string_t bin = {name, (uint32_t)len};
          result = binspush(bins, bin);
          if (result != OK) {
            free(name);
            binsfree(bins);
            goto done;
          }

          item.buf = bin.buf;
          result = set_add(&items, item);
          if (result != OK) {
            free(name);
            binsfree(bins);
            goto done;
          }
        }
      }
    }
    closedir(dir);
    dir = NULL;
  }

  qsort(bins->buf, bins->len, sizeof(string_t), &cmp);
done:
  if (dir)
    closedir(dir);
  free(path);
  set_deinit(&paths);
  set_deinit(&items);
  return result;
}

void run_deinit(strings_t *bins) { binsfree(bins); }
