# Project 39 — detailed project plan

| Item | Description |
|---|---|
| Title | Smart Home Device Controller Simulator with Scene Presets and Energy Usage Logging |
| Language | C23 |
| Application | `smarthome` |
| Type | C fundamentals micro assignment |

## Contents

1. [Aim of the project](#1-aim-of-the-project)
2. [What the application represents](#2-what-the-application-represents)
3. [Features and limits](#3-features-and-limits)
4. [Directory and module structure](#4-directory-and-module-structure)
5. [Data declarations and their purpose](#5-data-declarations-and-their-purpose)
6. [Command processing and persistence](#6-command-processing-and-persistence)
7. [Function interfaces and responsibilities](#7-function-interfaces-and-responsibilities)
8. [Command reference and dispatch](#8-command-reference-and-dispatch)
9. [Demonstration cases](#9-demonstration-cases)
10. [Implementation stages](#10-implementation-stages)
11. [Verification plan](#11-verification-plan)
12. [Final submission](#12-final-submission)

## 1. Aim of the project

The statement asks for a smart home simulator with device control, scene presets,
and energy usage logging. I am treating a device as an individual entity belonging
to a group. Each group has one supported model associated with it. The model
decides which settings and functions are applicable to the entities in that group.

The final output is a terminal application. A user should be able to create a group,
add entities, switch them ON or OFF, change their settings, save a scene, and check
energy consumption. The data should still be present after the application exits.

This plan expands [plan-1.md](plan-1.md). The earlier raw plan records how the idea
changed; this file records the structure and behaviour intended for implementation.
The declarations already present in [device.h](../../../include/device.h) are
included below, followed by the planned function interfaces and their responsibilities.

> [!NOTE]
> The current project has a data model and a Makefile. The source directory is
> empty. Descriptions such as “creates,” “saves,” or “returns” below specify the
> intended behaviour of a function; they do not mean its implementation is complete.

### 1.1 Objectives

1. Represent device state using structures, enums, a tagged union, and bit flags.
2. Use fixed slots for entity addresses and dynamic allocation for groups.
3. Associate a model with its operations through function pointers.
4. Validate a command before accepting a change to the stored home.
5. Execute several ordered device actions through a named scene.
6. Calculate energy from simulated power and elapsed simulation time.
7. Save application state in binary files and append readable activity logs.
8. Keep input, device behaviour, storage, and display in separate source modules.

### 1.2 The five functions from the assignment

| Assignment requirement | Function | Place in this design |
|---|---|---|
| Set up the device list | `init_devices()` | Initialise an empty home with valid defaults |
| Device status as bit flags | `toggle_device_flag()` | Toggle power through the model's validated operations |
| Scene presets | `apply_scene()` | Execute a saved sequence without leaving a partial result |
| Energy usage log | `log_energy_usage()` | Append the current energy totals to the text log |
| Display device status | `display_device_status()` | Print state, settings, health, power, and consumption |

The assignment specifies these names without parameter lists. Their planned
signatures appear in section 7. Supporting functions handle creation, lookup,
validation, time, files, and command parsing.

## 2. What the application represents

### 2.1 Model, group, and entity

A model is the supported device definition. For example, model `0101` is a fan.
It has a rated power, default speed, permitted options, and an operation table.
The catalogue is part of the program; the user cannot add a model through the CLI.

A group is a collection of entities of the same model. Bedroom fans can contain
several fans, but it cannot also contain a bulb. A second group can use the same
fan model. The group's name is descriptive and does not decide its capabilities.

An entity is one simulated device, such as Window fan. It stores its own name,
optional location, settings, flags, health, operating time, and accumulated energy.
It obtains its model from its group. There is no separate model field to keep in
sync inside every entity.

```mermaid
classDiagram
    class home_t {
        group_t* groups[255]
        scene_t scenes[16]
        bool logging_on
        uint64_t simulated_seconds
        uint64_t retired_energy_ws
    }
    class group_t {
        group_id_t gid
        model_id_t model
        uint16_t entity_count
        entity_t entities[255]
    }
    class entity_t {
        entity_kind_t kind
        uint8_t flags
        entity_health_t health
        uint64_t energy_ws
        entity_data_t data
    }
    class model_descriptor_t {
        model_id_t id
        uint32_t rated_watts
        uint32_t capabilities
    }
    class model_ops_t
    class scene_t
    class scene_action_t
    home_t "1" *-- "0..255" group_t : owns allocated groups
    group_t "1" *-- "255" entity_t : fixed slots
    group_t --> model_descriptor_t : resolves model ID
    model_descriptor_t --> model_ops_t : operation table
    home_t "1" *-- "16" scene_t : fixed slots
    scene_t "1" *-- "32" scene_action_t : fixed action slots
    scene_action_t ..> entity_t : address selects entity or group
```

The numbers 255, 16, and 32 describe reserved slot counts. They do not mean every slot is occupied. A home may start with no groups and no scenes at all.

### 2.2 Addressing a device

Each GID and UID is one unsigned byte. Stored IDs run from `01` to `FF`, written
as two hexadecimal digits. An entity address has the form `gid.uid`.

| Address | Meaning |
|---|---|
| `01.01` | First entity slot of group 01 |
| `01.0A` | Entity slot 10 in group 01 |
| `01.00` | Every occupied entity in group 01 |
| `00.01` | Invalid: group zero does not exist |
| `FF.FF` | Last possible entity slot of the last possible group |

The index is the ID minus one. Thus UID `01` uses index 0, and UID `FF` uses index
254. UID `00` is handled before subtracting one. It is a selector, not an entity.
Removing an entity leaves a hole; it does not move later entities into new slots.

> [!IMPORTANT]
> An empty slot is identified by `ENTITY_NONE`, not by its health percentage or
> its power flags. An OFF device still exists. A failed device also still exists.

```mermaid
flowchart TD
    A[Read gid.uid] --> B{Exactly two hex digits per part?}
    B -- No --> X[Reject address]
    B -- Yes --> C{GID is nonzero?}
    C -- No --> X
    C -- Yes --> D{Group exists?}
    D -- No --> G[Return group not found]
    D -- Yes --> E{UID is zero?}
    E -- Yes --> F[Select occupied members of group]
    E -- No --> H{Entity slot occupied?}
    H -- No --> I[Return entity not found]
    H -- Yes --> J[Select one entity]
```

### 2.3 Capacity and allocation

There are 255 group pointer slots in `home_t`. A null pointer means that group
has not been created. Creating a group allocates one `group_t`, which contains
255 entity slots. There is no separate allocation for each entity.

This permits at most 65,025 entities, subject to memory. The actual memory use
must be measured with `sizeof`; structure padding means that adding field sizes
by hand does not necessarily give the structure's size.

The first available ID is assigned automatically. Group and entity names may
repeat because IDs identify them. Scene names must be unique because scene
commands select by name. Names are case sensitive; duplicate scene checks use
that same rule.

## 3. Features and limits

### 3.1 Supported device catalogue

| ID | Model | Kind | Rating | Initial settings |
|---|---|---|---|---|
| `0101` | Fan | FAN | 60 W | Speed 3 of 5, forward |
| `0201` | LED tube | LIGHT | 20 W | Brightness 100%, fixed 4000 K |
| `0202` | LED bulb | LIGHT | 9 W | Brightness 100%, 4000 K; adjustable 2700–6500 K |
| `0203` | Ceiling light | LIGHT | 40 W | Brightness 100%, 4000 K; adjustable 2700–6500 K |
| `0301` | Automatic door | DOOR | 120 W while moving | Closed, unlocked, no movement pending |

These ratings and the five-second door travel time are simulation constants
selected in plan 1. They are not measurements of a physical product. The fan ID
is `0101`, matching the header. The earlier `0103` example is superseded.

Every newly created entity starts OFF with 100 percent health and zero energy.
The defaults are copied from the selected model descriptor, not requested from
the user in the creation menu.

### 3.2 Creation and removal

Group creation asks for a name and a model. Entity creation asks for a group,
name, and optional location. Empty names are rejected. Names can contain up to
47 bytes and locations up to 63 bytes, leaving room for the null terminator.
A blank location means unspecified. These are byte limits, not Unicode character
counts. Menu input removes its line ending and rejects all-whitespace names.

An entity can be removed only when it is OFF, not RUNNING, and not referenced
by any scene. A group selector in a scene counts as a reference to its members.
The removed entity's energy is transferred to `retired_energy_ws`; then its slot
is cleared. The group count of occupied entities is reduced by one.

A group can be removed only when it is empty and no scene action mentions its
GID. Its allocation is freed, its pointer is set to NULL, and `group_count` is
reduced. A failed removal must leave both the records and counters unchanged.

### 3.3 Power and operating state

ON and RUNNING are separate bits. ON means powered; RUNNING means actively
operating. A fan or light sets both bits when switched ON and clears both when
switched OFF. An automatic door may be ON while stationary, with RUNNING clear.

| Device state | ON bit | RUNNING bit | Power draw |
|---|---|---|---|
| Fan or light OFF | 0 | 0 | 0 W |
| Fan or light operating | 1 | 1 | Calculated from its setting |
| Door powered and stationary | 1 | 0 | 0 W |
| Door moving | 1 | 1 | 120 W |
| Failed or destroyed device | 0 | 0 | 0 W |

The user can toggle ON through `toggle_device_flag()`. RUNNING follows model
behaviour. A direct request to toggle RUNNING, an unknown bit, or several bits
at once is invalid. For a mixed group, toggle inverts each member individually.
Repeated ON or OFF requests are successful no-ops when the device is already in
that power state, except that a failed device still rejects ON.

### 3.4 Device settings and door movement

| Option | Input | Rule |
|---|---|---|
| `fan_speed` | Decimal 1–5 | Fan only; zero is not OFF |
| `fan_direction` | `forward` or `reverse` | Fan only |
| `brightness` | Decimal 1–100 | Light only; zero is not OFF |
| `color_temperature` | Decimal kelvin | Bulb and ceiling light, 2700–6500 K |
| `door_open` | 0 or 1 | Close or open an eligible door |
| `door_locked` | 0 or 1 | Unlock or lock an eligible door |

Fan and light settings can change while OFF. A tube rejects any colour
temperature change, including a request for its fixed value. Unsupported options
return `SH_UNSUPPORTED_OPERATION`; supported options with invalid values return
`SH_INVALID_VALUE`.

A door can begin moving only when powered, unlocked, healthy, and stationary.
Locking requires a closed stationary door. Unlocking requires a stationary door,
including an OFF door. A busy movement request returns `SH_ENTITY_BUSY`.
A locked movement request or movement while OFF returns `SH_INVALID_VALUE` with
an explanatory CLI message. A valid request for the already settled position is
a no-op after checking these prerequisites.

During movement, `position` keeps the last settled position, `target` holds the
requested position, and the timer starts at five seconds. When time reaches the
end of travel, the target becomes the position and RUNNING is cleared. Switching
OFF cancels movement and resets the target to the last settled position. There
is no representation of a half-open door in this assignment.

```mermaid
stateDiagram-v2
    [*] --> OffClosed
    OffClosed --> Closed: on
    Closed --> Opening: open while unlocked
    Opening --> Open: tick completes travel
    Open --> Closing: close while unlocked
    Closing --> Closed: tick completes travel
    Closed --> OffClosed: off
    Open --> OffOpen: off
    OffOpen --> Open: on
    Opening --> OffClosed: off cancels opening
    Closing --> OffOpen: off cancels closing
    OffClosed --> Destroyed: blast
    Closed --> Destroyed: blast
    Opening --> Destroyed: blast
    Open --> Destroyed: blast
    Closing --> Destroyed: blast
    OffOpen --> Destroyed: blast
    Destroyed --> [*]: remove entity
```

The diagram describes position and power. The lock is an additional field:
locking a closed door prevents the transition to Opening.

`blast` is a direct single-door operation retained from the existing header.
It clears power and movement, sets position and target to DESTROYED, and sets
health to zero. It cannot appear in a scene or target UID `00`. A repeated blast
returns `SH_ENTITY_FAILED`. It does not delete the entity or erase its energy.

### 3.5 Health

Health has a stored percentage and operating seconds. The classification is
calculated: 0 is FAILED, 1–49 is DEGRADED, and 50–100 is GOOD. It is not stored
a second time in the entity.

There is no automatic wear, random failure, or repair command in this version.
New devices start at 100; blast produces a failed door. Failed entities reject
ON and settings changes but permit OFF, inspection, and eligible removal.
The percentage does not multiply or reduce simulated power.

### 3.6 Time and energy

Time advances only through `tick <seconds>`. Waiting between commands consumes
no simulated energy. No background process needs to remain running.

```text
fan watts       = ceil(rated watts × speed / maximum speed)
light watts     = ceil(rated watts × brightness / 100)
door watts      = rated watts while moving; otherwise zero
energy_ws       = watts × active seconds
energy_Wh       = energy_ws / 3600.0
energy_kWh      = energy_ws / 3600000.0
lifetime energy = retired energy + sum of occupied entity energies
```

The ceiling calculation can use integer arithmetic; it does not require a
floating-point accumulator. Floating point is used only to display Wh or kWh.
For example, 60 W for 1800 seconds is 108,000 watt-seconds, or 30 Wh. A door that
moves for five seconds consumes 600 watt-seconds, even if the tick is 1800 seconds.

Operating seconds count only RUNNING time. The home clock counts the entire tick,
including time when no entity is operating. A zero-second tick is a valid no-op.
All counter additions and products must be checked before accepting the update.
The sum of live and retired energy must also fit in `uint64_t`.

```mermaid
flowchart LR
    T[Tick duration] --> A[Find active duration for each entity]
    M[Model and current settings] --> P[Calculate watts]
    A --> E[Calculate watt-seconds]
    P --> E
    E --> C[Check counters and home total for overflow]
    C --> U[Update staged energy and operating time]
    U --> D[Complete any door movement]
    D --> H[Advance home clock and commit]
```

> [!IMPORTANT]
> Logging OFF does not stop energy calculation. The counters are part of the
> saved home. Logging only decides whether a text record is appended.

### 3.7 Scenes

A scene is a named list of actions in a fixed order. Night could set a bedroom
fan to speed 1, turn it ON, and switch the hall lights OFF. The limit is 16 scenes
and 32 actions per scene. A saved scene must contain at least one action.

Each action contains a target address and one of three operations: power ON,
power OFF, or set option. Actions may address a single entity or a whole group.
There are no nested scenes, delays, ticks, creation, removal, logging changes,
or blast actions inside a scene.

Creation checks the action structure, address, model capability, and value range.
It uses descriptor capabilities and range rules for this structural check,
rather than calling a mutating setter or treating the current entity state as
an execution request. It does not require every runtime condition to be true at
creation. For example,
an open action can be saved while the door is OFF. Application checks runtime
conditions in order, so a preceding ON action can make that open action valid.

The complete scene is executed on an independent copy of the home. A failure
discards that copy. A success transfers its result to the original home. This
means a failing fourth action does not leave the first three applied.

```mermaid
flowchart TD
    A[Find scene by name] --> B{Scene exists?}
    B -- No --> X[Return invalid value]
    B -- Yes --> C[Deep-copy home]
    C --> D{Copy allocated?}
    D -- No --> O[Return out of memory]
    D -- Yes --> E[Execute next action on copy]
    E --> F{Action successful?}
    F -- No --> G[Destroy copy and return error]
    F -- Yes --> H{More actions?}
    H -- Yes --> E
    H -- No --> I[Transfer completed copy into home]
    I --> J[Return success to command coordinator]
```

A `gid.00` target resolves its occupied members when the scene is applied.
Entities added after scene creation therefore participate too. An empty group
is a successful no-op. Scene references block entity or group removal until
the referencing scene is removed. Version one has no scene editing command;
changing a scene means removing it and creating it again.

### 3.8 Scope of this micro assignment

The application runs one command per invocation, for one local home, with commands
issued sequentially. It has no GUI, network discovery, scheduled scenes, cloud
account, concurrent writers, real electricity tariff, or physical device control.
The binary state format is local to the build. A later portable format or a real
device connection would be a separate extension.

## 4. Directory and module structure

The source files stay directly under `src/`, matching the Makefile's `src/*.c`
rule. Headers belong in `include/`. Additional headers are planned; `device.h`
is the header already present.

```text
project-39/
├── Makefile
├── readme.md
├── .clangd
├── .gitignore
├── include/
│   ├── device.h       existing types, catalogue and model interface
│   ├── home.h         ownership, creation, removal and lookup
│   ├── control.h      addressed device operations and queries
│   ├── scene.h        scene management and application
│   ├── simulation.h   clock and energy calculation
│   ├── storage.h      paths, state files and home validation
│   ├── logging.h      command and energy records
│   └── cli.h          parsing, menus and display
├── src/
│   ├── main.c
│   ├── device.c
│   ├── home.c
│   ├── control.c
│   ├── scene.c
│   ├── simulation.c
│   ├── storage.c
│   ├── logging.c
│   └── cli.c
├── tests/             planned behavioural checks and file fixtures
├── docs/plans/
│   ├── raw/plan-0.md
│   └── std/
│       ├── device.md
│       ├── plan-0.md
│       ├── plan-1.md
│       └── plan-2.md
├── assets/            setup records and screenshots
└── build/             generated objects, dependencies and binary
    └── bin/smarthome
```

The proposed tests directory contains checks, not application modules. Generated
build files should be ignored by Git. Runtime state and logs belong in the user's
application directories, outside this source tree.

```mermaid
flowchart TD
    Main[main.c] --> CLI[cli.c]
    CLI --> Home[home.c]
    CLI --> Control[control.c]
    CLI --> Scene[scene.c]
    CLI --> Sim[simulation.c]
    CLI --> Store[storage.c]
    CLI --> Log[logging.c]
    Scene --> Control
    Scene --> Home
    Control --> Device[device.c]
    Sim --> Device
    Sim --> Home
    Store --> Home
    Store --> Device
    Log --> Control
```

This diagram shows the main calls, not every header inclusion. Core operations
accept typed arguments and return results. They do not ask terminal questions or
save a file after every field change. The CLI owns the invocation and decides
when to save, log, display, and exit.

## 5. Data declarations and their purpose

The following C blocks reproduce the declaration groups from `include/device.h`.
They are data definitions and interfaces, not function implementations. Comments
below each block explain how the fields are intended to be used.

### 5.1 Constants and address types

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

The suffix `u` makes these integer constants unsigned. `SH_STATE_VERSION` is the
state-file format version, not the command line program's release number. A name
array includes its final null byte in the declared size. The two address fields
store numbers; the full stop and hexadecimal formatting belong to parsing/display.

### 5.2 Model, kind, flags, and health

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

`model_id_t` identifies a catalogue entry. `entity_kind_t` selects the correct
settings member. The three light models share one kind but have different model
capabilities and ratings. `entity_flag_t` gives bit masks; `flags` itself is an
unsigned byte so both bits can be stored together.

`entity_health_t.percent` is the stored health value. `operating_seconds` records
how long the entity has actually been RUNNING. An empty slot has zero health too,
which is why occupancy must be checked using `kind`.

### 5.3 Settings and the tagged union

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

The union provides storage for one kind of settings. `kind == ENTITY_FAN` means
`data.fan` is meaningful. Reading `data.door` for that entity would not give door
settings. The model establishes the tag and defaults when the entity is created.

For a stationary door, `target` equals `position` and the movement timer is zero.
A destroyed door has both position fields set to DESTROYED, lock zero, zero health,
and no power or movement flags. A moving door has a nonzero timer, different valid
OPEN/CLOSED position and target values, ON and RUNNING set, and lock zero.

### 5.4 Entity and group storage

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

The UID is not stored in the entity: its slot already determines it. A group's
GID is stored because the file contains only created groups, and loading must
know which pointer slot owns each record. `entity_count` counts occupied slots;
it is not the last used index.

A group keeps its model ID, not a copied function table. On every invocation the
ID is resolved against the compiled catalogue. All occupied entities must have
the kind required by that model. Unused entity slots remain zeroed.

### 5.5 Options, capabilities, and result codes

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

An option ID names the setting being requested. A capability mask describes
which operations a model offers. Capabilities cannot be inferred just from the
union layout: the LED tube has a temperature field but no adjustable temperature
capability.

`sh_result_t` carries errors back to the CLI without printing from each module.
The CLI adds context such as the address, option, or scene name. The current enum
has no scene-not-found or locked-door result, so those cases use
`SH_INVALID_VALUE` with an appropriate message.

### 5.6 Status, model callbacks, and descriptors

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

`entity_status_t` is a temporary output snapshot. It contains derived values such
as classification and watts, so it is not the persistent entity record.

`model_ops_t` contains function addresses. For a fan, `on` points to fan behaviour;
for a door it points to door behaviour. The public control module performs address
lookup, selects the group's descriptor, and calls its operation table.

`model_descriptor_t` joins the model ID, kind, defaults, rating, option limits,
capabilities, and callbacks. `supported_models` has five entries. A non-door model
has a NULL `blast` callback; the caller must check before invoking it.

> [!IMPORTANT]
> The callbacks receive an entity, not its group's model ID. The three light
> models therefore need model-specific wrappers for power and option handling.
> A generic light callback must not guess which rating or temperature limits apply.

### 5.7 Scene storage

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

`present` distinguishes an unused scene slot. `action_count` says how many actions
are meaningful, starting from index zero. Unused action storage is cleared.
`SCENE_ACTION_NONE` belongs only to unused storage; it is invalid inside the used
action range. For power actions, unused `option` and `value` fields are set to zero.

Scene targets store GIDs and UIDs, not pointers to entities. Removing a referenced
entity would otherwise allow its reused ID to control a different device later,
so the removal checks reject that case.

### 5.8 Saved-file header and runtime home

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

The file begins with the header, then `group_count` full `group_t` records, then
`scene_count` full `scene_t` records. Each group record includes its fixed entity
array. Absent groups and absent scenes are omitted as records. Present scenes can
be packed into the first free scene slots when loaded, because scene names are
the public identifiers.

The signature bytes are `S`, `M`, `H`, `M`, followed by four zero bytes. The size
fields help reject incompatible layouts. Version and size checks do not make raw
structures portable across every build; byte order and representation still
matter. Binary files are also not encrypted or protected from manual alteration.

`home_t` owns the allocated groups. Copying this structure by assignment alone
would copy pointers and make both homes refer to the same groups. A deep copy
must allocate independent group records. After a successful ownership transfer,
the old allocations are freed exactly once and the source copy is cleared.

The header already includes these compile-time size checks:

```c
static_assert(sizeof(group_id_t) == 1, "GID must occupy one byte");
static_assert(sizeof(entity_id_t) == 1, "UID must occupy one byte");
static_assert(sizeof(model_id_t) == 2, "Model ID must occupy two bytes");
static_assert(sizeof(entity_kind_t) == 1, "Entity tag must occupy one byte");
```

These check the chosen ID and tag widths. They do not fix the total size of
`entity_t`, `group_t`, or the on-disk layout across compilers.

### 5.9 Additional runtime path structure

The following declaration is planned for `storage.h`; it is not in `device.h` yet.
It is used only during a command invocation and is never written as a state record.

```c
#define SH_PATH_SIZE 4096u

typedef struct {
    char state_file[SH_PATH_SIZE];
    char log_directory[SH_PATH_SIZE];
} app_paths_t;
```

The 4096-byte arrays are an application limit. Path construction must detect
truncation and fail instead of opening a shortened path.

## 6. Command processing and persistence

### 6.1 Invocation sequence

The application executes one command and exits. The in-memory home is temporary;
the binary file carries the state between invocations.

```mermaid
sequenceDiagram
    actor User
    participant CLI as CLI and main
    participant Storage as State storage
    participant Core as Device or scene operation
    participant Log as Text logging
    User->>CLI: smarthome on 01.01
    CLI->>CLI: Parse command and resolve paths
    CLI->>Storage: load_state
    Storage-->>CLI: Validated home
    CLI->>Core: power_on(home, address)
    alt Operation rejected
        Core-->>CLI: Error without partial mutation
        CLI->>Log: Record failure if enabled
        CLI-->>User: Error and nonzero exit
    else Operation accepted
        Core-->>CLI: Updated in-memory home
        CLI->>Storage: save_state
        alt Save fails
            Storage-->>CLI: I/O error, previous file retained
            CLI->>Log: Record save failure if enabled
            CLI-->>User: Failure, no success message
        else Save succeeds
            Storage-->>CLI: New state installed
            CLI->>Log: Command result and energy snapshot if enabled
            CLI-->>User: Success, plus warning if logging failed
        end
    end
    CLI->>CLI: Destroy temporary home and exit
```

Read commands load and query without saving. Help can run without loading state.
An output-stream failure after a successful save cannot reverse that save; it is
reported as an output failure. Creation menus must not print “created” before
the command coordinator has successfully saved.

### 6.2 File locations

| Data | Preferred location | Fallback |
|---|---|---|
| State | `$XDG_STATE_HOME/smarthome/state.bin` | `$HOME/.local/state/smarthome/state.bin` |
| Logs | `$XDG_CACHE_HOME/smarthome/logs/log-YYYY-MM-DD.log` | `$HOME/.cache/smarthome/logs/log-YYYY-MM-DD.log` |

An XDG base must be nonempty and absolute; otherwise the HOME fallback is used.
A missing or unusable fallback is an I/O error. The date in a log filename is the
local real date, while each record also includes the simulated clock.

A missing state file means first use and produces an empty home. A state file
that exists but is unreadable, truncated, or incompatible is an error. It must
not be overwritten as though it were a new installation.

### 6.3 Saving a changed home

1. Validate the home before writing.
2. Build a zero-initialised file header with the signature, version, record sizes,
   counts, logging preference, simulation clock, and retired energy.
3. Create a uniquely named temporary file beside the state file.
4. Write the header, existing groups, and present scenes, checking every write.
5. Check flushing and closing before renaming the temporary file.
6. Rename it over the state file only after the entire write succeeds.
7. On failure, remove the temporary file and retain the previous state file.

This guards against accepting a short write as a complete save. Power-loss
recovery guarantees and simultaneous command execution are outside this version.
A save failure ends the invocation and discards the mutated in-memory home.

### 6.4 What loading must validate

| Area | Checks |
|---|---|
| File header | Signature, supported version, expected record sizes, bounded counts, valid logging byte |
| Record stream | Exact read lengths, expected record count, no trailing data |
| Groups | Nonzero unique GIDs, supported model, terminated nonempty names, matching occupied count |
| Entities | Valid tag, legal flags, health 0–100, valid settings, terminated text, zeroed unused slots |
| Device relationships | Kind matches model; RUNNING requires ON; failed devices cannot operate; valid door timer and lock combinations |
| Scenes | Presence marker, unique terminated names, action count 1–32, valid used actions and zeroed unused action fields |
| Scene targets | Existing group and, for direct targets, an occupied entity; allowed operation and value range |
| Totals | Counts match records; lifetime energy fits in the chosen counter type |

Stored scene validation checks definitions, not whether every action could run
immediately. A saved scene may legitimately require a door to be powered first.
Runtime state checks happen when the scene is applied. Raw structure padding is
not compared as though it were a semantic field; initialising records avoids
writing unintended bytes, but validation operates on the declared data.

### 6.5 Logging behaviour

Command records contain a real timestamp, simulated time, invocation, and result.
Energy records contain current total watts, live energy, retired energy, and
lifetime energy. User-controlled text must be escaped to keep each record on its
own line. The creation command and result are logged; the menu conversation is
not reconstructed from command arguments.

| Transition | Record decision |
|---|---|
| Logging ON, ordinary command | Record command; add energy snapshot after a saved mutation |
| Logging OFF, ordinary command | Append nothing |
| ON to OFF | Record the command using the previous ON preference after the save result is known |
| OFF to ON | Record after a successful save enables logging |
| Failed OFF-to-ON save | Logging stays OFF; report failure on stderr, append no record |
| Log write failure after save | Keep the saved state and print a warning |

No energy snapshot is written after a rejected mutation or a failed save.
Turning logging OFF suppresses the snapshot for that transition, because the
saved home's preference is now OFF. Logging errors must not change device state.

## 7. Function interfaces and responsibilities

Only declarations are included here. There are no function bodies in this plan.
`static` marks a private helper intended to stay inside its source file. Headers
will include `device.h`, `<stddef.h>`, and `<stdio.h>` where their declarations
need `size_t` or `FILE`.

The following contracts apply unless a function states otherwise:

- Required pointers are non-null. Output objects do not alias input objects.
- Queries leave the home unchanged. Returned record pointers are borrowed and
  must not be freed by callers.
- A `sh_result_t` function returns `SH_OK` on success and an appropriate error
  on failure. Output values become valid only on success.
- Allocating functions clean up their partial allocations before returning an error.
- Rejected mutating operations leave the original home unchanged.
- Low-level operations work in memory. The CLI saves once per successful command.
- Empty group targets are valid no-ops, with zero aggregate watts and energy.
- Domain results do not print messages; presentation functions and the CLI do.

### 7.1 Home ownership and device records — `home.h`, `home.c`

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

#### `init_devices()`

Initialise a fresh `home_t`: clear group pointers, scenes, counts, clock, and
retired energy, then enable logging. It creates no sample devices. This is the
assignment's device-list setup function. Calling it on a home that still owns
groups would lose their pointers, so destruction must happen first.

#### `destroy_home()`

Free each allocated group, clear its pointer, and reset the home. Scene arrays
are embedded and do not need separate frees. This function is used on normal
exit, load failure, discarded scene copies, and discarded simulation copies.
Destroying an already cleared home is safe.

#### `clone_home()`

Copy the source into independent storage. Copy the embedded scene data and
counters, allocate each occupied group, and copy its record. The destination
must be fresh and must not be the source. On allocation failure, free only the
new allocations and leave the source untouched. The output must remain safely
destroyable. A successful clone is owned by the caller.

#### `create_group()`

Check the name length, name content, and model ID. Find the first null group
slot, allocate a zeroed group, assign GID equal to index plus one, and store the
name and model. The entity count starts at zero. Install the pointer and increase
the home count only after preparation succeeds. Return the assigned GID through
`out_gid`. Full capacity and allocation failure have different result codes.

#### `create_entity()`

Find the requested group and its descriptor. Validate the name and location,
then find the first `ENTITY_NONE` slot. Fill a zeroed temporary entity with the
model's kind, defaults, metadata, 100 percent health, and zero counters. Install
it in the slot, increase `entity_count`, and return its full address. The supplied
location may be an empty string; it is not a separate room object.

#### `remove_entity()`

Reject UID zero, an absent target, ON or RUNNING flags, and any scene reference.
Check that transferring its energy into retired energy cannot overflow. Transfer
the energy, clear the complete slot, and reduce the group's count. Nothing is
changed if any prerequisite fails. A failed but already OFF entity can be removed.

#### `remove_group()`

Reject GID zero, an absent group, a nonempty group, or a scene mentioning its
GID. Otherwise free the group, clear the owning pointer, and reduce the home
count. It does not remove members automatically or alter retired energy.

#### `find_group()`

Check GID before using `gid - 1`. Return `SH_INVALID_ADDRESS` for zero and
`SH_GROUP_NOT_FOUND` for an unused valid slot. On success return the borrowed
mutable group pointer through `out`. This function does not allocate.

#### `find_entity()`

Resolve a group and a nonzero UID, then check the entity tag for occupancy.
UID zero is rejected because this function returns one pointer, not a selection.
Return a borrowed mutable entity pointer. An unused valid slot returns
`SH_ENTITY_NOT_FOUND`.

#### `find_group_const()`

Perform the same lookup as `find_group()`, returning a pointer to const data.
Display and query paths use this version so they cannot accidentally mutate a
record through the returned pointer.

#### `find_entity_const()`

Perform the same single-entity checks as `find_entity()` and return a const
pointer. Its lifetime ends when the group is removed, the owning home is replaced,
or the home is destroyed. Callers must not keep it across those operations.

### 7.2 Catalogue and per-model functions — `device.h`, `device.c`

```c
const model_descriptor_t *find_model(model_id_t id);
health_state_t classify_health(uint8_t percent);
sh_result_t validate_entity(const model_descriptor_t *model,
                            const entity_t *entity);
```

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

#### `find_model()`

Search the five compiled catalogue entries for an exact model ID. Return a
const descriptor pointer when found, otherwise NULL. The pointer refers to
static catalogue storage and must not be freed.

#### `classify_health()`

Map a validated percentage to FAILED, DEGRADED, or GOOD using the stated
thresholds. This is a calculation, not a state mutation. Percentages above 100
are rejected by record validation before this helper is called.

#### `validate_entity()`

Check a nonempty entity against its group's descriptor: matching kind, valid
flags and health, terminated metadata, valid settings, and model-specific state
relationships. For fans and lights, ON and RUNNING must agree. For doors, verify
position, target, lock, timer, flags, and destroyed-state consistency. This checks
stored state; it does not execute an operation. Semantic failures return
`SH_INVALID_VALUE`; the loader converts rejected stored records to `SH_INVALID_FILE`.

#### `fan_on()`

Reject a failed fan. Otherwise retain speed and direction and set ON and
RUNNING. Calling ON on an already operating fan has no further effect.

#### `fan_off()`

Clear ON and RUNNING without changing the stored speed, direction, health, or
energy. OFF is permitted on a failed fan and is safe to repeat.

#### `fan_validate_option()`

Accept only fan speed and direction options. Check speed 1–5 or the two valid
direction enum values, then check failure state before accepting a change. Return
unsupported operation for settings belonging to another kind. Do not write fields.

#### `fan_set_option()`

Call the fan option validator and update only the selected field after success.
It can configure an OFF fan. Changing a setting does not retroactively change
energy already accumulated.

#### `fan_get_power()`

Return zero for an OFF or failed fan. Otherwise calculate the integer ceiling
of rated watts times speed divided by maximum speed, using the fan constants.
It reads current state and does not increment energy.

#### `light_on()`

Reject a failed light and otherwise set ON and RUNNING. It is shared by the
three light models because switching power does not depend on their wattages.

#### `light_off()`

Clear both operating flags and preserve brightness, temperature, and energy.
It is shared by the three light models and succeeds when the light is already OFF.

#### `light_validate_option()`

Check the common brightness option, its 1–100 range, and failure state.
Other option IDs return unsupported operation here. Model wrappers handle
colour temperature, because an entity alone does not identify its light model.

#### `light_set_option()`

Use the common brightness validator and write the brightness after success.
This private shared setter handles brightness only. Per-model setters handle
temperature and delegate brightness to this helper.

#### `tube_get_power()`

Use the tube's 20 W rating and brightness percentage to calculate current
watts, rounded upward. Return zero when OFF or failed.

#### `bulb_get_power()`

Use the bulb's 9 W rating with the same brightness formula and OFF/failure
rules. Colour temperature does not affect power in this simulation.

#### `ceiling_get_power()`

Use the ceiling light's 40 W rating with the brightness formula. Separate
callbacks prevent a shared LIGHT kind from accidentally selecting the wrong rating.

#### `tube_validate_option()`

Select the tube descriptor and call `validate_light_for_model()`. Brightness
is supported. Temperature changes are rejected because the descriptor has no
adjustable-temperature capability.

#### `tube_set_option()`

Select the tube descriptor and call `set_light_for_model()`. Only a validated
brightness change can be committed; the fixed 4000 K value remains unchanged.

#### `bulb_validate_option()`

Select the bulb descriptor and validate brightness or temperature against its
capabilities and limits. The entity itself is not modified.

#### `bulb_set_option()`

Select the bulb descriptor and apply a validated brightness or temperature
change. No power flag is changed by this setter.

#### `ceiling_validate_option()`

Select the ceiling descriptor and validate its brightness or temperature
request. Keeping this wrapper separate permits later catalogue limits to differ
without adding a model field to each entity.

#### `ceiling_set_option()`

Select the ceiling descriptor and apply only the requested validated field.
All other settings, flags, counters, and metadata remain unchanged.

#### `validate_light_for_model()`

Inspect the supplied descriptor's capabilities. Delegate brightness checks
to the common validator; validate temperature against the descriptor limits only
when supported. Reject unrelated options and failed entities. It performs no writes.

#### `set_light_for_model()`

Validate with the explicit descriptor, then dispatch to the common brightness
setter or assign the temperature. This is the shared implementation path behind
the three model-specific setting wrappers.

#### `door_on()`

Reject a failed or destroyed door. Otherwise set ON without inventing a
movement. If already ON, retain an existing movement and its RUNNING bit rather
than restarting or cancelling it.

#### `door_off()`

Clear ON and RUNNING, clear remaining movement time, and set target to the
last settled position. Preserve lock and energy. A destroyed door stays destroyed;
OFF does not repair it.

#### `door_validate_option()`

Accept only open/close and lock/unlock options with values 0 or 1. Reject
failed doors. Movement requires ON, unlocked, and stationary. Locking requires
closed and stationary; unlocking requires stationary. A moving door returns
`SH_ENTITY_BUSY`. This helper performs no writes.

#### `door_set_option()`

Validate the request. A new position request sets target, sets the timer to
five seconds, and sets RUNNING. A valid already-settled request changes nothing.
A lock request changes only the lock byte. Actual movement completion belongs
to `advance_entity()`.

#### `door_get_power()`

Return 120 W only for a healthy powered door with RUNNING set and a valid
movement timer. Otherwise return zero. Stationary standby consumption is zero
in the assignment's model.

#### `door_blast()`

Reject an already failed door. Otherwise set both position fields to DESTROYED,
health to zero, lock to zero, flags to zero, and timer to zero. Retain name,
location, operating seconds, and energy. The public caller restricts the target
to a single door entity.

#### `model_status()`

Copy kind, flags, health percentage, derived classification, energy, and settings
into an output snapshot. Initialise `power_watts` to zero. The public query then
fills watts using the resolved descriptor, since this shared callback cannot
identify a light model from the entity alone.

#### `model_get_energy()`

Return the entity's stored watt-second counter without conversion or mutation.
This callback can be shared by all five model tables.

### 7.3 Addressed control and queries — `control.h`, `control.c`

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

#### `power_on()`

Resolve the target and call its model's ON callback. A direct target affects
one entity. A group target stages the whole affected group and invokes ON for
every occupied member. Install the staged result only after all members succeed.

#### `power_off()`

Resolve and switch OFF selected occupied entities through their model tables.
A group follows the same staged commit rule. Door movement cancellation is
handled by the door callback rather than special CLI code.

#### `toggle_device_flag()`

Accept only the single ON flag. For each selected entity, inspect its original
ON bit and call the corresponding OFF or ON callback. For a mixed group, each
member is inverted individually. Stage the result so a failed member cannot leave
the rest partly toggled. This is the assignment's bit-flag function.

#### `set_device_option()`

Resolve the target and descriptor, check capability, and invoke the model
setter. For a group, apply all setters to a staged group and commit only if every
member accepts the request. Do not use a group loop that changes real members
before discovering a later error.

#### `blast_device()`

Reject UID zero. Resolve one occupied entity and check that its model provides
a blast callback. A non-door target returns unsupported operation. Delegate the
state change to `door_blast()`; saving remains the CLI's responsibility.

#### `get_device_status()`

Resolve a single entity and its descriptor. Call the status callback, then
fill `power_watts` using that descriptor's power callback. Return one complete
snapshot; UID zero is invalid for this single-record query.

#### `get_power()`

Return the selected entity's current watts or the sum for a group. Use a
64-bit output for the aggregate, skip empty slots, and check additions. A valid
empty group returns zero. This is instantaneous power, not energy.

#### `get_energy()`

Return stored watt-seconds for one entity or sum the occupied members of a
group, checking additions. It excludes retired entities because they no longer
belong to an occupied address. Convert units only when displaying the result.

#### `get_total_energy()`

Sum the energy of every occupied entity and add `retired_energy_ws`, with
overflow checks. This produces lifetime home energy and preserves consumption
from devices that have been removed.

For a direct mutation, the callback validates before writing. A group copy is
allocated separately rather than placing a potentially large `group_t` on the
stack. Failure to obtain that staging allocation returns `SH_OUT_OF_MEMORY`.

### 7.4 Scene functions — `scene.h`, `scene.c`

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

#### `find_scene()`

Search present scene slots by exact case-sensitive name. Return a borrowed
const pointer, or NULL when no scene matches. Scene slot positions are not part
of the user-facing identity.

#### `validate_scene()`

Check a candidate scene's name, presence marker, action count, used action
kinds, targets, capability, and value ranges. Ensure unused action fields follow
the zeroed-storage convention. Exclude dynamic conditions such as a door currently
being OFF or locked. Duplicate-name checking belongs to creation or the home-wide
validator, not a lookup that would reject a scene for matching itself.

#### `create_scene()`

Reject an empty, oversized, or already used name; reject zero actions or more
than 32. Require the input action array to contain at least `count` elements.
Copy actions into a zeroed candidate, mark it present, validate it, and install it
in the first unused scene slot. Increment `scene_count` only after success.
It copies values; it does not retain the caller's action-array pointer.

#### `remove_scene()`

Find the scene by name, zero its complete slot, and reduce the scene count.
A missing scene returns `SH_INVALID_VALUE`. Removing a scene changes no entity
state or energy and releases the references that blocked device removal.

#### `apply_scene()`

Find and structurally validate the scene, then deep-copy the home. Execute the
ordered actions against that copy. On failure, free it and return the first
failing action's result. On success, replace the original home through an ownership
transfer. It does not advance time or save a file.

#### `scene_references_entity()`

Check every used action of every present scene. Return true for an exact
address match or for the same GID with UID zero. Used by entity removal so that
a scene cannot silently begin referring to a different occupant after ID reuse.

#### `scene_references_group()`

Return true if any used action mentions the requested GID, regardless of its
UID. Group removal must reject both direct-member references and group selectors.

#### `execute_scene_action()`

Dispatch one action on the supplied working home to `power_on()`, `power_off()`,
or `set_device_option()`. Reject NONE and unrecognised kinds. This private helper
uses the normal control paths so scenes do not implement a second set of device rules.

The existing `apply_scene()` signature returns a result but no action index.
The first implementation should report the scene name and error. A detailed
failing-action index would require an explicit output parameter or a separate
runtime diagnostic structure; it must not be hidden in a stored scene or global
error variable. The signature in this plan stays the same as plan 1.

### 7.5 Time and energy functions — `simulation.h`, `simulation.c`

```c
sh_result_t advance_time(home_t *home, uint64_t seconds);
double energy_to_wh(uint64_t energy_ws);
double energy_to_kwh(uint64_t energy_ws);

static sh_result_t advance_entity(entity_t *entity,
                                  const model_descriptor_t *model,
                                  uint64_t seconds);
```

#### `advance_time()`

Reject any update that would overflow the home clock, entity energy, operating
time, or lifetime energy. Clone the home, advance each occupied entity, check the
complete result, and transfer ownership only after success. A zero-second request
can return immediately without allocation. Empty homes still advance their clocks.

#### `advance_entity()`

Resolve active seconds from RUNNING state and the requested duration. For a
moving door use the smaller of duration and remaining timer. Calculate energy at
the pre-tick power, check counters, then update energy, operating time, and door
movement. Completing movement copies target to position and clears RUNNING.
It is private and acts only on a staged entity.

#### `energy_to_wh()`

Convert a stored integer watt-second value to `double` and divide by 3600.0
for display. It does not alter the original counter or round the saved value.

#### `energy_to_kwh()`

Convert watt-seconds to displayed kilowatt-hours by dividing by 3600000.0.
Large integer counters may not be exactly representable as doubles; the integer
state remains authoritative even when formatted output is rounded.

### 7.6 Paths, state files, and validation — `storage.h`, `storage.c`

```c
sh_result_t resolve_app_paths(app_paths_t *out);
sh_result_t ensure_app_directories(const app_paths_t *paths);
sh_result_t load_state(home_t *out, const char *path);
sh_result_t save_state(const home_t *home, const char *path);
sh_result_t validate_home(const home_t *home);
```

#### `resolve_app_paths()`

Read the XDG bases and HOME, choose valid absolute directories, and construct
the state-file and log-directory paths. Check every result for truncation before
accepting it. Fill `app_paths_t` only after both paths are valid. No files are
created by this function.

#### `ensure_app_directories()`

Create missing application directories and necessary parent directories.
Treat an existing directory as success, but reject a regular file occupying a
required directory path. It must not truncate an existing state file or log.
Only commands needing a write should require writable application directories.

#### `load_state()`

Accept a fresh output home. Open the state file; if and only if it is absent,
initialise an empty home successfully. Otherwise read and validate the header,
allocate records in a temporary home, check the complete record stream, and call
`validate_home()`. Transfer ownership to the output only after success. Close the
file and release all temporary allocations on every failure path.

#### `save_state()`

Validate the home, construct its file header, and write only existing group
and scene records through a temporary file. Check writes, flush, close, and rename.
Return `SH_IO_ERROR` for filesystem failure and never report success for a partial
write. Clean up the temporary file on failure. The function does not free or
mutate the caller's home.

#### `validate_home()`

Check pointer slots, GID/index agreement, counts, catalogue matches, each
occupied entity, unused slots, scene-name uniqueness, scene definitions and
references, and total energy bounds. It validates semantic data without running
scene actions. Invalid in-memory content returns `SH_INVALID_VALUE`; loading
maps semantic rejection to `SH_INVALID_FILE`. Allocation and actual I/O errors
retain their own result codes.

### 7.7 Text logging — `logging.h`, `logging.c`

```c
sh_result_t set_logging(home_t *home, bool enabled);
sh_result_t log_command(const home_t *home, const app_paths_t *paths,
                         bool record_enabled, int argc, char *const argv[],
                         sh_result_t result);
sh_result_t log_energy_usage(const home_t *home,
                              const app_paths_t *paths);
```

#### `set_logging()`

Assign the requested Boolean preference in memory. Repeating the current
preference succeeds without affecting energy or time. The coordinator saves the
preference before reporting that logging has changed.

#### `log_command()`

If `record_enabled` is false, return success without opening a file. Otherwise
choose the current date's log, append a timestamped command and result, escape
argument text, and check write/close results. The explicit Boolean handles logging
transitions using the old or newly committed preference as appropriate.
It does not infer menu answers from `argv`.

#### `log_energy_usage()`

Return success without writing if `home->logging_on` is false. Otherwise
query current total power and live/retired/lifetime energy, then append a dated
snapshot including simulated seconds. It is called after a successfully saved
mutation, including a tick. It reads counters rather than calculating wall-clock
consumption. This is the assignment's energy-log function.

Log-directory creation should happen on the logging path. Failure to create the
log directory is a logging warning, not a reason to reject an otherwise writable
state change. `ensure_app_directories()` remains available for initial setup, but
the coordinator must not make every state save depend on successful log setup.

### 7.8 CLI, menus, and display — `cli.h`, `cli.c`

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

#### `run_cli()`

Own the complete invocation. Classify the command as help, query, or mutation;
check arguments; resolve paths; load the home; dispatch; save changed state; log
using the correct preference; print the outcome; and destroy all owned objects.
Return 0 for success, 1 for operation/I/O failure, or 2 for invalid command usage.
A log-only failure produces a warning and does not turn a committed operation
into a rejected device change.

#### `sh_result_string()`

Map each defined result enum to a stable readable description. Return a
fallback for an unknown enum value. The returned text is borrowed static storage.
Address, option, and scene context are added by the caller.

#### `parse_group_id()`

Require exactly two hexadecimal digits, accepting upper or lower case letters.
Reject zero and values outside the one-byte stored range. Return a numeric GID,
not a string. The internal listing sentinel zero bypasses this user-input parser.

#### `parse_model_id()`

Require exactly four hexadecimal digits and convert to the two-byte model ID.
Syntax validity and catalogue support are separate checks: creation or lookup
rejects a syntactically valid but unsupported model.

#### `parse_entity_address()`

Require exactly two hex digits, one full stop, and two hex digits, with no
trailing text. Reject GID zero, allow UID zero for later group selection, and fill
the two address fields. It does not check whether the addressed group exists.

#### `parse_option()`

Map the exact supported option spelling and its value to `option_id_t` and
`int32_t`. Convert direction words to enum values. Numeric values require unsigned
decimal syntax and must fit `int32_t`. Basic option ranges can be rejected here;
model-specific capability and state checks remain in the core.

#### `parse_seconds()`

Require a complete unsigned decimal integer, including zero, that fits in
`uint64_t`. Reject signs, an empty string, whitespace around the value, overflow,
and trailing characters. The simulation checks whether adding it is safe.

#### `create_group_menu()`

Read a name, display the supported models, and read a model selection from
`FILE *in`. Validate and call `create_group()` only after all input is available.
Write prompts to `FILE *out`. It changes the in-memory home but leaves the final
saved-success message to the coordinator.

#### `create_entity_menu()`

Display existing groups and request GID, entity name, and optional location.
Build the request before calling `create_entity()`. With no groups, explain that
a group must be created first. End-of-input cancels without a partially created
entity.

#### `create_scene_menu()`

Read a unique scene name and an action count from 1 to 32, then read each
action kind, address, and any option/value. Build a temporary action array, display
its order, and call `create_scene()` after the complete request is valid. No scene
slot becomes present halfway through input. There is no execution at creation.

#### `print_help()`

Print the command forms, address notation, option spellings, and basic usage.
It does not require a home or state file. The coordinator checks stream errors
because this function has a void return.

#### `list_models()`

Print each supported model's ID, name, kind, rating, defaults, and capabilities.
Use the compiled catalogue, not a scan of created groups. An unused model still
appears because support is independent of whether a user has created it.

#### `list_groups()`

Visit non-null group slots and print GID, name, associated model, and occupied
count out of 255. Do not create or load descriptors into saved records. The
coordinator checks output-stream errors after this void function.

#### `list_entities()`

If its internal GID argument is zero, visit every created group; otherwise
require that group to exist. Print only occupied entities with `gid.uid`, names,
locations, and model information. Empty groups are reported as having no entities.
Return an I/O error if output fails.

#### `display_device_status()`

For a direct address, combine metadata with `get_device_status()` and print
model, name, location, flags, settings, health, operating seconds, watts, and Wh.
For UID zero, print each occupied member and an ON/OFF/MIXED power summary.
This is the assignment's display function; it must not change state or energy.

#### `display_options()`

Resolve the target group's model and print its supported option names, input
forms, and ranges. A direct address must still refer to an occupied entity.
A valid empty group can show model options because its model is already known.
Unsupported options are not advertised as configurable.

#### `display_energy_summary()`

Print live energy, retired energy, and their lifetime sum, with clear units.
Use integer counters as the source and conversion helpers for Wh/kWh. Current
watts may also be printed, but must be labelled separately from energy.

#### `list_scenes()`

Print present scene names and action counts, or an empty-list message.
Do not expose slot indices as stable scene IDs. Stream errors are checked by
the coordinator.

#### `display_scene()`

Find one scene by name and print its actions in order, with target addresses,
action names, and option/value details where applicable. Do not execute the scene
or require it to be executable in the current power state.

Menu input uses line reads, with detection and draining of overlong lines. Avoid
mixing token reads and line reads that leave an unexpected newline for the next
prompt. End-of-input is a cancelled invocation with exit code 1 and no save.
The menu functions may use `SH_INVALID_VALUE` internally for cancellation, but
the CLI should print “Cancelled” rather than a misleading device-state error.

### 7.9 Program entry — `main.c`

```c
int main(int argc, char *argv[]);
```

#### `main()`

Pass `argc` and `argv` to `run_cli()` and return its exit status. It should
remain a small entry point. Device rules, menus, file formats, and energy formulas
belong in their respective modules rather than accumulating in `main()`.

## 8. Command reference and dispatch

The executable is produced at `build/bin/smarthome`. The shorter name below
assumes that executable is available on PATH. Creation remains menu driven;
there are no command-line creation flags in this version.

| Command | Main function or path | Saved mutation? |
|---|---|---|
| `smarthome help` | `print_help()` | No |
| `smarthome models list` | `list_models()` | No |
| `smarthome groups list` | `list_groups()` | No |
| `smarthome entity list [gid]` | `list_entities()` | No |
| `smarthome create group` | `create_group_menu()` then `create_group()` | Yes |
| `smarthome create entity` | `create_entity_menu()` then `create_entity()` | Yes |
| `smarthome remove entity <gid.uid>` | `remove_entity()` | Yes |
| `smarthome remove group <gid>` | `remove_group()` | Yes |
| `smarthome on <gid.uid>` | `power_on()` | Yes |
| `smarthome off <gid.uid>` | `power_off()` | Yes |
| `smarthome toggle <gid.uid>` | `toggle_device_flag(..., ENTITY_FLAG_ON)` | Yes |
| `smarthome status <gid.uid>` | `display_device_status()` | No |
| `smarthome get_power <gid.uid>` | `get_power()` and output in watts | No |
| `smarthome get_energy <gid.uid>` | `get_energy()` and output in Wh | No |
| `smarthome energy` | `display_energy_summary()` | No |
| `smarthome options <gid.uid>` | `display_options()` | No |
| `smarthome set <gid.uid> <option> <value>` | `set_device_option()` | Yes |
| `smarthome blast <gid.uid>` | `blast_device()` | Yes |
| `smarthome tick <seconds>` | `advance_time()` | Yes |
| `smarthome scenes list` | `list_scenes()` | No |
| `smarthome scenes show <name>` | `display_scene()` | No |
| `smarthome create scene` | `create_scene_menu()` then `create_scene()` | Yes |
| `smarthome scenes apply <name>` | `apply_scene()` | Yes |
| `smarthome scenes remove <name>` | `remove_scene()` | Yes |
| `smarthome logging on` or `logging off` | `set_logging()` | Yes |

“Yes” identifies a mutating command path. A successful no-op can skip rewriting
state if the coordinator can establish that nothing changed. That optimisation
must not skip validation or alter the command's result. Extra arguments and
unknown command names are rejected rather than ignored. Scene names with spaces
are quoted, for example `smarthome scenes apply "Night mode"`.

### 8.1 Error reporting

| Case | Result or handling |
|---|---|
| Malformed command or numeric text | Usage error, exit 2 |
| GID zero or invalid selector for an operation | `SH_INVALID_ADDRESS` |
| Missing valid group or entity | `SH_GROUP_NOT_FOUND` / `SH_ENTITY_NOT_FOUND` |
| Unsupported catalogue model | `SH_UNSUPPORTED_MODEL` |
| Setting not offered by that model | `SH_UNSUPPORTED_OPERATION` |
| Out-of-range option, locked/OFF movement, invalid scene name | `SH_INVALID_VALUE` |
| Failed device receiving ON or setting change | `SH_ENTITY_FAILED` |
| Door movement or locking request while moving | `SH_ENTITY_BUSY` |
| Removal of nonempty group | `SH_GROUP_NOT_EMPTY` |
| Removal blocked by a saved scene | `SH_SCENE_REFERENCE_EXISTS` |
| No available slot | `SH_CAPACITY_REACHED` |
| Allocation failure | `SH_OUT_OF_MEMORY` |
| File access, write, or output failure | `SH_IO_ERROR` |
| Invalid state-file content or layout | `SH_INVALID_FILE` |

Messages should name the operation and target where possible. A failed option
request should identify the option and applicable rule, rather than only print
“error.” The result enum remains the return contract; detailed context belongs
to the CLI, not extra fields stored in the home.

## 9. Demonstration cases

### 9.1 Fan control and saved energy

The following is a demonstration transcript. Indented lines describe menu answers
or expected output; they are not separate shell commands.

```text
$ make
$ ./build/bin/smarthome models list
$ ./build/bin/smarthome create group
    Group name: Bedroom fans
    Model: 0101
    Created group: 01
$ ./build/bin/smarthome create entity
    Group: 01
    Entity name: Window fan
    Location: Bedroom
    Created entity: 01.01
$ ./build/bin/smarthome on 01.01
$ ./build/bin/smarthome set 01.01 fan_speed 5
$ ./build/bin/smarthome tick 1800
$ ./build/bin/smarthome status 01.01
    Power state: ON
    Power draw: 60 W
    Energy consumed: 30 Wh
$ ./build/bin/smarthome off 01.00
$ ./build/bin/smarthome get_energy 01.01
    Energy consumed: 30 Wh
```

Each command starts a new process. The last query demonstrates that OFF does not
erase energy and that state survives process exit. Exact display layout can be
chosen during implementation; the values and units must agree with this example.

### 9.2 Night scene

Assume group `01` contains fans and group `02` contains lights. The scene menu
can save these actions under the name Night:

| Order | Action | Target | Option/value |
|---|---|---|---|
| 1 | Set option | `01.00` | `fan_speed = 1` |
| 2 | Power ON | `01.00` | Not applicable |
| 3 | Power OFF | `02.00` | Not applicable |

Applying Night changes the settings and flags, but consumes no energy until a
later tick. If action 2 fails because one fan is failed, action 1 must not remain
applied to the real home. All three actions succeed or none is committed.

### 9.3 Door movement across commands

Starting with a healthy closed unlocked door:

1. ON supplies power but leaves current draw at zero.
2. Set `door_open` to 1: RUNNING becomes set and the timer becomes five.
3. Tick two seconds: position remains CLOSED, target is OPEN, timer becomes three,
   energy becomes 240 watt-seconds, and operating time becomes two seconds.
4. Tick ten seconds: only three more seconds consume power. Position becomes OPEN,
   timer becomes zero, RUNNING clears, and total energy becomes 600 watt-seconds.
5. The home clock has advanced twelve seconds; door operating time is five seconds.

### 9.4 Removal and retained history

After the 30 Wh fan demonstration, remove any scene referencing that fan, ensure
it is OFF, and remove entity `01.01`. Its slot becomes empty and 108,000
watt-seconds move into retired energy. A newly created entity may reuse `01.01`,
but starts with zero energy. Lifetime home consumption still includes the old 30 Wh.

## 10. Implementation stages

| Stage | Work | Expected result before moving on |
|---|---|---|
| 1. Types and catalogue | Check the existing header; define descriptors, defaults, and operation tables | All five models resolve by ID; defaults satisfy model rules |
| 2. Ownership and records | Initialise, allocate, clone, find, create, and remove | No shifted IDs, count mismatches, shared clone pointers, or leaked groups |
| 3. Model operations | Implement fan, light, and door callbacks | State changes obey flags, capabilities, failure, and movement rules |
| 4. Addressed control | Add single and group commands and query functions | Failed group mutation leaves all original members unchanged |
| 5. Simulation | Implement ticks, integer energy, timers, and overflow checks | Known fan and door calculations match; failed tick changes nothing |
| 6. Scenes | Validate, create, show, apply, and remove named presets | Ordered execution works and later failure discards all earlier changes |
| 7. Persistence | Add paths, record validation, load, and temporary-file saving | State survives invocation boundaries; bad input files do not replace it |
| 8. CLI and logging | Connect parsers, menus, output, logging preference, and records | Every documented command runs with clear errors and correct save order |
| 9. Verification and write-up | Run behavioural checks and document usage | A fresh user can build and repeat the demonstration |

The compiler flags remain `-std=c23 -Wall -Wextra -Wpedantic -g`. Any required
build adjustments should be limited to the actual modules and checks. The plan
does not require third-party runtime libraries for the simulator.

## 11. Verification plan

The checks should exercise observable behaviour and important failure paths.
They should use temporary state and cache directories so the demonstration does
not overwrite a normal user's saved home.

| Area | Inputs or setup | Expected behaviour |
|---|---|---|
| Address parser | `01.0A`, `FF.FF`, `01.00` | Correct numeric fields; group selector retained |
| Invalid address | `1.01`, `00.01`, `01.G1`, extra text | Rejected without indexing invalid storage |
| Capacity | Fill a group's 255 slots; request another entity | Capacity error, count remains 255 |
| ID reuse | Remove a middle entity, then create another | Freed ID reused; other addresses unchanged |
| Metadata | Empty name, all-space name, oversized line, optional blank location | Reject invalid names; accept blank location; no truncated stored name |
| Capability | Set temperature on tube; set fan speed on light | Unsupported operation, no mutation |
| Group rollback | Mixed valid and failed entities receiving ON | Error and no changed flags on the valid members |
| Toggle | Mixed ON/OFF group; invalid RUNNING mask | Individual ON states invert; invalid mask is rejected |
| Fan energy | Speed 5, ON, tick 1800 | 108,000 watt-seconds, displayed as 30 Wh |
| OFF energy | OFF device, positive tick | No entity energy or operating-time increment |
| Door completion | Start motion, tick longer than five seconds | Only five active seconds charged; settled position and timer correct |
| Door cancellation | OFF during opening or closing | Last settled position retained; movement flags/timer cleared |
| Scene order | ON door, then open it in the same scene | Second action sees the first action's result |
| Scene rollback | Early successful action followed by rejected action | Original home, clock, settings, and energy unchanged |
| Scene references | Remove a directly referenced or group-selected member | Removal blocked until referencing scenes are removed |
| Retired energy | Remove an eligible energy-consuming entity | Live energy decreases, retired increases, lifetime stays constant |
| Counter bounds | Near-limit clock, energy, and retired totals | Overflow rejected before committing changes |
| Round trip | Save populated groups, scenes, timers, logging and counters | Reloaded semantic fields match, independent of padding |
| Invalid file | Bad signature, version, sizes, count, IDs, strings, flags, reference, truncation, trailing bytes | Invalid file error; previous valid state not overwritten |
| Missing file | Start with an empty state directory | Empty home with logging ON |
| Save failure | State directory cannot accept a replacement file | Failure, previous file retained, no created/success message |
| Logging preference | ON, OFF, tick while OFF, ON | Correct transition records; counters advance while text logging is disabled |
| Log failure | State writable, log directory unwritable | State command succeeds with a warning |
| Menu cancellation | End input before the final required answer | No partial group, entity, or scene saved |
| Memory ownership | Clone failure, rejected scene, rejected load, normal exit | No leak, double-free, or shared group ownership |

Compiler sanitizers can check invalid memory access and ownership cleanup during
these cases. File comparisons should inspect declared values rather than assume
raw padding bytes are identical. No claim of test completion belongs in the final
assignment until the corresponding implementation has actually been checked.

## 12. Final submission

The final submission consists of the source files, headers, Makefile, usage
instructions, this plan, and a short demonstration of the required features.
The README should state the C23 compiler requirement, build command, command
syntax, state/log locations, simulation formulas, limits, and example results.

> [!TIP]
> A useful demonstration starts from an empty home, creates one fan and one
> light, controls a whole group, applies Night, advances time, checks energy,
> and queries the saved state from a new command invocation.

> [!IMPORTANT]
> Completion means that the five assignment functions are implemented and used
> by the application, the documented commands work across separate invocations,
> and failed operations do not leave partial state. A populated header or a
> successful compile alone does not demonstrate those behaviours.
