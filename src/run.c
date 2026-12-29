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
        uint64_t entrylen = strlen(entry->d_name);
        if (entrylen >= UINT32_MAX) {
          log_warn("binary name too long %*.s... (%lu), skipping", 64,
                   entry->d_name, entrylen);
          continue;
        }

        literal_t entry_key = {entry->d_name, (uint32_t)entrylen};

        if (!set_has(&items, entry_key)) {
          // pass ownership if needs adding
          entry_key.buf = strdup(entry->d_name);
          if (!entry_key.buf) {
            log_error("cannot allocat memory for binary entry", NULL);
            result = ERR_RUN_ALLOC;
            goto done;
          }

          result = set_add(&items, entry_key);
          if (result != OK)
            goto done;
        }
      }
    }
    closedir(dir);
    dir = NULL;

  }

  qsort(items.buf, items.cap, sizeof(string_t), &cmp);
  bins->buf = (string_t *)items.buf;
  bins->len = items.len;
done:
  if (dir)
    closedir(dir);
  free(path);
  set_deinit(&paths);
  return result;
}

void run_deinit(strings_t *bins) {
  for (uint32_t i = 0; i < bins->len; i++) {
    free(bins->buf[i].buf);
    bins->buf[i].buf = NULL;
  }
  free(bins->buf);
}
