#pragma once

#include "device.h"
#include <stddef.h>
#include <stdio.h>

// the functions to control a specific entity;

sh_result_t power_on(home_t *home, entity_address_t target);
sh_result_t power_off(home_t *home, entity_address_t target);
sh_result_t toggle_device_flag(home_t *home, entity_address_t target,
                               entity_flag_t flag);
sh_result_t set_device_option(home_t *home, entity_address_t target,
                              option_id_t option, int32_t value);
sh_result_t blast_device(home_t *home, entity_address_t address);
sh_result_t get_device_status(const home_t *home, entity_address_t address,
                              entity_status_t *out);
sh_result_t get_power(const home_t *home, entity_address_t target,
                      uint64_t *out_watts);
sh_result_t get_energy(const home_t *home, entity_address_t target,
                       uint64_t *out_energy_ws);
sh_result_t get_total_energy(const home_t *home, uint64_t *out_energy_ws);
