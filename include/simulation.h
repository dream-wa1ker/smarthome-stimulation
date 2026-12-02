#pragma once

#include "device.h"
#include <stddef.h>
#include <stdio.h>

sh_result_t advance_time(home_t *home, uint64_t seconds);
double energy_to_wh(uint64_t energy_ws);
double energy_to_kwh(uint64_t energy_ws);
