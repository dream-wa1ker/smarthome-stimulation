// name : home.c
// date : 2026-11-04
// std  : C 23 standard

// the home; all the functions in home.h are defined here;

#include "home.h"
#include "scene.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

// helper function to validate the text and name;
bool valid_text(const char *text, size_t capacity) {
    if (text == NULL) {
        return false;
    }
    for (size_t index = 0; index < capacity; ++index) {
        if (text[index] == '\0') {
            return true;
        }
    }
    return false;
}

bool valid_name(const char *text, size_t capacity) {
    if (!valid_text(text, capacity)) {
        return false;
    }
    for (size_t index = 0; text[index] != '\0'; ++index) {
        if (!isspace((unsigned char)text[index])) {
            return true;
        }
    }
    return false;
}

bool checked_add(uint64_t left, uint64_t right, uint64_t *out) {
    if (UINT64_MAX - left < right) {
        return false;
    }
    *out = left + right;
    return true;
}

void init_devices(home_t *home) {
    *home = (home_t){.logging_on = true};
}

void destroy_home(home_t *home) {
    for (size_t index = 0; index < SH_GROUP_SLOTS; ++index) {
        free(home->groups[index]);
    }
    *home = (home_t){0};
}

sh_result_t clone_home(const home_t *source, home_t *out) {
    *out = *source;
    for (size_t index = 0; index < SH_GROUP_SLOTS; ++index) {
        out->groups[index] = NULL;
    }
    for (size_t index = 0; index < SH_GROUP_SLOTS; ++index) {
        if (source->groups[index] != NULL) {
            out->groups[index] = malloc(sizeof(group_t));
            if (out->groups[index] == NULL) {
                destroy_home(out);
                return SH_OUT_OF_MEMORY;
            }
            memcpy(out->groups[index], source->groups[index], sizeof(group_t));
        }
    }
    return SH_OK;
}

sh_result_t find_group_const(const home_t *home, group_id_t gid, const group_t **out) {
    if (gid == 0) {
        return SH_INVALID_ADDRESS;
    }
    if (home->groups[gid - 1] == NULL) {
        return SH_GROUP_NOT_FOUND;
    }
    *out = home->groups[gid - 1];
    return SH_OK;
}

// refectored the function.

sh_result_t find_group(home_t *home, group_id_t gid, group_t **out) {
    const group_t *group;
    sh_result_t result = find_group_const(home, gid, &group);
    if (result == SH_OK) {
        *out = home->groups[gid - 1];
    }
    return result;
}

sh_result_t find_entity_const(const home_t *home, entity_address_t address, const entity_t **out) {
    if (address.uid == 0) {
        return SH_INVALID_ADDRESS;
    }
    const group_t *group;
    sh_result_t result = find_group_const(home, address.gid, &group);
    if (result != SH_OK) {
        return result;
    }
    if (group->entities[address.uid - 1].kind == ENTITY_NONE) {
        return SH_ENTITY_NOT_FOUND;
    }
    *out = &group->entities[address.uid - 1];
    return SH_OK;
}

// bug 1; remove the function
sh_result_t find_entity(home_t *home, entity_address_t address, entity_t **out) {
    const entity_t *entity;
    sh_result_t result = find_entity_const(home, address, &entity);
    if (result == SH_OK) {
        *out = &home->groups[address.gid - 1]->entities[address.uid - 1];
    }
    return result;
}

sh_result_t create_group(home_t *home, const char *name, model_id_t model, group_id_t *out_gid) {
    if (!valid_name(name, SH_NAME_SIZE)) {
        return SH_INVALID_VALUE;
    }
    if (find_model(model) == NULL) {
        return SH_UNSUPPORTED_MODEL;
    }
    for (size_t index = 0; index < SH_GROUP_SLOTS; ++index) {
        if (home->groups[index] == NULL) {
            group_t *group = calloc(1, sizeof(*group));
            if (group == NULL) {
                return SH_OUT_OF_MEMORY;
            }
            group->gid = (group_id_t)(index + 1);
            group->model = model;
            memcpy(group->name, name, strlen(name) + 1);
            home->groups[index] = group;
            ++home->group_count;
            *out_gid = group->gid;
            return SH_OK;
        }
    }
    return SH_CAPACITY_REACHED;
}

sh_result_t create_entity(home_t *home, group_id_t gid, const char *name, const char *location, entity_address_t *out_address) {
    group_t *group;
    sh_result_t result = find_group(home, gid, &group);
    if (result != SH_OK) {
        return result;
    }
    // if the name is not valid, or if it is not valid text, return the smart home result as invalid value.
    if (!valid_name(name, SH_NAME_SIZE) || !valid_text(location, SH_LOCATION_SIZE)) {
        return SH_INVALID_VALUE;
    }
    const model_descriptor_t *model = find_model(group->model);
    if (model == NULL) {
        return SH_UNSUPPORTED_MODEL;
    }
    for (size_t index = 0; index < SH_ENTITY_SLOTS; ++index) {
        if (group->entities[index].kind == ENTITY_NONE) {
            entity_t *entity = &group->entities[index];
            // fix : zero initialise the entity for safety purposes.
            memset(entity, 0, sizeof(*entity));
            entity->kind = model->kind;
            entity->health.percent = 100;
            entity->data = model->defaults;
            memcpy(entity->name, name, strlen(name) + 1);
            memcpy(entity->location, location, strlen(location) + 1);
            ++group->entity_count;
            *out_address = (entity_address_t){gid, (entity_id_t)(index + 1)};
            return SH_OK;
        }
    }
    return SH_CAPACITY_REACHED;
}

sh_result_t remove_entity(home_t *home, entity_address_t address) {
    entity_t *entity;
    sh_result_t result = find_entity(home, address, &entity);
    if (result != SH_OK) {
        return result;
    }
    if (entity->flags != 0) {
        return SH_ENTITY_BUSY;
    }
    if (scene_references_entity(home, address)) {
        return SH_SCENE_REFERENCE_EXISTS;
    }
    uint64_t retired;
    if (!checked_add(home->retired_energy_ws, entity->energy_ws, &retired)) {
        return SH_INVALID_VALUE;
    }
    home->retired_energy_ws = retired;
    memset(entity, 0, sizeof(*entity));
    --home->groups[address.gid - 1]->entity_count;
    return SH_OK;
}

sh_result_t remove_group(home_t *home, group_id_t gid) {
    group_t *group;
    sh_result_t result = find_group(home, gid, &group);
    if (result != SH_OK) {
        return result;
    }
    if (group->entity_count != 0) {
        return SH_GROUP_NOT_EMPTY;
    }
    if (scene_references_group(home, gid)) {
        return SH_SCENE_REFERENCE_EXISTS;
    }
    free(group);
    home->groups[gid - 1] = NULL;
    --home->group_count;
    return SH_OK;
}
