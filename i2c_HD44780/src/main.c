#include "config.h"
#include "logger.h"
#include "lcd_hal.h"
#include "lcd_font.h"
#include "sensors.h"
#include "thermostat.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <getopt.h>
#include <signal.h>
#include <pthread.h>
#include <sys/time.h>

#define IDX_LOOP        0
#define IDX_CLOCK       1
#define IDX_LED         2
#define IDX_STRING      3
#define IDX_SENSOR      4
#define IDX_THERMO_BASE 5

static volatile sig_atomic_t keep_running = 1;

static pthread_mutex_t data_mutex = PTHREAD_MUTEX_INITIALIZER;
static char shared_temp_text[MAX_SENSORS][SENSOR_DATA_BUF_SIZE];
static sensor_status_t shared_temp_status[MAX_SENSORS];

static void handle_signal(int sig)
{
    (void)sig;
    keep_running = 0;
}

static void print_usage(const char *prog)
{
    printf("\nUniversal LCD Monitor HD44780 v2.0 (libgpiod v2 / I2C / GPIO)\n");
    printf("Usage: %s -d <dev> -a <addr> -f <file> -u <flags> [options]\n", prog);
    printf("  -d <num>     Device index (e.g., 0 for /dev/i2c-0 or /dev/hd44780.0)\n");
    printf("  -a <hex>     I2C address of PCF8574 (e.g., 0x27)\n");
    printf("  -f <name>    File name inside /tmp/ to display (e.g., NNN)\n");
    printf("  -u <flags>   9-digit mode flags (loop,clock,led,file,sensor,t1..t4)\n");
    printf("  -b <ids>     1-Wire DS18B20 IDs separated by '\\' or '``'\n");
    printf("  -c <nicks>   Sensor nicknames separated by '/'\n");
    printf("  -p <params>  Thermostat params: g1/g2/g3/g4/a1..a4/h1..h4/inv1..inv4/\n");
    printf("  -l <0..4>    Font size: 0=normal, 1/2=2-row big, 3/4=4-row big\n");
    printf("  -s <16|20>   LCD columns count (default 16)\n");
    printf("  -n <0|1>     Show startup system banner\n\n");
}

static void show_startup_banner(const app_config_t *cfg)
{
    int r1 = system("echo \"Free mem: $(df -h | awk 'NR==5{print $4}')\" > /tmp/tmpo");
    int r2 = system("grep -m1 'model name\\|machine' /proc/cpuinfo | cut -d: -f2 >> /tmp/tmpo");
    (void)r1; (void)r2;
    sensors_render_text_file(cfg, "/tmp/tmpo");
    unlink("/tmp/tmpo");
    sleep(2);
    lcd_clear();
}

static void wait_with_accurate_clock(const app_config_t *cfg, int seconds)
{
    if (seconds <= 0) return;

    if (cfg->clock_mode == 1 && cfg->wide_mode != '0') {
        int half_secs = seconds * 2;
        for (int hs = 0; hs < half_secs && keep_running; hs++) {
            lcd_draw_clock(cfg);
            struct timeval tv;
            gettimeofday(&tv, NULL);
            long rem_us = CLOCK_TICK_HALF_SEC_US - (tv.tv_usec % CLOCK_TICK_HALF_SEC_US);
            if (rem_us > 10000) {
                usleep((useconds_t)rem_us);
            }
        }
    } else if (cfg->clock_mode == 1 && cfg->sensor_count < 4 && cfg->wide_mode == '0') {
        for (int s = 0; s < seconds && keep_running; s++) {
            lcd_draw_clock(cfg);
            sleep(1);
        }
    } else {
        sleep((unsigned int)seconds);
    }
}

static void *w1_worker_thread(void *arg)
{
    app_config_t *cfg = (app_config_t *)arg;

    while (keep_running) {
        FILE *sd_fp = fopen(SD_TMP_PATH, "w");

        for (int i = 0; i < cfg->sensor_count && keep_running; i++) {
            char local_text[SENSOR_DATA_BUF_SIZE];
            int temp_x10 = 0;

            sensor_status_t st = sensors_read_w1(cfg, i, local_text, sizeof(local_text), &temp_x10);
            if (st == SENSOR_OK) {
                thermostat_update_channel(cfg, i, temp_x10);
            }

            pthread_mutex_lock(&data_mutex);
            snprintf(shared_temp_text[i], SENSOR_DATA_BUF_SIZE, "%s", local_text);
            shared_temp_status[i] = st;
            pthread_mutex_unlock(&data_mutex);

            if (sd_fp) {
                if (st == SENSOR_OFFLINE) fprintf(sd_fp, "Nope !!\n");
                else if (st == SENSOR_CRC_ERR) fprintf(sd_fp, "CRC !!\n");
                else fprintf(sd_fp, "%s \n", local_text);
            }
        }

        if (sd_fp) {
            fclose(sd_fp);
            rename(SD_TMP_PATH, DS_OUT_PATH);
        }

        for (int s = 0; s < W1_POLL_INTERVAL_SEC && keep_running; s++) {
            sleep(1);
        }
    }
    return NULL;
}

int main(int argc, char **argv)
{
    app_config_t cfg;
    memset(&cfg, 0, sizeof(cfg));
    snprintf(cfg.dev_num, sizeof(cfg.dev_num), "0");
    cfg.i2c_addr = 0x27;
    cfg.wide_mode = '0';
    cfg.lcd_cols = 16;

    const char *raw_ids = NULL;
    const char *raw_nicks = NULL;
    const char *raw_thermo = NULL;
    char setlcd[SETLCD_BUF_SIZE] = { 0 };
    int req_args = 0;
    int opt;

    while ((opt = getopt(argc, argv, "d:a:f:u:b:c:p:n:l:s:h")) != -1) {
        switch (opt) {
            case 'd': snprintf(cfg.dev_num, sizeof(cfg.dev_num), "%s", optarg); req_args++; break;
            case 'a': cfg.i2c_addr = (int)strtoul(optarg, NULL, 0); req_args++; break;
            case 'f': snprintf(cfg.read_filename, sizeof(cfg.read_filename), "%s", optarg); cfg.has_file = true; req_args++; break;
            case 'u': snprintf(setlcd, sizeof(setlcd), "%s", optarg); break;
            case 'b': raw_ids = optarg; break;
            case 'c': raw_nicks = optarg; break;
            case 'p': raw_thermo = optarg; cfg.has_thermostat = true; break;
            case 'n': cfg.show_banner = atoi(optarg); break;
            case 'l': cfg.wide_mode = (char)(atoi(optarg) + '0'); break;
            case 's': cfg.lcd_cols = atoi(optarg); break;
            case 'h':
            default: print_usage(argv[IDX_LOOP]); return 0;
        }
    }

    if (req_args < 2) {
        print_usage(argv[IDX_LOOP]);
        logger_write("Error: Missing required arguments (-d / -a / -f)", true);
    }

    size_t ulen = strlen(setlcd);
    if (ulen > IDX_LOOP)   cfg.loop_mode     = setlcd[IDX_LOOP]   - '0';
    if (ulen > IDX_CLOCK)  cfg.clock_mode    = setlcd[IDX_CLOCK]  - '0';
    if (ulen > IDX_LED)    cfg.backlight     = setlcd[IDX_LED]    - '0';
    if (ulen > IDX_STRING) cfg.string_mode   = setlcd[IDX_STRING] - '0';
    if (ulen > IDX_SENSOR) cfg.sensor_source = setlcd[IDX_SENSOR] - '0';
    for (int i = 0; i < MAX_SENSORS; i++) {
        if (ulen > (size_t)(IDX_THERMO_BASE + i)) {
            cfg.thermo[i].mode_type = setlcd[IDX_THERMO_BASE + i] - '0';
        }
    }

    signal(SIGINT, handle_signal);
    signal(SIGTERM, handle_signal);

    lcd_hal_open(cfg.dev_num, cfg.i2c_addr, cfg.backlight == 1);

    if (cfg.has_file && cfg.show_banner == 1) {
        show_startup_banner(&cfg);
    }

    if (raw_ids) sensors_parse_ids(&cfg, raw_ids);
    sensors_parse_nicks(&cfg, raw_nicks);

    if (cfg.has_thermostat && raw_thermo) {
        thermostat_parse_params(&cfg, raw_thermo);
        thermostat_init_gpio(&cfg);
    }

    if (cfg.loop_mode == 1 && cfg.sensor_source == 1 && cfg.sensor_count > 0) {
        sensors_write_nick_file(&cfg);

        for (int i = 0; i < MAX_SENSORS; i++) {
            snprintf(shared_temp_text[i], SENSOR_DATA_BUF_SIZE, "Wait... ");
            shared_temp_status[i] = SENSOR_OK;
        }

        pthread_t w1_tid;
        if (pthread_create(&w1_tid, NULL, w1_worker_thread, &cfg) != 0) {
            logger_write("Error: Failed to create w1 worker thread", true);
        }

        if (cfg.wide_mode == '0' || cfg.wide_mode == '1') {
            for (int i = 0; i < cfg.sensor_count; i++) {
                uint8_t row_cmd = LCD_SETSTROKA1;
                if (cfg.clock_mode == 1 && cfg.sensor_count < 4) {
                    if (cfg.wide_mode == '0') {
                        if (i == 0) row_cmd = LCD_SETSTROKA2;
                        else if (i == 1) row_cmd = LCD_SETSTROKA3;
                        else if (i == 2) row_cmd = LCD_SETSTROKA4;
                    } else if (cfg.wide_mode == '1') {
                        row_cmd = (i == 0) ? LCD_SETSTROKA3 : LCD_SETSTROKA4;
                    }
                } else if (cfg.wide_mode == '0') {
                    if (i == 1) row_cmd = LCD_SETSTROKA2;
                    else if (i == 2) row_cmd = LCD_SETSTROKA3;
                    else if (i == 3) row_cmd = LCD_SETSTROKA4;
                }
                lcd_write_cmd(row_cmd);
                lcd_print_str(cfg.sensor_nicks[i]);
            }
        }

        while (keep_running) {
            for (int i = 0; i < cfg.sensor_count && keep_running; i++) {
                char temp_text[SENSOR_DATA_BUF_SIZE];

                pthread_mutex_lock(&data_mutex);
                snprintf(temp_text, sizeof(temp_text), "%s", shared_temp_text[i]);
                pthread_mutex_unlock(&data_mutex);

                if (cfg.wide_mode == '2' || cfg.wide_mode == '4') {
                    lcd_draw_big_temp(&cfg, temp_text, cfg.wide_mode);
                    for (int s = 0; s < TEMP_SHOW_SEC && keep_running; s++) sleep(1);
                } else if (cfg.wide_mode == '1' && cfg.clock_mode == 1) {
                    lcd_draw_big_temp(&cfg, temp_text, '2');
                    if (cfg.sensor_count > 1) {
                        wait_with_accurate_clock(&cfg, TEMP_SHOW_SEC);
                    }
                } else if (cfg.wide_mode == '1' && cfg.clock_mode == 0 && (i == 0 || i == 1)) {
                    lcd_draw_big_temp(&cfg, temp_text, (i == 0) ? '1' : '2');
                } else if (cfg.wide_mode == '0') {
                    uint8_t base_row = LCD_SETSTROKA1;
                    if (cfg.clock_mode == 1 && cfg.sensor_count < 4) {
                        if (i == 0) base_row = LCD_SETSTROKA2;
                        else if (i == 1) base_row = LCD_SETSTROKA3;
                        else if (i == 2) base_row = LCD_SETSTROKA4;
                    } else {
                        if (i == 1) base_row = LCD_SETSTROKA2;
                        else if (i == 2) base_row = LCD_SETSTROKA3;
                        else if (i == 3) base_row = LCD_SETSTROKA4;
                    }
                    lcd_write_cmd((uint8_t)(base_row + 11));
                    lcd_print_str(temp_text);
                }
            }

            int pause_sec = (cfg.wide_mode == '2' || cfg.wide_mode == '4') ? CLOCK_SHOW_SEC : TEMP_SHOW_SEC;
            wait_with_accurate_clock(&cfg, pause_sec);
        }

        pthread_join(w1_tid, NULL);
    } else if (cfg.loop_mode == 1) {
        char file_path[PATH_BUF_SIZE];
        if (cfg.sensor_source == 2) snprintf(file_path, sizeof(file_path), "%s", DIGITEMP_LOG_PATH);
        else snprintf(file_path, sizeof(file_path), "/tmp/%s", cfg.read_filename);

        while (keep_running) {
            if (cfg.clock_mode == 1) lcd_draw_clock(&cfg);
            if (cfg.string_mode == 1 || cfg.sensor_source == 2) sensors_render_text_file(&cfg, file_path);
            if (cfg.wide_mode != '0') {
                struct timeval tv;
                gettimeofday(&tv, NULL);
                long rem_us = CLOCK_TICK_HALF_SEC_US - (tv.tv_usec % CLOCK_TICK_HALF_SEC_US);
                if (rem_us < 20000) rem_us += CLOCK_TICK_HALF_SEC_US;
                usleep((useconds_t)rem_us);
            } else {
                sleep(1);
            }
        }
    } else if (cfg.has_file) {
        char file_path[PATH_BUF_SIZE];
        snprintf(file_path, sizeof(file_path), "/tmp/%s", cfg.read_filename);
        sensors_render_text_file(&cfg, file_path);
    }

    thermostat_cleanup();
    lcd_hal_close();
    return 0;
}
