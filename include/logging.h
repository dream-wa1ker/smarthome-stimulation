// name : logging.h
// date : 2026-11-13
// std  : C 23 standard

// the loggin part;
#pragma once

#include "device.h"
#include "storage.h"
#include <stddef.h>
#include <stdio.h>

sh_result_t set_logging(home_t *home, bool enabled);
sh_result_t log_command(const home_t *home, const app_paths_t *paths,
                        bool record_enabled, int argc, char *const argv[],
                        sh_result_t result);
sh_result_t log_energy_usage(const home_t *home, const app_paths_t *paths);
