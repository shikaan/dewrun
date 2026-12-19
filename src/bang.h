#pragma once

#include "array.h"
#include "config.h"
#include "result.h"

result_t bang_init(const config_t *config, literals_t **keys,
                   literals_t **previews);
