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

  bangs->buf = (literal_t *)cfg->bangs.keys;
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
      uint32_t len = BANG_PREVIEW_LENGTH;
      preview[len - 4] = '.';
      preview[len - 3] = '.';
      preview[len - 2] = '.';
      preview[len - 1] = 0;
    }
  }

  return OK;
}

void bang_deinit(strings_t *prevs) {
  for (uint32_t i = 0; i < prevs->len; i++) {
    free(prevs->buf[i].buf);
    prevs->buf[i].buf = NULL;
  }

  free(prevs->buf);
}
