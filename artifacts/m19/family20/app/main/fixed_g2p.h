#pragma once
#include "esp_err.h"
unsigned m16b_registration_faults(void);
unsigned m16b_registry_entries(void);
esp_err_t __wrap_esp_mn_commands_add(int id,const char *word);
