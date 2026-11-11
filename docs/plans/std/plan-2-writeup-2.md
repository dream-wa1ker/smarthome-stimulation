# Smart Home Device Controller Simulator with Scene Presets and Energy Usage Logging

**Project 39 · C fundamentals micro assignment · Project plan and design**

## 1. Problem statement

Develop a Smart Home Device Controller Simulator with Scene Presets and Energy
Usage Logging. The application should represent devices, maintain their state
using bit flags, execute scene presets, record energy usage, and display device
status.

The functions named in the assignment are:

- Set up the device list — `init_devices()`
- Device status as bit flags — `toggle_device_flag()`
- Scene presets — `apply_scene()`
- Energy usage log — `log_energy_usage()`
- Display device status — `display_device_status()`

## 2. Project description

I am planning a C23 terminal application called `smarthome`. The user will create
groups and devices, control their settings, save named scenes, advance simulated
time, and inspect power and accumulated consumption. The saved home should remain
available when the program is opened through another command invocation.

The design separates three things. A **model** describes a supported device,
including its defaults, rating, capabilities, and operations. A **group** contains
entities of exactly one model. An **entity** is one individual device in that
group. Bedroom fans can be a group using the fan model; Window fan and Bed fan
can be its entities. Location is optional descriptive text, not another grouping
system.

Each entity has its own power state, settings, health, operating seconds, and
energy counter. A model's function table selects the applicable behaviour.
A scene stores several addressed actions under one name, such as Night or Away.
The application processes one command per invocation, with a binary state file
carrying the home between invocations.

The final product will include the C source and headers, Makefile, command-line
executable, usage instructions, and demonstration cases. The existing header
contains the data declarations; the source implementation is still planned.

> [!NOTE]
> This is a simulation. Model ratings and movement times are program constants.
> The first version does not connect to physical devices, a network, or a cloud
> service. Commands are issued sequentially for one local home.

```mermaid
flowchart TD
    H["Home"] --> G1["Group 01: Bedroom fans"]
    H --> G2["Group 02: Hall lights"]
    H --> S["Named scenes"]
    G1 --> F1["01.01: Window fan"]
    G1 --> F2["01.02: Bed fan"]
    G2 --> L1["02.01: Entrance bulb"]
    G1 -.-> FM["Model 0101: fan operations"]
    G2 -.-> LM["Model 0202: bulb operations"]
    S -.-> F1
    S -.-> L1
```

## 3. Rules and constraints

### 3.1 Capacity, IDs, and input

| Item | Rule |
|---|---|
| Groups | At most 255, allocated only when created |
| Entity slots | 255 per created group, at most 65,025 across the home, subject to memory |
| Address | Exactly two hexadecimal digits for each part, written as `gid.uid` |
| GID | `01`–`FF`; zero is invalid |
| UID | `01`–`FF` identifies one stored entity; `00` selects occupied members of a group |
| Assignment of IDs | First available slot; removing a record does not shift other IDs |
| Names | Nonempty, not all whitespace, at most 47 bytes plus null terminator |
| Location | Optional, at most 63 bytes plus null terminator |
| Scenes | At most 16, each with 1–32 ordered actions |
| Scene names | Unique and case sensitive; group and entity names may repeat |
| Numeric input | Complete conversion with range checks; no ignored trailing text |
| Failed commands | No partial device, group, scene, or clock update |

Group and entity creation remain menu driven. A group asks for name and model;
an entity asks for group, name, and optional location. End-of-input cancels the
request without leaving a partially created record. Overlong input is rejected
rather than stored as a truncated name.

### 3.2 Supported models and options

| Model | Kind | Proposed rating | Settings and defaults |
|---|---|---|---|
| `0101` Fan | FAN | 60 W | Speed 1–5, default 3; direction forward/reverse, default forward |
| `0201` LED tube | LIGHT | 20 W | Brightness 1–100%, default 100%; fixed 4000 K |
| `0202` LED bulb | LIGHT | 9 W | Brightness 1–100%, default 100%; 2700–6500 K, default 4000 K |
| `0203` Ceiling light | LIGHT | 40 W | Brightness 1–100%, default 100%; 2700–6500 K, default 4000 K |
| `0301` Automatic door | DOOR | 120 W while moving | Initially closed and unlocked; five-second travel time |

CLI option names are `fan_speed`, `fan_direction`, `brightness`,
`color_temperature`, `door_open`, and `door_locked`. Directions use `forward`
or `reverse`; door options use 0 or 1. A tube rejects temperature changes.
Zero fan speed and zero brightness do not represent OFF; the flags do that.
Unsupported settings return `SH_UNSUPPORTED_OPERATION`, while invalid values
for supported settings return `SH_INVALID_VALUE`.

### 3.3 Flags, health, and door movement

New entities start OFF with model defaults, 100 percent health, zero operating
time, and zero energy. ON means powered; RUNNING means actively operating.
Fans and lights set both while ON. A powered stationary door has ON set and
RUNNING clear. The user can toggle ON, but cannot directly toggle RUNNING.

Health is stored as a percentage. Zero is FAILED, 1–49 is DEGRADED, and 50–100
is GOOD. There is no automatic decay or repair feature. Failed entities reject
ON and setting changes; OFF, inspection, and eligible removal remain possible.

A door must be healthy, ON, unlocked, and stationary before starting movement.
Its position remains the last settled position until travel completes. Locking
requires CLOSED and stationary; unlocking requires stationary, including OFF.
A movement request while busy returns `SH_ENTITY_BUSY`. Switching OFF cancels
movement and resets the target to the last settled position. Partial opening
is not represented. The direct single-door `blast` operation produces a destroyed,
failed, OFF entity and is excluded from scenes.

### 3.4 Scenes, removal, and energy

Scenes can contain power ON, power OFF, and set-option actions. They cannot
contain other scenes, ticks, delays, creation, removal, logging changes, or blast.
Actions run in order. A group selector resolves its occupied members at application
time, including members added after scene creation. Empty groups are valid no-ops.

Removing an entity requires OFF, not RUNNING, and no scene reference to either
its exact address or its group's `00` selector. Its energy moves to the retired
counter before its slot is cleared. Removing a group requires it to be empty and
unreferenced by any scene action. Reusing a free ID does not reset lifetime energy.

The clock advances only through `tick <seconds>`. Waiting between invocations
consumes no energy. Zero seconds is valid. Energy is stored as integer watt-seconds;
all products, counters, and aggregate totals must be checked for overflow.

> [!IMPORTANT]
> Logging controls text records only. Turning it OFF does not stop simulation,
> energy calculation, or saving the home. Device state, current watts, and
> accumulated energy are separate values.

## 4. Suggested data layout

The following layout is already declared in `include/device.h`, except for the
path structure identified in section 4.9. The blocks contain types and declarations,
not function bodies. Function requirements are listed separately in section 6.

### 4.1 Header, constants, and addresses

```c
#pragma once

#include <stdbool.h>
#include <stdint.h>
```

```c
#define SMARTHOME_MANUFACTURER "SmartHome Tech. Ltd"
#define SH_GROUP_SLOTS 255u
#define SH_ENTITY_SLOTS 255u
#define SH_MODEL_COUNT 5u
#define SH_NAME_SIZE 48u
#define SH_LOCATION_SIZE 64u
#define SH_MAX_SCENES 16u
#define SH_MAX_SCENE_ACTIONS 32u
#define SH_STATE_VERSION 1u

typedef uint8_t group_id_t;
typedef uint8_t entity_id_t;

// Zero GID is invalid; zero UID selects all occupied entities in a group.
typedef struct {
    group_id_t gid;
    entity_id_t uid;
} entity_address_t;
```

The `u` suffix denotes an unsigned constant. The name and location sizes include
the terminating null byte. `SH_STATE_VERSION` identifies the saved-state format.
IDs map to array indices by subtracting one, after checking for reserved zero.

### 4.2 Model identity, kind, flags, and health

```c
typedef enum model_id : uint16_t {
    MODEL_NONE          = 0x0000,
    MODEL_FAN           = 0x0101,
    MODEL_LED_TUBE      = 0x0201,
    MODEL_LED_BULB      = 0x0202,
    MODEL_CEILING_LIGHT = 0x0203,
    MODEL_DOOR          = 0x0301
} model_id_t;

// The tag selects the union member; it is derived from the group's model.
typedef enum entity_kind : uint8_t {
    ENTITY_NONE = 0,
    ENTITY_FAN,
    ENTITY_LIGHT,
    ENTITY_DOOR
} entity_kind_t;

typedef enum entity_flag : uint8_t {
    ENTITY_FLAG_ON      = 0x01,
    ENTITY_FLAG_RUNNING = 0x02
} entity_flag_t;

typedef enum health_state : uint8_t {
    HEALTH_FAILED = 0,
    HEALTH_DEGRADED,
    HEALTH_GOOD
} health_state_t;

/* Only percent is stored as the health value. Derive the classification:
 * 0 = FAILED; 1..49 = DEGRADED; 50..100 = GOOD.
 * A new entity starts at 100. Empty slots also contain zero health, but are
 * absent because their kind is ENTITY_NONE. No automatic decay is specified.
 */

typedef struct {
    uint8_t percent;
    uint64_t operating_seconds;
} entity_health_t;
```

The model determines supported behaviour. The kind selects the settings union
member. Classification is derived from the stored health percentage; it is not
another field that needs to be updated inside every entity.

### 4.3 Device settings and tagged union

```c
typedef enum fan_direction : uint8_t {
    FAN_FORWARD = 0,
    FAN_REVERSE
} fan_direction_t;

typedef struct {
    uint8_t speed;
    // 1..5; OFF is represented by flags.
    fan_direction_t direction;
} fan_data_t;

// All three light models use this member. The model validates capabilities.
typedef struct {
    uint8_t brightness_percent;
    // 1..100; OFF is represented by flags.
    uint16_t color_temperature_k;
} light_data_t;

typedef enum door_position : uint8_t {
    DOOR_CLOSED = 0,
    DOOR_OPEN,
    DOOR_DESTROYED
} door_position_t;

typedef struct {
    door_position_t position;
    // Current settled position.
    door_position_t target;
    // CLOSED or OPEN during movement
    uint8_t locked;
    // Exactly 0 or 1.
    uint32_t motion_remaining_seconds;
} door_data_t;

typedef union {
    fan_data_t fan;
    light_data_t light;
    door_data_t door;
} entity_data_t;
```

Only the union member selected by the entity kind is used. For a stationary
door, target equals position and the timer is zero. During movement, the target
is OPEN or CLOSED, differs from the settled position, and has a nonzero timer.
A destroyed door has both position fields DESTROYED, zero lock, timer and flags,
and zero health.

### 4.4 Entity and group records

```c
// Binary-saveable: no pointers or function addresses. UID = slot index + 1.
typedef struct {
    entity_kind_t kind;
    char name[SH_NAME_SIZE];
    char location[SH_LOCATION_SIZE];
    // Empty string means unspecified.
    uint8_t flags;
    entity_health_t health;
    uint64_t energy_ws;
    entity_data_t data;
} entity_t;

// Binary-saveable. Each created group owns exactly 255 fixed entity slots.
typedef struct {
    group_id_t gid;
    char name[SH_NAME_SIZE];
    model_id_t model;
    uint16_t entity_count;
    //* 0..255; must equal occupied slot count.
    entity_t entities[SH_ENTITY_SLOTS];
} group_t;
```

The UID is implied by the entity's slot. The GID is stored because the file
contains only created group records and the loader must restore each to its
correct slot. `entity_count` is the occupied count, not the highest UID.

`ENTITY_NONE` marks an unused entity. OFF and FAILED entities are still occupied.
Removing one clears its slot without moving the records after it.

### 4.5 Options, capabilities, and results

```c
typedef enum option_id : uint8_t {
    OPTION_FAN_SPEED = 0,
    OPTION_FAN_DIRECTION,
    OPTION_BRIGHTNESS,
    OPTION_COLOR_TEMPERATURE,
    OPTION_DOOR_OPEN,
    OPTION_DOOR_LOCKED
} option_id_t;

typedef enum capability : uint32_t {
    CAP_FAN_SPEED         = 0x0001,
    CAP_FAN_DIRECTION     = 0x0002,
    CAP_BRIGHTNESS        = 0x0004,
    CAP_COLOR_TEMPERATURE = 0x0008,
    CAP_DOOR_OPEN_CLOSE   = 0x0010,
    CAP_DOOR_LOCK         = 0x0020,
    CAP_DOOR_BLAST        = 0x0040
} capability_t;

typedef enum sh_result {
    SH_OK = 0,
    SH_INVALID_ADDRESS,
    SH_GROUP_NOT_FOUND,
    SH_ENTITY_NOT_FOUND,
    SH_UNSUPPORTED_MODEL,
    SH_UNSUPPORTED_OPERATION,
    SH_INVALID_VALUE,
    SH_ENTITY_FAILED,
    SH_ENTITY_BUSY,
    SH_GROUP_NOT_EMPTY,
    SH_SCENE_REFERENCE_EXISTS,
    SH_CAPACITY_REACHED,
    SH_OUT_OF_MEMORY,
    SH_IO_ERROR,
    SH_INVALID_FILE
} sh_result_t;
```

Capabilities are model properties, while flags are entity state. A shared
LIGHT layout does not imply identical options for all three light models.
`sh_result_t` returns the outcome to the caller; terminal messages are handled
by the CLI. Missing scenes and locked/OFF door movement use `SH_INVALID_VALUE`
with context because the existing enum has no dedicated codes for those cases.

### 4.6 Status snapshots and model dispatch

```c
// Runtime-only output snapshot, suitable for formatting status in the CLI.
typedef struct {
    entity_kind_t kind;
    uint8_t flags;
    uint8_t health_percent;
    health_state_t health_state;
    uint32_t power_watts;
    uint64_t energy_ws;
    entity_data_t data;
} entity_status_t;

// Runtime-only dispatch table. NEVER fwrite this or the descriptor below.
typedef struct {
    sh_result_t (*on)(entity_t *entity);
    sh_result_t (*off)(entity_t *entity);
    sh_result_t (*status)(const entity_t *entity, entity_status_t *out);
    uint32_t (*get_power)(const entity_t *entity);
    uint64_t (*get_energy)(const entity_t *entity);
    sh_result_t (*validate_option)(const entity_t *entity,
                                   option_id_t option, int32_t value);
    sh_result_t (*set_option)(entity_t *entity,
                              option_id_t option, int32_t value);
    sh_result_t (*blast)(entity_t *entity);
    // Door only; NULL otherwise
} model_ops_t;

typedef struct {
    model_id_t id;
    entity_kind_t kind;
    char name[SH_NAME_SIZE];
    uint32_t rated_watts;
    uint32_t capabilities;
    uint16_t min_color_temperature_k;
    uint16_t max_color_temperature_k;
    uint8_t max_fan_speed;
    entity_data_t defaults;
    const model_ops_t *ops;
} model_descriptor_t;

extern const model_descriptor_t supported_models[SH_MODEL_COUNT];
```

The status record is temporary output data. The descriptor and operation table
are runtime catalogue data. They must not be loaded as pointers from a file.
The three light models use separate power and option wrappers so the correct
rating and temperature limits are selected despite sharing `ENTITY_LIGHT`.

### 4.7 Scenes and action records

```c
// Binary-saveable scenes. Blast is deliberately a direct operation only.
typedef enum scene_action_kind : uint8_t {
    SCENE_ACTION_NONE = 0,
    SCENE_ACTION_POWER_ON,
    SCENE_ACTION_POWER_OFF,
    SCENE_ACTION_SET_OPTION
} scene_action_kind_t;

typedef struct {
    entity_address_t target;
    // uid 00 can select the whole group
    scene_action_kind_t action;
    option_id_t option;
    // Used only by SET_OPTION
    int32_t value;
    // Used only by SET_OPTION
} scene_action_t;

typedef struct {
    uint8_t present;
    // Exactly 0 or 1
    char name[SH_NAME_SIZE];
    uint16_t action_count;
    scene_action_t actions[SH_MAX_SCENE_ACTIONS];
} scene_t;
```

A present scene uses the first `action_count` actions. NONE is valid only in
unused action slots. For power actions, unused option and value fields are zero.
Names identify scenes publicly, so compacting scene records during loading does
not change their user-facing identity. References use addresses, not pointers.

### 4.8 File header and home ownership

```c
/* Binary-saveable file header, followed by group_count group_t records,
 * then scene_count scene_t records. Write existing groups/scenes only.
 * Zero-initialize before filling. Signature is {'S','M','H','M',0,0,0,0}.
 * Raw structures remain specific to this build's layout and byte order.
 */
typedef struct {
    uint8_t signature[8];
    uint16_t format_version;
    uint32_t header_size;
    uint32_t group_record_size;
    uint32_t scene_record_size;
    uint16_t group_count;
    uint16_t scene_count;
    uint8_t logging_on;
    // Exactly 0 or 1.
    uint64_t simulated_seconds;
    uint64_t retired_energy_ws;
    // Energy of removed entities, never erased.
} state_file_header_t;

/* Runtime ownership only. Allocate each group when created; all its entity
 * slots start empty. NULL means no group at this GID. NEVER fwrite home_t.
 * Lifetime energy = retired_energy_ws + sum of occupied entity energies.
 */
typedef struct {
    group_t *groups[SH_GROUP_SLOTS];
    // index = gid - 1
    uint16_t group_count;
    scene_t scenes[SH_MAX_SCENES];
    uint16_t scene_count;
    bool logging_on;
    uint64_t simulated_seconds;
    uint64_t retired_energy_ws;
} home_t;
```

The file stores one header, then existing group records, then present scene
records. Group records include their complete fixed entity array. Absent groups
are omitted as records. The file signature is `SMHM` followed by four zero bytes.
The header's counts, version, and sizes are checked before records are accepted.

A NULL group pointer means no group at that GID. A scene with `present == 0` is
unused. Counts must match occupied records. Unused fields and slots are cleared.
`home_t` must never be saved directly, because it owns pointers.

```mermaid
classDiagram
    class home_t
    class group_t
    class entity_t
    class entity_data_t
    class model_descriptor_t
    class model_ops_t
    class scene_t
    class scene_action_t
    home_t "1" *-- "0..255" group_t : allocated groups
    group_t "1" *-- "255" entity_t : fixed slots
    entity_t *-- entity_data_t : tagged settings
    group_t --> model_descriptor_t : model ID lookup
    model_descriptor_t --> model_ops_t : runtime dispatch
    home_t "1" *-- "16" scene_t : fixed slots
    scene_t "1" *-- "32" scene_action_t : fixed slots
    scene_action_t ..> entity_t : target address or group selector
```

Slot counts in the diagram do not mean every slot is occupied. A deep copy
allocates independent groups; assigning `home_t` alone would share their pointers.
After a successful transfer, the old owned groups are freed once, and the
transferred temporary owner is cleared.

The existing header also checks the selected widths at compile time:

```c
static_assert(sizeof(group_id_t) == 1, "GID must occupy one byte");
static_assert(sizeof(entity_id_t) == 1, "UID must occupy one byte");
static_assert(sizeof(model_id_t) == 2, "Model ID must occupy two bytes");
static_assert(sizeof(entity_kind_t) == 1, "Entity tag must occupy one byte");
```

### 4.9 Planned application paths

`storage.h` will add this runtime-only structure. It is not a saved record.
The fixed path size is an application limit; truncated paths must be rejected.

```c
#define SH_PATH_SIZE 4096u

typedef struct {
    char state_file[SH_PATH_SIZE];
    char log_directory[SH_PATH_SIZE];
} app_paths_t;
```

## 5. Tasks, plan, and design

### 5.1 Tasks to complete

1. Define the five catalogue descriptors, defaults, ratings, capabilities, and
   model operation tables.
2. Implement home ownership, deep copying, slot lookup, creation, and removal.
3. Implement model behaviour and addressed single-entity/group operations.
4. Add simulation ticks, door movement, energy counters, and checked arithmetic.
5. Implement named scenes, reference checks, ordered application, and rollback.
6. Implement path resolution, binary validation, loading, and safe replacement
   of saved state.
7. Add command/energy logs and the persisted logging preference.
8. Connect argument parsing, menus, display, errors, and exit status.
9. Verify the behaviour, document usage, and repeat the sample cases.

### 5.2 Source and header structure

```text
include/
    device.h       existing types, catalogue and model interface
    home.h         ownership, records and lookup
    control.h      addressed operations and queries
    scene.h        scene creation, references and application
    simulation.h   time and energy
    storage.h      paths, validation and saved state
    logging.h      command and energy records
    cli.h          parsing, menus and output
src/
    main.c         entry point
    device.c       catalogue and callbacks
    home.c         home ownership and records
    control.c      single and group control
    scene.c        scene management
    simulation.c   ticks, movement and accounting
    storage.c      file operations
    logging.c      text logs
    cli.c          command coordinator and user interaction
tests/             planned behavioural checks and file fixtures
build/bin/
    smarthome      generated executable
```

The existing Makefile discovers `src/*.c` and uses C23 with warnings enabled.
Generated build files should be ignored by Git. Core modules accept typed inputs
and return results; they do not ask menu questions or write state after each
individual field change. The CLI saves once after an accepted mutating command.

### 5.3 Command execution

```mermaid
sequenceDiagram
    actor User
    participant CLI as Command coordinator
    participant Storage as State storage
    participant Core as Device control
    participant Log as Text logging
    User->>CLI: smarthome on 01.01
    CLI->>CLI: Parse command and resolve paths
    CLI->>Storage: Load and validate home
    Storage-->>CLI: Current home
    CLI->>Core: power_on with target address
    alt Operation rejected
        Core-->>CLI: Error with original state unchanged
        CLI->>Log: Record failure if enabled
        CLI-->>User: Report operation error
    else Operation accepted
        Core-->>CLI: Updated in-memory home
        CLI->>Storage: Save through temporary file
        alt Save fails
            Storage-->>CLI: Error with previous file retained
            CLI->>Log: Record save failure if enabled
            CLI-->>User: Report save error
        else Save succeeds
            Storage-->>CLI: New state installed
            CLI->>Log: Record result and energy if enabled
            CLI-->>User: Report success
        end
    end
    CLI->>CLI: Destroy temporary home and exit
```

Help runs without loading state. Queries load and inspect without saving.
Creation menus collect a complete request before creating a record and defer
success output until saving succeeds. Exit status is 0 for success, 1 for an
operation or I/O failure, and 2 for invalid command usage. A logging-only failure
is a warning after the saved operation.

### 5.4 Scene and group transactions

Scenes operate on a deep copy of the home; group mutations stage the affected
group. A rejected action discards its working result. Later scene actions see
successful earlier actions on that same copy. Creation validates definitions
and value ranges; application additionally validates current power, lock, health,
and busy conditions.

```mermaid
sequenceDiagram
    participant CLI as Command coordinator
    participant Scene as Scene manager
    participant Working as Independent home copy
    participant Control as Device control
    CLI->>Scene: apply_scene with name
    Scene->>Scene: Find and validate scene
    Scene->>Working: Deep-copy current home
    loop Actions in order until failure
        Scene->>Control: Execute action on working home
        Control->>Working: Validate and apply change
        Working-->>Control: Result
        Control-->>Scene: Action result
    end
    alt Any action failed
        Scene->>Working: Discard copy
        Scene-->>CLI: Failure with original unchanged
    else All actions succeeded
        Scene->>Working: Transfer completed result into original
        Scene-->>CLI: Success ready for saving
    end
```

### 5.5 Simulation formulas

```text
fan watts       = ceil(rated watts × speed / maximum speed)
light watts     = ceil(rated watts × brightness / 100)
door watts      = 120 while moving, otherwise zero
energy_ws       = watts × active seconds
energy_Wh       = energy_ws / 3600.0
energy_kWh      = energy_ws / 3600000.0
lifetime energy = retired energy + sum of live entity energies
```

OFF or failed entities draw zero. For a moving door, active seconds are the
smaller of tick duration and remaining travel time. The home clock advances by
the whole tick. A tick is staged and rejected if any counter or total would
overflow; display conversion never replaces the integer stored counter.

### 5.6 Phases of completion

| Phase | Work | Completion condition |
|---|---|---|
| 1. Catalogue and types | Define descriptors, defaults, capabilities and tables | Every model resolves and defaults satisfy its rules |
| 2. Home records | Implement allocation, cloning, lookup, creation and removal | Counts, addresses, ownership and ID reuse remain correct |
| 3. Device control | Add callbacks, option checks, flags and group staging | Model rules hold and rejected group operations change nothing |
| 4. Time and scenes | Add checked energy, movement, ordered actions and references | Known calculations match and scenes roll back on failure |
| 5. Files and logging | Add paths, record validation, safe saving and logs | State reloads across invocations and failures retain valid data |
| 6. CLI integration | Connect commands, menus, displays and exit codes | All documented command forms reach the intended functions |
| 7. Verification and submission | Run behavioural checks and write usage instructions | Sample results are reproducible and the five required functions are used |

## 6. Function requirements

The tables list signatures and responsibilities. `static` identifies a private
source-file helper. The additional interfaces are planned, not already
implemented. Headers use `device.h`, `<stddef.h>`, and `<stdio.h>` where needed.

Required pointers are non-null, output arguments do not alias inputs, and
outputs become valid only on success. Record lookup pointers are borrowed;
callers must not free them or keep them after their home is replaced or destroyed.
Allocating functions release partial allocations on failure. Unless stated
otherwise, a rejected mutation leaves the input home unchanged.

The five assignment functions are `init_devices`, `toggle_device_flag`,
`apply_scene`, `log_energy_usage`, and `display_device_status`. All other
functions support their use through the command-line application.

### 6.1 Home ownership and device creation — `home.h`, `home.c`

| Function signature | Requirement and responsibility |
|---|---|
| `void init_devices(home_t *home);` | Initialise a fresh `home_t`: clear group pointers, scenes, counts, clock, and retired energy, then enable logging. It creates no sample devices. |
| `void destroy_home(home_t *home);` | Free each allocated group, clear its pointer, and reset the home. Scene arrays are embedded and do not need separate frees. |
| `sh_result_t clone_home(const home_t *source, home_t *out);` | Copy counters and embedded scenes, and allocate independent copies of every occupied group. Require a fresh destination, preserve the source, and release partial allocations if copying fails. |
| `sh_result_t create_group(home_t *home, const char *name, model_id_t model, group_id_t *out_gid);` | Validate the name and model, allocate a zeroed group in the first free slot, and install its name, GID, and model. Increase the home group count and return the assigned GID only after success. |
| `sh_result_t create_entity(home_t *home, group_id_t gid, const char *name, const char *location, entity_address_t *out_address);` | Validate the group and metadata, then fill the first empty entity slot with model defaults, OFF state, full health, and zero counters. Increase the occupied count and return the assigned address. |
| `sh_result_t remove_entity(home_t *home, entity_address_t address);` | Reject UID zero, absent targets, ON/RUNNING state, and scene references. After checking overflow, transfer energy to the retired counter, clear the entire slot, and decrease the occupied count. |
| `sh_result_t remove_group(home_t *home, group_id_t gid);` | Reject GID zero, an absent group, a nonempty group, or a scene mentioning its GID. Otherwise free the group, clear the owning pointer, and reduce the home count. |
| `sh_result_t find_group(home_t *home, group_id_t gid, group_t **out);` | Validate the GID and return a borrowed mutable group pointer through out. Reject reserved zero before indexing, and return group-not-found for an unused valid slot. |
| `sh_result_t find_entity(home_t *home, entity_address_t address, entity_t **out);` | Resolve a nonzero single-entity address and return a borrowed mutable entity pointer through out. Reject group selectors and empty slots without allocating anything. |
| `sh_result_t find_group_const(const home_t *home, group_id_t gid, const group_t **out);` | Perform the same lookup as `find_group()`, returning a pointer to const data. Display and query paths use this version so they cannot accidentally mutate a record through the returned pointer. |
| `sh_result_t find_entity_const(const home_t *home, entity_address_t address, const entity_t **out);` | Perform the same single-entity checks as `find_entity()` and return a const pointer. Its lifetime ends when the group is removed, the owning home is replaced, or the home is destroyed. |

### 6.2 Catalogue and model behaviour — `device.h`, `device.c`

| Function signature | Requirement and responsibility |
|---|---|
| `const model_descriptor_t *find_model(model_id_t id);` | Search the five compiled catalogue entries for an exact model ID. Return a const descriptor pointer when found, otherwise NULL. |
| `health_state_t classify_health(uint8_t percent);` | Map a validated percentage to FAILED, DEGRADED, or GOOD using the stated thresholds. This is a calculation, not a state mutation. |
| `sh_result_t validate_entity(const model_descriptor_t *model, const entity_t *entity);` | Check a nonempty entity against its group's descriptor: matching kind, valid flags and health, terminated metadata, valid settings, and model-specific state relationships. For fans and lights, ON and RUNNING must agree. |
| `static sh_result_t fan_on(entity_t *entity);` | Reject a failed fan. Otherwise retain speed and direction and set ON and RUNNING. |
| `static sh_result_t fan_off(entity_t *entity);` | Clear ON and RUNNING without changing the stored speed, direction, health, or energy. OFF is permitted on a failed fan and is safe to repeat. |
| `static sh_result_t fan_validate_option(const entity_t *entity, option_id_t option, int32_t value);` | Accept only fan speed and direction options. Check speed 1–5 or the two valid direction enum values, then check failure state before accepting a change. |
| `static sh_result_t fan_set_option(entity_t *entity, option_id_t option, int32_t value);` | Call the fan option validator and update only the selected field after success. It can configure an OFF fan. |
| `static uint32_t fan_get_power(const entity_t *entity);` | Return zero for an OFF or failed fan. Otherwise calculate the integer ceiling of rated watts times speed divided by maximum speed, using the fan constants. |
| `static sh_result_t light_on(entity_t *entity);` | Reject a failed light and otherwise set ON and RUNNING. It is shared by the three light models because switching power does not depend on their wattages. |
| `static sh_result_t light_off(entity_t *entity);` | Clear both operating flags and preserve brightness, temperature, and energy. It is shared by the three light models and succeeds when the light is already OFF. |
| `static sh_result_t light_validate_option(const entity_t *entity, option_id_t option, int32_t value);` | Check the common brightness option, its 1–100 range, and failure state. Other option IDs return unsupported operation here. |
| `static sh_result_t light_set_option(entity_t *entity, option_id_t option, int32_t value);` | Use the common brightness validator and write the brightness after success. This private shared setter handles brightness only. |
| `static uint32_t tube_get_power(const entity_t *entity);` | Use the tube's 20 W rating and brightness percentage to calculate current watts, rounded upward. Return zero when OFF or failed. |
| `static uint32_t bulb_get_power(const entity_t *entity);` | Use the bulb's 9 W rating with the same brightness formula and OFF/failure rules. Colour temperature does not affect power in this simulation. |
| `static uint32_t ceiling_get_power(const entity_t *entity);` | Use the ceiling light's 40 W rating with the brightness formula. Separate callbacks prevent a shared LIGHT kind from accidentally selecting the wrong rating. |
| `static sh_result_t door_on(entity_t *entity);` | Reject a failed or destroyed door. Otherwise set ON without inventing a movement. |
| `static sh_result_t door_off(entity_t *entity);` | Clear ON and RUNNING, clear remaining movement time, and set target to the last settled position. Preserve lock and energy. |
| `static sh_result_t door_validate_option(const entity_t *entity, option_id_t option, int32_t value);` | Accept only Boolean open/close and lock/unlock values on a healthy door. Check power, lock, settled position, and busy conditions for the requested operation without writing fields. |
| `static sh_result_t door_set_option(entity_t *entity, option_id_t option, int32_t value);` | Validate, then either start five-second travel by updating target, timer and RUNNING, or change the lock field. A valid request for the settled position is a no-op; movement completes through a later tick. |
| `static uint32_t door_get_power(const entity_t *entity);` | Return 120 W only for a healthy powered door with RUNNING set and a valid movement timer. Otherwise return zero. |
| `static sh_result_t door_blast(entity_t *entity);` | Reject an already failed door. Otherwise set both position fields to DESTROYED, health to zero, lock to zero, flags to zero, and timer to zero. |
| `static sh_result_t model_status(const entity_t *entity, entity_status_t *out);` | Copy kind, flags, health percentage, derived classification, energy, and settings into an output snapshot. Initialise `power_watts` to zero. |
| `static uint64_t model_get_energy(const entity_t *entity);` | Return the entity's stored watt-second counter without conversion or mutation. This callback can be shared by all five model tables. |
| `static sh_result_t tube_validate_option(const entity_t *entity, option_id_t option, int32_t value);` | Select the tube descriptor and call `validate_light_for_model()`. Brightness is supported. |
| `static sh_result_t tube_set_option(entity_t *entity, option_id_t option, int32_t value);` | Select the tube descriptor and call `set_light_for_model()`. Only a validated brightness change can be committed; the fixed 4000 K value remains unchanged. |
| `static sh_result_t bulb_validate_option(const entity_t *entity, option_id_t option, int32_t value);` | Select the bulb descriptor and validate brightness or temperature against its capabilities and limits. The entity itself is not modified. |
| `static sh_result_t bulb_set_option(entity_t *entity, option_id_t option, int32_t value);` | Select the bulb descriptor and apply a validated brightness or temperature change. No power flag is changed by this setter. |
| `static sh_result_t ceiling_validate_option(const entity_t *entity, option_id_t option, int32_t value);` | Select the ceiling descriptor and validate its brightness or temperature request. Keeping this wrapper separate permits later catalogue limits to differ without adding a model field to each entity. |
| `static sh_result_t ceiling_set_option(entity_t *entity, option_id_t option, int32_t value);` | Select the ceiling descriptor and apply only the requested validated field. All other settings, flags, counters, and metadata remain unchanged. |
| `static sh_result_t validate_light_for_model( const model_descriptor_t *model, const entity_t *entity, option_id_t option, int32_t value);` | Inspect the supplied descriptor's capabilities. Delegate brightness checks to the common validator; validate temperature against the descriptor limits only when supported. |
| `static sh_result_t set_light_for_model( const model_descriptor_t *model, entity_t *entity, option_id_t option, int32_t value);` | Validate with the explicit descriptor, then dispatch to the common brightness setter or assign the temperature. This is the shared implementation path behind the three model-specific setting wrappers. |

### 6.3 Addressed control and queries — `control.h`, `control.c`

| Function signature | Requirement and responsibility |
|---|---|
| `sh_result_t power_on(home_t *home, entity_address_t target);` | Resolve the target and call its model's ON callback. A direct target affects one entity. |
| `sh_result_t power_off(home_t *home, entity_address_t target);` | Resolve and switch OFF selected occupied entities through their model tables. A group follows the same staged commit rule. |
| `sh_result_t toggle_device_flag(home_t *home, entity_address_t target, entity_flag_t flag);` | Accept only the single ON flag. For each selected entity, inspect its original ON bit and call the corresponding OFF or ON callback. |
| `sh_result_t set_device_option(home_t *home, entity_address_t target, option_id_t option, int32_t value);` | Resolve the target and descriptor, check capability, and invoke the model setter. For a group, apply all setters to a staged group and commit only if every member accepts the request. |
| `sh_result_t blast_device(home_t *home, entity_address_t address);` | Reject UID zero. Resolve one occupied entity and check that its model provides a blast callback. |
| `sh_result_t get_device_status(const home_t *home, entity_address_t address, entity_status_t *out);` | Resolve a single entity and its descriptor. Call the status callback, then fill `power_watts` using that descriptor's power callback. |
| `sh_result_t get_power(const home_t *home, entity_address_t target, uint64_t *out_watts);` | Return the selected entity's current watts or the sum for a group. Use a 64-bit output for the aggregate, skip empty slots, and check additions. |
| `sh_result_t get_energy(const home_t *home, entity_address_t target, uint64_t *out_energy_ws);` | Return stored watt-seconds for one entity or sum the occupied members of a group, checking additions. It excludes retired entities because they no longer belong to an occupied address. |
| `sh_result_t get_total_energy(const home_t *home, uint64_t *out_energy_ws);` | Sum the energy of every occupied entity and add `retired_energy_ws`, with overflow checks. This produces lifetime home energy and preserves consumption from devices that have been removed. |

### 6.4 Scene management — `scene.h`, `scene.c`

| Function signature | Requirement and responsibility |
|---|---|
| `const scene_t *find_scene(const home_t *home, const char *name);` | Search present scene slots by exact case-sensitive name. Return a borrowed const pointer, or NULL when no scene matches. |
| `sh_result_t validate_scene(const home_t *home, const scene_t *scene);` | Check a candidate scene's name, presence marker, action count, used action kinds, targets, capability, and value ranges. Ensure unused action fields follow the zeroed-storage convention. |
| `sh_result_t create_scene(home_t *home, const char *name, const scene_action_t *actions, size_t count);` | Validate a unique name, action count, definitions, and targets, then copy the actions into a zeroed present scene in the first free slot. Increase the scene count only after the candidate is accepted. |
| `sh_result_t remove_scene(home_t *home, const char *name);` | Find the scene by name, zero its complete slot, and reduce the scene count. A missing scene returns `SH_INVALID_VALUE`. |
| `sh_result_t apply_scene(home_t *home, const char *name);` | Find and validate the named scene, execute its ordered actions on a deep copy, and accept the complete result only after all succeed. Return the first failing result and discard the copy on failure; do not advance time or save here. |
| `bool scene_references_entity(const home_t *home, entity_address_t address);` | Check every used action of every present scene. Return true for an exact address match or for the same GID with UID zero. |
| `bool scene_references_group(const home_t *home, group_id_t gid);` | Return true if any used action mentions the requested GID, regardless of its UID. Group removal must reject both direct-member references and group selectors. |
| `static sh_result_t execute_scene_action(home_t *home, const scene_action_t *action);` | Dispatch one action on the supplied working home to `power_on()`, `power_off()`, or `set_device_option()`. Reject NONE and unrecognised kinds. |

### 6.5 Simulation and energy — `simulation.h`, `simulation.c`

| Function signature | Requirement and responsibility |
|---|---|
| `sh_result_t advance_time(home_t *home, uint64_t seconds);` | Reject any update that would overflow the home clock, entity energy, operating time, or lifetime energy. Clone the home, advance each occupied entity, check the complete result, and transfer ownership only after success. |
| `double energy_to_wh(uint64_t energy_ws);` | Convert a stored integer watt-second value to `double` and divide by 3600.0 for display. It does not alter the original counter or round the saved value. |
| `double energy_to_kwh(uint64_t energy_ws);` | Convert watt-seconds to displayed kilowatt-hours by dividing by 3600000.0. Large integer counters may not be exactly representable as doubles; the integer state remains authoritative even when formatted output is rounded. |
| `static sh_result_t advance_entity(entity_t *entity, const model_descriptor_t *model, uint64_t seconds);` | Resolve active seconds from RUNNING state and the requested duration. For a moving door use the smaller of duration and remaining timer. |

### 6.6 State files and paths — `storage.h`, `storage.c`

| Function signature | Requirement and responsibility |
|---|---|
| `sh_result_t resolve_app_paths(app_paths_t *out);` | Read the XDG bases and HOME, choose valid absolute directories, and construct the state-file and log-directory paths. Check every result for truncation before accepting it. |
| `sh_result_t ensure_app_directories(const app_paths_t *paths);` | Create missing application directories and necessary parent directories. Treat an existing directory as success, but reject a regular file occupying a required directory path. |
| `sh_result_t load_state(home_t *out, const char *path);` | Build a fresh output home from validated header, group, and scene records, transferring ownership only after the whole file is accepted. A missing file initialises an empty home; other failures close the file and release temporary allocations. |
| `sh_result_t save_state(const home_t *home, const char *path);` | Validate the home, construct its file header, and write only existing group and scene records through a temporary file. Check writes, flush, close, and rename. |
| `sh_result_t validate_home(const home_t *home);` | Check pointer slots, GID/index agreement, counts, catalogue matches, each occupied entity, unused slots, scene-name uniqueness, scene definitions and references, and total energy bounds. It validates semantic data without running scene actions. |

### 6.7 Logging — `logging.h`, `logging.c`

| Function signature | Requirement and responsibility |
|---|---|
| `sh_result_t set_logging(home_t *home, bool enabled);` | Assign the requested Boolean preference in memory. Repeating the current preference succeeds without affecting energy or time. |
| `sh_result_t log_command(const home_t *home, const app_paths_t *paths, bool record_enabled, int argc, char *const argv[], sh_result_t result);` | If `record_enabled` is false, return success without opening a file. Otherwise choose the current date's log, append a timestamped command and result, escape argument text, and check write/close results. |
| `sh_result_t log_energy_usage(const home_t *home, const app_paths_t *paths);` | Return success without writing if `home->logging_on` is false. Otherwise query current total power and live/retired/lifetime energy, then append a dated snapshot including simulated seconds. |

### 6.8 CLI parsing, menus, and output — `cli.h`, `cli.c`

| Function signature | Requirement and responsibility |
|---|---|
| `int run_cli(int argc, char *argv[]);` | Own the complete invocation. Classify the command as help, query, or mutation; check arguments; resolve paths; load the home; dispatch; save changed state; log using the correct preference; print the outcome; and destroy all owned objects. |
| `const char *sh_result_string(sh_result_t result);` | Map each defined result enum to a stable readable description. Return a fallback for an unknown enum value. |
| `sh_result_t parse_group_id(const char *text, group_id_t *out);` | Require exactly two hexadecimal digits, accepting upper or lower case letters. Reject zero and values outside the one-byte stored range. |
| `sh_result_t parse_model_id(const char *text, model_id_t *out);` | Require exactly four hexadecimal digits and convert to the two-byte model ID. Syntax validity and catalogue support are separate checks: creation or lookup rejects a syntactically valid but unsupported model. |
| `sh_result_t parse_entity_address(const char *text, entity_address_t *out);` | Require exactly two hex digits, one full stop, and two hex digits, with no trailing text. Reject GID zero, allow UID zero for later group selection, and fill the two address fields. |
| `sh_result_t parse_option(const char *name, const char *value, option_id_t *out_option, int32_t *out_value);` | Map the exact supported option spelling and its value to `option_id_t` and `int32_t`. Convert direction words to enum values. |
| `sh_result_t parse_seconds(const char *text, uint64_t *out);` | Require a complete unsigned decimal integer, including zero, that fits in `uint64_t`. Reject signs, an empty string, whitespace around the value, overflow, and trailing characters. |
| `sh_result_t create_group_menu(home_t *home, FILE *in, FILE *out);` | Read a name, display the supported models, and read a model selection from `FILE *in`. Validate and call `create_group()` only after all input is available. |
| `sh_result_t create_entity_menu(home_t *home, FILE *in, FILE *out);` | Display existing groups and request GID, entity name, and optional location. Build the request before calling `create_entity()`. |
| `sh_result_t create_scene_menu(home_t *home, FILE *in, FILE *out);` | Read a unique scene name and an action count from 1 to 32, then read each action kind, address, and any option/value. Build a temporary action array, display its order, and call `create_scene()` after the complete request is valid. |
| `void print_help(FILE *out);` | Print the command forms, address notation, option spellings, and basic usage. It does not require a home or state file. |
| `void list_models(FILE *out);` | Print each supported model's ID, name, kind, rating, defaults, and capabilities. Use the compiled catalogue, not a scan of created groups. |
| `void list_groups(const home_t *home, FILE *out);` | Visit non-null group slots and print GID, name, associated model, and occupied count out of 255. Do not create or load descriptors into saved records. |
| `sh_result_t list_entities(const home_t *home, group_id_t gid, FILE *out);` | If its internal GID argument is zero, visit every created group; otherwise require that group to exist. Print only occupied entities with `gid.uid`, names, locations, and model information. |
| `sh_result_t display_device_status(const home_t *home, entity_address_t target, FILE *out);` | For a direct address, combine metadata with `get_device_status()` and print model, name, location, flags, settings, health, operating seconds, watts, and Wh. For UID zero, print each occupied member and an ON/OFF/MIXED power summary. |
| `sh_result_t display_options(const home_t *home, entity_address_t target, FILE *out);` | Resolve the target group's model and print its supported option names, input forms, and ranges. A direct address must still refer to an occupied entity. |
| `sh_result_t display_energy_summary(const home_t *home, FILE *out);` | Print live energy, retired energy, and their lifetime sum, with clear units. Use integer counters as the source and conversion helpers for Wh/kWh. |
| `void list_scenes(const home_t *home, FILE *out);` | Print present scene names and action counts, or an empty-list message. Do not expose slot indices as stable scene IDs. |
| `sh_result_t display_scene(const home_t *home, const char *name, FILE *out);` | Find one scene by name and print its actions in order, with target addresses, action names, and option/value details where applicable. Do not execute the scene or require it to be executable in the current power state. |

### 6.9 Program entry — `main.c`

| Function signature | Requirement and responsibility |
|---|---|
| `int main(int argc, char *argv[]);` | Pass `argc` and `argv` to `run_cli()` and return its exit status. It should remain a small entry point. |

### 6.10 Additional interface conditions

- `toggle_device_flag()` accepts only `ENTITY_FLAG_ON`. Unknown masks, several
  masks together, and direct RUNNING changes are invalid.
- `get_device_status()` returns one snapshot and rejects UID zero. Its display
  caller expands group selectors. The shared callback fills common fields;
  the public query fills watts through the selected descriptor.
- `find_entity()` and its const version reject UID zero. Group expansion belongs
  in the control layer. A zero GID is used only as the internal “list all”
  sentinel for `list_entities()`, not as a valid stored group.
- Light option wrappers pass the appropriate descriptor to shared helpers.
  Common light validation/setting handles brightness; model-aware helpers
  handle supported temperature changes.
- `validate_scene()` checks definitions using descriptors and range rules,
  rather than treating every action as an immediate execution request.
- `apply_scene()` returns a result code, not an action index. The initial CLI
  reports the scene name and error; no global diagnostic state is required.
- `validate_home()` returns `SH_INVALID_VALUE` for semantic defects in memory.
  Loading maps invalid stored content to `SH_INVALID_FILE` without hiding
  actual allocation or I/O failures.
- Menus read complete lines and detect oversized input. EOF cancels without
  saving; the coordinator displays cancellation rather than a device-state error.
- Output functions returning `void` are followed by stream-error checks in the
  coordinator. Queries and displays must not mutate the home.

## 7. Sample input and expected output — five cases

These are proposed demonstration cases, not captured runs of an implemented
program. Each case has its own stated starting home and runs independently.
In input blocks, `$` marks a shell command; labelled answers below creation
commands are the responses entered into that menu. Output blocks show the
relevant results; catalogue listings and repeated prompts are omitted.

### Case 1 — create a group and an entity

**Starting condition:** No state file exists. The first group and entity slots
are free. This case checks initialisation, menu creation, defaults, and storage
between separate invocations.

**Sample input**

```text
$ ./build/bin/smarthome create group
Group name: Bedroom fans
Model: 0101
$ ./build/bin/smarthome create entity
Group: 01
Entity name: Window fan
Location: Bedroom
$ ./build/bin/smarthome groups list
$ ./build/bin/smarthome status 01.01
```

**Expected output**

```text
Created group 01: Bedroom fans
Model: 0101 - Fan
Created entity 01.01: Window fan

GID  NAME          MODEL  ENTITIES
01   Bedroom fans  0101   1 / 255

Address: 01.01
Name: Window fan
Location: Bedroom
Model: 0101 - Fan
Power state: OFF
Running: NO
Speed: 3
Direction: FORWARD
Health: 100% - GOOD
Operating time: 0 seconds
Power draw: 0 W
Energy consumed: 0.000000 Wh
```

**Expected effect:** State contains one group and one occupied entity. A later
query sees the same name, model, and defaults without creating them again.

### Case 2 — control a group and calculate fan energy

**Starting condition:** Group `01` contains two healthy OFF fans, Window fan at
`01.01` and Bed fan at `01.02`. Both have zero energy and operating time; the
home clock is zero.

**Sample input**

```text
$ ./build/bin/smarthome on 01.00
$ ./build/bin/smarthome set 01.00 fan_speed 5
$ ./build/bin/smarthome tick 1800
$ ./build/bin/smarthome get_power 01.00
$ ./build/bin/smarthome get_energy 01.01
$ ./build/bin/smarthome get_energy 01.02
$ ./build/bin/smarthome get_energy 01.00
```

**Expected output**

```text
Switched ON 2 entities in group 01.
Set fan_speed to 5 for 2 entities in group 01.
Advanced simulation by 1800 seconds.
Simulated time: 1800 seconds

Group 01 power draw: 120 W
Entity 01.01 energy consumed: 30.000000 Wh
Entity 01.02 energy consumed: 30.000000 Wh
Group 01 energy consumed: 60.000000 Wh
```

**Calculation:** Each fan draws 60 W at speed 5. Each uses 108,000 watt-seconds,
or 30 Wh. The group uses 60 Wh; both operating-time counters become 1800.

### Case 3 — create and apply the Night scene

**Starting condition:** Group `01` contains two healthy OFF fans at speed 3.
Group `02` contains one healthy ON bulb. All energy counters and the clock
are zero. No Night scene exists.

**Sample input**

```text
$ ./build/bin/smarthome create scene
Scene name: Night
Action count: 3
Action 1 type: set_option
Action 1 target: 01.00
Action 1 option: fan_speed
Action 1 value: 1
Action 2 type: power_on
Action 2 target: 01.00
Action 3 type: power_off
Action 3 target: 02.00
$ ./build/bin/smarthome scenes show Night
$ ./build/bin/smarthome scenes apply Night
$ ./build/bin/smarthome get_power 01.00
$ ./build/bin/smarthome get_power 02.00
$ ./build/bin/smarthome energy
```

**Expected output**

```text
Created scene: Night
Actions: 3

Scene: Night
1. SET_OPTION 01.00 fan_speed 1
2. POWER_ON 01.00
3. POWER_OFF 02.00

Applied scene: Night
Group 01 power draw: 24 W
Group 02 power draw: 0 W
Live energy: 0.000000 Wh
Retired energy: 0.000000 Wh
Lifetime energy: 0.000000 Wh
```

**Expected effect:** Each fan is ON at speed 1 and draws 12 W. The bulb is OFF.
No energy is added because applying a scene does not advance time.

### Case 4 — complete door movement across two ticks

**Starting condition:** Entity `01.01` is a healthy OFF door, CLOSED and unlocked,
with zero counters. The home clock is zero.

**Sample input**

```text
$ ./build/bin/smarthome on 01.01
$ ./build/bin/smarthome set 01.01 door_open 1
$ ./build/bin/smarthome tick 2
$ ./build/bin/smarthome status 01.01
$ ./build/bin/smarthome tick 10
$ ./build/bin/smarthome status 01.01
```

**Expected output**

```text
Switched ON entity 01.01.
Door 01.01 started opening.
Advanced simulation by 2 seconds.
Simulated time: 2 seconds

Address: 01.01
Power state: ON
Running: YES
Position: CLOSED
Target: OPEN
Locked: NO
Motion remaining: 3 seconds
Operating time: 2 seconds
Power draw: 120 W
Energy: 240 Ws (0.066667 Wh)

Advanced simulation by 10 seconds.
Simulated time: 12 seconds

Address: 01.01
Power state: ON
Running: NO
Position: OPEN
Target: OPEN
Locked: NO
Motion remaining: 0 seconds
Operating time: 5 seconds
Power draw: 0 W
Energy: 600 Ws (0.166667 Wh)
```

**Calculation:** The second tick charges only the remaining three active seconds.
Total door energy is 120 × 5 = 600 watt-seconds, although twelve seconds have
elapsed on the home clock. The powered stationary door then draws zero.

### Case 5 — reject invalid input and roll back a failed scene

**Starting condition:** Bulb `01.01` is healthy and ON at 100% brightness with
zero energy. Door `02.01` is healthy and OFF. A saved scene named Away has two
actions: switch bulb `01.01` OFF, then switch door `02.01` ON. The scene was
created before the door is destroyed in the following commands.

**Sample input**

```text
$ ./build/bin/smarthome set 01.01 brightness 101
$ ./build/bin/smarthome blast 02.01
$ ./build/bin/smarthome scenes apply Away
$ ./build/bin/smarthome status 01.01
$ ./build/bin/smarthome status 02.01
```

**Expected output**

```text
Error: brightness must be between 1 and 100.
Destroyed door 02.01.
Error: scene Away could not be applied because a target entity has failed.
No scene changes were committed.

Address: 01.01
Power state: ON
Running: YES
Brightness: 100%
Health: 100% - GOOD
Power draw: 9 W
Energy consumed: 0.000000 Wh

Address: 02.01
Power state: OFF
Running: NO
Position: DESTROYED
Target: DESTROYED
Health: 0% - FAILED
Power draw: 0 W
Energy consumed: 0.000000 Wh
```

**Expected effect:** Invalid brightness changes nothing. Blast is a separate
successful command and stays saved. During scene execution the temporary bulb
switches OFF, but powering the destroyed door fails. Discarding that scene copy
preserves the original bulb's ON state. The failed scene does not undo the
previous blast command or erase any energy.

## 8. Files, logging, and failure handling

### 8.1 File locations and format

| Data | Preferred path | Fallback |
|---|---|---|
| State | `$XDG_STATE_HOME/smarthome/state.bin` | `$HOME/.local/state/smarthome/state.bin` |
| Logs | `$XDG_CACHE_HOME/smarthome/logs/log-YYYY-MM-DD.log` | `$HOME/.cache/smarthome/logs/log-YYYY-MM-DD.log` |

Only nonempty absolute XDG bases are used; otherwise use the HOME fallback.
A missing state file initialises an empty home with logging ON. An unreadable,
truncated, or incompatible existing file produces an error, not a new empty home.
Raw structure files are specific to this build's layout and byte order. Binary
storage is not encryption.

A save validates the home, writes a zero-initialised header and records to a
unique temporary file beside the destination, checks writing, flushing, and
closing, and renames only after success. Failure retains the previous state
file and removes temporary output. Power-loss recovery and concurrent writers
are outside this version's guarantees.

### 8.2 Logging policy

Command records contain real timestamps, simulated time, invocation, and result.
Energy snapshots contain current total watts, live energy, retired energy, and
lifetime energy. User-controlled text is escaped so it cannot add fake log lines.
Interactive menu conversations are not reconstructed from `argv`.

The OFF transition is recorded using its previous enabled preference after the
save result is known. The ON transition is recorded after a successful save
reenables logging. A failed OFF-to-ON save leaves logging OFF. Energy snapshots
are written only after accepted saved mutations while the new preference is ON.
Log write failures warn without undoing committed state; a failed log directory
must not prevent an otherwise valid state save.

### 8.3 Error reporting

| Error category | Intended result |
|---|---|
| Malformed command, extra arguments or invalid numeric syntax | Usage error, exit 2 |
| Invalid reserved address or operation selector | `SH_INVALID_ADDRESS` |
| Absent group or entity | `SH_GROUP_NOT_FOUND` or `SH_ENTITY_NOT_FOUND` |
| Model not in catalogue | `SH_UNSUPPORTED_MODEL` |
| Unsupported model operation | `SH_UNSUPPORTED_OPERATION` |
| Invalid setting, scene name, locked/OFF movement, or arithmetic overflow | `SH_INVALID_VALUE` |
| Failed entity receiving ON or setting changes | `SH_ENTITY_FAILED` |
| Door operation while moving | `SH_ENTITY_BUSY` |
| Removing a nonempty group | `SH_GROUP_NOT_EMPTY` |
| Removal blocked by a scene | `SH_SCENE_REFERENCE_EXISTS` |
| Full slots or failed allocation | `SH_CAPACITY_REACHED` or `SH_OUT_OF_MEMORY` |
| Filesystem or output failure | `SH_IO_ERROR` |
| Invalid saved records or incompatible file layout | `SH_INVALID_FILE` |

Errors should identify the operation and relevant target or option. Logging-only
warnings do not reverse success. An output failure after a save cannot reverse
that save either; it must be reported without pretending the old state remains.

## 9. Verification and submission

### 9.1 Checks before completion

| Area | Verification |
|---|---|
| Addresses and input | Hex notation, reserved zero, absent slots, extra text, oversized names, and EOF cancellation |
| Capacity and ownership | Full slots, first-free reuse, unshifted IDs, deep copies, allocation failure and cleanup |
| Model behaviour | Correct defaults, capabilities, flags, option bounds, failed devices and door prerequisites |
| Group and scene execution | Ordered actions, empty groups, dynamic group membership and rejection without partial changes |
| Energy | Known fan/door calculations, OFF consumption, operating time, aggregate totals and overflow rejection |
| Removal | ON/RUNNING rejection, direct/group scene references, retired energy and lifetime preservation |
| State files | Round trip, version/signature/size errors, malformed records, invalid references, truncation and trailing bytes |
| Logging and I/O | OFF/ON transitions, energy while logging is disabled, log warnings and previous-file retention on save failure |

Checks should run with temporary state and cache directories. Compiler sanitizers
can be used to inspect invalid memory access, leaked allocations, and double frees.
Record comparisons should inspect fields rather than assume padding bytes match.
The five sample cases become demonstration targets only after implementation.

### 9.2 Final deliverables

The project is complete when the five assignment functions are implemented and
used by the CLI, state survives separate invocations, the sample calculations
match, and failed operations leave no partial changes. The submission should
contain source files, headers, Makefile, this design write-up, usage instructions,
and verified demonstration results.

The README should explain building with C23, running
`./build/bin/smarthome`, supported command forms, file locations, simulation
assumptions, and known limits. The earlier [plan-2.md](plan-2.md) retains the longer
per-function discussion; this document arranges the design as an assignment
statement, layout, task plan, function specification, and sample cases.
