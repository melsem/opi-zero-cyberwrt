#ifndef LCD_FONT_H
#define LCD_FONT_H

#include "config.h"

void lcd_font_reset_cache(void);
void lcd_draw_clock(const app_config_t *cfg);
void lcd_draw_big_temp(const app_config_t *cfg, const char *temp_str, char active_wide_mode);

#endif /* LCD_FONT_H */
