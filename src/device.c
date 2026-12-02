#include "device.h"
#include "home.h"
#include <string.h>

// if the functions used are confusing, better keep the include header side by side;
// should have made it small, but yeah, contining;

// a function fo classifying if the health is alive or dead.
health_state_t classify_health(uint8_t percent) {
    return percent == 0 ? HEALTH_FAILED : percent <= 49 ? HEALTH_DEGRADED
                                                        : HEALTH_GOOD;
}

static sh_result_t fan_on(entity_t *entity) {
    if (entity->health.percent == 0) {
        return SH_ENTITY_FAILED;
    }
    // bit wise flags work here too; (see the definition of entity_t in include/device.h)
    entity->flags = ENTITY_FLAG_ON | ENTITY_FLAG_RUNNING;
    return SH_OK;
}

// similarly, a function to mask the light_on and light_off, as it just sets the state flag of the entity to 0,
// can use a global function, but this will help for dispatch table.
static sh_result_t fan_off(entity_t *entity) {
    entity->flags = 0;
    return SH_OK;
}

static sh_result_t light_on(entity_t *entity) {
    return fan_on(entity);
}

static sh_result_t light_off(entity_t *entity) {
    return fan_off(entity);
}

const model_descriptor_t *find_model(model_id_t id) {
    for (size_t index = 0; index < SH_MODEL_COUNT; ++index) {
        if (supported_models[index].id == id) {
            return &supported_models[index];
        }
    }
    return NULL;
}

sh_result_t validate_option_value(const model_descriptor_t *model, option_id_t option, int32_t value) {
    if (model == NULL) {
        return SH_UNSUPPORTED_MODEL;
    }
    uint32_t capability;
    switch (option) {
    case OPTION_FAN_SPEED:
        capability = CAP_FAN_SPEED;
        break;
    case OPTION_FAN_DIRECTION:
        capability = CAP_FAN_DIRECTION;
        break;
    case OPTION_BRIGHTNESS:
        capability = CAP_BRIGHTNESS;
        break;
    case OPTION_COLOR_TEMPERATURE:
        capability = CAP_COLOR_TEMPERATURE;
        break;
    case OPTION_DOOR_OPEN:
        capability = CAP_DOOR_OPEN_CLOSE;
        break;
    case OPTION_DOOR_LOCKED:
        capability = CAP_DOOR_LOCK;
        break;
    default:
        return SH_UNSUPPORTED_OPERATION;
    }
    if ((model->capabilities & capability) == 0) {
        return SH_UNSUPPORTED_OPERATION;
    }
    switch (option) {
    case OPTION_FAN_SPEED:
        return value >= 1 && value <= model->max_fan_speed ? SH_OK : SH_INVALID_VALUE;
    case OPTION_BRIGHTNESS:
        return value >= 1 && value <= 100 ? SH_OK : SH_INVALID_VALUE;
    case OPTION_COLOR_TEMPERATURE:
        return value >= model->min_color_temperature_k && value <= model->max_color_temperature_k ? SH_OK : SH_INVALID_VALUE;
    case OPTION_FAN_DIRECTION:
    case OPTION_DOOR_OPEN:
    case OPTION_DOOR_LOCKED:
        return value == 0 || value == 1 ? SH_OK : SH_INVALID_VALUE;
    default:
        return SH_UNSUPPORTED_OPERATION;
    }
}

static sh_result_t fan_validate_option(const entity_t *entity, option_id_t option, int32_t value) {
    sh_result_t result = validate_option_value(find_model(MODEL_FAN), option, value);
    return result == SH_OK && entity->health.percent == 0 ? SH_ENTITY_FAILED : result;
}

static sh_result_t fan_set_option(entity_t *entity, option_id_t option, int32_t value) {
    sh_result_t result = fan_validate_option(entity, option, value);
    if (result != SH_OK) {
        return result;
    }
    if (option == OPTION_FAN_SPEED) {
        entity->data.fan.speed = (uint8_t)value;
    } else {
        entity->data.fan.direction = (fan_direction_t)value;
    }
    return SH_OK;
}

static uint32_t fan_get_power(const entity_t *entity) {
    const model_descriptor_t *model = find_model(MODEL_FAN);
    if (entity->health.percent == 0 || (entity->flags & ENTITY_FLAG_ON) == 0) {
        return 0;
    }
    return (model->rated_watts * entity->data.fan.speed + model->max_fan_speed - 1) / model->max_fan_speed;
}

static sh_result_t light_validate_option(const entity_t *entity, option_id_t option, int32_t value) {
    if (option != OPTION_BRIGHTNESS) {
        return SH_UNSUPPORTED_OPERATION;
    }
    if (value < 1 || value > 100) {
        return SH_INVALID_VALUE;
    }
    return entity->health.percent == 0 ? SH_ENTITY_FAILED : SH_OK;
}

static sh_result_t light_set_option(entity_t *entity, option_id_t option, int32_t value) {
    sh_result_t result = light_validate_option(entity, option, value);
    if (result == SH_OK) {
        entity->data.light.brightness_percent = (uint8_t)value;
    }
    return result;
}

static sh_result_t validate_light_for_model(const model_descriptor_t *model, const entity_t *entity, option_id_t option, int32_t value) {
    if (option == OPTION_BRIGHTNESS) {
        return light_validate_option(entity, option, value);
    }
    sh_result_t result = validate_option_value(model, option, value);
    return result == SH_OK && entity->health.percent == 0 ? SH_ENTITY_FAILED : result;
}

static sh_result_t set_light_for_model(const model_descriptor_t *model, entity_t *entity, option_id_t option, int32_t value) {
    sh_result_t result = validate_light_for_model(model, entity, option, value);
    if (result != SH_OK) {
        return result;
    }
    if (option == OPTION_BRIGHTNESS) {
        return light_set_option(entity, option, value);
    }
    entity->data.light.color_temperature_k = (uint16_t)value;
    return SH_OK;
}

static sh_result_t tube_validate_option(const entity_t *entity, option_id_t option, int32_t value) {
    return validate_light_for_model(find_model(MODEL_LED_TUBE), entity, option, value);
}

static sh_result_t tube_set_option(entity_t *entity, option_id_t option, int32_t value) {
    return set_light_for_model(find_model(MODEL_LED_TUBE), entity, option, value);
}

static sh_result_t bulb_validate_option(const entity_t *entity, option_id_t option, int32_t value) {
    return validate_light_for_model(find_model(MODEL_LED_BULB), entity, option, value);
}

static sh_result_t bulb_set_option(entity_t *entity, option_id_t option, int32_t value) {
    return set_light_for_model(find_model(MODEL_LED_BULB), entity, option, value);
}

static sh_result_t ceiling_validate_option(const entity_t *entity, option_id_t option, int32_t value) {
    return validate_light_for_model(find_model(MODEL_CEILING_LIGHT), entity, option, value);
}

static sh_result_t ceiling_set_option(entity_t *entity, option_id_t option, int32_t value) {
    return set_light_for_model(find_model(MODEL_CEILING_LIGHT), entity, option, value);
}

static uint32_t light_get_power(const entity_t *entity, model_id_t id) {
    if (entity->health.percent == 0 || (entity->flags & ENTITY_FLAG_ON) == 0) {
        return 0;
    }
    return (find_model(id)->rated_watts * entity->data.light.brightness_percent + 99) / 100;
}

static uint32_t tube_get_power(const entity_t *entity) {
    return light_get_power(entity, MODEL_LED_TUBE);
}

static uint32_t bulb_get_power(const entity_t *entity) {
    return light_get_power(entity, MODEL_LED_BULB);
}

static uint32_t ceiling_get_power(const entity_t *entity) {
    return light_get_power(entity, MODEL_CEILING_LIGHT);
}

static sh_result_t door_on(entity_t *entity) {
    if (entity->health.percent == 0 || entity->data.door.position == DOOR_DESTROYED) {
        return SH_ENTITY_FAILED;
    }
    entity->flags |= ENTITY_FLAG_ON;
    return SH_OK;
}

static sh_result_t door_off(entity_t *entity) {
    entity->flags = 0;
    entity->data.door.motion_remaining_seconds = 0;
    entity->data.door.target = entity->data.door.position;
    return SH_OK;
}

static sh_result_t door_validate_option(const entity_t *entity, option_id_t option, int32_t value) {
    sh_result_t result = validate_option_value(find_model(MODEL_DOOR), option, value);
    if (result != SH_OK) {
        return result;
    }
    if (entity->health.percent == 0) {
        return SH_ENTITY_FAILED;
    }
    const door_data_t *door = &entity->data.door;
    if ((entity->flags & ENTITY_FLAG_RUNNING) != 0 || door->motion_remaining_seconds != 0) {
        return SH_ENTITY_BUSY;
    }
    if (option == OPTION_DOOR_OPEN) {
        return (entity->flags & ENTITY_FLAG_ON) == 0 || door->locked ? SH_INVALID_VALUE : SH_OK;
    }
    return value == 1 && door->position != DOOR_CLOSED ? SH_INVALID_VALUE : SH_OK;
}

static sh_result_t door_set_option(entity_t *entity, option_id_t option, int32_t value) {
    sh_result_t result = door_validate_option(entity, option, value);
    if (result != SH_OK) {
        return result;
    }
    door_data_t *door = &entity->data.door;
    if (option == OPTION_DOOR_LOCKED) {
        door->locked = (uint8_t)value;
    } else if (door->position != (door_position_t)value) {
        door->target = (door_position_t)value;
        door->motion_remaining_seconds = 5;
        entity->flags |= ENTITY_FLAG_RUNNING;
    }
    return SH_OK;
}

static uint32_t door_get_power(const entity_t *entity) {
    return entity->health.percent > 0 && (entity->flags & (ENTITY_FLAG_ON | ENTITY_FLAG_RUNNING)) == (ENTITY_FLAG_ON | ENTITY_FLAG_RUNNING) && entity->data.door.motion_remaining_seconds > 0 ? find_model(MODEL_DOOR)->rated_watts : 0;
}

static sh_result_t door_blast(entity_t *entity) {
    if (entity->health.percent == 0) {
        return SH_ENTITY_FAILED;
    }
    entity->flags = 0;
    entity->health.percent = 0;
    entity->data.door = (door_data_t){.position = DOOR_DESTROYED, .target = DOOR_DESTROYED};
    return SH_OK;
}

static sh_result_t model_status(const entity_t *entity, entity_status_t *out) {
    *out = (entity_status_t){.kind = entity->kind, .flags = entity->flags, .health_percent = entity->health.percent, .health_state = classify_health(entity->health.percent), .energy_ws = entity->energy_ws, .data = entity->data};
    return SH_OK;
}

static uint64_t model_get_energy(const entity_t *entity) {
    return entity->energy_ws;
}

static const model_ops_t fan_ops = {fan_on, fan_off, model_status, fan_get_power, model_get_energy, fan_validate_option, fan_set_option, NULL};
static const model_ops_t tube_ops = {light_on, light_off, model_status, tube_get_power, model_get_energy, tube_validate_option, tube_set_option, NULL};
static const model_ops_t bulb_ops = {light_on, light_off, model_status, bulb_get_power, model_get_energy, bulb_validate_option, bulb_set_option, NULL};
static const model_ops_t ceiling_ops = {light_on, light_off, model_status, ceiling_get_power, model_get_energy, ceiling_validate_option, ceiling_set_option, NULL};
static const model_ops_t door_ops = {door_on, door_off, model_status, door_get_power, model_get_energy, door_validate_option, door_set_option, door_blast};

const model_descriptor_t supported_models[SH_MODEL_COUNT] = {
    {.id = MODEL_FAN, .kind = ENTITY_FAN, .name = "Fan", .rated_watts = 60, .capabilities = CAP_FAN_SPEED | CAP_FAN_DIRECTION, .max_fan_speed = 5, .defaults.fan = {.speed = 3, .direction = FAN_FORWARD}, .ops = &fan_ops},
    {.id = MODEL_LED_TUBE, .kind = ENTITY_LIGHT, .name = "LED tube", .rated_watts = 20, .capabilities = CAP_BRIGHTNESS, .min_color_temperature_k = 4000, .max_color_temperature_k = 4000, .defaults.light = {.brightness_percent = 100, .color_temperature_k = 4000}, .ops = &tube_ops},
    {.id = MODEL_LED_BULB, .kind = ENTITY_LIGHT, .name = "LED bulb", .rated_watts = 9, .capabilities = CAP_BRIGHTNESS | CAP_COLOR_TEMPERATURE, .min_color_temperature_k = 2700, .max_color_temperature_k = 6500, .defaults.light = {.brightness_percent = 100, .color_temperature_k = 4000}, .ops = &bulb_ops},
    {.id = MODEL_CEILING_LIGHT, .kind = ENTITY_LIGHT, .name = "Ceiling light", .rated_watts = 40, .capabilities = CAP_BRIGHTNESS | CAP_COLOR_TEMPERATURE, .min_color_temperature_k = 2700, .max_color_temperature_k = 6500, .defaults.light = {.brightness_percent = 100, .color_temperature_k = 4000}, .ops = &ceiling_ops},
    {.id = MODEL_DOOR, .kind = ENTITY_DOOR, .name = "Automatic door", .rated_watts = 120, .capabilities = CAP_DOOR_OPEN_CLOSE | CAP_DOOR_LOCK | CAP_DOOR_BLAST, .defaults.door = {.position = DOOR_CLOSED, .target = DOOR_CLOSED}, .ops = &door_ops}};

sh_result_t validate_entity(const model_descriptor_t *model, const entity_t *entity) {
    if (model == NULL || entity == NULL || entity->kind != model->kind || !valid_name(entity->name, sizeof(entity->name)) || !valid_text(entity->location, sizeof(entity->location)) || entity->health.percent > 100 || (entity->flags & ~(ENTITY_FLAG_ON | ENTITY_FLAG_RUNNING)) != 0) {
        return SH_INVALID_VALUE;
    }
    bool on = (entity->flags & ENTITY_FLAG_ON) != 0;
    bool running = (entity->flags & ENTITY_FLAG_RUNNING) != 0;
    if ((running && !on) || (entity->health.percent == 0 && entity->flags != 0)) {
        return SH_INVALID_VALUE;
    }
    if (entity->kind == ENTITY_FAN) {
        return on == running && entity->data.fan.speed >= 1 && entity->data.fan.speed <= model->max_fan_speed && entity->data.fan.direction <= FAN_REVERSE ? SH_OK : SH_INVALID_VALUE;
    }
    if (entity->kind == ENTITY_LIGHT) {
        const light_data_t *light = &entity->data.light;
        return on == running && light->brightness_percent >= 1 && light->brightness_percent <= 100 && light->color_temperature_k >= model->min_color_temperature_k && light->color_temperature_k <= model->max_color_temperature_k ? SH_OK : SH_INVALID_VALUE;
    }
    const door_data_t *door = &entity->data.door;
    if (door->locked > 1 || door->position > DOOR_DESTROYED || door->target > DOOR_DESTROYED || (door->locked && door->position != DOOR_CLOSED)) {
        return SH_INVALID_VALUE;
    }
    if (door->position == DOOR_DESTROYED || door->target == DOOR_DESTROYED) {
        return door->position == DOOR_DESTROYED && door->target == DOOR_DESTROYED && entity->health.percent == 0 && entity->flags == 0 && door->locked == 0 && door->motion_remaining_seconds == 0 ? SH_OK : SH_INVALID_VALUE;
    }
    if (running) {
        return !door->locked && door->position != door->target && door->motion_remaining_seconds >= 1 && door->motion_remaining_seconds <= 5 ? SH_OK : SH_INVALID_VALUE;
    }
    return door->position == door->target && door->motion_remaining_seconds == 0 ? SH_OK : SH_INVALID_VALUE;
}

// code already went big, not going to add any other comments to this.
