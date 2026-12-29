#ifndef LCD_HAL_H
#define LCD_HAL_H

#include <stdint.h>

int lcd_hal_open(const char *dev_num, int i2c_addr, int backlight_on);
void lcd_hal_close(void);
void lcd_write_cmd(uint8_t cmd);
void lcd_write_data(uint8_t data);
void lcd_print_str(const char *str);
void lcd_clear(void);

#endif /* LCD_HAL_H */
