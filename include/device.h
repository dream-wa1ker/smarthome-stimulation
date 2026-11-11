#pragma once


#include <stdbool.h>
#include <stdint.h>

// C23 declarations. Implementations and the model catalogue are not included.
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

// Fixed underlying types are C23: model IDs occupy exactly two bytes.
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

/* Typed options let unsupported operations return an error. */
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

/* Module interfaces: validate and persist mutations before reporting success.
 * remove_entity rejects uid 00, ON/RUNNING entities, and scene references.
 * Transfer energy to retired_energy_ws, then zero the entire entity slot.
 * remove_group rejects nonempty groups and any scene references to the GID.
 */
sh_result_t remove_entity(home_t *home, entity_address_t address);
sh_result_t remove_group(home_t *home, group_id_t gid);

static_assert(sizeof(group_id_t) == 1, "GID must occupy one byte");
static_assert(sizeof(entity_id_t) == 1, "UID must occupy one byte");
static_assert(sizeof(model_id_t) == 2, "Model ID must occupy two bytes");
static_assert(sizeof(entity_kind_t) == 1, "Entity tag must occupy one byte");


