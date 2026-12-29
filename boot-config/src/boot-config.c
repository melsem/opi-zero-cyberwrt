#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdlib.h>
#include <ctype.h>
#include <errno.h>

#include "include/boot-config.h"
#include "include/fit_engine.h"
#include "include/overlays_set_gpio.h"
#include "include/test_dts.h"
#include "include/okay_disabled.h"
#include "include/read_boardname.h"
#include "include/err_help.h"
#include "include/dt_overlays.h"

static int match_node_pattern(const char *line, const char *pattern)
{
    const char *p = pattern;
    while (*p) {
        const char *sep = strstr(p, "\\|");
        size_t len = sep ? (size_t)(sep - p) : strlen(p);
        if (strncmp(line, p, len) == 0 && (line[len] == ' ' || line[len] == '\t' || line[len] == '{')) {
            return 1;
        }
        if (!sep) break;
        p = sep + 2;
    }
    return 0;
}

static int is_usb_otg_peripheral_active(void)
{
    FILE *fp = fopen(tmp_dts, "r");
    if (!fp) return 0;

    char line[LINE_BUF_SIZE];
    int in_otg = 0, depth = 0, in_comment = 0;
    int is_okay = 0, is_peripheral = 0;

    while (fgets(line, sizeof(line), fp)) {
        int delta = count_braces(line, &in_comment);
        const char *p = skip_ws(line);

        if (!in_otg && (match_node_pattern(p, usb_otg) || match_node_pattern(p, usb_otg_ovl))) {
            in_otg = 1;
            depth = delta;
            if (depth <= 0) in_otg = 0;
            continue;
        }

        if (in_otg) {
            if (strstr(p, "status")) {
                if (strstr(p, "\"okay\"")) is_okay = 1;
                else if (strstr(p, "\"disabled\"")) is_okay = 0;
            }
            if (strstr(p, "dr_mode")) {
                if (strstr(p, "\"peripheral\"")) is_peripheral = 1;
                else is_peripheral = 0;
            }

            depth += delta;
            if (depth <= 0) in_otg = 0;
        }
    }

    fclose(fp);
    return (is_okay && is_peripheral);
}


int main(int argc, char *argv[])
{
    FILE *fd;
    char *on_off;

    read_boardname();

    if (argc >= 2) {
        const char *cmd = *(argv + 1);
        const char *target_path = NULL;
        const char *node_name = NULL;
        int dry_run = 0;

        for (int i = 2; i < argc; i++) {
            const char *arg = *(argv + i);
            if (strcmp(arg, "--dry-run") == 0) {
                dry_run = 1;
            } else if ((strcmp(arg, "--node") == 0 || strcmp(arg, "-n") == 0) && (i + 1 < argc)) {
                node_name = *(argv + (++i));
            } else if (strncmp(arg, "--node=", 7) == 0) {
                node_name = arg + 7;
            } else if (!target_path && *arg != '-') {
                target_path = arg;
            }
        }

        if (strcasecmp(cmd, "detect") == 0) { imag_detect(target_path); return 0; }
        if (strcasecmp(cmd, "list") == 0) { imag_list(target_path); return 0; }
        if (strcasecmp(cmd, "repack") == 0 || strcasecmp(cmd, "dtb-dts") == 0) { imag_repack(target_path, node_name); return 0; }
        if (strcasecmp(cmd, "pack") == 0 || strcasecmp(cmd, "dts-dtb") == 0) { pack_imag(target_path, node_name, dry_run); return 0; }
        if (strcasecmp(cmd, "check") == 0 || strcasecmp(cmd, "test") == 0) { pack_imag(target_path, node_name, 1); return 0; }
        if (strcasecmp(cmd, "restore") == 0) { restore_imag(target_path); return 0; }
        if (strcasecmp(cmd, "save") == 0) { save_dts(); return 0; }
    }

    if ((fd = fopen(tmp_dts, "r")) == NULL) {
        if (argc >= 2 && (strcasecmp(*(argv + 1), "-h") == 0 || 
                          strcasecmp(*(argv + 1), "--help") == 0 ||
                          strcasecmp(*(argv + 1), "-?") == 0)) {
            mini_help(HELP, argv);
        }
        imag_repack(NULL, NULL);
    } else {
        fclose(fd);
    }

    if ((argc == 3) && (strcasecmp(*(argv + 1 + ofset), "overlays") == 0)) {
        dt_overlays(OVERLAYS, argv);
        return 0;
    } else if ((argc == 3) && (
        (strcasecmp(*(argv + 1 + ofset), "erase") == 0) ||
        (strcasecmp(*(argv + 1 + ofset), "del") == 0) ||
        (strcasecmp(*(argv + 1 + ofset), "delete") == 0))) {
        dt_overlays(OVERLAYS_ERASE, argv);
        return 0;
    }

    if (argc != 3) {
        if (argc == 1) err_help(ERROR_ON_OFF, argv);
        else if ((strcasecmp(*(argv + 1 + ofset), "-h") == 0) || (argc == 2)) mini_help(HELP, argv);
        else if ((strcasecmp(*(argv + 1 + ofset), "-g") == 0) && (argc == 4)) ofset = 1;
        else err_help(ERROR_ON_OFF, argv);
    } else if (strcasecmp(*(argv + 1 + ofset), "-g") == 0) {
        err_help(NUM_GPIO, argv);
    }

    const char *mod = *(argv + 1 + ofset);
    const char *val = *(argv + 2 + ofset);

    if ((strcasecmp(mod, "w1pin") == 0) || (strcasecmp(mod, "w1") == 0))
        set_gpio((char *)mod, argc, argv);
    else if ((strcasecmp(mod, "sda_i2c4") == 0) || (strcasecmp(mod, "scl_i2c4") == 0) ||
             (strcasecmp(mod, "sda-i2c4") == 0) || (strcasecmp(mod, "scl-i2c4") == 0))
        set_gpio((char *)mod, argc, argv);
    else if ((strcasecmp(mod, "gpios_pps") == 0) || (strcasecmp(mod, "gpios-pps") == 0) ||
             (strcasecmp(mod, "echo_pps") == 0) || (strcasecmp(mod, "echo-pps") == 0))
        set_gpio((char *)mod, argc, argv);

    if ((argc >= 4) || (strcasecmp(mod, "-g") == 0)) err_help(MODULE, argv);

    if ((strcasecmp(val, "disabled") == 0) || (strcasecmp(val, "off") == 0))
        on_off = OFF_STATUS;
    else if ((strcasecmp(val, "okay") == 0) || (strcasecmp(val, "on") == 0))
        on_off = ON_STATUS;
    else
        err_help(ERROR_ON_OFF, argv);

    if (strcasecmp(mod, "usb0") == 0) {
        if ((strcasecmp(val, "okay") == 0 || strcasecmp(val, "on") == 0) && is_usb_otg_peripheral_active()) {
            fprintf(stderr, "Warning: cannot enable usb0 while usb_otg is active in 'peripheral' (g_ether) mode.\n");
            return 0;
        }
        okay_disabled(ehci0, on_off); okay_disabled(ohci0, on_off);
    }
    else if (strcasecmp(mod, "usb1") == 0) { okay_disabled(ehci1, on_off); okay_disabled(ohci1, on_off); }
    else if (strcasecmp(mod, "usb2") == 0) { okay_disabled(ehci2, on_off); okay_disabled(ohci2, on_off); }
    else if (strcasecmp(mod, "usb3") == 0) { okay_disabled(ehci3, on_off); okay_disabled(ohci3, on_off); }
    else if ((strcasecmp(mod, "usb_otg") == 0) || (strcasecmp(mod, "otg") == 0) ||
             (strcasecmp(mod, "usb_host") == 0) || (strcasecmp(mod, "host") == 0) ||
             (strcasecmp(mod, "usb_peripheral") == 0) || (strcasecmp(mod, "peripheral") == 0)) {
        okay_disabled(usb_otg, on_off);
        if ((strcasecmp(mod, "usb_otg") == 0) || (strcasecmp(mod, "otg") == 0))
            okay_disabled(usb_otg, otg_tipe);
        else if ((strcasecmp(mod, "usb_host") == 0) || (strcasecmp(mod, "host") == 0))
            okay_disabled(usb_otg, host_tipe);
        else
            okay_disabled(usb_otg, peripheral_tipe);
    }
    else if ((strcasecmp(mod, "audcodec") == 0) || (strcasecmp(mod, "codec") == 0) || (strcasecmp(mod, "audio") == 0))
        okay_disabled(codec, on_off);
    else if (strcasecmp(mod, "uart0") == 0) {
        okay_disabled(uart0, on_off);
        if ((strcasecmp(val, "okay") == 0) || (strcasecmp(val, "on") == 0)) okay_disabled(pwm, OFF_STATUS);
    } else if (strcasecmp(mod, "pwm") == 0) {
        okay_disabled(pwm, on_off);
        if ((strcasecmp(val, "okay") == 0) || (strcasecmp(val, "on") == 0)) okay_disabled(uart0, OFF_STATUS);
    }
    else if (strcasecmp(mod, "uart1") == 0) okay_disabled(uart1, on_off);
    else if (strcasecmp(mod, "uart2") == 0) okay_disabled(uart2, on_off);
    else if (strcasecmp(mod, "spi0") == 0) okay_disabled(spi0, on_off);
    else if (strcasecmp(mod, "spi1") == 0) okay_disabled(spi1, on_off);
    else if (strcasecmp(mod, "ethernet0") == 0) okay_disabled(ethernet0, on_off);
    else if (strcasecmp(mod, "i2s0") == 0) okay_disabled(i2s0, on_off);
    else if (strcasecmp(mod, "i2s1") == 0) okay_disabled(i2s1, on_off);
    else if (strcasecmp(mod, "camera") == 0) okay_disabled(camera, on_off);
    else if (strcasecmp(mod, "ir") == 0) okay_disabled(ir, on_off);
    else if (strcasecmp(mod, "i2c0") == 0) okay_disabled(i2c0, on_off);
    else if (strcasecmp(mod, "i2c1") == 0) okay_disabled(i2c1, on_off);
    else if (strcasecmp(mod, "i2c2") == 0) okay_disabled(i2c2, on_off);
    else if (strcasecmp(mod, "ehci0") == 0) {
        if ((strcasecmp(val, "okay") == 0 || strcasecmp(val, "on") == 0) && is_usb_otg_peripheral_active()) {
            fprintf(stderr, "Warning: cannot enable ehci0 while usb_otg is active in 'peripheral' (g_ether) mode.\n");
            return 0;
        }
        okay_disabled(ehci0, on_off);
    }
    else if (strcasecmp(mod, "ohci0") == 0) {
        if ((strcasecmp(val, "okay") == 0 || strcasecmp(val, "on") == 0) && is_usb_otg_peripheral_active()) {
            fprintf(stderr, "Warning: cannot enable ohci0 while usb_otg is active in 'peripheral' (g_ether) mode.\n");
            return 0;
        }
        okay_disabled(ohci0, on_off);
    }
    else if (strcasecmp(mod, "ehci1") == 0) okay_disabled(ehci1, on_off);
    else if (strcasecmp(mod, "ohci1") == 0) okay_disabled(ohci1, on_off);
    else if (strcasecmp(mod, "ehci2") == 0) okay_disabled(ehci2, on_off);
    else if (strcasecmp(mod, "ohci2") == 0) okay_disabled(ohci2, on_off);
    else if (strcasecmp(mod, "ehci3") == 0) okay_disabled(ehci3, on_off);
    else if (strcasecmp(mod, "ohci3") == 0) okay_disabled(ohci3, on_off);
    else if (strcasecmp(mod, "mmc0") == 0) okay_disabled(mmc0, on_off);
    else if ((strcasecmp(mod, "wifi") == 0) || (strcasecmp(mod, "mmc1") == 0)) okay_disabled(mmc1, on_off);
    else if (strcasecmp(mod, "mmc2") == 0) okay_disabled(mmc2, on_off);
    else if (strcasecmp(mod, "spdif") == 0) {
        okay_disabled(spdif, on_off);
        if ((strcasecmp(val, "okay") == 0) || (strcasecmp(val, "on") == 0)) okay_disabled(status_led, OFF_STATUS);
    } else if ((strcasecmp(mod, "pwr_led") == 0) || (strcasecmp(mod, "green-led") == 0)) {
        okay_disabled(pwr_led, on_off);
    } else if ((strcasecmp(mod, "status_led") == 0) || (strcasecmp(mod, "red-led") == 0)) {
        okay_disabled(status_led, on_off);
        if ((strcasecmp(val, "okay") == 0) || (strcasecmp(val, "on") == 0)) okay_disabled(spdif, OFF_STATUS);
    }
    else if ((strcasecmp(mod, "w1") == 0) || (strcasecmp(mod, "w1pin") == 0)) okay_disabled(w1, on_off);
    else if ((strcasecmp(mod, "pps") == 0) || (strcasecmp(mod, "ppspin") == 0)) okay_disabled(pps, on_off);
    else if ((strcasecmp(mod, "gpio_keys_user") == 0) || (strcasecmp(mod, "gpio_keys") == 0) ||
             (strcasecmp(mod, "keys") == 0) || (strcasecmp(mod, "keys_user") == 0))
        okay_disabled(gpio_keys_user, on_off);
    else if ((strcasecmp(mod, "rotary") == 0) || (strcasecmp(mod, "rotary_button") == 0) ||
             (strcasecmp(mod, "rotary_axis") == 0)) {
        if ((strcasecmp(mod, "rotary") == 0) || (strcasecmp(mod, "rotary_button") == 0))
            okay_disabled(rotary_button, on_off);
        if ((strcasecmp(mod, "rotary") == 0) || (strcasecmp(mod, "rotary_axis") == 0))
            okay_disabled(rotary_axis, on_off);
    } else if (strcasecmp(mod, "i2c4") == 0) {
        okay_disabled(i2c4, on_off);
    } else {
        okay_disabled((char *)mod, on_off);
    }

    /* Changes saved in /tmp/t-dts. Run 'boot-config pack' (or 'dts-dtb') to flash. */
    return 0;
}
