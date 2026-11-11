# Project 39 — project plan write-up

**Smart Home Device Controller Simulator with Scene Presets and Energy Usage Logging**

## Assignment question

**Title:** Smart Home Device Controller Simulator with Scene Presets and Energy Usage Logging

**Functions to implement:**

- Set up the device list — `init_devices()`
- Device status as bit flags — `toggle_device_flag()`
- Scene presets — `apply_scene()`
- Energy usage log — `log_energy_usage()`
- Display device status — `display_device_status()`

## Aim of the project

The assignment asks for device control, scene presets, and energy usage logging.
I am planning a C23 command line application called `smarthome`. It will allow a
user to create simulated devices, change their settings, apply saved presets,
and inspect their power and energy consumption. The application will save its
state so that devices and settings remain available after the program exits.

The main programming concepts involved are structures, enums, unions, bitwise
operations, pointers, dynamic memory, function pointers, and file handling.
The existing `include/device.h` contains the data declarations. The source
functions are the next part of the implementation.

The aim is to keep the device rules separate from terminal input and file
handling. A fan should behave the same whether its speed is changed directly
or through a scene. Each invocation will process one command for one local
simulated home. Commands will run sequentially, without a background service.

> [!NOTE]
> This is a simulator. Power ratings and movement times are defined by the
> program. There is no connection to physical devices or a home network.

## Model, group, and entity

The design has three levels. A **model** describes a supported device and its
capabilities. A **group** contains devices of one model. An **entity** is one
individual device inside that group. For example, Bedroom fans is a group using
the fan model, and Window fan is an entity belonging to it. Location is optional
descriptive information and does not determine group membership.

The supported models are a fan (`0101`), LED tube (`0201`), LED bulb (`0202`),
ceiling light (`0203`), and automatic door (`0301`). Model descriptors contain
defaults, power ratings, supported options, and an operation table. This table
associates each model with its functions through function pointers.

Each group and entity has a one-byte ID. Addresses use hexadecimal `gid.uid`
notation: `01.02` selects one entity, while `01.00` selects every occupied entity
in group 01. GID zero is invalid. There can be 255 groups with 255 entity slots
each. Removing an entity clears its slot without shifting other addresses.

```mermaid
flowchart TD
    H["Home: runtime owner"] --> G1["Group 01: Bedroom fans"]
    H --> G2["Group 02: Hall lights"]
    H --> S["Named scenes"]
    G1 --> F1["01.01: Window fan"]
    G1 --> F2["01.02: Bed fan"]
    G2 --> L1["02.01: Entrance bulb"]
    G1 -.-> FM["Model 0101: fan rules"]
    G2 -.-> LM["Model 0202: bulb rules"]
```

Group creation will ask for a name and a supported model. Entity creation will
ask for the group, a name, and an optional location. IDs will be assigned from
the first free slot. The user does not enter internal flags or repeat the model
selection for every entity. New entities inherit valid model defaults.

An address is checked before indexing an array. A direct target must refer to
an occupied entity; a group target visits only occupied slots. An empty group
has zero power and energy and reports that it has no entities. The maximum
capacity is 65,025 entities, subject to the memory available for group allocation.

## Data structures and device behaviour

`home_t` owns the group pointers, scenes, simulation clock, logging preference,
and retired energy counter. A group is dynamically allocated when created;
its `group_t` contains a fixed array of 255 `entity_t` records. Each entity
stores its name, location, flags, health, operating time, energy, and settings.
The `entity_data_t` union holds fan, light, or door settings, selected by the
entity's kind. `ENTITY_NONE` identifies an empty slot.

ON and RUNNING are bit flags. Fans and lights set both while operating. A door
can remain ON while stationary and sets RUNNING only during movement. Fan options
include speed and direction; light options include brightness and, where
supported, colour temperature. Door options control opening and locking.
Unsupported operations and invalid values are rejected through `sh_result_t`.

New entities start OFF, with model defaults, 100 percent health, and zero energy.
A door takes five simulated seconds to move and must be powered and unlocked.
The direct `blast` operation destroys one door and sets its health to zero.
Failed devices permit inspection and OFF but reject ON and settings changes.

The union keeps the settings for one kind of device in the same storage area.
The tag decides which member is valid. A fan uses `data.fan`; a light uses
`data.light`. The three light models share a settings layout but can still have
different capabilities. For example, the LED tube has a fixed colour temperature,
while the bulb and ceiling light allow changes from 2700 K to 6500 K.

| Record | Main responsibility |
|---|---|
| `entity_t` | Store one device's metadata, state, settings, and consumption |
| `group_t` | Associate one model with a fixed array of entity slots |
| `model_descriptor_t` | Describe defaults, limits, rating, and capabilities |
| `model_ops_t` | Select the functions applicable to a model |
| `scene_t` and `scene_action_t` | Store a named list of addressed actions |
| `home_t` | Own groups, scenes, the clock, and home-wide counters |
| `state_file_header_t` | Identify and describe the saved binary records |

Health stores a percentage and operating seconds. The displayed classification
is derived: zero is FAILED, 1–49 is DEGRADED, and 50–100 is GOOD. There is no
automatic wear or repair command in the first version. Operating seconds
increase only while the entity is RUNNING.

For the automatic door, the settled position and requested target are separate.
Starting movement sets a five-second timer. A tick reduces that timer and
completes the movement when it reaches zero. Switching OFF during movement
cancels it and retains the previous settled position.

```mermaid
stateDiagram-v2
    [*] --> OffClosed
    OffClosed --> Closed: power on
    Closed --> Opening: open while unlocked
    Opening --> Open: travel timer completes
    Open --> Closing: close while unlocked
    Closing --> Closed: travel timer completes
    Closed --> OffClosed: power off
    Opening --> OffClosed: power off cancels movement
    Open --> OffOpen: power off
    OffOpen --> Open: power on
    Closing --> OffOpen: power off cancels movement
```

The diagram shows normal movement. Locking is allowed only while closed and
stationary. A destroyed door stays present as a failed entity until removed.

## Main functions

The five assignment functions have the following planned interfaces:

```c
void init_devices(home_t *home);
sh_result_t toggle_device_flag(home_t *home, entity_address_t target,
                               entity_flag_t flag);
sh_result_t apply_scene(home_t *home, const char *name);
sh_result_t log_energy_usage(const home_t *home, const app_paths_t *paths);
sh_result_t display_device_status(const home_t *home,
                                   entity_address_t target, FILE *out);
```

`init_devices()` initialises an empty home, clears its records and counters,
and enables logging by default. It does not create sample devices. Allocated
groups are released separately through `destroy_home()` when the invocation ends.

`toggle_device_flag()` accepts the ON flag and calls the selected model's ON or
OFF function. It does not directly invert RUNNING, because that bit depends on
device behaviour. A mixed group toggles each member's original power state.

`apply_scene()` finds a preset by name and executes its saved actions in order.
The complete result is accepted only if every action succeeds. It does not
advance time or write the state file itself.

`log_energy_usage()` appends an energy summary after a successfully saved
mutation, provided logging is enabled. It reads existing counters rather than
calculating consumption from real time between commands.

`display_device_status()` prints identity, settings, health, flags, watts, and
accumulated consumption. A group target displays occupied members and an
ON/OFF/MIXED summary. Displaying status must not change device state.

Supporting functions include `create_group()`, `create_entity()`, lookup and
removal functions, `power_on()`, `power_off()`, `set_device_option()`,
`advance_time()`, `load_state()`, and `save_state()`. These accept typed values
after the CLI has parsed the user's input. Function bodies belong in the source
files rather than this write-up.

## Command processing

The CLI will support model and entity listings, creation menus, addressed
operations, scene commands, ticks, and logging controls. Typical commands are
`smarthome on 01.01`, `smarthome set 01.00 fan_speed 3`, and
`smarthome status 01.00`. Extra arguments, malformed addresses, unsupported
settings, and invalid values will produce an error instead of a partial change.

```mermaid
sequenceDiagram
    actor User
    participant CLI as Command line
    participant Storage as State file
    participant Control as Device control
    participant Logger as Text log
    User->>CLI: smarthome on 01.01
    CLI->>CLI: Parse command and address
    CLI->>Storage: Load and validate home
    Storage-->>CLI: Current home
    CLI->>Control: power_on with target address
    alt Device operation rejected
        Control-->>CLI: Error with original state retained
        CLI->>Logger: Record failure if enabled
        CLI-->>User: Explain error
    else Device operation accepted
        Control-->>CLI: Updated in-memory home
        CLI->>Storage: Save through temporary file
        alt Save succeeds
            Storage-->>CLI: New state installed
            CLI->>Logger: Record command and energy if enabled
            CLI-->>User: Report success
        else Save fails
            Storage-->>CLI: Previous file retained
            CLI->>Logger: Record failure if enabled
            CLI-->>User: Report save failure
        end
    end
    CLI->>CLI: Free home and exit
```

Read commands load and inspect without saving. Help does not require a state
file. Creation menus collect and validate all required input before creating
an object. End-of-input cancels the request, and a success message is delayed
until the new state has been saved.

## Scene presets

A scene is a named preset containing up to 32 actions; the home supports 16
scenes. Actions switch power ON, switch it OFF, or set an option. A Night scene
could reduce fan speed and switch off the lights. Scene execution uses a deep
copy of the home. If an action fails, the copy is discarded. Group mutations
also commit only after every selected member accepts the operation.

For example, Night can contain these actions:

| Order | Target | Action |
|---|---|---|
| 1 | `01.00` | Set fan speed to 1 |
| 2 | `01.00` | Switch the fans ON |
| 3 | `02.00` | Switch the hall lights OFF |

Later actions see the effects of earlier actions in the working copy. This
allows a scene to power a door ON and then request opening. Creating the scene
checks addresses, capabilities, and value ranges; applying it also checks the
runtime conditions in order. Scenes cannot contain delays, ticks, nested scenes,
creation, removal, or blast.

```mermaid
sequenceDiagram
    participant CLI as Command line
    participant Scene as Scene manager
    participant Working as Independent home copy
    participant Control as Device control
    CLI->>Scene: apply_scene with name Night
    Scene->>Scene: Find and validate scene
    Scene->>Working: Deep-copy current home
    loop Actions in saved order until failure
        Scene->>Control: Execute action against working home
        Control->>Working: Validate and apply device change
        Working-->>Control: Result
        Control-->>Scene: Action result
    end
    alt An action failed
        Scene->>Working: Discard copy
        Scene-->>CLI: Error with original home unchanged
    else All actions succeeded
        Scene->>Working: Transfer result into original home
        Scene-->>CLI: Success ready for saving
    end
```

The copy must own separate group allocations. Assigning `home_t` alone would
copy its pointers and let scene actions change the original groups. Scene
references also prevent removal of their targets. A group selector is resolved
when applied, so entities added later participate in that scene too.

> [!IMPORTANT]
> A failure in a later action must not leave earlier actions applied. Scene
> execution and group control must preserve the original state on rejection.

## Simulation time and energy

Time advances explicitly through `tick <seconds>`. Energy is stored as integer
watt-seconds: power multiplied by active seconds. Dividing by 3600 gives Wh.
A 60 W fan running for 1800 seconds therefore consumes 30 Wh. Door consumption
counts only its movement time. Removed entities transfer their consumption into
retired energy so lifetime usage is preserved. Disabling text logging does not
stop these calculations.

The proposed ratings are 60 W for the fan, 20 W for the tube, 9 W for the bulb,
40 W for the ceiling light, and 120 W for a moving door. Fan power scales with
speed from 1 to 5; light power scales with brightness from 1 to 100 percent.
Calculated watts are rounded upward to an integer. OFF and failed entities
draw zero power, and a stationary door draws zero in this simulation.

```mermaid
flowchart TD
    T["Receive tick duration"] --> C["Create independent working home"]
    C --> A["Determine active seconds for each entity"]
    A --> P["Calculate watts from model and settings"]
    P --> E["Calculate energy and operating-time increments"]
    E --> V{"Do all counters and totals fit?"}
    V -- No --> R["Discard copy and return error"]
    V -- Yes --> U["Update counters and complete door movement"]
    U --> H["Advance home clock and commit result"]
```

A door moving for five seconds consumes 600 watt-seconds even if a tick covers
half an hour. Its operating time increases by five seconds, while the home clock
increases by the full tick. Multiplication and addition must be checked for
overflow before accepting the update. Waiting in the terminal does not advance
the simulation.

## Files and removal rules

Each invocation loads state, processes one command, saves any accepted change,
and exits. Binary storage contains the file header, group records, and scenes;
pointers and function tables are never saved. Loading validates the records.
Saving uses a temporary file before replacing the previous state. Command and
energy logs are readable text in the user's application directories.

State will use `$XDG_STATE_HOME/smarthome/state.bin`, falling back to
`$HOME/.local/state/smarthome/state.bin`. Logs will use
`$XDG_CACHE_HOME/smarthome/logs/`, falling back to
`$HOME/.cache/smarthome/logs/`. Log filenames include the real date, and each
record also includes simulated time. Logging can be switched ON or OFF without
changing device operation or saved energy counters.

A missing state file starts a new empty home. An existing invalid file is an
error and must not be silently replaced. Loading checks the signature, version,
record sizes, counts, IDs, model compatibility, settings, and scene references.
Binary structure files are specific to the build's layout and byte order.

An entity can be removed only while OFF, not RUNNING, and unreferenced by scenes.
Its energy is added to retired energy before the slot is cleared. A group can
be removed only when empty and unreferenced. Reusing a freed entity ID starts a
new device with zero energy, while lifetime consumption retains the old total.

> [!NOTE]
> A logging failure after a successful state save produces a warning. It must
> not undo a device change that has already been saved.

## Implementation and expected result

Source modules will separate home ownership, model behaviour, addressed control,
scenes, simulation, storage, logging, and the CLI. Implementation starts with
the catalogue and device records, followed by control, energy, scenes, files,
and menus. Verification will check energy calculations, failed-operation rollback,
saved-state recovery, invalid input, and memory cleanup. The final submission
will include the executable source, headers, Makefile, usage instructions, and
a demonstration covering all five assignment requirements.

| Stage | Intended result |
|---|---|
| Catalogue and ownership | Valid defaults, allocation, lookup, creation, and cleanup |
| Device and group operations | Correct flags, supported settings, and rejected partial changes |
| Simulation and scenes | Verified consumption, movement timing, and ordered presets |
| Storage and logging | State survives separate invocations and enabled logs are appended |
| CLI and verification | Menus, commands, errors, and demonstration work together |

Verification will include the 60 W fan calculation, a door tick longer than its
travel time, a scene whose later action fails, and a saved-state round trip.
Invalid addresses, full slots, cancelled menus, corrupt files, and failed saves
must leave existing records intact. Memory checks will cover deep copies and
cleanup after both success and failure.

The finished application should build through the existing Makefile and run as
`./build/bin/smarthome`. A demonstration should create groups and entities,
control one entity and a whole group, apply Night, advance time, and inspect the
saved energy from a separate invocation. The detailed declarations and complete
function descriptions remain in [plan-2.md](plan-2.md).
