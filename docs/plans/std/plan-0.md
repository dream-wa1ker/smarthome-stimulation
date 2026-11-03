
Support is a property of the **model**, while ON/OFF is the operating state of an **entity**. There is no need for an additional “active” classification at this stage.

our revised CLI becomes:

| Command | Behavior |
|---|---|
| `smarthome models list` | List supported model numbers, names, types, and capabilities |
| `smarthome groups list` | List created groups, their GIDs, names, associated models, and entity counts |
| `smarthome entity list <gid>` | List occupied entity slots in that group |
| `smarthome entity list` | List every existing entity using `gid.uid` addresses |
| `smarthome create group` | Open the interactive group-creation menu |
| `smarthome create entity` | Open the interactive entity-creation menu |
| `smarthome <operation> <gid.uid>` | Perform a common operation on an entity or entire group |

**Group creation asks for exactly two things:**

```text
$ smarthome create group

Group name: Bedroom fans

Supported models:
MODEL   NAME              TYPE
0103    Simulated Fan     FAN
0201    Simulated Light   LIGHT

Select model: 0103

Created group 01: Bedroom fans
Model: 0103 — Simulated Fan
Entities: 0 / 255
```

The program automatically assigns the GID, initializes all 255 entity slots to empty, and associates the model’s capabilities and operations with the group.

Every group has exactly one model. Multiple groups may use the same model.

**Entity creation asks for the group, name, and optional location:**

```text
$ smarthome create entity

Select group: 01
Entity name: Window fan
Location [optional]: Living room

Created entity 01.01
Model: 0103 — Simulated Fan
Power: OFF
```

The program assigns the UID automatically. The entity inherits its model/type, gets valid default settings, and starts with zero accumulated energy. Users do not enter a model again or supply internal flags.

A blank location means “unspecified.” Location is descriptive metadata; it does not affect grouping or control.

**Common operations should use clear, separate names:**

| Command | Meaning |
|---|---|
| `smarthome on 01.01` | Switch the entity ON |
| `smarthome off 01.01` | Switch the entity OFF |
| `smarthome status 01.01` | Show its name, location, model, power state, settings, and consumption |
| `smarthome get_power 01.01` | Show current simulated power draw in watts |
| `smarthome get_energy 01.01` | Show accumulated energy consumption in Wh |
| `smarthome options 01.01` | List applicable settings and valid ranges |

**Power state, power draw, and accumulated energy are different:**

```text
Power state: ON
Power draw: 60 W
Energy consumed: 30 Wh
```

UID `00` retains its group-wide meaning:

```text
smarthome on 01.00
smarthome off 01.00
smarthome status 01.00
smarthome get_power 01.00
```

For group queries, `status` lists members and indicates ON/OFF/MIXED; `get_power` returns their combined watts. Group mutations validate every occupied slot before changing any. An empty group reports “No entities”; empty slots never participate.

Internally, the supported-model registry owns the operation tables. The saved group contains its model number; loading resolves that number back to the correct functions. Entity records retain their tagged settings, with the tag derived from the group’s model.

**This replaces the earlier enable/disable workflow.** The workflow is now: **inspect supported models → create a group → create entities → inspect or control them using `gid.uid`.**
