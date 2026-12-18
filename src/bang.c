#include "bang.h"
#include "array.h"
#include "hashmap.h"
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static literals_t _keys = {0};
static literals_t _previews = {0};

enum { BANG_PREVIEW_LENGTH = 40 };

static int cmp(const void *a, const void *b) {
  const string_t *s = (const string_t *)a;
  const string_t *t = (const string_t *)b;

  if (s->len == 0 || t->len == 0)
    return (s->len == 0) - (t->len == 0);

  return strcmp(s->buf, t->buf);
}

void bang_init(const map_t bangs, literals_t **keys, literals_t **previews) {
  qsort(bangs.keys, bangs.cap, sizeof(string_t), &cmp);
  _keys.buf = (literal_t *)bangs.keys;

  _previews.buf = realloc(_previews.buf, sizeof(_previews.buf[0]) * bangs.len);
  if (!_previews.buf) return;

  for (size_t i = 0; i < bangs.len; i++) {
    char *preview = strdup(bangs.vals[i]);
    size_t len = strlen(preview);

    if (len > BANG_PREVIEW_LENGTH) {
      preview[BANG_PREVIEW_LENGTH - 4] = '.';
      preview[BANG_PREVIEW_LENGTH - 3] = '.';
      preview[BANG_PREVIEW_LENGTH - 2] = '.';
      preview[BANG_PREVIEW_LENGTH - 1] = 0;
      len = BANG_PREVIEW_LENGTH;
    }

    _previews.buf[_previews.len].buf = preview;
    _previews.buf[_previews.len].len = len;
    _previews.len++;
  }

  _keys.len = bangs.len;
  _previews.len = bangs.len;

  *keys = &_keys;
  *previews = &_previews;
}
