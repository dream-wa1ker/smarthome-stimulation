// name : home.h
// date : 2026-11-04
// std  : C 23 standard

// create helper functions for the home,
// create group, create entity, remove group, remove entity and all smarthome
// <subcommand> goes here.
#pragma once

#include "device.h"
#include <stddef.h>
#include <stdio.h>

// the main home function declarations.
void init_devices(home_t *home);
void destroy_home(home_t *home);
sh_result_t clone_home(const home_t *source, home_t *out);
sh_result_t create_group(home_t *home, const char *name, model_id_t model,
                         group_id_t *out_gid);
sh_result_t create_entity(home_t *home, group_id_t gid, const char *name,
                          const char *location, entity_address_t *out_address);
sh_result_t remove_entity(home_t *home, entity_address_t address);
sh_result_t remove_group(home_t *home, group_id_t gid);
sh_result_t find_group(home_t *home, group_id_t gid, group_t **out);
sh_result_t find_entity(home_t *home, entity_address_t address, entity_t **out);
sh_result_t find_group_const(const home_t *home, group_id_t gid,
                             const group_t **out);
sh_result_t find_entity_const(const home_t *home, entity_address_t address,
                              const entity_t **out);
bool valid_name(const char *text, size_t capacity);
bool valid_text(const char *text, size_t capacity);
bool checked_add(uint64_t left, uint64_t right, uint64_t *out);
