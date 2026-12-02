#pragma once

#include "device.h"
#include <stddef.h>
#include <stdio.h>

const scene_t *find_scene(const home_t *home, const char *name);
sh_result_t validate_scene(const home_t *home, const scene_t *scene);
sh_result_t create_scene(home_t *home, const char *name, const scene_action_t *actions, size_t count);
sh_result_t remove_scene(home_t *home, const char *name);
sh_result_t apply_scene(home_t *home, const char *name);
bool scene_references_entity(const home_t *home, entity_address_t address);
bool scene_references_group(const home_t *home, group_id_t gid);
