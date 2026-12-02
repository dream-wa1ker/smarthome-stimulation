// name : log.c
// date : 2026-11-08
// std  : C 23 standard

// initialise log.c file
#include "logging.h"
#include "cli.h"
#include "control.h"
#include "home.h"
#include <inttypes.h>
#include <time.h>

sh_result_t set_logging(home_t *home, bool enabled) {
    home->logging_on = enabled;
    return SH_OK;
}

// a helper function top open the log
// the time and validation is provided via linux time.h header file;
static sh_result_t open_log(const home_t *home, const app_paths_t *paths, FILE **out) {
    sh_result_t result = ensure_directory(paths->log_directory);
    if (result != SH_OK) {
        return result;
    }
    time_t now = time(NULL);
    struct tm local;
    char date[32];
    char timestamp[64];
    // string format time; (use man 3 strftime in nvim to know more)
    if (now == (time_t)-1 || localtime_r(&now, &local) == NULL || strftime(date, sizeof(date), "%Y-%m-%d", &local) == 0 || strftime(timestamp, sizeof(timestamp), "%Y-%m-%dT%H:%M:%S%z", &local) == 0) {
        return SH_IO_ERROR;
    }
    char path[SH_PATH_SIZE];
    int length = snprintf(path, sizeof(path), "%s/log-%s.log", paths->log_directory, date);
    if (length < 0 || (size_t)length >= sizeof(path)) {
        return SH_IO_ERROR;
    }
    FILE *file = fopen(path, "a");
    if (file == NULL) {
        return SH_IO_ERROR;
    }
    if (fprintf(file, "%s simulated_seconds=%" PRIu64 " ", timestamp, home->simulated_seconds) < 0) {
        fclose(file);
        return SH_IO_ERROR;
    }
    *out = file;
    return SH_OK;
}

// >>>> date added : 2026-11-15
// honesty : these are suggessions from AI as a safety check feature for the code;
static void write_escaped(FILE *file, const char *text) {
    fputc('"', file);
    for (size_t index = 0; text[index] != '\0'; ++index) {
        unsigned char byte = (unsigned char)text[index];
        if (byte == '"' || byte == '\\') {
            fputc('\\', file);
            fputc(byte, file);
        } else if (byte < 32 || byte == 127) {
            fprintf(file, "\\x%02x", byte);
        } else {
            fputc(byte, file);
        }
    }
    fputc('"', file);
}
// <<<<

static sh_result_t close_log(FILE *file) {
    bool failed = ferror(file) != 0;
    if (fclose(file) != 0) {
        failed = true;
    }
    return failed ? SH_IO_ERROR : SH_OK;
}

sh_result_t log_command(const home_t *home, const app_paths_t *paths, bool record_enabled, int argc, char *const argv[], sh_result_t result) {
    if (!record_enabled) {
        return SH_OK;
    }
    FILE *file;
    sh_result_t opened = open_log(home, paths, &file);
    if (opened != SH_OK) {
        return opened;
    }
    fputs("command=", file);
    for (int index = 0; index < argc; ++index) {
        if (index != 0) {
            fputc(' ', file);
        }
        write_escaped(file, argv[index]);
    }
    fprintf(file, " result=%d message=", (int)result);
    write_escaped(file, sh_result_string(result));
    fputc('\n', file);
    return close_log(file);
}

sh_result_t log_energy_usage(const home_t *home, const app_paths_t *paths) {
    if (!home->logging_on) {
        return SH_OK;
    }
    uint64_t total;
    sh_result_t result = get_total_energy(home, &total);
    if (result != SH_OK) {
        return result;
    }
    uint64_t watts = 0;
    for (size_t index = 0; index < SH_GROUP_SLOTS; ++index) {
        if (home->groups[index] != NULL) {
            uint64_t group_watts;
            result = get_power(home, (entity_address_t){(group_id_t)(index + 1), 0}, &group_watts);
            if (result != SH_OK || !checked_add(watts, group_watts, &watts)) {
                return result != SH_OK ? result : SH_INVALID_VALUE;
            }
        }
    }
    FILE *file;
    result = open_log(home, paths, &file);
    if (result != SH_OK) {
        return result;
    }
    fprintf(file, "energy power_watts=%" PRIu64 " live_energy_ws=%" PRIu64 " retired_energy_ws=%" PRIu64 " lifetime_energy_ws=%" PRIu64 "\n", watts, total - home->retired_energy_ws, home->retired_energy_ws, total);
    return close_log(file);
}
