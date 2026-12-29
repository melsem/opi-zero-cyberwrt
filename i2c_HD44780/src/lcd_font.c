#include "lcd_font.h"
#include "lcd_hal.h"

#include <stdio.h>
#include <string.h>
#include <time.h>
#include <sys/time.h>

static char clock_cache[CLOCK_BUF_SIZE];
static int last_screen_id = 0; /* 1 = clock, 2 = temp */

void lcd_font_reset_cache(void)
{
    memset(clock_cache, 0, sizeof(clock_cache));
}

static void draw_col_blank(int pos, char mode)
{
    if (mode == '1') {
        lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + pos)); lcd_write_data(LCD_PROBELPOZYTYV);
        lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + pos)); lcd_write_data(LCD_PROBELPOZYTYV);
    } else if (mode == '2') {
        lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + pos)); lcd_write_data(LCD_PROBELPOZYTYV);
        lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + pos)); lcd_write_data(LCD_PROBELPOZYTYV);
    } else if (mode == '3' || mode == '4') {
        lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + pos)); lcd_write_data(LCD_PROBELPOZYTYV);
        lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + pos)); lcd_write_data(LCD_PROBELPOZYTYV);
        lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + pos)); lcd_write_data(LCD_PROBELPOZYTYV);
        lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + pos)); lcd_write_data(LCD_PROBELPOZYTYV);
    }
}

static void write_3(uint8_t a, uint8_t b, uint8_t c)
{
    lcd_write_data(a);
    lcd_write_data(b);
    lcd_write_data(c);
}

static void draw_glyph(char ch, int *pos, char mode, int lcd_cols)
{
    int p = *pos;
    uint8_t r1 = (mode == '2') ? LCD_SETSTROKA3 : LCD_SETSTROKA1;
    uint8_t r2 = (mode == '2') ? LCD_SETSTROKA4 : LCD_SETSTROKA2;
    bool is_4row = (mode == '3' || mode == '4');

    if (ch == ' ') {
        draw_col_blank(p, mode);
        return;
    }

    if (ch == '.') {
        if (!is_4row) {
            lcd_write_cmd((uint8_t)(r1 + p)); lcd_write_data(LCD_PROBELPOZYTYV);
            lcd_write_cmd((uint8_t)(r2 + p)); lcd_write_data(LCD_CGRAM7);
        } else {
            lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + p)); lcd_write_data(LCD_PROBELPOZYTYV);
            lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + p)); lcd_write_data(LCD_PROBELPOZYTYV);
            lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + p)); lcd_write_data(LCD_PROBELPOZYTYV);
            lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + p)); lcd_write_data(LCD_CGRAM7);
        }
        return;
    }

    if (ch == ':') {
        struct timeval tv;
        gettimeofday(&tv, NULL);
        if (lcd_cols == 16) { p -= 1; *pos = p; }

        if (tv.tv_usec < CLOCK_TICK_HALF_SEC_US) {
            if (!is_4row) {
                lcd_write_cmd((uint8_t)(r1 + p)); lcd_write_data(LCD_CGRAM7);
                lcd_write_cmd((uint8_t)(r2 + p)); lcd_write_data(LCD_CGRAM7);
            } else {
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + p)); lcd_write_data(LCD_PROBELPOZYTYV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + p)); lcd_write_data(LCD_CGRAM7);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + p)); lcd_write_data(LCD_CGRAM7);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + p)); lcd_write_data(LCD_PROBELPOZYTYV);
            }
        } else {
            draw_col_blank(p, mode);
        }
        return;
    }

    if (ch == '-') {
        if (!is_4row) {
            lcd_write_cmd((uint8_t)(r1 + p)); lcd_write_data(LCD_CGRAM1);
            lcd_write_cmd((uint8_t)(r2 + p)); lcd_write_data(LCD_PROBELPOZYTYV);
        } else {
            lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + p)); lcd_write_data(LCD_PROBELPOZYTYV);
            lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + p)); lcd_write_data(LCD_CGRAM1);
            lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + p)); lcd_write_data(LCD_PROBELPOZYTYV);
            lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + p)); lcd_write_data(LCD_PROBELPOZYTYV);
        }
        return;
    }

    if (ch == 'C') {
        if (!is_4row) {
            lcd_write_cmd((uint8_t)(r1 + p));
            lcd_write_data(0x4F); lcd_write_data(LCD_PROBELPOZYTYV);
            write_3(LCD_CGRAM5, LCD_CGRAM0, LCD_CGRAM0);
            lcd_write_cmd((uint8_t)(r2 + p));
            lcd_write_data(LCD_PROBELPOZYTYV); lcd_write_data(LCD_PROBELPOZYTYV);
            write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_CGRAM1);
        } else {
            lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + p));
            lcd_write_data(0x4F); lcd_write_data(LCD_PROBELPOZYTYV);
            write_3(LCD_CGRAM5, LCD_CGRAM0, LCD_CGRAM4);
            lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + p));
            lcd_write_data(LCD_PROBELPOZYTYV); lcd_write_data(LCD_PROBELPOZYTYV);
            write_3(LCD_PROBELNEGATIV, LCD_PROBELPOZYTYV, LCD_PROBELPOZYTYV);
            lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + p));
            lcd_write_data(LCD_PROBELPOZYTYV); lcd_write_data(LCD_PROBELPOZYTYV);
            write_3(LCD_PROBELNEGATIV, LCD_PROBELPOZYTYV, LCD_PROBELPOZYTYV);
            lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + p));
            lcd_write_data(LCD_PROBELPOZYTYV); lcd_write_data(LCD_PROBELPOZYTYV);
            write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_CGRAM3);
        }
        return;
    }
    if (!is_4row) {
        lcd_write_cmd((uint8_t)(r1 + p));
        switch (ch) {
            case '0': write_3(LCD_CGRAM5, LCD_CGRAM0, LCD_CGRAM4); break;
            case '1': write_3(LCD_CGRAM0, LCD_CGRAM4, LCD_PROBELPOZYTYV); break;
            case '2': write_3(LCD_CGRAM2, LCD_CGRAM2, LCD_CGRAM4); break;
            case '3': write_3(LCD_CGRAM2, LCD_CGRAM2, LCD_CGRAM4); break;
            case '4': write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_PROBELNEGATIV); break;
            case '5': write_3(LCD_CGRAM5, LCD_CGRAM2, LCD_CGRAM2); break;
            case '6': write_3(LCD_CGRAM5, LCD_CGRAM2, LCD_CGRAM2); break;
            case '7': write_3(LCD_CGRAM0, LCD_CGRAM0, LCD_CGRAM4); break;
            case '8': write_3(LCD_CGRAM5, LCD_CGRAM2, LCD_CGRAM4); break;
            case '9': write_3(LCD_CGRAM5, LCD_CGRAM2, LCD_CGRAM4); break;
            default: break;
        }
        lcd_write_cmd((uint8_t)(r2 + p));
        switch (ch) {
            case '0': write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_CGRAM3); break;
            case '1': write_3(LCD_CGRAM1, LCD_PROBELNEGATIV, LCD_CGRAM1); break;
            case '2': write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_CGRAM1); break;
            case '3': write_3(LCD_CGRAM1, LCD_CGRAM1, LCD_CGRAM3); break;
            case '4': write_3(LCD_PROBELPOZYTYV, LCD_PROBELPOZYTYV, LCD_PROBELNEGATIV); break;
            case '5': write_3(LCD_CGRAM1, LCD_CGRAM1, LCD_CGRAM3); break;
            case '6': write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_CGRAM3); break;
            case '7': write_3(LCD_PROBELPOZYTYV, LCD_CGRAM5, LCD_PROBELPOZYTYV); break;
            case '8': write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_CGRAM3); break;
            case '9': write_3(LCD_CGRAM1, LCD_CGRAM1, LCD_CGRAM3); break;
            default: break;
        }
    } else {
        switch (ch) {
            case '0':
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + p)); write_3(LCD_CGRAM5, LCD_CGRAM0, LCD_CGRAM4);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + p)); write_3(LCD_PROBELNEGATIV, LCD_PROBELPOZYTYV, LCD_PROBELNEGATIV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + p)); write_3(LCD_PROBELNEGATIV, LCD_PROBELPOZYTYV, LCD_PROBELNEGATIV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + p)); write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_CGRAM3);
                break;
            case '1':
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + p)); write_3(LCD_CGRAM0, LCD_CGRAM4, LCD_PROBELPOZYTYV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + p)); write_3(LCD_PROBELPOZYTYV, LCD_PROBELNEGATIV, LCD_PROBELPOZYTYV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + p)); write_3(LCD_PROBELPOZYTYV, LCD_PROBELNEGATIV, LCD_PROBELPOZYTYV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + p)); write_3(LCD_CGRAM1, LCD_PROBELNEGATIV, LCD_CGRAM1);
                break;
            case '2':
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + p)); write_3(LCD_CGRAM5, LCD_CGRAM0, LCD_CGRAM4);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + p)); write_3(LCD_PROBELPOZYTYV, LCD_CGRAM1, LCD_CGRAM3);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + p)); write_3(LCD_CGRAM5, LCD_PROBELPOZYTYV, LCD_PROBELPOZYTYV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + p)); write_3(LCD_PROBELNEGATIV, LCD_CGRAM1, LCD_CGRAM1);
                break;
            case '3':
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + p)); write_3(LCD_CGRAM5, LCD_CGRAM0, LCD_CGRAM4);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + p)); write_3(LCD_PROBELPOZYTYV, LCD_CGRAM1, LCD_CGRAM3);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + p)); write_3(LCD_PROBELPOZYTYV, LCD_PROBELPOZYTYV, LCD_CGRAM4);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + p)); write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_CGRAM3);
                break;
            case '4':
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + p)); write_3(LCD_PROBELNEGATIV, LCD_PROBELPOZYTYV, LCD_PROBELNEGATIV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + p)); write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_PROBELNEGATIV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + p)); write_3(LCD_PROBELPOZYTYV, LCD_PROBELPOZYTYV, LCD_PROBELNEGATIV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + p)); write_3(LCD_PROBELPOZYTYV, LCD_PROBELPOZYTYV, LCD_PROBELNEGATIV);
                break;
            case '5':
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + p)); write_3(LCD_PROBELNEGATIV, LCD_CGRAM0, LCD_CGRAM0);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + p)); write_3(LCD_PROBELNEGATIV, LCD_CGRAM1, LCD_CGRAM1);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + p)); write_3(LCD_PROBELPOZYTYV, LCD_PROBELPOZYTYV, LCD_PROBELNEGATIV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + p)); write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_CGRAM3);
                break;
            case '6':
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + p)); write_3(LCD_CGRAM5, LCD_CGRAM0, LCD_CGRAM4);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + p)); write_3(LCD_PROBELNEGATIV, LCD_PROBELPOZYTYV, LCD_PROBELPOZYTYV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + p)); write_3(LCD_PROBELNEGATIV, LCD_CGRAM0, LCD_CGRAM4);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + p)); write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_CGRAM3);
                break;
            case '7':
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + p)); write_3(LCD_PROBELNEGATIV, LCD_CGRAM0, LCD_PROBELNEGATIV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + p)); write_3(LCD_PROBELPOZYTYV, LCD_PROBELPOZYTYV, LCD_PROBELNEGATIV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + p)); write_3(LCD_PROBELPOZYTYV, LCD_PROBELPOZYTYV, LCD_PROBELNEGATIV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + p)); write_3(LCD_PROBELPOZYTYV, LCD_PROBELPOZYTYV, LCD_PROBELNEGATIV);
                break;
            case '8':
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + p)); write_3(LCD_CGRAM5, LCD_CGRAM0, LCD_CGRAM4);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + p)); write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_CGRAM3);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + p)); write_3(LCD_CGRAM5, LCD_PROBELPOZYTYV, LCD_CGRAM4);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + p)); write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_CGRAM3);
                break;
            case '9':
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA1 + p)); write_3(LCD_CGRAM5, LCD_CGRAM0, LCD_CGRAM4);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA2 + p)); write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_PROBELNEGATIV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA3 + p)); write_3(LCD_PROBELPOZYTYV, LCD_PROBELPOZYTYV, LCD_PROBELNEGATIV);
                lcd_write_cmd((uint8_t)(LCD_SETSTROKA4 + p)); write_3(LCD_CGRAM6, LCD_CGRAM1, LCD_CGRAM3);
                break;
            default: break;
        }
    }
}

void lcd_draw_clock(const app_config_t *cfg)
{
    static const char *months[] = {
        "Jan", "Feb", "Mar", "Apr", "May", "Jun",
        "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"
    };

    time_t secs = time(NULL);
    struct tm *local = localtime(&secs);
    if (!local) return;

    char strclock[CLOCK_BUF_SIZE];
    snprintf(strclock, sizeof(strclock), "%02d %s  %02d:%02d:%02d",
             local->tm_mday, months[local->tm_mon % 12],
             local->tm_hour, local->tm_min, local->tm_sec);

    if (cfg->wide_mode == '0') {
        lcd_write_cmd(LCD_SETSTROKA1);
        lcd_print_str(strclock);
        return;
    }

    if ((cfg->wide_mode == '2' || cfg->wide_mode == '4') && last_screen_id != 1) {
        lcd_clear();
        lcd_font_reset_cache();
        last_screen_id = 1;
    }

    int pos = (cfg->lcd_cols == 20) ? 1 : 0;
    for (int i = 8; i < 13; i++) {
        char ch = strclock[i];
        int width = (ch >= '0' && ch <= '9') ? 3 : 1;

        if (clock_cache[i] != ch || ch == ':') {
            draw_glyph(ch, &pos, cfg->wide_mode, cfg->lcd_cols);
            clock_cache[i] = ch;
        }
        pos += width;
        draw_col_blank(pos, cfg->wide_mode);
        pos += 1;
    }

    if (cfg->lcd_cols == 20) {
        draw_col_blank(0, cfg->wide_mode);
    }
}

void lcd_draw_big_temp(const app_config_t *cfg, const char *temp_str, char active_wide_mode)
{
    if ((active_wide_mode == '2' || active_wide_mode == '4') && last_screen_id != 2) {
        lcd_clear();
        lcd_font_reset_cache();
        last_screen_id = 2;
    }

    int pos = 0;
    if (strlen(temp_str) < 4) {
        draw_col_blank(pos, active_wide_mode);
        pos += 1;
    }

    for (size_t i = 0; temp_str[i] != '\0'; i++) {
        char ch = temp_str[i];
        if (ch == ' ') continue;

        if (ch == '.') {
            pos -= 1;
            draw_glyph(ch, &pos, active_wide_mode, cfg->lcd_cols);
        } else {
            draw_glyph(ch, &pos, active_wide_mode, cfg->lcd_cols);
        }

        int width = (ch >= '0' && ch <= '9') ? 3 : 1;
        if (ch != 'C') {
            pos += width;
            draw_col_blank(pos, active_wide_mode);
            pos += 1;
        }
    }
}
