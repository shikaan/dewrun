#pragma once

#include "array.h"

Buffer(literal_t, 64) argv = {0};

void argv_from_args(literal_t args);
