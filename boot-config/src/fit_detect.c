#include "include/fit_engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/wait.h>

typedef struct {
    int mtd_num;
    uint32_t size;
    uint32_t erasesize;
    char name[MTD_NAME_MAX];
} mtd_part_t;

static uint32_t read_be32(const uint8_t *b) {
    return ((uint32_t)(*(b + IDX_FIRST))  << 24) |
           ((uint32_t)(*(b + IDX_SECOND)) << 16) |
           ((uint32_t)(*(b + IDX_THIRD))  << 8)  |
           ((uint32_t)(*(b + IDX_FOURTH)));
}

static int read_fdt_header(const char *path, uint32_t max_allowed, uint32_t *out_totalsize) {
    FILE *fp = fopen(path, "rb");
    if (!fp) return 0;
    uint8_t hdr[FDT_HDR_SIZE];
    size_t n = fread(hdr, 1, sizeof(hdr), fp);
    fclose(fp);
    if (n < sizeof(hdr)) return 0;
    uint32_t magic = read_be32(hdr + FDT_MAGIC_OFFSET);
    uint32_t totalsize = read_be32(hdr + FDT_SIZE_OFFSET);
    if (magic != FDT_MAGIC || totalsize < 40 || (max_allowed > 0 && totalsize > max_allowed)) return 0;
    if (out_totalsize) *out_totalsize = totalsize;
    return 1;
}

static int dump_exact_bytes(const char *src_dev, const char *dst_file, uint32_t totalsize) {
    FILE *in = fopen(src_dev, "rb");
    if (!in) return -1;
    FILE *out = fopen(dst_file, "wb");
    if (!out) { fclose(in); return -1; }
    uint8_t buf[LINE_BUF_SIZE];
    uint32_t rem = totalsize;
    while (rem > 0) {
        size_t chunk = (rem > sizeof(buf)) ? sizeof(buf) : (size_t)rem;
        size_t n = fread(buf, 1, chunk, in);
        if (n == 0 || fwrite(buf, 1, n, out) != n) { fclose(in); fclose(out); return -1; }
        rem -= (uint32_t)n;
    }
    fclose(in); fclose(out);
    return 0;
}

static int is_fit_with_fdt(const char *path, uint32_t totalsize, int is_mtd_dev) {
    const char *check_path = path;
    if (is_mtd_dev) {
        if (dump_exact_bytes(path, TMP_PROBE_FILE, totalsize) != 0) return 0;
        check_path = TMP_PROBE_FILE;
    }
    int pipefd[PIPE_FDS_COUNT];
    if (pipe(pipefd) != 0) { if (is_mtd_dev) unlink(TMP_PROBE_FILE); return 0; }
    fflush(stdout); fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) {
        close(*(pipefd + PIPE_READ_END)); close(*(pipefd + PIPE_WRITE_END));
        if (is_mtd_dev) unlink(TMP_PROBE_FILE);
        return 0;
    }
    if (pid == 0) {
        close(*(pipefd + PIPE_READ_END));
        dup2(*(pipefd + PIPE_WRITE_END), STDOUT_FILENO);
        int devnull = open("/dev/null", O_WRONLY);
        if (devnull >= 0) { dup2(devnull, STDERR_FILENO); close(devnull); }
        close(*(pipefd + PIPE_WRITE_END));
        execlp("dumpimage", "dumpimage", "-l", check_path, (char *)NULL);
        _exit(127);
    }
    close(*(pipefd + PIPE_WRITE_END));
    FILE *fp = fdopen(*(pipefd + PIPE_READ_END), "r");
    int has_fdt = 0;
    if (fp) {
        char line[LINE_BUF_SIZE];
        while (fgets(line, sizeof(line), fp)) {
            int idx; char name_buf[NODE_NAME_MAX];
            if (sscanf(skip_ws(line), "Image %d (%255[^)])", &idx, name_buf) == 2 && strncmp(name_buf, "fdt", 3) == 0) {
                has_fdt = 1; break;
            }
        }
        fclose(fp);
    } else {
        close(*(pipefd + PIPE_READ_END));
    }
    int status = 0; waitpid(pid, &status, 0);
    if (is_mtd_dev) unlink(TMP_PROBE_FILE);
    return (WIFEXITED(status) && WEXITSTATUS(status) == 0 && has_fdt);
}

static int parse_proc_mtd(mtd_part_t *parts, int max_parts) {
    FILE *fp = fopen("/proc/mtd", "r");
    if (!fp) return 0;
    int count = 0; char line[LINE_BUF_SIZE];
    while (fgets(line, sizeof(line), fp) && count < max_parts) {
        int num = 0; unsigned int sz = 0, erase = 0; char name_buf[MTD_NAME_MAX];
        if (sscanf(line, "mtd%d: %x %x \"%63[^\"]\"", &num, &sz, &erase, name_buf) == 4) {
            mtd_part_t *cur = parts + count;
            cur->mtd_num = num; cur->size = (uint32_t)sz; cur->erasesize = (uint32_t)erase;
            snprintf(cur->name, sizeof(cur->name), "%s", name_buf);
            count++;
        }
    }
    fclose(fp);
    return count;
}

static int probe_regular_file(const char *path, target_info_t *info) {
    struct stat st;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)) return 0;
    uint32_t totalsize = 0;
    if (!read_fdt_header(path, (uint32_t)st.st_size, &totalsize)) return 0;
    memset(info, 0, sizeof(*info));
    snprintf(info->path, sizeof(info->path), "%s", path);
    snprintf(info->backup_path, sizeof(info->backup_path), "%s.orig", path);
    info->fdt_totalsize = totalsize;
    info->mode = is_fit_with_fdt(path, totalsize, 0) ? TARGET_BOOT_FIT : TARGET_BOOT_RAW_DTB;
    return 1;
}

static int probe_mtd_device(const mtd_part_t *part, target_info_t *info) {
    char dev_path[PATH_MAX];
    snprintf(dev_path, sizeof(dev_path), "/dev/mtd%d", part->mtd_num);
    if (access(dev_path, R_OK) != 0) {
        snprintf(dev_path, sizeof(dev_path), "/dev/mtdblock%d", part->mtd_num);
        if (access(dev_path, R_OK) != 0) return 0;
    }
    uint32_t totalsize = 0;
    if (!read_fdt_header(dev_path, part->size, &totalsize)) return 0;
    memset(info, 0, sizeof(*info));
    snprintf(info->path, sizeof(info->path), "%s", dev_path);
    snprintf(info->mtd_name, sizeof(info->mtd_name), "%s", part->name);
    info->mtd_size = part->size; info->mtd_erasesize = part->erasesize; info->fdt_totalsize = totalsize;
    if (is_fit_with_fdt(dev_path, totalsize, 1)) {
        info->mode = TARGET_SPI_MTD_FIT;
        snprintf(info->backup_path, sizeof(info->backup_path), "%s", MTD_FIT_ORIG);
    } else {
        info->mode = TARGET_SPI_MTD_DTB;
        snprintf(info->backup_path, sizeof(info->backup_path), "%s", MTD_DTB_ORIG);
    }
    return 1;
}

const char *target_mode_str(target_mode_t mode) {
    switch (mode) {
        case TARGET_BOOT_FIT:     return "Scenario 1: FIT uImage on filesystem (/boot)";
        case TARGET_BOOT_RAW_DTB: return "Scenario 2: Standalone .dtb file on filesystem (/boot)";
        case TARGET_SPI_MTD_DTB:  return "Scenario 3: Raw DTB on dedicated SPI MTD partition";
        case TARGET_SPI_MTD_FIT:  return "Scenario 4: FIT uImage on SPI MTD partition (offset 0)";
        default:                  return "Unknown";
    }
}

int detect_target(const char *explicit_path, target_info_t *info, int verbose) {
    if (explicit_path && *explicit_path) {
        ensure_boot_mounted(explicit_path, verbose);
        if (strncmp(explicit_path, "/dev/mtd", 8) == 0) {
            int mtd_idx = -1;
            if (sscanf(explicit_path, "/dev/mtdblock%d", &mtd_idx) != 1) sscanf(explicit_path, "/dev/mtd%d", &mtd_idx);
            mtd_part_t parts[MAX_MTD_PARTS];
            int count = parse_proc_mtd(parts, MAX_MTD_PARTS);
            for (int i = 0; i < count; i++) {
                if ((parts + i)->mtd_num == mtd_idx) return probe_mtd_device(parts + i, info);
            }
            return 0;
        }
        return probe_regular_file(explicit_path, info);
    }
    ensure_boot_mounted(DEFAULT_UIMAGE, verbose);
    const char *boot_candidates[] = {"/boot/uImage", "/boot/dtb", "/boot/fitImage", "/boot/kernel.itb", NULL};
    for (int i = 0; *(boot_candidates + i) != NULL; i++) {
        if (probe_regular_file(*(boot_candidates + i), info)) return 1;
    }
    DIR *dir = opendir(BOOT_DIR);
    if (dir) {
        struct dirent *ent;
        while ((ent = readdir(dir)) != NULL) {
            size_t len = strlen(ent->d_name);
            if (len > 4 && strcmp(ent->d_name + len - 4, ".dtb") == 0) {
                char full_path[PATH_MAX];
                snprintf(full_path, sizeof(full_path), "%s/%s", BOOT_DIR, ent->d_name);
                if (probe_regular_file(full_path, info)) { closedir(dir); return 1; }
            }
        }
        closedir(dir);
    }
    mtd_part_t parts[MAX_MTD_PARTS];
    int mtd_count = parse_proc_mtd(parts, MAX_MTD_PARTS);
    for (int i = 0; i < mtd_count; i++) {
        mtd_part_t *p = parts + i;
        if (strcmp(p->name, "dtb") == 0 || strcmp(p->name, "fdt") == 0) {
            if (probe_mtd_device(p, info) && info->mode == TARGET_SPI_MTD_DTB) return 1;
        }
    }
    for (int i = 0; i < mtd_count; i++) {
        if (probe_mtd_device(parts + i, info) && info->mode == TARGET_SPI_MTD_FIT) return 1;
    }
    return 0;
}

void imag_detect(const char *explicit_path) {
    target_info_t info;
    if (!detect_target(explicit_path, &info, 1)) {
        fprintf(stderr, "Error: could not auto-detect any valid FIT uImage or DTB.\n");
        exit(1);
    }
    printf("Detected mode : %s\nTarget device : %s", target_mode_str(info.mode), info.path);
    if (*(info.mtd_name) != '\0') printf(" (MTD: \"%s\", size: %u bytes / 0x%x)", info.mtd_name, info.mtd_size, info.mtd_size);
    printf("\nPayload size  : %u bytes\nBackup path   : %s\n", info.fdt_totalsize, info.backup_path);
}
