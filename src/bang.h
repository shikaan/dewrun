#pragma once

#include "array.h"
#include "config.h"
#include "result.h"

result_t bang_init(literals_t *bangs, strings_t *prevs, const config_t *cfg);
void bang_deinit(strings_t* prevs);
