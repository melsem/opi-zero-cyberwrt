#include "logger.h"
#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

void logger_write(const char *msg, bool fatal)
{
    time_t now = time(NULL);
    char time_str[32];
    struct tm *tm_info = localtime(&now);

    if (tm_info) {
        strftime(time_str, sizeof(time_str), "%Y-%m-%d %H:%M:%S", tm_info);
    } else {
        snprintf(time_str, sizeof(time_str), "unknown-time");
    }

    char lines[LOG_MAX_LINES][LOG_LINE_LEN];
    int count = 0;

    FILE *f = fopen(LOG_FILE_PATH, "r");
    if (f != NULL) {
        char buf[LOG_LINE_LEN];
        while (fgets(buf, sizeof(buf), f)) {
            size_t len = strlen(buf);
            while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) {
                buf[--len] = '\0';
            }
            if (len == 0) continue;

            if (count < LOG_MAX_LINES) {
                snprintf(lines[count], LOG_LINE_LEN, "%s", buf);
                count++;
            } else {
                for (int i = 1; i < LOG_MAX_LINES; i++) {
                    memcpy(lines[i - 1], lines[i], LOG_LINE_LEN);
                }
                snprintf(lines[LOG_MAX_LINES - 1], LOG_LINE_LEN, "%s", buf);
            }
        }
        fclose(f);
    }

    char new_entry[LOG_LINE_LEN];
    snprintf(new_entry, sizeof(new_entry), "[%s] %s", time_str, msg);

    if (count < LOG_MAX_LINES) {
        snprintf(lines[count], LOG_LINE_LEN, "%s", new_entry);
        count++;
    } else {
        for (int i = 1; i < LOG_MAX_LINES; i++) {
            memcpy(lines[i - 1], lines[i], LOG_LINE_LEN);
        }
        snprintf(lines[LOG_MAX_LINES - 1], LOG_LINE_LEN, "%s", new_entry);
    }

    f = fopen(LOG_FILE_PATH, "w");
    if (f != NULL) {
        for (int i = 0; i < count; i++) {
            fprintf(f, "%s\n", lines[i]);
        }
        fclose(f);
    }

    if (fatal) {
        fprintf(stderr, "FATAL: %s\n", msg);
        int ret = system("killall digitemp_dem 2>/dev/null");
        (void)ret;
        exit(EXIT_FAILURE);
    }
}
