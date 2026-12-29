#include "thermostat.h"
#include "logger.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <gpiod.h>

static struct gpiod_chip *gpio_chip = NULL;
static struct gpiod_line_request *line_reqs[MAX_SENSORS] = { NULL };

void thermostat_parse_params(app_config_t *cfg, const char *param_str)
{
    if (!param_str) return;
    int vals[16] = { 0 };
    const char *p = param_str;

    for (int i = 0; i < 16 && *p; i++) {
        if (*p == '/') {
            vals[i] = 0;
            p++;
            continue;
        }
        vals[i] = atoi(p);
        while (*p && *p != '/') p++;
        if (*p == '/') p++;
    }

    for (int ch = 0; ch < MAX_SENSORS; ch++) {
        cfg->thermo[ch].gpio_pin   = vals[ch];
        cfg->thermo[ch].alarm_temp = vals[4 + ch];
        cfg->thermo[ch].histe_temp = vals[8 + ch];
        cfg->thermo[ch].invert     = vals[12 + ch];
        cfg->thermo[ch].current_state = 0;

        if (cfg->thermo[ch].alarm_temp == cfg->thermo[ch].histe_temp) {
            cfg->thermo[ch].histe_temp -= 1;
        }
    }
}

int thermostat_init_gpio(app_config_t *cfg)
{
    if (!cfg->has_thermostat) return 0;

    gpio_chip = gpiod_chip_open(GPIO_CHIP_PATH);
    if (!gpio_chip) {
        char log_msg[LOG_LINE_LEN];
        snprintf(log_msg, sizeof(log_msg), "libgpiod: Cannot open %s: %s", GPIO_CHIP_PATH, strerror(errno));
        logger_write(log_msg, false);
        return -1;
    }

    for (int ch = 0; ch < MAX_SENSORS; ch++) {
        if (cfg->thermo[ch].mode_type == 0 || cfg->thermo[ch].gpio_pin <= 0) {
            continue;
        }

        unsigned int offset = (unsigned int)cfg->thermo[ch].gpio_pin;
        enum gpiod_line_value init_val = cfg->thermo[ch].invert ?
            GPIOD_LINE_VALUE_ACTIVE : GPIOD_LINE_VALUE_INACTIVE;

        struct gpiod_line_settings *settings = gpiod_line_settings_new();
        struct gpiod_line_config *lcfg = gpiod_line_config_new();
        struct gpiod_request_config *rcfg = gpiod_request_config_new();

        if (!settings || !lcfg || !rcfg) {
            if (settings) gpiod_line_settings_free(settings);
            if (lcfg) gpiod_line_config_free(lcfg);
            if (rcfg) gpiod_request_config_free(rcfg);
            continue;
        }

        gpiod_line_settings_set_direction(settings, GPIOD_LINE_DIRECTION_OUTPUT);
        gpiod_line_settings_set_output_value(settings, init_val);
        gpiod_line_config_add_line_settings(lcfg, &offset, 1, settings);
        gpiod_request_config_set_consumer(rcfg, "i2c_HD44780_thermo");

        line_reqs[ch] = gpiod_chip_request_lines(gpio_chip, rcfg, lcfg);
        if (!line_reqs[ch]) {
            char log_msg[LOG_LINE_LEN];
            snprintf(log_msg, sizeof(log_msg), "libgpiod: Failed to request GPIO line %u (Sensor-%d): %s",
                     offset, ch + 1, strerror(errno));
            logger_write(log_msg, false);
        }

        gpiod_request_config_free(rcfg);
        gpiod_line_config_free(lcfg);
        gpiod_line_settings_free(settings);
    }

    return 0;
}

void thermostat_update_channel(app_config_t *cfg, int idx, int temp_x10)
{
    if (!cfg->has_thermostat || idx < 0 || idx >= MAX_SENSORS) return;
    if (!line_reqs[idx]) return;

    thermo_channel_t *tc = &cfg->thermo[idx];
    int active = tc->current_state;

    if (tc->alarm_temp >= tc->histe_temp) {
        if (active == 0) {
            if (temp_x10 >= tc->alarm_temp) active = 1;
        } else {
            if (temp_x10 <= tc->histe_temp) active = 0;
        }
    } else {
        if (active == 0) {
            if (temp_x10 <= tc->alarm_temp) active = 1;
        } else {
            if (temp_x10 >= tc->histe_temp) active = 0;
        }
    }

    tc->current_state = active;
    int pin_level = tc->invert ? !active : active;

    gpiod_line_request_set_value(line_reqs[idx], (unsigned int)tc->gpio_pin,
        pin_level ? GPIOD_LINE_VALUE_ACTIVE : GPIOD_LINE_VALUE_INACTIVE);
}

void thermostat_cleanup(void)
{
    for (int i = 0; i < MAX_SENSORS; i++) {
        if (line_reqs[i]) {
            gpiod_line_request_release(line_reqs[i]);
            line_reqs[i] = NULL;
        }
    }
    if (gpio_chip) {
        gpiod_chip_close(gpio_chip);
        gpio_chip = NULL;
    }
}
