// name : storage.c
// date : 2026-11-14
// std  : C 23 standard

#include "storage.h"
#include "control.h"
#include "home.h"
#include "scene.h"
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// a function to tell if the text is empty or not;
// if text[index] is not zero, then return false;
static bool zero_text(const char *text, size_t size) {
    for (size_t index = 0; index < size; ++index) {
        if (text[index] != 0) {
            return false;
        }
    }
    return true;
}

// another wrapper fucntion around the entity to check if the entity is empty;
static bool empty_entity(const entity_t *entity) {
    return zero_text(entity->name, sizeof(entity->name)) && zero_text(entity->location, sizeof(entity->location)) && entity->flags == 0 && entity->health.percent == 0 && entity->health.operating_seconds == 0 && entity->energy_ws == 0 && entity->data.door.position == 0 && entity->data.door.target == 0 && entity->data.door.locked == 0 && entity->data.door.motion_remaining_seconds == 0;
}

// validate if the home is empty or not; this is done with help of AI; after running into some unexplanable errors;
sh_result_t validate_home(const home_t *home) {
    uint16_t group_count = 0;
    uint16_t scene_count = 0;
    for (size_t group_index = 0; group_index < SH_GROUP_SLOTS; ++group_index) {
        const group_t *group = home->groups[group_index];
        if (group == NULL) {
            continue;
        }
        ++group_count;
        const model_descriptor_t *model = find_model(group->model);
        if (group->gid != group_index + 1 || model == NULL || !valid_name(group->name, sizeof(group->name))) {
            return SH_INVALID_VALUE;
        }
        uint16_t entity_count = 0;
        for (size_t index = 0; index < SH_ENTITY_SLOTS; ++index) {
            const entity_t *entity = &group->entities[index];
            if (entity->kind == ENTITY_NONE) {
                if (!empty_entity(entity)) {
                    return SH_INVALID_VALUE;
                }
            } else {
                ++entity_count;
                if (validate_entity(model, entity) != SH_OK || entity->health.operating_seconds > home->simulated_seconds) {
                    return SH_INVALID_VALUE;
                }
            }
        }
        if (entity_count != group->entity_count) {
            return SH_INVALID_VALUE;
        }
    }
    for (size_t index = 0; index < SH_MAX_SCENES; ++index) {
        const scene_t *scene = &home->scenes[index];
        if (!scene->present) {
            if (scene->action_count != 0 || !zero_text(scene->name, sizeof(scene->name))) {
                return SH_INVALID_VALUE;
            }
            for (size_t action_index = 0; action_index < SH_MAX_SCENE_ACTIONS; ++action_index) {
                const scene_action_t *action = &scene->actions[action_index];
                if (action->target.gid || action->target.uid || action->action || action->option || action->value) {
                    return SH_INVALID_VALUE;
                }
            }
        } else {
            ++scene_count;
            if (validate_scene(home, scene) != SH_OK) {
                return SH_INVALID_VALUE;
            }
            for (size_t earlier = 0; earlier < index; ++earlier) {
                if (home->scenes[earlier].present && strcmp(home->scenes[earlier].name, scene->name) == 0) {
                    return SH_INVALID_VALUE;
                }
            }
        }
    }
    uint64_t total;
    return group_count == home->group_count && scene_count == home->scene_count && get_total_energy(home, &total) == SH_OK ? SH_OK : SH_INVALID_VALUE;
}

static sh_result_t build_path(char *out, size_t capacity, const char *base_variable, const char *fallback, const char *suffix) {
    const char *base = getenv(base_variable);
    int length;
    if (base != NULL && base[0] == '/') {
        length = snprintf(out, capacity, "%s/%s", base, suffix);
    } else {
        const char *home = getenv("HOME");
        if (home == NULL || home[0] != '/') {
            return SH_IO_ERROR;
        }
        length = snprintf(out, capacity, "%s/%s/%s", home, fallback, suffix);
    }
    return length >= 0 && (size_t)length < capacity ? SH_OK : SH_IO_ERROR;
}

sh_result_t resolve_app_paths(app_paths_t *out) {
    app_paths_t paths = {0};
    sh_result_t result = build_path(paths.state_file, sizeof(paths.state_file), "XDG_STATE_HOME", ".local/state", "smarthome/state.bin");
    if (result == SH_OK) {
        result = build_path(paths.log_directory, sizeof(paths.log_directory), "XDG_CACHE_HOME", ".cache", "smarthome/logs");
    }
    if (result == SH_OK) {
        *out = paths;
    }
    return result;
}

sh_result_t ensure_directory(const char *path) {
    if (!valid_text(path, SH_PATH_SIZE) || path[0] != '/') {
        return SH_IO_ERROR;
    }
    char copy[SH_PATH_SIZE];
    memcpy(copy, path, strlen(path) + 1);
    size_t length = strlen(copy);
    for (size_t index = 1; index <= length; ++index) {
        if (copy[index] != '/' && copy[index] != '\0') {
            continue;
        }
        char saved = copy[index];
        copy[index] = '\0';
        if (mkdir(copy, 0700) != 0 && errno != EEXIST) {
            return SH_IO_ERROR;
        }
        struct stat status;
        if (stat(copy, &status) != 0 || !S_ISDIR(status.st_mode)) {
            return SH_IO_ERROR;
        }
        copy[index] = saved;
    }
    return SH_OK;
}

static sh_result_t ensure_parent_directory(const char *path) {
    if (!valid_text(path, SH_PATH_SIZE)) {
        return SH_IO_ERROR;
    }
    char parent[SH_PATH_SIZE];
    memcpy(parent, path, strlen(path) + 1);
    char *slash = strrchr(parent, '/');
    if (slash == NULL) {
        return SH_OK;
    }
    if (slash == parent) {
        return SH_OK;
    }
    *slash = '\0';
    return ensure_directory(parent);
}

sh_result_t ensure_app_directories(const app_paths_t *paths) {
    sh_result_t result = ensure_parent_directory(paths->state_file);
    return result == SH_OK ? ensure_directory(paths->log_directory) : result;
}

sh_result_t load_state(home_t *out, const char *path) {
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        if (errno == ENOENT) {
            init_devices(out);
            return SH_OK;
        }
        return SH_IO_ERROR;
    }
    home_t working;
    init_devices(&working);
    state_file_header_t header;
    const uint8_t signature[8] = {'S', 'M', 'H', 'M', 0, 0, 0, 0};
    sh_result_t result = SH_INVALID_FILE;
    if (fread(&header, sizeof(header), 1, file) != 1) {
        result = ferror(file) ? SH_IO_ERROR : SH_INVALID_FILE;
        goto finish;
    }
    if (memcmp(header.signature, signature, sizeof(signature)) != 0 || header.format_version != SH_STATE_VERSION || header.header_size != sizeof(header) || header.group_record_size != sizeof(group_t) || header.scene_record_size != sizeof(scene_t) || header.group_count > SH_GROUP_SLOTS || header.scene_count > SH_MAX_SCENES || header.logging_on > 1) {
        goto finish;
    }
    working.logging_on = header.logging_on != 0;
    working.simulated_seconds = header.simulated_seconds;
    working.retired_energy_ws = header.retired_energy_ws;
    for (size_t index = 0; index < header.group_count; ++index) {
        group_t *group = malloc(sizeof(*group));
        if (group == NULL) {
            result = SH_OUT_OF_MEMORY;
            goto finish;
        }
        if (fread(group, sizeof(*group), 1, file) != 1) {
            free(group);
            result = ferror(file) ? SH_IO_ERROR : SH_INVALID_FILE;
            goto finish;
        }
        if (group->gid == 0 || working.groups[group->gid - 1] != NULL) {
            free(group);
            goto finish;
        }
        working.groups[group->gid - 1] = group;
        ++working.group_count;
    }
    for (size_t index = 0; index < header.scene_count; ++index) {
        if (fread(&working.scenes[index], sizeof(scene_t), 1, file) != 1) {
            result = ferror(file) ? SH_IO_ERROR : SH_INVALID_FILE;
            goto finish;
        }
        if (working.scenes[index].present != 1) {
            goto finish;
        }
        ++working.scene_count;
    }
    if (fgetc(file) != EOF || ferror(file)) {
        result = ferror(file) ? SH_IO_ERROR : SH_INVALID_FILE;
        goto finish;
    }
    result = validate_home(&working) == SH_OK ? SH_OK : SH_INVALID_FILE;
finish:
    if (fclose(file) != 0 && result == SH_OK) {
        result = SH_IO_ERROR;
    }
    if (result == SH_OK) {
        *out = working;
    } else {
        destroy_home(&working);
    }
    return result;
}

sh_result_t save_state(const home_t *home, const char *path) {
    sh_result_t result = validate_home(home);
    if (result != SH_OK) {
        return result;
    }
    result = ensure_parent_directory(path);
    if (result != SH_OK) {
        return result;
    }
    char temporary[SH_PATH_SIZE];
    int length = snprintf(temporary, sizeof(temporary), "%s.tmp.XXXXXX", path);
    if (length < 0 || (size_t)length >= sizeof(temporary)) {
        return SH_IO_ERROR;
    }
    int descriptor = mkstemp(temporary);
    if (descriptor < 0) {
        return SH_IO_ERROR;
    }
    FILE *file = fdopen(descriptor, "wb");
    if (file == NULL) {
        close(descriptor);
        unlink(temporary);
        return SH_IO_ERROR;
    }
    state_file_header_t header;
    memset(&header, 0, sizeof(header));
    memcpy(header.signature, "SMHM", 4);
    header.format_version = SH_STATE_VERSION;
    header.header_size = sizeof(header);
    header.group_record_size = sizeof(group_t);
    header.scene_record_size = sizeof(scene_t);
    header.group_count = home->group_count;
    header.scene_count = home->scene_count;
    header.logging_on = home->logging_on;
    header.simulated_seconds = home->simulated_seconds;
    header.retired_energy_ws = home->retired_energy_ws;
    result = fwrite(&header, sizeof(header), 1, file) == 1 ? SH_OK : SH_IO_ERROR;
    for (size_t index = 0; index < SH_GROUP_SLOTS && result == SH_OK; ++index) {
        if (home->groups[index] != NULL && fwrite(home->groups[index], sizeof(group_t), 1, file) != 1) {
            result = SH_IO_ERROR;
        }
    }
    for (size_t index = 0; index < SH_MAX_SCENES && result == SH_OK; ++index) {
        if (home->scenes[index].present && fwrite(&home->scenes[index], sizeof(scene_t), 1, file) != 1) {
            result = SH_IO_ERROR;
        }
    }
    if (fflush(file) != 0 || fsync(fileno(file)) != 0) {
        result = SH_IO_ERROR;
    }
    if (fclose(file) != 0) {
        result = SH_IO_ERROR;
    }
    if (result == SH_OK && rename(temporary, path) != 0) {
        result = SH_IO_ERROR;
    }
    if (result != SH_OK) {
        unlink(temporary);
    }
    return result;
}

// this entire file was programmed with AI assistance; too many errors;
