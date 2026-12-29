#ifndef THERMOSTAT_H
#define THERMOSTAT_H

#include "config.h"

void thermostat_parse_params(app_config_t *cfg, const char *param_str);
int thermostat_init_gpio(app_config_t *cfg);
void thermostat_update_channel(app_config_t *cfg, int idx, int temp_x10);
void thermostat_cleanup(void);

#endif /* THERMOSTAT_H */
