#include "fuzzy.h"
#include "array.h"
#include "log.h"
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

static struct {
  indices_t indices;
  size_t *scores;
} outputs = {0};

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

result_t fuz_find(literal_t term, literals_t *in, indices_t **out) {
  assert(term.len < TERM_MAX_LEN && "search term too long");
  assert(in && in->len && "input list should be non-null");
  assert(out && "output list reference should be non-null");

  // realloc does not really reallocate if size <= expected
  outputs.indices.buf =
      realloc(outputs.indices.buf, in->len * sizeof(outputs.indices.buf[0]));
  if (!outputs.indices.buf) {
    log_error("cannot allocate memory for the output list", NULL);
    return ERR_FUZ_ALLOC;
  }
  outputs.indices.len = 0;
  outputs.scores = realloc(outputs.scores, in->len * sizeof(size_t));
  if (!outputs.scores) {
    log_error("cannot allocate memory for the output list", NULL);
    return ERR_FUZ_ALLOC;
  }
  for (uint32_t i = 0; i < in->len; i++) {
    uint32_t score = match(term, in->buf[i].buf);
    if (!score)
      continue;

    uint32_t j = outputs.indices.len;
    while (j > 0 && outputs.scores[j - 1] < score) {
      outputs.indices.buf[j] = outputs.indices.buf[j - 1];
      outputs.scores[j] = outputs.scores[j - 1];
      j--;
    }

    outputs.indices.buf[j] = i;
    outputs.scores[j] = score;
    outputs.indices.len++;
  }
  (*out) = &outputs.indices;

  assert(*out && "output list should be non-null");
  return OK;
}
