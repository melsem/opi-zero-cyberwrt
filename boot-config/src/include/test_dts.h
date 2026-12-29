#ifndef TEST_DTS_H
#define TEST_DTS_H

#include "fit_engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

void test_dts(int file_dts, int exi_dts) {
    (void)file_dts;

    if (exi_dts == DTB_TO_DTS) {
        imag_repack(NULL, NULL);
        if (access(TMP_DTS, F_OK) != 0) {
            printf("   Error: Missing file: %s !!\n   DTB is not converted..\n   EXIT!!\n", TMP_DTS);
            exit(EXIT_FAILURE);
        }
        printf("   %s file converted.. OK\n", TMP_DTS);
        exit(EXIT_SUCCESS);
    }

    if (exi_dts == CONV) {
        pack_imag(NULL, NULL, 0);
        printf("   Writing updated DTB/FIT to flash drive. - OK.\n");
        exit(EXIT_SUCCESS);
    }

    if (exi_dts == OVERLAYS) {
        if (access(TMP_DTS, F_OK) != 0) {
            imag_repack(NULL, NULL);
        } else {
            pack_imag(NULL, NULL, 0);
        }
    }
}

#endif /* TEST_DTS_H */
