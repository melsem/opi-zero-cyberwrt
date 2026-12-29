#include "sensors.h"
#include "logger.h"
#include "lcd_hal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>

void sensors_parse_ids(app_config_t *cfg, const char *raw_ids)
{
    if (!raw_ids) return;
    size_t len = strlen(raw_ids);
    size_t pos = 0;
    int count = 0;

    while (pos < len && count < MAX_SENSORS) {
        if (raw_ids[pos] == '\\' || raw_ids[pos] == '`') {
            pos++;
            continue;
        }
        size_t j = 0;
        while (pos < len && raw_ids[pos] != '\\' && raw_ids[pos] != '`' && j < (DS_ID_BUF_SIZE - 1)) {
            cfg->sensor_ids[count][j++] = raw_ids[pos++];
        }
        cfg->sensor_ids[count][j] = '\0';
        if (j >= 10) {
            count++;
        }
    }
    cfg->sensor_count = count;
}

void sensors_parse_nicks(app_config_t *cfg, const char *raw_nicks)
{
    for (int i = 0; i < MAX_SENSORS; i++) {
        snprintf(cfg->sensor_nicks[i], SENSOR_TXT_BUF_SIZE, "Sensor-%u: ", (unsigned int)((i + 1) % 10));
    }
    if (!raw_nicks) return;

    size_t pos = 0;
    size_t len = strlen(raw_nicks);

    for (int i = 0; i < MAX_SENSORS && pos < len; i++) {
        char tmp[SENSOR_TXT_BUF_SIZE];
        size_t j = 0;
        while (pos < len && raw_nicks[pos] != '/') {
            if (j < 10) tmp[j++] = raw_nicks[pos];
            pos++;
        }
        if (pos < len && raw_nicks[pos] == '/') pos++;

        if (j > 0) {
            while (j < 10) tmp[j++] = ' ';
            tmp[10] = '\0';
            snprintf(cfg->sensor_nicks[i], SENSOR_TXT_BUF_SIZE, "%s", tmp);
        }
    }
}

void sensors_write_nick_file(const app_config_t *cfg)
{
    FILE *f = fopen(NICK_FILE_PATH, "w");
    if (!f) return;
    for (int i = 0; i < cfg->sensor_count; i++) {
        fprintf(f, "%s\n", cfg->sensor_nicks[i]);
    }
    fclose(f);
}

sensor_status_t sensors_read_w1(app_config_t *cfg, int idx, char *out_text, size_t out_sz, int *out_temp_x10)
{
    char path[PATH_BUF_SIZE];
    char raw[TEMPRAW_BUF_SIZE];
    char log_msg[LOG_LINE_LEN];
    FILE *fp = NULL;
    int open_err = 0;

    unsigned int s_num = (unsigned int)((idx + 1) % 10);
    snprintf(path, sizeof(path), "/sys/bus/w1/devices/%s/w1_slave", cfg->sensor_ids[idx]);

    for (int attempt = 0; attempt <= W1_OPEN_RETRIES; attempt++) {
        fp = fopen(path, "r");
        if (fp != NULL) break;
        open_err = errno;
        if (attempt < W1_OPEN_RETRIES) {
            usleep(W1_RETRY_DELAY_US);
        }
    }

    if (fp == NULL) {
        if (cfg->sensor_last_err[idx] != SENSOR_OFFLINE) {
            const char *reason = strerror(open_err);
            if (open_err == ENOENT) reason = "ENOENT (Device removed / power or contact loss)";
            else if (open_err == EIO) reason = "EIO (Physical line break or short circuit)";
            else if (open_err == EBUSY) reason = "EBUSY (1-Wire bus busy)";

            snprintf(log_msg, sizeof(log_msg), "Sensor-%u OFFLINE: %s [%.110s]", s_num, reason, path);
            logger_write(log_msg, false);
            cfg->sensor_last_err[idx] = SENSOR_OFFLINE;
        }
        snprintf(out_text, out_sz, "Nope !!!");
        return SENSOR_OFFLINE;
    }

    size_t n = fread(raw, 1, sizeof(raw) - 1, fp);
    raw[n] = '\0';
    fclose(fp);

    int retries = 0;
    while (n > 36 && raw[36] == 'N' && retries < W1_CRC_RETRIES) {
        usleep(W1_RETRY_DELAY_US);
        fp = fopen(path, "r");
        if (!fp) break;
        n = fread(raw, 1, sizeof(raw) - 1, fp);
        raw[n] = '\0';
        fclose(fp);
        retries++;
    }

    if (n <= 38 || raw[36] != 'Y' || (raw[33] == '0' && raw[34] == '0')) {
        if (cfg->sensor_last_err[idx] != SENSOR_CRC_ERR) {
            snprintf(log_msg, sizeof(log_msg), "Sensor-%u CRC ERROR (Line interference / noise)", s_num);
            logger_write(log_msg, false);
            cfg->sensor_last_err[idx] = SENSOR_CRC_ERR;
        }
        snprintf(out_text, out_sz, "CRC !!  ");
        return SENSOR_CRC_ERR;
    }

    char *t_ptr = strstr(raw, "t=");
    if (!t_ptr) {
        snprintf(out_text, out_sz, "CRC !!  ");
        return SENSOR_CRC_ERR;
    }

    int temp_milli = atoi(t_ptr + 2);
    int temp_x10 = temp_milli / 100;
    if (out_temp_x10) *out_temp_x10 = temp_x10;

    int abs_x10 = (temp_x10 < 0) ? -temp_x10 : temp_x10;
    char sign = (temp_x10 < 0) ? '-' : ' ';
    snprintf(out_text, out_sz, "%c%d.%dC ", sign, abs_x10 / 10, abs_x10 % 10);

    if (cfg->sensor_last_err[idx] != SENSOR_OK) {
        snprintf(log_msg, sizeof(log_msg), "Sensor-%u RECOVERED (OK)", s_num);
        logger_write(log_msg, false);
        cfg->sensor_last_err[idx] = SENSOR_OK;
    }

    return SENSOR_OK;
}

void sensors_render_text_file(const app_config_t *cfg, const char *filepath)
{
    FILE *fp = fopen(filepath, "r");
    if (!fp) return;

    char raw[TEMPRAW_BUF_SIZE];
    size_t n = fread(raw, 1, sizeof(raw) - 1, fp);
    raw[n] = '\0';
    fclose(fp);

    char lines[4][LCD_LINE_BUF_SIZE];
    for (int r = 0; r < 4; r++) {
        memset(lines[r], ' ', 20);
        lines[r][20] = '\0';
    }

    size_t pos = 0;
    if (n >= 3 && (uint8_t)raw[0] == 0xEF && (uint8_t)raw[1] == 0xBB && (uint8_t)raw[2] == 0xBF) {
        pos = 3;
    }

    int row = 0, col = 0;
    while (pos < n && row < 4) {
        char c = raw[pos++];
        if (c == '\r') continue;
        if (c == '\t') c = ' ';
        if (c == '\n') {
            row++;
            col = 0;
            continue;
        }
        if (col < 20 && (uint8_t)c >= 0x20 && (uint8_t)c < 0x7F) {
            lines[row][col++] = c;
        }
    }

    if (cfg->loop_mode == 1 && cfg->clock_mode == 1) {
        lcd_write_cmd(LCD_SETSTROKA2); usleep(1500); lcd_print_str(lines[0]);
        lcd_write_cmd(LCD_SETSTROKA3); usleep(1500); lcd_print_str(lines[1]);
        lcd_write_cmd(LCD_SETSTROKA4); usleep(1500); lcd_print_str(lines[2]);
    } else {
        lcd_write_cmd(LCD_SETSTROKA1); usleep(1500); lcd_print_str(lines[0]);
        lcd_write_cmd(LCD_SETSTROKA2); usleep(1500); lcd_print_str(lines[1]);
        lcd_write_cmd(LCD_SETSTROKA3); usleep(1500); lcd_print_str(lines[2]);
        lcd_write_cmd(LCD_SETSTROKA4); usleep(1500); lcd_print_str(lines[3]);
    }
}
