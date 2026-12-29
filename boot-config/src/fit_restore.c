#include "include/fit_engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

void restore_imag(const char *explicit_path) {
    target_info_t info;
    if (!detect_target(explicit_path, &info, 0)) {
        fprintf(stderr, "Error: target not detected.\n");
        exit(1);
    }
    if (access(info.backup_path, F_OK) != 0) {
        fprintf(stderr, "Error: backup %s not found.\n", info.backup_path);
        exit(1);
    }
    if (info.mode == TARGET_BOOT_FIT || info.mode == TARGET_SPI_MTD_FIT) {
        char *a[] = {"dumpimage", "-l", info.backup_path, NULL};
        run_argv_or_exit(a, NULL);
    } else {
        char *a[] = {"dtc", "-q", "-I", "dtb", "-O", "dtb", "-o", "/dev/null", info.backup_path, NULL};
        run_argv_or_exit(a, NULL);
    }
    if (info.mode == TARGET_BOOT_FIT || info.mode == TARGET_BOOT_RAW_DTB) {
        copy_file_or_exit(info.backup_path, info.path, NULL);
    } else {
        char *a[] = {"mtd", "write", info.backup_path, info.mtd_name, NULL};
        run_argv_or_exit(a, NULL);
    }
    sync();
    cleanup_temp_files();
    printf("Restored %s successfully!\n", info.path);
}
