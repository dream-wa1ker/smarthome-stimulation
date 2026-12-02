// name : control.c
// date : 2026-11-17
// std  : C 23 standard

#include "control.h"
#include "home.h"
#include <stdlib.h>
#include <string.h>

typedef enum {
    CONTROL_ON,
    CONTROL_OFF,
    CONTROL_TOGGLE,
    CONTROL_SET
} control_operation_t;

static sh_result_t change_entity(entity_t *entity, const model_descriptor_t *model, control_operation_t operation, option_id_t option, int32_t value) {
    switch (operation) {
    case CONTROL_ON:
        return model->ops->on(entity);
    case CONTROL_OFF:
        return model->ops->off(entity);
    case CONTROL_TOGGLE:
        return entity->flags & ENTITY_FLAG_ON ? model->ops->off(entity) : model->ops->on(entity);
    case CONTROL_SET:
        return model->ops->set_option(entity, option, value);
    default:
        return SH_INVALID_VALUE;
    }
}

static sh_result_t change_target(home_t *home, entity_address_t target, control_operation_t operation, option_id_t option, int32_t value) {
    group_t *group;
    sh_result_t result = find_group(home, target.gid, &group);
    if (result != SH_OK) {
        return result;
    }
    const model_descriptor_t *model = find_model(group->model);
    if (model == NULL) {
        return SH_UNSUPPORTED_MODEL;
    }
    if (operation == CONTROL_SET) {
        result = validate_option_value(model, option, value);
        if (result != SH_OK) {
            return result;
        }
    }
    if (target.uid != 0) {
        entity_t *entity;
        result = find_entity(home, target, &entity);
        if (result != SH_OK) {
            return result;
        }
        entity_t staged = *entity;
        result = change_entity(&staged, model, operation, option, value);
        if (result == SH_OK) {
            *entity = staged;
        }
        return result;
    }
    if (group->entity_count == 0) {
        return SH_OK;
    }
    group_t *staged = malloc(sizeof(*staged));
    if (staged == NULL) {
        return SH_OUT_OF_MEMORY;
    }
    memcpy(staged, group, sizeof(*staged));
    for (size_t index = 0; index < SH_ENTITY_SLOTS; ++index) {
        if (staged->entities[index].kind != ENTITY_NONE) {
            result = change_entity(&staged->entities[index], model, operation, option, value);
            if (result != SH_OK) {
                break;
            }
        }
    }
    if (result == SH_OK) {
        memcpy(group, staged, sizeof(*group));
    }
    free(staged);
    return result;
}

sh_result_t power_on(home_t *home, entity_address_t target) {
    return change_target(home, target, CONTROL_ON, 0, 0);
}

sh_result_t power_off(home_t *home, entity_address_t target) {
    return change_target(home, target, CONTROL_OFF, 0, 0);
}

sh_result_t toggle_device_flag(home_t *home, entity_address_t target, entity_flag_t flag) {
    return flag == ENTITY_FLAG_ON ? change_target(home, target, CONTROL_TOGGLE, 0, 0) : SH_INVALID_VALUE;
}

sh_result_t set_device_option(home_t *home, entity_address_t target, option_id_t option, int32_t value) {
    return change_target(home, target, CONTROL_SET, option, value);
}

sh_result_t blast_device(home_t *home, entity_address_t address) {
    entity_t *entity;
    sh_result_t result = find_entity(home, address, &entity);
    if (result != SH_OK) {
        return result;
    }
    const model_descriptor_t *model = find_model(home->groups[address.gid - 1]->model);
    if (model == NULL) {
        return SH_UNSUPPORTED_MODEL;
    }
    return model->ops->blast == NULL ? SH_UNSUPPORTED_OPERATION : model->ops->blast(entity);
}

sh_result_t get_device_status(const home_t *home, entity_address_t address, entity_status_t *out) {
    const entity_t *entity;
    sh_result_t result = find_entity_const(home, address, &entity);
    if (result != SH_OK) {
        return result;
    }
    const model_descriptor_t *model = find_model(home->groups[address.gid - 1]->model);
    if (model == NULL) {
        return SH_UNSUPPORTED_MODEL;
    }
    entity_status_t status;
    result = model->ops->status(entity, &status);
    if (result == SH_OK) {
        status.power_watts = model->ops->get_power(entity);
        *out = status;
    }
    return result;
}

static sh_result_t get_measure(const home_t *home, entity_address_t target, bool energy, uint64_t *out) {
    const group_t *group;
    sh_result_t result = find_group_const(home, target.gid, &group);
    if (result != SH_OK) {
        return result;
    }
    const model_descriptor_t *model = find_model(group->model);
    if (model == NULL) {
        return SH_UNSUPPORTED_MODEL;
    }
    uint64_t total = 0;
    if (target.uid != 0) {
        const entity_t *entity;
        result = find_entity_const(home, target, &entity);
        if (result != SH_OK) {
            return result;
        }
        total = energy ? model->ops->get_energy(entity) : model->ops->get_power(entity);
    } else {
        for (size_t index = 0; index < SH_ENTITY_SLOTS; ++index) {
            const entity_t *entity = &group->entities[index];
            if (entity->kind != ENTITY_NONE) {
                uint64_t amount = energy ? model->ops->get_energy(entity) : model->ops->get_power(entity);
                if (!checked_add(total, amount, &total)) {
                    return SH_INVALID_VALUE;
                }
            }
        }
    }
    *out = total;
    return SH_OK;
}

sh_result_t get_power(const home_t *home, entity_address_t target, uint64_t *out_watts) {
    return get_measure(home, target, false, out_watts);
}

sh_result_t get_energy(const home_t *home, entity_address_t target, uint64_t *out_energy_ws) {
    return get_measure(home, target, true, out_energy_ws);
}

sh_result_t get_total_energy(const home_t *home, uint64_t *out_energy_ws) {
    uint64_t total = home->retired_energy_ws;
    for (size_t index = 0; index < SH_GROUP_SLOTS; ++index) {
        if (home->groups[index] != NULL) {
            uint64_t energy;
            sh_result_t result = get_energy(home, (entity_address_t){(group_id_t)(index + 1), 0}, &energy);
            if (result != SH_OK) {
                return result;
            }
            if (!checked_add(total, energy, &total)) {
                return SH_INVALID_VALUE;
            }
        }
    }
    *out_energy_ws = total;
    return SH_OK;
}
