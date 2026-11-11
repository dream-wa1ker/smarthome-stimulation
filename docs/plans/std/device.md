# device.h

The device structures, enums, and the data model, how the system is gonna work is declared in the device.h file. I put this device.h file in include/device.h directory. And all the source files will be in the src/*; the device.h will have it's own device.c file.

As part one of the device.h file, I migrated from #ifndef .... #define .. #ifend to #pragma, which is just a short form of this, to include the header file only once if the entire header defintion is not included. 

the stdbool.h and stdint.h will give me the bool type and the integer types.
The lengths and values for the different datas in project 39 is defined as a macro in C 


### defining the constant device data.

- SMARTHOME_MANUFACTURER - The name of the manufacturer of the smart devices and the applications. This is a smart home cli propritary to SmartHome Tech. Ltd only.
- SH_GROUP_SLOTS - The total number of groups supported by the smarthome.
- SH_ENTITY_SLOTS - Total entities each group can support. 
- SH_MODEL_COUNT - Total number of models in the entity system.
- SH_NAME_SIZE - The maximum length of the name.
- SH_LOCATION_SIZE - The maxinum length of the location (location of the particular entity, like in the bedroom, living hall, etc).
- SH_MAX_SCENES - The maximum number of scenes to stimulate.
- SH_MAX_SCENE_ACTIONS - maximum actions a scene can have.
- SH_STATE_VERSION - The version of the cli.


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

```

255u, etc *u are the unsigned integer value. 

### defining the ids 

As planned, each of the entity and the group will be represented by an id, that is one byte long. That is 8 bits and is unsigned. That is, there can be a maximum of 255 groups in a system. And a maximum of 255 entities in a group. And when a group is created, First, it is zeroed out. And the data is filled only if the entity is created.

```c
typedef uint8_t group_id_t;
typedef uint8_t entity_id_t;

```

### defining the entity address

Each entity can be represented by the address, let us call that the entity_address_t (or the entity address type), which can be represented as the unique identifier entity_id_t in that particular group and a group_id_t, the group identifier. entity_address_t is a struct which has group_id_t and entity_id_t as shown.

```c
typedef struct {
    group_id_t gid;
    entity_id_t uid;
} entity_address_t;

```
### defining the model

Each entity has a model associated with it, we can associate each model to a set of functions, or the kind it belongs to; The model id is how the entity is represented whether it is a fan, led tube light, led bulb or a ceiling light, or an automatic door. We can call it the model_id_t.

```c
typedef enum model_id : uint16_t {
    MODEL_NONE          = 0x0000,
    MODEL_FAN           = 0x0101,
    MODEL_LED_TUBE      = 0x0201,
    MODEL_LED_BULB      = 0x0202,
    MODEL_CEILING_LIGHT = 0x0203,
    MODEL_DOOR          = 0x0301
} model_id_t;

```

Now that each entity has it's own kind. All the three, model led fan, model led bulb and model ceiling light are all of light kind, they have the same functions, and same function mechanisms. Unless untill a recharchable bulb is bought in, as a seperate kind of light. We call it the entity_kind, which is a property of the entity group. A group is a collection of entities, which have the same model id and same kind.This entity_kind is a tag, and is automatically derived from the group's model_id based on whether or not it is applicable.

```c
typedef enum entity_kind : uint8_t {
    ENTITY_NONE = 0,
    ENTITY_FAN,
    ENTITY_LIGHT,
    ENTITY_DOOR
} entity_kind_t;

```


