// name : cli.c
// date : 2026-11-02
// std  : C 23 standard

#include "cli.h"
#include "control.h"
#include "home.h"
#include "logging.h"
#include "scene.h"
#include "simulation.h"
#include "storage.h"
#include <inttypes.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

const char *sh_result_string(sh_result_t result) {
    switch (result) {
    case SH_OK:
        return "Success";
    case SH_INVALID_ADDRESS:
        return "Invalid address or selector";
    case SH_GROUP_NOT_FOUND:
        return "Group not found";
    case SH_ENTITY_NOT_FOUND:
        return "Entity not found";
    case SH_UNSUPPORTED_MODEL:
        return "Unsupported model";
    case SH_UNSUPPORTED_OPERATION:
        return "Unsupported operation for this model";
    case SH_INVALID_VALUE:
        return "Invalid value or state (check ranges, scene name, and door power/lock)";
    case SH_ENTITY_FAILED:
        return "Entity has failed";
    case SH_ENTITY_BUSY:
        return "Entity is ON or moving and cannot perform this operation";
    case SH_GROUP_NOT_EMPTY:
        return "Group is not empty";
    case SH_SCENE_REFERENCE_EXISTS:
        return "A scene still references this target";
    case SH_CAPACITY_REACHED:
        return "No free slots available";
    case SH_OUT_OF_MEMORY:
        return "Out of memory";
    case SH_IO_ERROR:
        return "Input/output error";
    case SH_INVALID_FILE:
        return "Invalid or incompatible state file";
    default:
        return "Unknown error";
    }
}

static sh_result_t parse_unsigned(const char *text, uint64_t maximum, uint64_t *out) {
    if (text == NULL || text[0] == '\0') {
        return SH_INVALID_VALUE;
    }
    uint64_t value = 0;
    for (size_t index = 0; text[index] != '\0'; ++index) {
        if (text[index] < '0' || text[index] > '9') {
            return SH_INVALID_VALUE;
        }
        uint64_t digit = (uint64_t)(text[index] - '0');
        if (value > maximum / 10 || (value == maximum / 10 && digit > maximum % 10)) {
            return SH_INVALID_VALUE;
        }
        value = value * 10 + digit;
    }
    *out = value;
    return SH_OK;
}

static int hex_digit(char byte) {
    if (byte >= '0' && byte <= '9') {
        return byte - '0';
    }
    if (byte >= 'a' && byte <= 'f') {
        return byte - 'a' + 10;
    }
    if (byte >= 'A' && byte <= 'F') {
        return byte - 'A' + 10;
    }
    return -1;
}

static sh_result_t parse_hex(const char *text, size_t digits, uint16_t *out) {
    if (text == NULL || strlen(text) != digits) {
        return SH_INVALID_VALUE;
    }
    uint16_t value = 0;
    for (size_t index = 0; index < digits; ++index) {
        int digit = hex_digit(text[index]);
        if (digit < 0) {
            return SH_INVALID_VALUE;
        }
        value = (uint16_t)(value * 16 + digit);
    }
    *out = value;
    return SH_OK;
}

sh_result_t parse_group_id(const char *text, group_id_t *out) {
    uint16_t value;
    sh_result_t result = parse_hex(text, 2, &value);
    if (result != SH_OK || value == 0) {
        return SH_INVALID_ADDRESS;
    }
    *out = (group_id_t)value;
    return SH_OK;
}

sh_result_t parse_model_id(const char *text, model_id_t *out) {
    uint16_t value;
    sh_result_t result = parse_hex(text, 4, &value);
    if (result == SH_OK) {
        *out = (model_id_t)value;
    }
    return result;
}

sh_result_t parse_entity_address(const char *text, entity_address_t *out) {
    if (text == NULL || strlen(text) != 5 || text[2] != '.') {
        return SH_INVALID_ADDRESS;
    }
    char gid_text[3] = {text[0], text[1], 0};
    char uid_text[3] = {text[3], text[4], 0};
    group_id_t gid;
    uint16_t uid;
    if (parse_group_id(gid_text, &gid) != SH_OK || parse_hex(uid_text, 2, &uid) != SH_OK) {
        return SH_INVALID_ADDRESS;
    }
    *out = (entity_address_t){gid, (entity_id_t)uid};
    return SH_OK;
}

static const char *option_names[] = {"fan_speed", "fan_direction", "brightness", "color_temperature", "door_open", "door_locked"};

sh_result_t parse_option(const char *name, const char *value, option_id_t *out_option, int32_t *out_value) {
    for (size_t index = 0; index < sizeof(option_names) / sizeof(option_names[0]); ++index) {
        if (strcmp(name, option_names[index]) != 0) {
            continue;
        }
        int32_t parsed;
        if (index == OPTION_FAN_DIRECTION) {
            if (strcmp(value, "forward") == 0) {
                parsed = FAN_FORWARD;
            } else if (strcmp(value, "reverse") == 0) {
                parsed = FAN_REVERSE;
            } else {
                return SH_INVALID_VALUE;
            }
        } else {
            uint64_t numeric;
            if (parse_unsigned(value, INT32_MAX, &numeric) != SH_OK) {
                return SH_INVALID_VALUE;
            }
            parsed = (int32_t)numeric;
        }
        *out_option = (option_id_t)index;
        *out_value = parsed;
        return SH_OK;
    }
    return SH_UNSUPPORTED_OPERATION;
}

sh_result_t parse_seconds(const char *text, uint64_t *out) {
    return parse_unsigned(text, UINT64_MAX, out);
}

void print_help(FILE *out) {
    fputs("SmartHome device simulator\n"
          "Usage: smarthome <command>\n\n"
          "  help\n"
          "  models list\n"
          "  groups list\n"
          "  entity list [gid]\n"
          "  create group | create entity | create scene\n"
          "  remove group <gid> | remove entity <gid.uid>\n"
          "  on | off | toggle | status | get_power | get_energy | options <gid.uid>\n"
          "  set <gid.uid> <option> <value>\n"
          "  blast <gid.uid>                  Destroy one door\n"
          "  tick <seconds>                    Advance simulated time\n"
          "  energy\n"
          "  scenes list | scenes show <name>\n"
          "  scenes apply <name> | scenes remove <name>\n"
          "  logging on | logging off\n\n"
          "Addresses: two hex digits per part, for example 01.0A. UID 00 selects a group.\n"
          "Options: fan_speed, fan_direction (forward/reverse), brightness,\n"
          "         color_temperature, door_open (0/1), door_locked (0/1).\n"
          "Creation is interactive. Quote scene names containing spaces.\n"
          "Time advances only through tick. Energy is stored in watt-seconds.\n",
          out);
}

static const char *kind_name(entity_kind_t kind) {
    switch (kind) {
    case ENTITY_FAN:
        return "FAN";
    case ENTITY_LIGHT:
        return "LIGHT";
    case ENTITY_DOOR:
        return "DOOR";
    default:
        return "NONE";
    }
}

static const char *position_name(door_position_t position) {
    switch (position) {
    case DOOR_CLOSED:
        return "CLOSED";
    case DOOR_OPEN:
        return "OPEN";
    case DOOR_DESTROYED:
        return "DESTROYED";
    default:
        return "INVALID";
    }
}

void list_models(FILE *out) {
    fputs("MODEL NAME             TYPE   RATED POWER AND DEFAULTS\n", out);
    for (size_t index = 0; index < SH_MODEL_COUNT; ++index) {
        const model_descriptor_t *model = &supported_models[index];
        fprintf(out, "%04X  %-16s %-6s %u W", (unsigned)model->id, model->name, kind_name(model->kind), model->rated_watts);
        if (model->kind == ENTITY_FAN) {
            fprintf(out, "; speed 1-%u (default %u); direction forward/reverse\n", model->max_fan_speed, model->defaults.fan.speed);
        } else if (model->kind == ENTITY_LIGHT) {
            fprintf(out, "; brightness 1-100%% (default 100%%); temperature %u-%u K (default %u K)\n", model->min_color_temperature_k, model->max_color_temperature_k, model->defaults.light.color_temperature_k);
        } else {
            fputs(" while moving; open/close, lock/unlock, blast; default closed/unlocked\n", out);
        }
    }
}

void list_groups(const home_t *home, FILE *out) {
    fprintf(out, "GID NAME MODEL ENTITIES\n");
    for (size_t index = 0; index < SH_GROUP_SLOTS; ++index) {
        const group_t *group = home->groups[index];
        if (group != NULL) {
            fprintf(out, "%02X %s %04X %u / 255\n", (unsigned)group->gid, group->name, (unsigned)group->model, group->entity_count);
        }
    }
    if (home->group_count == 0) {
        fputs("No groups. Create a group first.\n", out);
    }
}

sh_result_t list_entities(const home_t *home, group_id_t gid, FILE *out) {
    if (gid != 0) {
        const group_t *group;
        sh_result_t result = find_group_const(home, gid, &group);
        if (result != SH_OK) {
            return result;
        }
    }
    fputs("ADDRESS NAME MODEL LOCATION\n", out);
    bool found = false;
    for (size_t group_index = 0; group_index < SH_GROUP_SLOTS; ++group_index) {
        const group_t *group = home->groups[group_index];
        if (group == NULL || (gid != 0 && group->gid != gid)) {
            continue;
        }
        for (size_t index = 0; index < SH_ENTITY_SLOTS; ++index) {
            const entity_t *entity = &group->entities[index];
            if (entity->kind != ENTITY_NONE) {
                fprintf(out, "%02X.%02X %s %04X %s\n", (unsigned)group->gid, (unsigned)(index + 1), entity->name, (unsigned)group->model, entity->location[0] ? entity->location : "(unspecified)");
                found = true;
            }
        }
    }
    if (!found) {
        fputs("No entities.\n", out);
    }
    return ferror(out) ? SH_IO_ERROR : SH_OK;
}

static sh_result_t display_one_status(const home_t *home, entity_address_t address, FILE *out) {
    entity_status_t status;
    sh_result_t result = get_device_status(home, address, &status);
    if (result != SH_OK) {
        return result;
    }
    const group_t *group = home->groups[address.gid - 1];
    const entity_t *entity = &group->entities[address.uid - 1];
    const model_descriptor_t *model = find_model(group->model);
    fprintf(out, "Address: %02X.%02X\nName: %s\nLocation: %s\nModel: %04X - %s\n", (unsigned)address.gid, (unsigned)address.uid, entity->name, entity->location[0] ? entity->location : "(unspecified)", (unsigned)model->id, model->name);
    fprintf(out, "Power state: %s\nRunning: %s\n", status.flags & ENTITY_FLAG_ON ? "ON" : "OFF", status.flags & ENTITY_FLAG_RUNNING ? "YES" : "NO");
    if (status.kind == ENTITY_FAN) {
        fprintf(out, "Speed: %u\nDirection: %s\n", status.data.fan.speed, status.data.fan.direction == FAN_FORWARD ? "FORWARD" : "REVERSE");
    } else if (status.kind == ENTITY_LIGHT) {
        fprintf(out, "Brightness: %u%%\nColor temperature: %u K\n", status.data.light.brightness_percent, status.data.light.color_temperature_k);
    } else {
        fprintf(out, "Position: %s\nTarget: %s\nLocked: %s\nMotion remaining: %u seconds\n", position_name(status.data.door.position), position_name(status.data.door.target), status.data.door.locked ? "YES" : "NO", status.data.door.motion_remaining_seconds);
    }
    const char *health = status.health_state == HEALTH_FAILED ? "FAILED" : status.health_state == HEALTH_DEGRADED ? "DEGRADED"
                                                                                                                  : "GOOD";
    fprintf(out, "Health: %u%% - %s\nOperating time: %" PRIu64 " seconds\nPower draw: %u W\nEnergy consumed: %.6f Wh\nEnergy stored: %" PRIu64 " Ws\n", status.health_percent, health, entity->health.operating_seconds, status.power_watts, energy_to_wh(status.energy_ws), status.energy_ws);
    return ferror(out) ? SH_IO_ERROR : SH_OK;
}

sh_result_t display_device_status(const home_t *home, entity_address_t target, FILE *out) {
    if (target.uid != 0) {
        return display_one_status(home, target, out);
    }
    const group_t *group;
    sh_result_t result = find_group_const(home, target.gid, &group);
    if (result != SH_OK) {
        return result;
    }
    if (group->entity_count == 0) {
        fputs("No entities.\n", out);
    }
    unsigned on_count = 0;
    for (size_t index = 0; index < SH_ENTITY_SLOTS; ++index) {
        if (group->entities[index].kind != ENTITY_NONE) {
            result = display_one_status(home, (entity_address_t){target.gid, (entity_id_t)(index + 1)}, out);
            if (result != SH_OK) {
                return result;
            }
            fputc('\n', out);
            on_count += (group->entities[index].flags & ENTITY_FLAG_ON) != 0;
        }
    }
    if (group->entity_count != 0) {
        fprintf(out, "Group %02X power state: %s\n", (unsigned)target.gid, on_count == 0 ? "OFF" : on_count == group->entity_count ? "ON"
                                                                                                                                   : "MIXED");
    }
    return ferror(out) ? SH_IO_ERROR : SH_OK;
}

sh_result_t display_options(const home_t *home, entity_address_t target, FILE *out) {
    const group_t *group;
    sh_result_t result = find_group_const(home, target.gid, &group);
    if (result != SH_OK) {
        return result;
    }
    if (target.uid != 0) {
        const entity_t *entity;
        result = find_entity_const(home, target, &entity);
        if (result != SH_OK) {
            return result;
        }
    }
    const model_descriptor_t *model = find_model(group->model);
    if (model == NULL) {
        return SH_UNSUPPORTED_MODEL;
    }
    fprintf(out, "Options for %04X - %s:\n", (unsigned)model->id, model->name);
    if (model->capabilities & CAP_FAN_SPEED) {
        fprintf(out, "fan_speed: 1-%u\nfan_direction: forward/reverse\n", model->max_fan_speed);
    }
    if (model->capabilities & CAP_BRIGHTNESS) {
        fputs("brightness: 1-100\n", out);
    }
    if (model->capabilities & CAP_COLOR_TEMPERATURE) {
        fprintf(out, "color_temperature: %u-%u K\n", model->min_color_temperature_k, model->max_color_temperature_k);
    }
    if (model->capabilities & CAP_DOOR_OPEN_CLOSE) {
        fputs("door_open: 0/1 (powered, unlocked, stationary)\ndoor_locked: 0/1 (locking requires closed and stationary)\n", out);
    }
    return ferror(out) ? SH_IO_ERROR : SH_OK;
}

sh_result_t display_energy_summary(const home_t *home, FILE *out) {
    uint64_t total;
    sh_result_t result = get_total_energy(home, &total);
    if (result != SH_OK) {
        return result;
    }
    fprintf(out, "Live energy: %.6f Wh\nRetired energy: %.6f Wh\nLifetime energy: %.6f Wh\nLifetime energy: %.9f kWh\nSimulated time: %" PRIu64 " seconds\nLogging: %s\n", energy_to_wh(total - home->retired_energy_ws), energy_to_wh(home->retired_energy_ws), energy_to_wh(total), energy_to_kwh(total), home->simulated_seconds, home->logging_on ? "ON" : "OFF");
    return ferror(out) ? SH_IO_ERROR : SH_OK;
}

void list_scenes(const home_t *home, FILE *out) {
    for (size_t index = 0; index < SH_MAX_SCENES; ++index) {
        if (home->scenes[index].present) {
            fprintf(out, "%s: %u actions\n", home->scenes[index].name, home->scenes[index].action_count);
        }
    }
    if (home->scene_count == 0) {
        fputs("No scenes.\n", out);
    }
}

sh_result_t display_scene(const home_t *home, const char *name, FILE *out) {
    const scene_t *scene = find_scene(home, name);
    if (scene == NULL) {
        return SH_INVALID_VALUE;
    }
    fprintf(out, "Scene: %s\n", scene->name);
    for (size_t index = 0; index < scene->action_count; ++index) {
        const scene_action_t *action = &scene->actions[index];
        fprintf(out, "%zu. %s %02X.%02X", index + 1, action->action == SCENE_ACTION_POWER_ON ? "POWER_ON" : action->action == SCENE_ACTION_POWER_OFF ? "POWER_OFF"
                                                                                                                                                     : "SET_OPTION",
                (unsigned)action->target.gid, (unsigned)action->target.uid);
        if (action->action == SCENE_ACTION_SET_OPTION) {
            fprintf(out, " %s ", option_names[action->option]);
            if (action->option == OPTION_FAN_DIRECTION) {
                fputs(action->value == FAN_FORWARD ? "forward" : "reverse", out);
            } else {
                fprintf(out, "%" PRId32, action->value);
            }
        }
        fputc('\n', out);
    }
    return ferror(out) ? SH_IO_ERROR : SH_OK;
}

static sh_result_t read_input(FILE *in, FILE *out, const char *prompt, char *buffer, size_t capacity) {
    if (fputs(prompt, out) == EOF || fflush(out) != 0) {
        return SH_IO_ERROR;
    }
    size_t length = 0;
    bool invalid = false;
    int byte;
    while ((byte = fgetc(in)) != EOF && byte != '\n') {
        if (byte == 0 || length + 1 >= capacity) {
            invalid = true;
        } else {
            buffer[length++] = (char)byte;
        }
    }
    if (ferror(in)) {
        return SH_IO_ERROR;
    }
    if (invalid || (byte == EOF && length == 0)) {
        return SH_INVALID_VALUE;
    }
    if (length > 0 && buffer[length - 1] == '\r') {
        --length;
    }
    buffer[length] = '\0';
    return SH_OK;
}

sh_result_t create_group_menu(home_t *home, FILE *in, FILE *out) {
    char name[SH_NAME_SIZE];
    char text[32];
    sh_result_t result = read_input(in, out, "Group name: ", name, sizeof(name));
    if (result != SH_OK) {
        return result;
    }
    list_models(out);
    result = read_input(in, out, "Model (four hex digits): ", text, sizeof(text));
    model_id_t model;
    if (result != SH_OK) {
        return result;
    }
    result = parse_model_id(text, &model);
    group_id_t gid;
    return result == SH_OK ? create_group(home, name, model, &gid) : result;
}

sh_result_t create_entity_menu(home_t *home, FILE *in, FILE *out) {
    list_groups(home, out);
    if (home->group_count == 0) {
        return SH_GROUP_NOT_FOUND;
    }
    char text[32];
    char name[SH_NAME_SIZE];
    char location[SH_LOCATION_SIZE];
    sh_result_t result = read_input(in, out, "Group (two hex digits): ", text, sizeof(text));
    if (result != SH_OK) {
        return result;
    }
    group_id_t gid;
    result = parse_group_id(text, &gid);
    if (result != SH_OK) {
        return result;
    }
    result = read_input(in, out, "Entity name: ", name, sizeof(name));
    if (result == SH_OK) {
        result = read_input(in, out, "Location [optional]: ", location, sizeof(location));
    }
    entity_address_t address;
    return result == SH_OK ? create_entity(home, gid, name, location, &address) : result;
}

sh_result_t create_scene_menu(home_t *home, FILE *in, FILE *out) {
    char name[SH_NAME_SIZE];
    char text[64];
    sh_result_t result = read_input(in, out, "Scene name: ", name, sizeof(name));
    if (result == SH_OK) {
        result = read_input(in, out, "Action count (1-32): ", text, sizeof(text));
    }
    uint64_t count;
    if (result != SH_OK) {
        return result;
    }
    if (parse_unsigned(text, SH_MAX_SCENE_ACTIONS, &count) != SH_OK || count == 0) {
        return SH_INVALID_VALUE;
    }
    scene_action_t actions[SH_MAX_SCENE_ACTIONS] = {0};
    for (size_t index = 0; index < count; ++index) {
        char prompt[96];
        snprintf(prompt, sizeof(prompt), "Action %zu type (power_on/power_off/set_option): ", index + 1);
        result = read_input(in, out, prompt, text, sizeof(text));
        if (result != SH_OK) {
            return result;
        }
        if (strcmp(text, "power_on") == 0) {
            actions[index].action = SCENE_ACTION_POWER_ON;
        } else if (strcmp(text, "power_off") == 0) {
            actions[index].action = SCENE_ACTION_POWER_OFF;
        } else if (strcmp(text, "set_option") == 0) {
            actions[index].action = SCENE_ACTION_SET_OPTION;
        } else {
            return SH_INVALID_VALUE;
        }
        result = read_input(in, out, "Target (gid.uid): ", text, sizeof(text));
        if (result != SH_OK) {
            return result;
        }
        result = parse_entity_address(text, &actions[index].target);
        if (result != SH_OK) {
            return result;
        }
        if (actions[index].action == SCENE_ACTION_SET_OPTION) {
            char option[64];
            result = read_input(in, out, "Option: ", option, sizeof(option));
            if (result == SH_OK) {
                result = read_input(in, out, "Value: ", text, sizeof(text));
            }
            if (result != SH_OK) {
                return result;
            }
            result = parse_option(option, text, &actions[index].option, &actions[index].value);
            if (result != SH_OK) {
                return result;
            }
        }
    }
    return create_scene(home, name, actions, (size_t)count);
}

typedef enum {
    COMMAND_HELP,
    COMMAND_MODELS,
    COMMAND_GROUPS,
    COMMAND_ENTITIES,
    COMMAND_CREATE_GROUP,
    COMMAND_CREATE_ENTITY,
    COMMAND_CREATE_SCENE,
    COMMAND_REMOVE_GROUP,
    COMMAND_REMOVE_ENTITY,
    COMMAND_ON,
    COMMAND_OFF,
    COMMAND_TOGGLE,
    COMMAND_STATUS,
    COMMAND_POWER,
    COMMAND_ENERGY,
    COMMAND_OPTIONS,
    COMMAND_SET,
    COMMAND_BLAST,
    COMMAND_TICK,
    COMMAND_TOTAL_ENERGY,
    COMMAND_SCENES,
    COMMAND_SCENE_SHOW,
    COMMAND_SCENE_APPLY,
    COMMAND_SCENE_REMOVE,
    COMMAND_LOGGING
} command_kind_t;

typedef struct {
    command_kind_t kind;
    entity_address_t target;
    group_id_t gid;
    option_id_t option;
    int32_t value;
    uint64_t seconds;
    const char *name;
    bool enabled;
    bool mutation;
} command_t;

static bool parse_command(int argc, char *argv[], command_t *out) {
    command_t command = {0};
    if (argc == 1 || (argc == 2 && strcmp(argv[1], "help") == 0)) {
        command.kind = COMMAND_HELP;
    } else if (argc == 3 && strcmp(argv[1], "models") == 0 && strcmp(argv[2], "list") == 0) {
        command.kind = COMMAND_MODELS;
    } else if (argc == 3 && strcmp(argv[1], "groups") == 0 && strcmp(argv[2], "list") == 0) {
        command.kind = COMMAND_GROUPS;
    } else if ((argc == 3 || argc == 4) && strcmp(argv[1], "entity") == 0 && strcmp(argv[2], "list") == 0) {
        command.kind = COMMAND_ENTITIES;
        if (argc == 4 && parse_group_id(argv[3], &command.gid) != SH_OK) {
            return false;
        }
    } else if (argc == 3 && strcmp(argv[1], "create") == 0) {
        command.mutation = true;
        if (strcmp(argv[2], "group") == 0) {
            command.kind = COMMAND_CREATE_GROUP;
        } else if (strcmp(argv[2], "entity") == 0) {
            command.kind = COMMAND_CREATE_ENTITY;
        } else if (strcmp(argv[2], "scene") == 0) {
            command.kind = COMMAND_CREATE_SCENE;
        } else {
            return false;
        }
    } else if (argc == 4 && strcmp(argv[1], "remove") == 0) {
        command.mutation = true;
        if (strcmp(argv[2], "group") == 0 && parse_group_id(argv[3], &command.gid) == SH_OK) {
            command.kind = COMMAND_REMOVE_GROUP;
        } else if (strcmp(argv[2], "entity") == 0 && parse_entity_address(argv[3], &command.target) == SH_OK) {
            command.kind = COMMAND_REMOVE_ENTITY;
        } else {
            return false;
        }
    } else if (argc == 2 && strcmp(argv[1], "energy") == 0) {
        command.kind = COMMAND_TOTAL_ENERGY;
    } else if (argc == 3 && strcmp(argv[1], "tick") == 0) {
        command.kind = COMMAND_TICK;
        command.mutation = true;
        if (parse_seconds(argv[2], &command.seconds) != SH_OK) {
            return false;
        }
    } else if (argc == 3 && strcmp(argv[1], "logging") == 0 && (strcmp(argv[2], "on") == 0 || strcmp(argv[2], "off") == 0)) {
        command.kind = COMMAND_LOGGING;
        command.mutation = true;
        command.enabled = strcmp(argv[2], "on") == 0;
    } else if (argc == 3 && strcmp(argv[1], "scenes") == 0 && strcmp(argv[2], "list") == 0) {
        command.kind = COMMAND_SCENES;
    } else if (argc == 4 && strcmp(argv[1], "scenes") == 0) {
        command.name = argv[3];
        if (strcmp(argv[2], "show") == 0) {
            command.kind = COMMAND_SCENE_SHOW;
        } else if (strcmp(argv[2], "apply") == 0) {
            command.kind = COMMAND_SCENE_APPLY;
            command.mutation = true;
        } else if (strcmp(argv[2], "remove") == 0) {
            command.kind = COMMAND_SCENE_REMOVE;
            command.mutation = true;
        } else {
            return false;
        }
    } else if (argc == 5 && strcmp(argv[1], "set") == 0) {
        command.kind = COMMAND_SET;
        command.mutation = true;
        if (parse_entity_address(argv[2], &command.target) != SH_OK || parse_option(argv[3], argv[4], &command.option, &command.value) != SH_OK) {
            return false;
        }
    } else if (argc == 3) {
        const char *names[] = {"on", "off", "toggle", "status", "get_power", "get_energy", "options", "blast"};
        const command_kind_t kinds[] = {COMMAND_ON, COMMAND_OFF, COMMAND_TOGGLE, COMMAND_STATUS, COMMAND_POWER, COMMAND_ENERGY, COMMAND_OPTIONS, COMMAND_BLAST};
        bool found = false;
        for (size_t index = 0; index < sizeof(names) / sizeof(names[0]); ++index) {
            if (strcmp(argv[1], names[index]) == 0) {
                command.kind = kinds[index];
                command.mutation = index <= 2 || index == 7;
                found = true;
                break;
            }
        }
        if (!found || parse_entity_address(argv[2], &command.target) != SH_OK) {
            return false;
        }
    } else {
        return false;
    }
    *out = command;
    return true;
}

static sh_result_t execute_command(home_t *home, const command_t *command, char *message, size_t capacity) {
    switch (command->kind) {
    case COMMAND_MODELS:
        list_models(stdout);
        return SH_OK;
    case COMMAND_GROUPS:
        list_groups(home, stdout);
        return SH_OK;
    case COMMAND_ENTITIES:
        return list_entities(home, command->gid, stdout);
    case COMMAND_STATUS:
        return display_device_status(home, command->target, stdout);
    case COMMAND_OPTIONS:
        return display_options(home, command->target, stdout);
    case COMMAND_TOTAL_ENERGY:
        return display_energy_summary(home, stdout);
    case COMMAND_SCENES:
        list_scenes(home, stdout);
        return SH_OK;
    case COMMAND_SCENE_SHOW:
        return display_scene(home, command->name, stdout);
    case COMMAND_POWER:
    case COMMAND_ENERGY: {
        uint64_t amount;
        sh_result_t result = command->kind == COMMAND_POWER ? get_power(home, command->target, &amount) : get_energy(home, command->target, &amount);
        if (result == SH_OK) {
            if (command->target.uid == 0 && home->groups[command->target.gid - 1]->entity_count == 0) {
                puts("No entities.");
            }
            printf("Target %02X.%02X %s: ", (unsigned)command->target.gid, (unsigned)command->target.uid, command->kind == COMMAND_POWER ? "power draw" : "energy consumed");
            if (command->kind == COMMAND_POWER) {
                printf("%" PRIu64 " W\n", amount);
            } else {
                printf("%.6f Wh (%" PRIu64 " Ws)\n", energy_to_wh(amount), amount);
            }
        }
        return result;
    }
    case COMMAND_CREATE_GROUP: {
        size_t index = 0;
        while (index < SH_GROUP_SLOTS && home->groups[index] != NULL) {
            ++index;
        }
        sh_result_t result = create_group_menu(home, stdin, stdout);
        if (result == SH_OK) {
            snprintf(message, capacity, "Created group %02X: %s", (unsigned)(index + 1), home->groups[index]->name);
        }
        return result;
    }
    case COMMAND_CREATE_ENTITY: {
        uint16_t counts[SH_GROUP_SLOTS] = {0};
        entity_id_t slots[SH_GROUP_SLOTS] = {0};
        for (size_t index = 0; index < SH_GROUP_SLOTS; ++index) {
            if (home->groups[index] == NULL) {
                continue;
            }
            counts[index] = home->groups[index]->entity_count;
            for (size_t slot = 0; slot < SH_ENTITY_SLOTS; ++slot) {
                if (home->groups[index]->entities[slot].kind == ENTITY_NONE) {
                    slots[index] = (entity_id_t)(slot + 1);
                    break;
                }
            }
        }
        sh_result_t result = create_entity_menu(home, stdin, stdout);
        if (result == SH_OK) {
            for (size_t index = 0; index < SH_GROUP_SLOTS; ++index) {
                if (home->groups[index] != NULL && home->groups[index]->entity_count > counts[index]) {
                    snprintf(message, capacity, "Created entity %02X.%02X: %s", (unsigned)(index + 1), (unsigned)slots[index], home->groups[index]->entities[slots[index] - 1].name);
                    break;
                }
            }
        }
        return result;
    }
    case COMMAND_CREATE_SCENE: {
        size_t index = 0;
        while (index < SH_MAX_SCENES && home->scenes[index].present) {
            ++index;
        }
        sh_result_t result = create_scene_menu(home, stdin, stdout);
        if (result == SH_OK) {
            snprintf(message, capacity, "Created scene: %s", home->scenes[index].name);
        }
        return result;
    }
    case COMMAND_REMOVE_GROUP:
        return remove_group(home, command->gid);
    case COMMAND_REMOVE_ENTITY:
        return remove_entity(home, command->target);
    case COMMAND_ON:
        return power_on(home, command->target);
    case COMMAND_OFF:
        return power_off(home, command->target);
    case COMMAND_TOGGLE:
        return toggle_device_flag(home, command->target, ENTITY_FLAG_ON);
    case COMMAND_SET:
        return set_device_option(home, command->target, command->option, command->value);
    case COMMAND_BLAST:
        return blast_device(home, command->target);
    case COMMAND_TICK:
        return advance_time(home, command->seconds);
    case COMMAND_SCENE_APPLY:
        return apply_scene(home, command->name);
    case COMMAND_SCENE_REMOVE:
        return remove_scene(home, command->name);
    case COMMAND_LOGGING:
        return set_logging(home, command->enabled);
    default:
        return SH_INVALID_VALUE;
    }
}

int run_cli(int argc, char *argv[]) {
    command_t command;
    if (!parse_command(argc, argv, &command)) {
        fputs("Invalid command or argument syntax. Run smarthome help for usage.\n", stderr);
        return 2;
    }
    if (command.kind == COMMAND_HELP) {
        print_help(stdout);
        return fflush(stdout) != 0 || ferror(stdout) ? 1 : 0;
    }
    app_paths_t paths;
    sh_result_t result = resolve_app_paths(&paths);
    if (result != SH_OK) {
        fputs("Error: cannot resolve state/cache paths. Set HOME or absolute XDG paths.\n", stderr);
        return 1;
    }
    home_t home = {0};
    result = load_state(&home, paths.state_file);
    if (result != SH_OK) {
        fprintf(stderr, "Error loading %s: %s.\n", paths.state_file, sh_result_string(result));
        return 1;
    }
    bool previous_logging = home.logging_on;
    uint64_t previous_clock = home.simulated_seconds;
    char message[256] = "Command completed.";
    result = execute_command(&home, &command, message, sizeof(message));
    if (fflush(stdout) != 0 || ferror(stdout)) {
        result = SH_IO_ERROR;
    }
    bool saved = false;
    if (result == SH_OK && command.mutation) {
        result = save_state(&home, paths.state_file);
        saved = result == SH_OK;
    }
    bool record_enabled = previous_logging || (saved && home.logging_on);
    home_t log_home = home;
    if (!saved && command.mutation) {
        log_home.simulated_seconds = previous_clock;
    }
    if (log_command(&log_home, &paths, record_enabled, argc, argv, result) != SH_OK) {
        fputs("Warning: unable to append command log.\n", stderr);
    }
    if (saved && log_energy_usage(&home, &paths) != SH_OK) {
        fputs("Warning: state saved, but unable to append energy log.\n", stderr);
    }
    if (result == SH_OK && command.mutation) {
        puts(message);
        if (command.kind == COMMAND_TICK) {
            printf("Advanced simulation by %" PRIu64 " seconds.\nSimulated time: %" PRIu64 " seconds\n", command.seconds, home.simulated_seconds);
        } else if (command.kind == COMMAND_LOGGING) {
            printf("Logging: %s\n", home.logging_on ? "ON" : "OFF");
        } else if (command.kind == COMMAND_SCENE_APPLY) {
            printf("Applied scene: %s\n", command.name);
        } else if (command.target.gid != 0 && command.target.uid == 0 && command.kind != COMMAND_REMOVE_ENTITY && command.kind != COMMAND_BLAST && home.groups[command.target.gid - 1] != NULL && home.groups[command.target.gid - 1]->entity_count == 0) {
            puts("No entities.");
        }
    } else if (result != SH_OK) {
        if (feof(stdin) && (command.kind == COMMAND_CREATE_GROUP || command.kind == COMMAND_CREATE_ENTITY || command.kind == COMMAND_CREATE_SCENE)) {
            fputs("Cancelled: input ended before a valid request was completed.\n", stderr);
        } else {
            fprintf(stderr, "Error (%s): %s.\n", argv[1], sh_result_string(result));
        }
        if (command.kind == COMMAND_SCENE_APPLY) {
            fputs("No scene changes were committed.\n", stderr);
        }
    }
    if (fflush(stdout) != 0 || ferror(stdout)) {
        if (saved) {
            fputs("Error: state was saved, but writing the result failed.\n", stderr);
        }
        result = SH_IO_ERROR;
    }
    destroy_home(&home);
    return result == SH_OK ? 0 : 1;
}
