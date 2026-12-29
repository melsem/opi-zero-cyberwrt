#include "lcd_hal.h"
#include "config.h"
#include "logger.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <sys/ioctl.h>

#ifdef LCD_MODE_I2C
#include <linux/i2c-dev.h>
#define LCD_DEV_PREFIX  "/dev/i2c-"
#define LCD_SENIOR_CMD  0x04
#define LCD_JUNIOR_CMD  0x00
#define LCD_SENIOR_DATA 0x05
#define LCD_JUNIOR_DATA 0x01
#else
#define LCD_DEV_PREFIX      "/dev/hd44780."
#define LCD_IOC_MAGIC       'k'
#define LCD_IOC_WRITE_CMD   _IOW(LCD_IOC_MAGIC, 1, unsigned char)
#define LCD_IOC_WRITE_DATA  _IOW(LCD_IOC_MAGIC, 2, unsigned char)
#endif

static int lcd_fd = -1;
static uint8_t led_mask = LCD_NOBACKLIGHT;

#ifdef LCD_MODE_I2C
static void i2c_write_byte_retry(uint8_t byte)
{
    int retry = 3;
    while (retry > 0) {
        usleep(50);
        if (write(lcd_fd, &byte, 1) == 1) {
            usleep(50);
            return;
        }
        retry--;
        if (retry > 0) usleep(200);
    }

    char err_buf[LOG_LINE_LEN];
    snprintf(err_buf, sizeof(err_buf), "I2C Write Error (NAK): %s (%d)", strerror(errno), errno);
    logger_write(err_buf, false);
}
#endif

void lcd_write_cmd(uint8_t cmd)
{
    if (lcd_fd < 0) return;

#ifdef LCD_MODE_I2C
    uint8_t senior = cmd & 0xF0;
    uint8_t junior = (uint8_t)((cmd << 4) & 0xF0);
    i2c_write_byte_retry(LCD_SENIOR_CMD | senior | led_mask); usleep(1);
    i2c_write_byte_retry(LCD_JUNIOR_CMD | senior | led_mask); usleep(1);
    i2c_write_byte_retry(LCD_SENIOR_CMD | junior | led_mask); usleep(1);
    i2c_write_byte_retry(LCD_JUNIOR_CMD | junior | led_mask); usleep(1);
#else
    unsigned char val = cmd;
    if (ioctl(lcd_fd, LCD_IOC_WRITE_CMD, &val) < 0) {
        char err_buf[LOG_LINE_LEN];
        snprintf(err_buf, sizeof(err_buf), "IOCTL CMD Error: %s", strerror(errno));
        logger_write(err_buf, false);
    }
#endif
}

void lcd_write_data(uint8_t data)
{
    if (lcd_fd < 0) return;

#ifdef LCD_MODE_I2C
    uint8_t senior = data & 0xF0;
    uint8_t junior = (uint8_t)((data << 4) & 0xF0);
    i2c_write_byte_retry(LCD_SENIOR_DATA | senior | led_mask); usleep(1);
    i2c_write_byte_retry(LCD_JUNIOR_DATA | senior | led_mask); usleep(1);
    i2c_write_byte_retry(LCD_SENIOR_DATA | junior | led_mask); usleep(1);
    i2c_write_byte_retry(LCD_JUNIOR_DATA | junior | led_mask); usleep(1);
#else
    unsigned char val = data;
    if (ioctl(lcd_fd, LCD_IOC_WRITE_DATA, &val) < 0) {
        char err_buf[LOG_LINE_LEN];
        snprintf(err_buf, sizeof(err_buf), "IOCTL DATA Error: %s", strerror(errno));
        logger_write(err_buf, false);
    }
#endif
}

static void lcd_load_cgram(uint8_t slot, const uint8_t pattern[8])
{
    slot &= 0x07;
    lcd_write_cmd((uint8_t)(LCD_SETCGRAMADDR | (slot << 3)));
    usleep(50);
    for (int i = 0; i < 8; i++) {
        lcd_write_data(pattern[i]);
        usleep(50);
    }
}

static void lcd_init_custom_chars(void)
{
    static const uint8_t segm[8][8] = {
        { 0x1F, 0x1F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
        { 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1F, 0x1F },
        { 0x1F, 0x1F, 0x00, 0x00, 0x00, 0x00, 0x1F, 0x1F },
        { 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1E, 0x1C },
        { 0x1C, 0x1E, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F },
        { 0x07, 0x0F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F },
        { 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x1F, 0x0F, 0x07 },
        { 0x00, 0x00, 0x00, 0x00, 0x00, 0x07, 0x07, 0x07 }
    };

    for (uint8_t i = 0; i < 8; i++) {
        lcd_load_cgram(i, segm[i]);
    }
}

int lcd_hal_open(const char *dev_num, int i2c_addr, int backlight_on)
{
    char dev_path[PATH_BUF_SIZE];
    char err_buf[LOG_LINE_LEN];

    led_mask = backlight_on ? LCD_BACKLIGHT : LCD_NOBACKLIGHT;
    snprintf(dev_path, sizeof(dev_path), "%s%s", LCD_DEV_PREFIX, dev_num);

    lcd_fd = open(dev_path, O_RDWR);
    if (lcd_fd < 0) {
        snprintf(err_buf, sizeof(err_buf), "Open LCD Dev (%s) Error: %s (%d)", dev_path, strerror(errno), errno);
        logger_write(err_buf, true);
    }

#ifdef LCD_MODE_I2C
    if (ioctl(lcd_fd, I2C_SLAVE, i2c_addr) < 0) {
        snprintf(err_buf, sizeof(err_buf), "I2C_SLAVE (0x%02X) Error: %s (%d)", i2c_addr, strerror(errno), errno);
        logger_write(err_buf, true);
    }
    usleep(5000); lcd_write_cmd(0x03);
    usleep(5000); lcd_write_cmd(LCD_RETURNHOME);
    usleep(5000); lcd_write_cmd(0x28);
    usleep(5000); lcd_write_cmd(0x2C);
    usleep(5000); lcd_write_cmd(0x0C);
    usleep(5000); lcd_write_cmd(0x06);
#else
    (void)i2c_addr;
#endif

    usleep(5000); lcd_write_cmd(LCD_RETURNHOME);
    usleep(5000); lcd_write_cmd(LCD_CLEARDISPLAY);
    usleep(5000);
    lcd_init_custom_chars();
    return 0;
}

void lcd_hal_close(void)
{
    if (lcd_fd >= 0) {
        close(lcd_fd);
        lcd_fd = -1;
    }
}

void lcd_print_str(const char *str)
{
    if (!str) return;
    while (*str) {
        lcd_write_data((uint8_t)(*str++));
    }
}

void lcd_clear(void)
{
    lcd_write_cmd(LCD_CLEARDISPLAY);
    usleep(3000);
}
