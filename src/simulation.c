#include "simulation.h"
#include "control.h"
#include "home.h"

static sh_result_t advance_entity(entity_t *entity, const model_descriptor_t *model, uint64_t seconds) {
    uint64_t active = (entity->flags & ENTITY_FLAG_RUNNING) ? seconds : 0;
    if (entity->kind == ENTITY_DOOR && active > entity->data.door.motion_remaining_seconds) {
        active = entity->data.door.motion_remaining_seconds;
    }
    uint64_t power = model->ops->get_power(entity);
    if (power != 0 && active > UINT64_MAX / power) {
        return SH_INVALID_VALUE;
    }
    uint64_t energy;
    uint64_t operating;
    if (!checked_add(entity->energy_ws, power * active, &energy) || !checked_add(entity->health.operating_seconds, active, &operating)) {
        return SH_INVALID_VALUE;
    }
    entity->energy_ws = energy;
    entity->health.operating_seconds = operating;
    if (entity->kind == ENTITY_DOOR && active > 0) {
        entity->data.door.motion_remaining_seconds -= (uint32_t)active;
        if (entity->data.door.motion_remaining_seconds == 0) {
            entity->data.door.position = entity->data.door.target;
            entity->flags &= (uint8_t)~ENTITY_FLAG_RUNNING;
        }
    }
    return SH_OK;
}

sh_result_t advance_time(home_t *home, uint64_t seconds) {
    if (seconds == 0) {
        return SH_OK;
    }
    uint64_t clock;
    if (!checked_add(home->simulated_seconds, seconds, &clock)) {
        return SH_INVALID_VALUE;
    }
    home_t working;
    sh_result_t result = clone_home(home, &working);
    if (result != SH_OK) {
        return result;
    }
    for (size_t group_index = 0; group_index < SH_GROUP_SLOTS && result == SH_OK; ++group_index) {
        group_t *group = working.groups[group_index];
        if (group == NULL) {
            continue;
        }
        const model_descriptor_t *model = find_model(group->model);
        if (model == NULL) {
            result = SH_UNSUPPORTED_MODEL;
            break;
        }
        for (size_t index = 0; index < SH_ENTITY_SLOTS; ++index) {
            if (group->entities[index].kind != ENTITY_NONE) {
                result = advance_entity(&group->entities[index], model, seconds);
                if (result != SH_OK) {
                    break;
                }
            }
        }
    }
    uint64_t total;
    if (result == SH_OK) {
        result = get_total_energy(&working, &total);
    }
    if (result != SH_OK) {
        destroy_home(&working);
        return result;
    }
    working.simulated_seconds = clock;
    destroy_home(home);
    *home = working;
    return SH_OK;
}

double energy_to_wh(uint64_t energy_ws) {
    return (double)energy_ws / 3600.0;
}

double energy_to_kwh(uint64_t energy_ws) {
    return (double)energy_ws / 3600000.0;
}
