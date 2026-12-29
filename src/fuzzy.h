#pragma once

#include "array.h"
#include "result.h"
#include <stddef.h>

result_t fuz_find(literal_t term, literals_t *in, indices_t *out);
void fuz_deinit(indices_t *out);
