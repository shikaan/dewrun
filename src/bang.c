#include "bang.h"
#include "array.h"
#include "log.h"
#include "utils.h"
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

enum { BANG_PREVIEW_LENGTH = 40U };

result_t bang_init(literals_t *bangs, strings_t *prevs, const config_t *cfg) {
  if (cfg->bangs.len == 0) {
    log_debug("no bangs provided", NULL);
    return OK;
  }

  bangs->buf = cfg->bangs.keys;
  bangs->len = cfg->bangs.len;

  string_t *prevbuf = calloc(cfg->bangs.len, sizeof(string_t));
  if (!prevbuf) {
    log_error("cannot allocate preview list buffer", NULL);
    return ERR_BANG_ALLOC;
  }
  prevs->buf = prevbuf;
  prevs->len = cfg->bangs.len;

  for (uint32_t i = 0; i < cfg->bangs.len; i++) {
    string_t value = cfg->bangs.vals[i];

    char *preview = strdup(value.buf);
    if (!preview) {
      log_error("cannot allocate preview string", NULL);
      return ERR_BANG_ALLOC;
    }

    prevs->buf[i].buf = preview;
    prevs->buf[i].len = min(value.len, BANG_PREVIEW_LENGTH);

    if (value.len > BANG_PREVIEW_LENGTH) {
      preview[BANG_PREVIEW_LENGTH - 3] = '.';
      preview[BANG_PREVIEW_LENGTH - 2] = '.';
      preview[BANG_PREVIEW_LENGTH - 1] = '.';
      preview[BANG_PREVIEW_LENGTH] = 0;
    }
  }

  return OK;
}

void bang_deinit(strings_t *prevs) {
  for (uint32_t i = 0; i < prevs->len; i++) {
    free(prevs->buf[i].buf);
    prevs->buf[i].buf = NULL;
    prevs->buf[i].len = 0;
  }

  free(prevs->buf);
  prevs->buf = NULL;
  prevs->len = 0;
}
