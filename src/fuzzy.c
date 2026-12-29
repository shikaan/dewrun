#include "fuzzy.h"
#include "array.h"
#include "log.h"
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

static uint32_t *scores = NULL;

enum { TERM_MAX_LEN = 4096 };

static uint32_t match(literal_t term, const char *input) {
  const char *current = input;
  uint32_t score = TERM_MAX_LEN;
  const char *last = input;

  for (uint32_t i = 0; i < term.len; i++) {
    current = strchr(current, term.buf[i]);
    if (current == NULL)
      return 0;
    score -= (uint32_t)(current - input); // late matches score lower
    score -= (uint32_t)(current - last);  // cluster matches score higher
    last = current;
    current++;
  }
  return score;
}

result_t fuz_find(literal_t term, literals_t *in, indices_t *out) {
  assert(term.len < TERM_MAX_LEN && "search term too long");
  assert(in && in->len && "input list should be non-null");
  assert(out && "output list reference should be non-null");

  // realloc does not really reallocate if size <= expected
  uint32_t *indicesbuf = realloc(out->buf, in->len * sizeof(out->buf[0]));
  if (!indicesbuf) {
    log_error("cannot allocate memory for the output list", NULL);
    return ERR_FUZ_ALLOC;
  }
  out->buf = indicesbuf;
  out->len = 0;

  uint32_t *scoresbuf = realloc(scores, in->len * sizeof(uint32_t));
  if (!scoresbuf) {
    log_error("cannot allocate memory for the output list", NULL);
    return ERR_FUZ_ALLOC;
  }
  scores = scoresbuf;

  for (uint32_t i = 0; i < in->len; i++) {
    uint32_t score = match(term, in->buf[i].buf);
    if (!score)
      continue;

    uint32_t j = out->len;
    while (j > 0 && scores[j - 1] < score) {
      out->buf[j] = out->buf[j - 1];
      scores[j] = scores[j - 1];
      j--;
    }

    out->buf[j] = i;
    scores[j] = score;
    out->len++;
  }

  return OK;
}

void fuz_deinit(indices_t *out) {
  free(out->buf);
  out->buf = NULL;
  out->len = 0;
  free(scores);
}
