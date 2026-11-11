# Project 39 — implementation plan

## What we are going to make

The final product is a C23 command line program called `smarthome`. It is a
Smart Home Device Controller Simulator with Scene Presets and Energy Usage
Logging. We create devices, put them in groups, control their settings, apply a
saved scene, and inspect how much simulated energy they have consumed.

This is a simulation. The program does not connect to physical fans, lights,
doors, a network, or Home Assistant. The model catalogue and power values are
part of our program. We will advance time explicitly through a command, so the
same inputs give the same result every time.

This file brings the previous plans together and describes the proposed
implementation. `include/device.h` is the existing foundation; the interfaces
below are the functions we are going to add, not functions already implemented.
Where older examples disagree, use the decisions in this plan. In particular,
the fan model is `0101`, as declared in the header, rather than `0103` in the
earlier CLI examples.

The deliverable will contain the executable, its C source and headers, the
Makefile, instructions with a sample session, and checks for the important
behaviour. State files and command logs are produced when the program runs.

## The mental model

Think of the program as a small database of one simulated home. There are three
different things: a model, a group, and an entity.

A **model** describes what a supported device can do. For example, the fan
model defines speed, direction, defaults, and the functions used to operate a
fan. Models are compiled into the program. Users select models; they do not
create new model definitions.

A **group** is a named collection of devices of exactly one model. For example,
we can create a group called Bedroom fans using model `0101`. Another group
can use that same model. A group is not necessarily a room.

An **entity** is one actual simulated device in that group. Window fan and Bed
fan are two entities. Each has its own name, optional location, operating
state, settings, health, and energy total. An entity inherits its model from
the group. Location is just descriptive text; it does not change control.

```text
Home
  Model catalogue: fan, LED tube, LED bulb, ceiling light, door
  Group 01: Bedroom fans -> model 0101
    Entity 01.01: Window fan
    Entity 01.02: Bed fan
  Group 02: Hall lights -> model 0202
    Entity 02.01: Entrance bulb
  Scenes: Night, Away, ...
  Simulation clock, logging preference, lifetime energy totals
```

An address is written as `gid.uid`, in hexadecimal. Both parts contain exactly
two hexadecimal digits. `01.02` selects entity 02 in group 01. `01.00` selects
all occupied entities in group 01. GID `00` is invalid; UID `00` is a selector,
never a stored entity. The valid stored IDs run from `01` to `FF`.

Internally, IDs map to array indices by subtracting one. We choose the first
free slot when creating something. Removing an entity does not shift the
others, so their addresses stay the same. A freed ID can be reused after all
scene references to its previous occupant have been removed.

## Features and operating rules

### Groups and entities

We support at most 255 groups, each with 255 entity slots. The theoretical
maximum is 65,025 entities, subject to available memory. We allocate a group
only when it is created. Each allocated group contains its full fixed entity
array, initially zeroed.

Group creation is menu driven and asks for a name and a supported model.
Entity creation asks for the group, a name, and an optional location. New
entities start OFF, with valid model defaults, 100 percent health, zero
operating seconds, and zero energy. Empty names and text too large for the
destination arrays are rejected. Names allow at most 47 bytes and locations
63 bytes, leaving space for the terminating null byte.

Removing an entity requires it to be OFF and not RUNNING. It must not be
referenced by a scene, either directly or through its group's `00` selector.
Its energy moves into the home's retired energy counter before its entire
slot is zeroed. Removing a group requires it to be empty and unreferenced by
every scene.

### Supported models

The following catalogue values are proposed simulation constants, not claims
about real products. They will be defined in `device.c`.

| Model | Kind | Rated power | Settings and defaults |
|---|---|---|---|
| `0101` Fan | FAN | 60 W | Speed 1–5, default 3; forward/reverse, default forward |
| `0201` LED tube | LIGHT | 20 W | Brightness 1–100, default 100; fixed 4000 K |
| `0202` LED bulb | LIGHT | 9 W | Brightness 1–100, default 100; temperature 2700–6500 K, default 4000 K |
| `0203` Ceiling light | LIGHT | 40 W | Brightness 1–100, default 100; temperature 2700–6500 K, default 4000 K |
| `0301` Automatic door | DOOR | 120 W while moving | Open/close, lock/unlock; initially closed and unlocked |

The tube stores its fixed temperature but rejects temperature changes. A
request for an operation outside a model's capabilities returns
`SH_UNSUPPORTED_OPERATION`; a supported option with an invalid value returns
`SH_INVALID_VALUE`.

### Power state and flags

ON means the entity is powered. RUNNING means it is actively doing work. Both
are bits in `entity_t.flags`; neither is a separate enable/disable system.

For a fan or light, ON and RUNNING are set together. Switching OFF clears both.
An automatic door can remain ON while stationary, drawing zero watts in this
simulation. It becomes RUNNING only while opening or closing. Switching the
door OFF stops motion, clears the timer and RUNNING, and resets the target to
its last settled position. Partial physical positions are not represented.

The assignment function `toggle_device_flag()` will be a validated operation
on the ON bit. It will call the normal power functions, rather than XOR a bit
and leave the device in an inconsistent state. RUNNING is maintained by model
behaviour and cannot be toggled directly by the user. For a group target,
toggle means invert each member's ON state after validating the whole result.

### Options, doors, and health

Fan speed, direction, brightness, and temperature can be configured while OFF.
The settings are remembered when the device is switched ON again. Speed zero
and brightness zero are invalid; OFF is represented by the flags.

A door must be powered, unlocked, healthy, and stationary before starting a
movement. Movement takes five simulated seconds. Its `position` remains the
last settled position until the timer completes; then it becomes `target`.
Requesting the settled position is a successful no-op. A second movement
request while moving returns `SH_ENTITY_BUSY`. Locking is allowed only while
closed and stationary; unlocking is allowed while stationary, including OFF.

The direct `blast` operation destroys a door: position and target become
DESTROYED, health becomes zero, flags and movement timer are cleared. It is
irreversible within the simulator. It is excluded from scenes and requires a
single entity address. Repeating blast returns `SH_ENTITY_FAILED`.

Health stores a percentage, with FAILED at 0, DEGRADED at 1–49, and GOOD at
50–100. There is no automatic decay or repair feature in version one. New
devices start at 100, and blast is the initial way a device becomes failed.
Failed devices reject ON and setting changes; OFF, inspection, and eligible
removal remain possible. Health does not scale power consumption.

### Time, power, and energy

The clock advances only through `smarthome tick <seconds>`. Closing the
program or waiting in the terminal does not consume simulated energy.

An OFF or failed entity draws zero watts. A running fan draws
`ceil(rated_watts * speed / 5)` watts. An ON light draws
`ceil(rated_watts * brightness_percent / 100)` watts. A door draws its rated
power only while moving. These are simple integer simulation formulas.

```text
energy in watt-seconds = power in watts × active simulated seconds
energy in Wh          = energy_ws / 3600.0
energy in kWh         = energy_ws / 3600000.0
```

We store integer watt-seconds, so small increments are not lost to display
rounding. Operating seconds increase only while RUNNING. A moving door uses
only the smaller of the tick length and its remaining movement time. The rest
of that tick is stationary time. Time advancement updates all devices and the
home clock as one operation. We must check additions and multiplications for
overflow before changing the real home; overflow returns `SH_INVALID_VALUE`.

Current group power and energy are sums over occupied members. Lifetime home
energy is retired energy plus the energy of all currently occupied entities.
Removing a device therefore does not erase consumption history.

### Scenes

A scene is a named, ordered list of commands. For example, Night could switch
off the hall lights, set the bedroom fan to speed 1, and switch that fan ON.
Version one allows 16 scenes and at most 32 actions per scene. Scene names
must be unique and are how users select scenes; we do not expose persistent
scene slot numbers.

Each action is power ON, power OFF, or set one typed option. An action targets
one entity or a whole group. Scenes do not contain delays, other scenes,
creation, removal, logging changes, tick, or blast.

Actions run in order, and later actions see the earlier actions' results. We
validate by executing the complete scene on a deep copy of the home. If any
action fails, discard the copy and leave the original unchanged. If everything
succeeds, replace the original with the result. Thus an OFF door can be turned
ON and opened in the same scene. Motion then completes through later ticks.

Group selectors resolve at application time, so a newly added member is also
included. Empty groups are successful no-ops and are reported as having no
entities. Removing a scene clears its slot and releases its references.

### Persistence and logs

Every invocation loads the saved home, runs one command, and exits. On the
first run, a missing state file creates an empty home with logging ON. A
corrupt or incompatible existing file is an error; it must not be silently
replaced with an empty home.

State belongs in `$XDG_STATE_HOME/smarthome/state.bin`, falling back to
`~/.local/state/smarthome/state.bin`. Command and energy logs follow the
earlier plan: `$XDG_CACHE_HOME/smarthome/logs/log-YYYY-MM-DD.log`, falling back
to `~/.cache/smarthome/logs/`. Only absolute, nonempty XDG paths are used;
otherwise use the HOME fallback. Failure to determine a usable base path is
an I/O error.

The state file contains `state_file_header_t`, occupied group records, and
present scene records. It contains no pointers or operation tables. On load,
model IDs resolve back to the compiled catalogue. Raw structure files are
specific to the build's layout and byte order; they are not an encryption
mechanism or a portable exchange format.

Saving writes a temporary file in the same directory, checks writes and close,
and renames it over the destination only after success. A failed save must
preserve the previous state file. Validation checks sizes, version, signature,
counts, duplicate IDs/names, supported models, string termination, legal flags,
settings, timers, scene references, and truncated or trailing data.

State mutations occur in memory first; the CLI reports success only after the
new state has been saved. If saving fails, the invocation exits with failure
and discards its in-memory state. In the header's phrase “validate and persist
mutations,” persistence is the command coordinator's responsibility, not a
filesystem dependency inside every device function. Concurrent invocations
are outside version one's supported use; run commands sequentially.

Logs are readable text with real timestamps, simulated time, the command,
result, and relevant energy values. Logging OFF stops both command records
and energy snapshots; simulation and energy counters still work. The OFF
command is recorded using its previous enabled preference, and the ON command
using its new enabled preference, after the state-save result is known.
When already OFF, other commands produce no records. User text must be escaped
so a name cannot insert fake log lines. A logging failure is reported as a
warning and does not undo an already saved state change.

## The command line we are going to provide

Creation menus use line input and validated conversion. End-of-input cancels
creation without saving a partial object. Commands with too many arguments,
unknown names, malformed addresses, or out-of-range values print an error and
usage. Scene names containing spaces are quoted in shell commands.

| Command | What it does |
|---|---|
| `smarthome help` | Print usage and available commands |
| `smarthome models list` | List catalogue IDs, defaults, ratings, and capabilities |
| `smarthome groups list` | List groups, models, and occupied counts |
| `smarthome entity list [gid]` | List all entities, or just those in a group |
| `smarthome create group` | Ask for group name and model |
| `smarthome create entity` | Ask for group, name, and optional location |
| `smarthome remove entity <gid.uid>` | Remove one eligible entity |
| `smarthome remove group <gid>` | Remove an eligible empty group |
| `smarthome on <gid.uid>` | Power ON one entity or a group |
| `smarthome off <gid.uid>` | Power OFF one entity or a group |
| `smarthome toggle <gid.uid>` | Invert each selected entity's ON state |
| `smarthome status <gid.uid>` | Show identity, settings, health, flags, watts, and Wh |
| `smarthome get_power <gid.uid>` | Show current watts, summed for a group |
| `smarthome get_energy <gid.uid>` | Show accumulated Wh, summed for a group |
| `smarthome energy` | Show live, retired, and lifetime home energy |
| `smarthome options <gid.uid>` | List the model's option names and valid values |
| `smarthome set <gid.uid> <option> <value>` | Set a supported option |
| `smarthome blast <gid.uid>` | Destroy one door |
| `smarthome tick <seconds>` | Advance the simulation by a nonnegative decimal integer |
| `smarthome scenes list` | List scenes and their action counts |
| `smarthome scenes show <name>` | Show actions in execution order |
| `smarthome create scene` | Ask for a name and build a validated action list |
| `smarthome scenes apply <name>` | Apply the complete scene atomically |
| `smarthome scenes remove <name>` | Remove a scene |
| `smarthome logging on` / `smarthome logging off` | Persist the logging preference |

Option spellings are `fan_speed` (1–5), `fan_direction` (`forward`/`reverse`),
`brightness` (1–100), `color_temperature` (kelvin), `door_open` (0/1), and
`door_locked` (0/1). The parser converts names into `option_id_t` and an
`int32_t` value; unsupported combinations are rejected by the model.

For group status, show each occupied member and an ON/OFF/MIXED summary.
Group mutations validate every selected entity before committing any change.
An empty group prints “No entities”; its power and energy totals are zero.

## The data structures we already have

These types are declared in `include/device.h`. We will keep their ownership
rules visible when implementing the modules.

| Type | What it represents |
|---|---|
| `group_id_t`, `entity_id_t` | Unsigned one-byte IDs |
| `entity_address_t` | A GID and UID, including the group selector |
| `model_id_t` | A two-byte model number |
| `entity_kind_t` | Empty slot, fan, light, or door; selects the union member |
| `entity_flag_t` | ON and RUNNING bit masks |
| `entity_health_t`, `health_state_t` | Stored percentage and operating seconds; derived classification |
| `fan_data_t` | Speed and direction |
| `light_data_t` | Brightness and colour temperature |
| `door_data_t` | Settled position, target, lock, and movement timer |
| `entity_data_t` | Tagged settings union; only the member matching `kind` is used |
| `entity_t` | One device's metadata, flags, health, watt-seconds, and settings |
| `group_t` | GID, name, model, count, and 255 entity slots |
| `option_id_t`, `capability_t` | Typed option IDs and model capability bits |
| `model_ops_t` | Runtime function pointers for a model's operations |
| `model_descriptor_t` | Catalogue entry with rating, defaults, limits, and operation table |
| `entity_status_t` | Runtime snapshot used for display |
| `scene_action_kind_t`, `scene_action_t` | One action, target, option, and value |
| `scene_t` | Presence marker, name, count, and 32 action slots |
| `state_file_header_t` | File identity, sizes, counts, clock, logging, and retired energy |
| `home_t` | Runtime owner of allocated groups, scenes, and home counters |
| `sh_result_t` | Common success/error codes |

`ENTITY_NONE` identifies an empty entity slot. A null group pointer identifies
an absent group. `scene_t.present == 0` identifies an empty scene slot. Counts
must always match occupied records. We zero unused slots and reserved fields.

Only group records, scene records, and the file header are written as binary
structures. `home_t` owns pointers and must never be written directly.
Descriptors and operation tables are rebuilt by the program, never loaded as
function addresses from disk. Copying a home requires copying each allocated
group; assigning `home_t` alone would share pointers and cause ownership bugs.

## Functions and their signatures

These are the planned module interfaces and important internal helpers. Small
formatting helpers can remain private to their source files. The snippets are
declarations for the plan; we will place them in the corresponding headers
during implementation. Headers will include `device.h`, `<stddef.h>`, and
`<stdio.h>` where needed for `size_t` and `FILE`.

Unless stated otherwise, pointer arguments must be non-null, queries do not
mutate the home, output parameters are filled only on success, and allocation
failures return `SH_OUT_OF_MEMORY`. An operation returning `sh_result_t`
returns `SH_OK` on success. We reuse the existing error enum; a missing scene
or invalid/duplicate scene name returns `SH_INVALID_VALUE` with CLI context.

### Home ownership and device creation — `home.h`, `home.c`

```c
void init_devices(home_t *home);
void destroy_home(home_t *home);
sh_result_t clone_home(const home_t *source, home_t *out);

sh_result_t create_group(home_t *home, const char *name,
                         model_id_t model, group_id_t *out_gid);
sh_result_t create_entity(home_t *home, group_id_t gid,
                          const char *name, const char *location,
                          entity_address_t *out_address);
sh_result_t remove_entity(home_t *home, entity_address_t address);
sh_result_t remove_group(home_t *home, group_id_t gid);

sh_result_t find_group(home_t *home, group_id_t gid, group_t **out);
sh_result_t find_entity(home_t *home, entity_address_t address,
                        entity_t **out);
sh_result_t find_group_const(const home_t *home, group_id_t gid,
                             const group_t **out);
sh_result_t find_entity_const(const home_t *home,
                              entity_address_t address,
                              const entity_t **out);
```

`init_devices()` satisfies the assignment's device-list setup requirement by
initialising an empty home, not by inventing user devices. It is called only
on a fresh object. `destroy_home()` frees every allocated group and clears the
home. `clone_home()` accepts a fresh output object, makes an independent deep
copy, and cleans up its allocations on failure. The `find_entity` functions
reject UID `00`; higher-level control functions expand group selectors.

### Catalogue and model behaviour — `device.h`, `device.c`

```c
const model_descriptor_t *find_model(model_id_t id);
health_state_t classify_health(uint8_t percent);
sh_result_t validate_entity(const model_descriptor_t *model,
                            const entity_t *entity);
```

`find_model()` returns a pointer into `supported_models`, or NULL for an
unsupported ID. `validate_entity()` checks that a stored entity matches its
group's model and all of the model's invariants. Empty slots are validated
separately as zeroed storage.

The existing `model_ops_t` already defines the function pointer signatures.
The following private functions will populate those tables:

```c
static sh_result_t fan_on(entity_t *entity);
static sh_result_t fan_off(entity_t *entity);
static sh_result_t fan_validate_option(const entity_t *entity,
                                       option_id_t option, int32_t value);
static sh_result_t fan_set_option(entity_t *entity,
                                  option_id_t option, int32_t value);
static uint32_t fan_get_power(const entity_t *entity);

static sh_result_t light_on(entity_t *entity);
static sh_result_t light_off(entity_t *entity);
static sh_result_t light_validate_option(const entity_t *entity,
                                         option_id_t option, int32_t value);
static sh_result_t light_set_option(entity_t *entity,
                                    option_id_t option, int32_t value);
static uint32_t tube_get_power(const entity_t *entity);
static uint32_t bulb_get_power(const entity_t *entity);
static uint32_t ceiling_get_power(const entity_t *entity);

static sh_result_t door_on(entity_t *entity);
static sh_result_t door_off(entity_t *entity);
static sh_result_t door_validate_option(const entity_t *entity,
                                        option_id_t option, int32_t value);
static sh_result_t door_set_option(entity_t *entity,
                                   option_id_t option, int32_t value);
static uint32_t door_get_power(const entity_t *entity);
static sh_result_t door_blast(entity_t *entity);

static sh_result_t model_status(const entity_t *entity,
                                entity_status_t *out);
static uint64_t model_get_energy(const entity_t *entity);
```

The shared status helper fills the snapshot and leaves `power_watts` zero;
the public status query fills it through the selected model's `get_power`.
Energy is already stored on the entity, so its getter can be shared.

There is one important constraint in the current operation-table design:
callbacks receive only an entity, not the descriptor. We will therefore use
small tube/bulb/ceiling validation and setting wrappers to pass their
descriptor to private shared helpers:

```c
static sh_result_t tube_validate_option(const entity_t *entity,
                                        option_id_t option, int32_t value);
static sh_result_t tube_set_option(entity_t *entity,
                                   option_id_t option, int32_t value);
static sh_result_t bulb_validate_option(const entity_t *entity,
                                        option_id_t option, int32_t value);
static sh_result_t bulb_set_option(entity_t *entity,
                                   option_id_t option, int32_t value);
static sh_result_t ceiling_validate_option(const entity_t *entity,
                                           option_id_t option, int32_t value);
static sh_result_t ceiling_set_option(entity_t *entity,
                                      option_id_t option, int32_t value);

static sh_result_t validate_light_for_model(
    const model_descriptor_t *model, const entity_t *entity,
    option_id_t option, int32_t value);
static sh_result_t set_light_for_model(
    const model_descriptor_t *model, entity_t *entity,
    option_id_t option, int32_t value);
```

The generic light functions handle common brightness rules; the model
wrappers enforce fixed or adjustable temperature limits. Separate light power
callbacks use the correct rating. Non-door tables have a NULL `blast` entry.
The light variants do not require changing the existing callback ABI or
storing duplicate model IDs in every entity.

### Addressed control and queries — `control.h`, `control.c`

```c
sh_result_t power_on(home_t *home, entity_address_t target);
sh_result_t power_off(home_t *home, entity_address_t target);
sh_result_t toggle_device_flag(home_t *home, entity_address_t target,
                               entity_flag_t flag);
sh_result_t set_device_option(home_t *home, entity_address_t target,
                              option_id_t option, int32_t value);
sh_result_t blast_device(home_t *home, entity_address_t address);

sh_result_t get_device_status(const home_t *home,
                              entity_address_t address,
                              entity_status_t *out);
sh_result_t get_power(const home_t *home, entity_address_t target,
                      uint64_t *out_watts);
sh_result_t get_energy(const home_t *home, entity_address_t target,
                       uint64_t *out_energy_ws);
sh_result_t get_total_energy(const home_t *home,
                             uint64_t *out_energy_ws);
```

These functions resolve an address and call the model operations. A single
status snapshot requires a single entity; display code expands UID `00` into
member snapshots. Power queries use a 64-bit output so group totals are not
limited to the width of a single model's wattage.

`toggle_device_flag()` accepts only `ENTITY_FLAG_ON`. Unknown masks,
combinations, and direct requests to change RUNNING return
`SH_INVALID_VALUE`. Group mutations are staged on a copy of the affected
group, then committed after all callbacks succeed. This also covers callbacks
such as `on`, which have no separate validation entry in `model_ops_t`.

### Scene management — `scene.h`, `scene.c`

```c
const scene_t *find_scene(const home_t *home, const char *name);
sh_result_t validate_scene(const home_t *home, const scene_t *scene);
sh_result_t create_scene(home_t *home, const char *name,
                         const scene_action_t *actions, size_t count);
sh_result_t remove_scene(home_t *home, const char *name);
sh_result_t apply_scene(home_t *home, const char *name);
bool scene_references_entity(const home_t *home,
                              entity_address_t address);
bool scene_references_group(const home_t *home, group_id_t gid);

static sh_result_t execute_scene_action(home_t *home,
                                         const scene_action_t *action);
```

`find_scene()` returns NULL if absent. Creation requires 1–32 actions, valid
targets, action kinds, capabilities, and option ranges. It does not require
the scene to be executable in the current power/lock state: an open action
can be saved while the door is OFF and used after powering it ON. Application
performs full ordered runtime validation on a deep copy. Reference checks
include direct addresses and group selectors. Group removal is blocked by any
action using that GID, even if the group is empty.

### Simulation and energy — `simulation.h`, `simulation.c`

```c
sh_result_t advance_time(home_t *home, uint64_t seconds);
double energy_to_wh(uint64_t energy_ws);
double energy_to_kwh(uint64_t energy_ws);

static sh_result_t advance_entity(entity_t *entity,
                                  const model_descriptor_t *model,
                                  uint64_t seconds);
```

`advance_time()` stages the update on a deep copy, including overflow checks,
then commits it. `advance_entity()` calculates active duration, energy and
operating-time increments, and completes door movement when appropriate.
Unit conversion is for display only; saved counters remain integers.

### State files and paths — `storage.h`, `storage.c`

We will add this runtime-only path structure to `storage.h`:

```c
#define SH_PATH_SIZE 4096u

typedef struct {
    char state_file[SH_PATH_SIZE];
    char log_directory[SH_PATH_SIZE];
} app_paths_t;

sh_result_t resolve_app_paths(app_paths_t *out);
sh_result_t ensure_app_directories(const app_paths_t *paths);
sh_result_t load_state(home_t *out, const char *path);
sh_result_t save_state(const home_t *home, const char *path);
sh_result_t validate_home(const home_t *home);
```

The path size is an application limit, not a claim about every platform's
maximum. Overlong paths return an error. `load_state()` accepts a fresh output
object. It builds and validates a temporary home, then transfers ownership on
success. A missing file returns a newly initialised empty home; other read or
format failures clean up and return an error. `save_state()` validates before
writing and never serialises `home_t` itself.

### Logging — `logging.h`, `logging.c`

```c
sh_result_t set_logging(home_t *home, bool enabled);
sh_result_t log_command(const home_t *home, const app_paths_t *paths,
                         bool record_enabled, int argc, char *const argv[],
                         sh_result_t result);
sh_result_t log_energy_usage(const home_t *home,
                              const app_paths_t *paths);
```

`set_logging()` changes the in-memory preference, which the CLI then saves.
`log_command()` appends the invocation and result when `record_enabled` is
true. Normally this is the home's logging preference. The coordinator retains
the old preference for the OFF transition and uses the new preference for ON,
so both transitions can be recorded after the save result is known. Interactive
input is not reconstructed from `argv`; version one records the creation
command and outcome without reproducing the complete menu conversation.

`log_energy_usage()` is the assignment's energy logging function. It appends
one summary containing simulated time, current total power, live energy,
retired energy, and lifetime energy after a successful mutating command.
It does not calculate elapsed wall-clock consumption or alter energy counters.

### CLI parsing, menus, and output — `cli.h`, `cli.c`

```c
int run_cli(int argc, char *argv[]);
const char *sh_result_string(sh_result_t result);

sh_result_t parse_group_id(const char *text, group_id_t *out);
sh_result_t parse_model_id(const char *text, model_id_t *out);
sh_result_t parse_entity_address(const char *text,
                                 entity_address_t *out);
sh_result_t parse_option(const char *name, const char *value,
                          option_id_t *out_option, int32_t *out_value);
sh_result_t parse_seconds(const char *text, uint64_t *out);

sh_result_t create_group_menu(home_t *home, FILE *in, FILE *out);
sh_result_t create_entity_menu(home_t *home, FILE *in, FILE *out);
sh_result_t create_scene_menu(home_t *home, FILE *in, FILE *out);

void print_help(FILE *out);
void list_models(FILE *out);
void list_groups(const home_t *home, FILE *out);
sh_result_t list_entities(const home_t *home, group_id_t gid, FILE *out);
sh_result_t display_device_status(const home_t *home,
                                   entity_address_t target, FILE *out);
sh_result_t display_options(const home_t *home,
                             entity_address_t target, FILE *out);
sh_result_t display_energy_summary(const home_t *home, FILE *out);
void list_scenes(const home_t *home, FILE *out);
sh_result_t display_scene(const home_t *home, const char *name, FILE *out);
```

`list_entities()` uses GID zero internally to mean “list all groups”; this is
only a listing convention and does not make `00` a valid stored group.
All numeric parsers require the entire input to match and check the range
before narrowing the type. GIDs and addresses use two-digit hex components;
model IDs use four hex digits. Decimal settings and seconds reject signs,
overflow, and trailing text. Direction words map to the corresponding enum.

Menus build a complete temporary request before calling creation functions.
No group or entity exists until its input has been accepted. Menu EOF is
reported as a cancelled command, with no mutation; the CLI treats it as an
unsuccessful invocation rather than adding another stored result code.

`display_device_status()` satisfies the assignment's display function. It
combines entity metadata with `entity_status_t`; it does not alter the home.
Output functions report stream errors as `SH_IO_ERROR` where they return a
result. Void listing functions are followed by a stream-error check in the
coordinator.

### Program entry — `main.c`

```c
int main(int argc, char *argv[]);
```

`main()` delegates to `run_cli()`. The coordinator parses the command,
resolves paths, loads state, executes the selected operation, saves a changed
home, writes enabled logs, prints the result, and frees all allocations.
Help does not require a readable state file. Exit code 0 means success,
1 means an operation or I/O failure, and 2 means invalid command usage.
Menus defer success messages until the coordinator has saved the new state.

## How the assignment functions fit

The larger design still contains all five functions named in the assignment.
Their responsibilities are separated so that energy accounting, text logging,
and printing do not accidentally become the same operation.

| Required function | Responsibility in our program |
|---|---|
| `init_devices(home_t *home)` | Initialise the empty device store and home defaults |
| `toggle_device_flag(home_t *home, entity_address_t target, entity_flag_t flag)` | Validate and toggle the ON bit through model behaviour |
| `apply_scene(home_t *home, const char *name)` | Execute a saved ordered preset atomically |
| `log_energy_usage(const home_t *home, const app_paths_t *paths)` | Append an energy snapshot when logging is enabled |
| `display_device_status(const home_t *home, entity_address_t target, FILE *out)` | Display one device or the occupied members of a group |

The assignment lists names without signatures. These signatures are our
proposed interfaces for this design; if a supplied marking harness requires
different signatures, we will add small adapters rather than mix CLI input
into every device operation.

## What a complete session should look like

```text
make
./build/bin/smarthome models list
./build/bin/smarthome create group
    Group name: Bedroom fans
    Model: 0101
./build/bin/smarthome create entity
    Group: 01
    Name: Window fan
    Location: Bedroom
./build/bin/smarthome on 01.01
./build/bin/smarthome set 01.01 fan_speed 5
./build/bin/smarthome tick 1800
./build/bin/smarthome status 01.01
    Power state: ON
    Power draw: 60 W
    Energy consumed: 30 Wh
./build/bin/smarthome off 01.00
./build/bin/smarthome get_energy 01.01
    Energy consumed: 30 Wh
```

Each line invokes a fresh process. The last query must still show 30 Wh
because state is saved between commands. We should also be able to create a
Night scene through its menu, inspect its actions, apply it, and see the
result in a later status command.

## Order of implementation and completion checks

We will first implement the catalogue, ownership functions, creation, and
address lookup. Then implement model operations and group control, followed
by time advancement and energy. Scenes build on those operations. Persistence
and validation come next, then logging and the CLI menus/output. Finally, the
README will explain building, state locations, commands, and a demonstration.

The existing Makefile discovers `src/*.c`, so the proposed modules can stay
directly in `src/`, with their headers in `include/`. The finished program must
build with C23 and the existing warning flags. Generated `build/` files should
be added to `.gitignore` during implementation.

We will verify behaviour with focused checks:

- Create, remove, and reuse IDs without shifting other entities; reject invalid
  IDs, full capacity, oversized strings, and unsupported models.
- Confirm that each model accepts only its capabilities, OFF retains settings,
  and a failed group operation leaves every member unchanged.
- Check the known energy result: a 60 W fan for 1800 seconds consumes 30 Wh.
  Check that an OFF device consumes zero and a door stops drawing after five
  seconds even when the tick is longer.
- Confirm that ordered scenes work and a failing later action rolls back
  earlier actions. Check group targets and removal reference restrictions.
- Save and reload flags, settings, scenes, clock, logging preference, and
  retired energy. Reject malformed files without destroying valid state.
- Exercise menu cancellation, malformed CLI input, missing state on first run,
  save failure, logging OFF/ON, and log write failure.
- Run memory checks or compiler sanitizers for group allocation, deep copying,
  load failures, and cleanup.

Version one is complete when these behaviours work through separate CLI
invocations, the five required functions are present, and the documented
demonstration can be repeated from an empty state directory.
