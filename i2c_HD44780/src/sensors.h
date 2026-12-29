#ifndef SENSORS_H
#define SENSORS_H

#include "config.h"
#include <stddef.h>

typedef enum {
    SENSOR_OK = 0,
    SENSOR_OFFLINE = 1,
    SENSOR_CRC_ERR = 2
} sensor_status_t;

void sensors_parse_ids(app_config_t *cfg, const char *raw_ids);
void sensors_parse_nicks(app_config_t *cfg, const char *raw_nicks);
void sensors_write_nick_file(const app_config_t *cfg);
sensor_status_t sensors_read_w1(app_config_t *cfg, int idx, char *out_text, size_t out_sz, int *out_temp_x10);
void sensors_render_text_file(const app_config_t *cfg, const char *filepath);

#endif /* SENSORS_H */
