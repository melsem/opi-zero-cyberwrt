#ifndef FIT_ENGINE_H
#define FIT_ENGINE_H

#include <stddef.h>
#include <stdint.h>
#include <limits.h>

/* Buffer & Array Sizes */
#define LINE_BUF_SIZE       4096
#define NODE_NAME_MAX       256
#define MTD_NAME_MAX        64
#define MAX_FDT_ENTRIES     64
#define MAX_MTD_PARTS       32
#define FDT_HDR_SIZE        8
#define PIPE_FDS_COUNT      2
#define IDX_STR_SIZE        16

/* Array & Byte Indices */
#define IDX_FIRST           0
#define IDX_SECOND          1
#define IDX_THIRD           2
#define IDX_FOURTH          3
#define PIPE_READ_END       0
#define PIPE_WRITE_END      1
#define ARGV_PROG_IDX       0
#define FDT_MAGIC_OFFSET    0
#define FDT_SIZE_OFFSET     4

/* Paths & Constants */
#define DEFAULT_UIMAGE      "/boot/uImage"
#define BOOT_DEV            "/dev/mmcblk0p1"
#define BOOT_DIR            "/boot"
#define TMP_DTS             "/tmp/t-dts"
#define SYMBOLS_DTS         "/tmp/symbols.dts"
#define ERR_DTS             "/tmp/err-dts"
#define NODE_META_FILE      "/tmp/fdt_node_name"
#define BASE_DTB            "/tmp/base.dtb"
#define NEW_DTB             "/tmp/new.dtb"
#define FIT_DTS             "/tmp/fit.dts"
#define FIT_NEW_DTS         "/tmp/fit_new.dts"
#define UIMAGE_NEW          "/tmp/uImage_new"
#define TMP_PROBE_FILE      "/tmp/fit_edit_probe.bin"
#define MTD_DTB_ORIG        "/tmp/mtd_dtb.orig"
#define MTD_FIT_ORIG        "/tmp/mtd_fit.orig"
#define FDT_MAGIC           0xd00dfeedU

typedef enum {
    TARGET_BOOT_FIT = 1,
    TARGET_BOOT_RAW_DTB,
    TARGET_SPI_MTD_DTB,
    TARGET_SPI_MTD_FIT
} target_mode_t;

typedef struct {
    target_mode_t mode;
    char path[PATH_MAX];
    char backup_path[PATH_MAX];
    char mtd_name[MTD_NAME_MAX];
    uint32_t mtd_size;
    uint32_t mtd_erasesize;
    uint32_t fdt_totalsize;
} target_info_t;

int detect_target(const char *explicit_path, target_info_t *info, int verbose);
const char *target_mode_str(target_mode_t mode);
void imag_detect(const char *explicit_path);
void ensure_boot_mounted(const char *uimage_path, int verbose);
void cleanup_temp_files(void);
int copy_file(const char *src, const char *dst);
void copy_file_or_exit(const char *src, const char *dst, void (*on_error)(void));
int run_argv(char *const argv[]);
void run_argv_or_exit(char *const argv[], void (*on_error)(void));
const char *skip_ws(const char *s);
int count_braces(const char *line, int *in_block_comment);
int is_closing_brace_line(const char *line);
void imag_list(const char *explicit_path);
void imag_repack(const char *explicit_path, const char *node_name);
// void imag_save(void);
void pack_imag(const char *explicit_path, const char *node_name, int dry_run);
void restore_imag(const char *explicit_path);
void save_dts(void);

#endif /* FIT_ENGINE_H */
