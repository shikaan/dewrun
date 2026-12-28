#include "bang.h"
#include "array.h"
#include "log.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static strings_t bangkeys = {0};
static strings_t bangpreviews = {0};

enum { BANG_PREVIEW_LENGTH = 40 };

result_t bang_init(const config_t *config, literals_t **keys,
                   literals_t **previews) {
  if (config->bangs.len == 0) {
    log_debug("no bangs provided", NULL);
    return OK;
  }

  bangkeys.len = config->bangs.len;
  bangkeys.buf = config->bangs.keys;

  bangpreviews.len = config->bangs.len;
  bangpreviews.buf = realloc(bangpreviews.buf,
                             sizeof(bangpreviews.buf[0]) * config->bangs.len);
  if (!bangpreviews.buf) {
    log_error("cannot allocate preview list buffer", NULL);
    return ERR_BANG_ALLOC;
  }

  for (uint32_t i = 0; i < config->bangs.len; i++) {
    string_t value = config->bangs.vals[i];
    bangpreviews.buf[i].buf = value.buf;
    bangpreviews.buf[i].len = value.len;

    if (value.len > BANG_PREVIEW_LENGTH) {
      char *preview = strdup(value.buf);

      if (!preview) {
        log_error("cannot allocate preview string", NULL);
        return ERR_BANG_ALLOC;
      }

      uint32_t len = BANG_PREVIEW_LENGTH;
      preview[BANG_PREVIEW_LENGTH - 4] = '.';
      preview[BANG_PREVIEW_LENGTH - 3] = '.';
      preview[BANG_PREVIEW_LENGTH - 2] = '.';
      preview[BANG_PREVIEW_LENGTH - 1] = 0;
      bangpreviews.buf[i].buf = preview;
      bangpreviews.buf[i].len = len;
    }
    bangpreviews.len++;
  }

  *keys = (literals_t*)&bangkeys;
  *previews =  (literals_t*)&bangpreviews;
  return OK;
}
