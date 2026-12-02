// name : scene.c
// date : 2026-11-20
// std  : C 23 standard

// wire up the scnes;
#include "scene.h"
#include "control.h"
#include "home.h"
#include <stdlib.h>
#include <string.h>

// define a function to find the scene.
const scene_t *find_scene(const home_t *home, const char *name) {
    if (!valid_name(name, SH_NAME_SIZE)) {
        return NULL;
    }
    for (size_t index = 0; index < SH_MAX_SCENES; ++index) {
        if (home->scenes[index].present && strcmp(home->scenes[index].name, name) == 0) {
            return &home->scenes[index];
        }
    }
    return NULL;
}

// a function to validate the scene
sh_result_t validate_scene(const home_t *home, const scene_t *scene) {
    if (scene->present != 1 || !valid_name(scene->name, sizeof(scene->name)) || scene->action_count == 0 || scene->action_count > SH_MAX_SCENE_ACTIONS) {
        return SH_INVALID_VALUE;
    }
    for (size_t index = 0; index < SH_MAX_SCENE_ACTIONS; ++index) {
        const scene_action_t *action = &scene->actions[index];
        if (index >= scene->action_count) {
            if (action->target.gid || action->target.uid || action->action || action->option || action->value) {
                return SH_INVALID_VALUE;
            }
            continue;
        }
        const group_t *group;
        sh_result_t result = find_group_const(home, action->target.gid, &group);
        if (result != SH_OK) {
            return result;
        }
        if (action->target.uid != 0) {
            const entity_t *entity;
            result = find_entity_const(home, action->target, &entity);
            if (result != SH_OK) {
                return result;
            }
        }
        const model_descriptor_t *model = find_model(group->model);
        // if no model is returned; then, it is null, return the sh result type as sh unsupported model;
        if (model == NULL) {
            return SH_UNSUPPORTED_MODEL;
        }
        if (action->action == SCENE_ACTION_SET_OPTION) {
            result = validate_option_value(model, action->option, action->value);
            if (result != SH_OK) {
                return result;
            }
        } else if (action->action != SCENE_ACTION_POWER_ON && action->action != SCENE_ACTION_POWER_OFF) {
            return SH_INVALID_VALUE;
        } else if (action->option != 0 || action->value != 0) {
            return SH_INVALID_VALUE;
        }
    }
    return SH_OK;
}

// a function to create scenes, where each secne has a target, option, value;
// value inside array inside struct;
sh_result_t create_scene(home_t *home, const char *name, const scene_action_t *actions, size_t count) {
    if (!valid_name(name, SH_NAME_SIZE) || count == 0 || count > SH_MAX_SCENE_ACTIONS || actions == NULL || find_scene(home, name) != NULL) {
        return SH_INVALID_VALUE;
    }
    scene_t candidate = {.present = 1, .action_count = (uint16_t)count};
    memcpy(candidate.name, name, strlen(name) + 1);
    for (size_t index = 0; index < count; ++index) {
        candidate.actions[index].target = actions[index].target;
        candidate.actions[index].action = actions[index].action;
        candidate.actions[index].option = actions[index].option;
        candidate.actions[index].value = actions[index].value;
    }
    sh_result_t result = validate_scene(home, &candidate);
    if (result != SH_OK) {
        return result;
    }
    for (size_t index = 0; index < SH_MAX_SCENES; ++index) {
        if (!home->scenes[index].present) {
            home->scenes[index] = candidate;
            ++home->scene_count;
            return SH_OK;
        }
    }
    return SH_CAPACITY_REACHED;
}

// a function to remove the scene;
sh_result_t remove_scene(home_t *home, const char *name) {
    const scene_t *scene = find_scene(home, name);
    if (scene == NULL) {
        return SH_INVALID_VALUE;
    }
    size_t index = (size_t)(scene - home->scenes);
    memset(&home->scenes[index], 0, sizeof(scene_t));
    --home->scene_count;
    return SH_OK;
}

// use flags set in action->target, where target is the entity address;
// action->action is a scene_action_kind_t which is an enum;
// refer to device.h
// execute the appropriate action defined in thhe scene_action_t
static sh_result_t execute_scene_action(home_t *home, const scene_action_t *action) {
    // confusing;
    switch (action->action) {
    case SCENE_ACTION_POWER_ON:
        return power_on(home, action->target);
    case SCENE_ACTION_POWER_OFF:
        return power_off(home, action->target);
    case SCENE_ACTION_SET_OPTION:
        return set_device_option(home, action->target, action->option, action->value);
    default:
        return SH_INVALID_VALUE;
    }
}

// apply the scene;
sh_result_t apply_scene(home_t *home, const char *name) {
    const scene_t *scene = find_scene(home, name);
    if (scene == NULL) {
        return SH_INVALID_VALUE;
    }
    sh_result_t result = validate_scene(home, scene);
    if (result != SH_OK) {
        return result;
    }
    home_t working;
    result = clone_home(home, &working);
    if (result != SH_OK) {
        return result;
    }
    for (size_t index = 0; index < scene->action_count; ++index) {
        result = execute_scene_action(&working, &scene->actions[index]);
        if (result != SH_OK) {
            destroy_home(&working);
            return result;
        }
    }
    destroy_home(home);
    *home = working;
    return SH_OK;
}

bool scene_references_entity(const home_t *home, entity_address_t address) {
    for (size_t index = 0; index < SH_MAX_SCENES; ++index) {
        const scene_t *scene = &home->scenes[index];
        if (!scene->present) {
            continue;
        }
        for (size_t action_index = 0; action_index < scene->action_count; ++action_index) {
            entity_address_t target = scene->actions[action_index].target;
            if (target.gid == address.gid && (target.uid == 0 || target.uid == address.uid)) {
                return true;
            }
        }
    }
    return false;
}

// >>>> feature : helper function added by AI;
/* define a function to check if a scene is still pointing to a group
 * this will prevent the deletion of the group if the a group is referenced in a scene;
 */
bool scene_references_group(const home_t *home, group_id_t gid) {
    for (size_t index = 0; index < SH_MAX_SCENES; ++index) {
        const scene_t *scene = &home->scenes[index];
        if (!scene->present) {
            continue;
        }
        for (size_t action_index = 0; action_index < scene->action_count; ++action_index) {
            if (scene->actions[action_index].target.gid == gid) {
                return true;
            }
        }
    }
    return false;
}
// <<<<
