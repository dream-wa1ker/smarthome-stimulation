// name : storage.h
// date : 2026-11-14
// std  : C 23 standard

#pragma once

#include "device.h"
#include <stddef.h>
#include <stdio.h>
// the maximum allowed path is 4096 (unsigned value;)
// reference linux kernel source tree;
#define SH_PATH_SIZE 4096u

typedef struct {
  char state_file[SH_PATH_SIZE];
  char log_directory[SH_PATH_SIZE];
} app_paths_t;

// every smart home command returns the sh_result_t;
sh_result_t resolve_app_paths(app_paths_t *out);
sh_result_t ensure_app_directories(const app_paths_t *paths);

// state manipulation functions.
sh_result_t load_state(home_t *out, const char *path);
sh_result_t save_state(const home_t *home, const char *path);
sh_result_t validate_home(const home_t *home);
// define a function to ensure that it is a directory that is existent;
// get a const char *path, then verity;
// definiton in storeage.c
sh_result_t ensure_directory(const char *path);
