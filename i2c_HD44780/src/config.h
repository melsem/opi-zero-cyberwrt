#ifndef CONFIG_H
#define CONFIG_H

#include <stdbool.h>
#include <stdint.h>

#define PATH_BUF_SIZE           256
#define CMD_BUF_SIZE            512
#define TEMPRAW_BUF_SIZE        256
#define SETLCD_BUF_SIZE         24
#define DS_ID_BUF_SIZE          20
#define SENSOR_DATA_BUF_SIZE    16
#define SENSOR_TXT_BUF_SIZE     16
#define LCD_LINE_BUF_SIZE       21
#define CLOCK_BUF_SIZE          20
#define LOG_MAX_LINES           12
#define LOG_LINE_LEN            256
#define MAX_SENSORS             4

#define LOG_FILE_PATH           "/tmp/Err_i2c_hd44780.log"
#define NICK_FILE_PATH          "/tmp/nick"
#define SD_TMP_PATH             "/tmp/sd"
#define DS_OUT_PATH             "/tmp/d_s"
#define DIGITEMP_LOG_PATH       "/tmp/dig_log"
#define GPIO_CHIP_PATH          "/dev/gpiochip0"

#define W1_POLL_INTERVAL_SEC    3
#define W1_OPEN_RETRIES         2
#define W1_RETRY_DELAY_US       300000
#define W1_CRC_RETRIES          3
#define CLOCK_TICK_HALF_SEC_US  500000
#define TEMP_SHOW_SEC 2
#define CLOCK_SHOW_SEC 6

#define LCD_CLEARDISPLAY        0x01
#define LCD_RETURNHOME          0x02
#define LCD_ENTRYMODESET        0x04
#define LCD_DISPLAYCONTROL      0x08

#define LCD_SETSTROKA1          0x80
#define LCD_SETSTROKA2          0xC0
#define LCD_SETSTROKA3          0x94
#define LCD_SETSTROKA4          0xD4
#define LCD_SETCGRAMADDR        0x40

#define LCD_BACKLIGHT           0x08
#define LCD_NOBACKLIGHT         0x00

#define LCD_PROBELPOZYTYV       0x20
#define LCD_PROBELNEGATIV       0xFF

#define LCD_CGRAM0              0
#define LCD_CGRAM1              1
#define LCD_CGRAM2              2
#define LCD_CGRAM3              3
#define LCD_CGRAM4              4
#define LCD_CGRAM5              5
#define LCD_CGRAM6              6
#define LCD_CGRAM7              7

typedef struct {
    int gpio_pin;
    int alarm_temp;
    int histe_temp;
    int invert;
    int mode_type;
    int current_state;
} thermo_channel_t;

typedef struct {
    char dev_num[16];
    int i2c_addr;
    char read_filename[128];
    bool has_file;

    int loop_mode;
    int clock_mode;
    int backlight;
    int string_mode;
    int sensor_source;

    int sensor_count;
    char sensor_ids[MAX_SENSORS][DS_ID_BUF_SIZE];
    char sensor_nicks[MAX_SENSORS][SENSOR_TXT_BUF_SIZE];
    int sensor_last_err[MAX_SENSORS];

    bool has_thermostat;
    thermo_channel_t thermo[MAX_SENSORS];

    int show_banner;
    char wide_mode;
    int lcd_cols;
} app_config_t;

#endif /* CONFIG_H */
