// name : cli.h
// date : 2026-11-01
// std  : C 23 standard

// day 1 of project, ima try completing the cli part, just functions and
// structure definitions. add a device.h for some features.

#pragma once

#include "device.h"
#include <stddef.h>
#include <stdio.h>

int run_cli(int argc, char *argv[]);
const char *sh_result_string(sh_result_t result);
sh_result_t parse_group_id(const char *text, group_id_t *out);
sh_result_t parse_model_id(const char *text, model_id_t *out);
sh_result_t parse_entity_address(const char *text, entity_address_t *out);
sh_result_t parse_option(const char *name, const char *value,
                         option_id_t *out_option, int32_t *out_value);
sh_result_t parse_seconds(const char *text, uint64_t *out);
sh_result_t create_group_menu(home_t *home, FILE *in, FILE *out);
sh_result_t create_entity_menu(home_t *home, FILE *in, FILE *out);
sh_result_t create_scene_menu(home_t *home, FILE *in, FILE *out);
void print_help(FILE *out);
void list_models(FILE *out);
void list_groups(const home_t *home, FILE *out);
sh_result_t list_entities(const home_t *home, group_id_t gid, FILE *out);
sh_result_t display_device_status(const home_t *home, entity_address_t target,
                                  FILE *out);
sh_result_t display_options(const home_t *home, entity_address_t target,
                            FILE *out);
sh_result_t display_energy_summary(const home_t *home, FILE *out);
void list_scenes(const home_t *home, FILE *out);
sh_result_t display_scene(const home_t *home, const char *name, FILE *out);
