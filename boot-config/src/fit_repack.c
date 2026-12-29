#include "include/fit_engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/wait.h>

typedef struct { int index; char name[NODE_NAME_MAX]; } fdt_entry_t;

static int is_symbols_start(const char *line) {
    const char *p = skip_ws(line);
    if (strncmp(p, "__symbols__", 11) != 0) return 0;
    return (*skip_ws(p + 11) == '{');
}

static int parse_fdt_entries(const char *fit_file_path, fdt_entry_t *entries, int max_entries) {
    int pipefd[PIPE_FDS_COUNT];
    if (pipe(pipefd) != 0) exit(1);
    fflush(stdout); fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) exit(1);
    if (pid == 0) {
        close(*(pipefd + PIPE_READ_END));
        dup2(*(pipefd + PIPE_WRITE_END), STDOUT_FILENO);
        close(*(pipefd + PIPE_WRITE_END));
        execlp("dumpimage", "dumpimage", "-l", fit_file_path, (char *)NULL);
        _exit(127);
    }
    close(*(pipefd + PIPE_WRITE_END));
    FILE *fp = fdopen(*(pipefd + PIPE_READ_END), "r");
    if (!fp) exit(1);
    int count = 0; char line[LINE_BUF_SIZE];
    while (fgets(line, sizeof(line), fp)) {
        int idx; char name_buf[NODE_NAME_MAX];
        if (sscanf(skip_ws(line), "Image %d (%255[^)])", &idx, name_buf) == 2 &&
            strncmp(name_buf, "fdt", 3) == 0 && count < max_entries) {
            fdt_entry_t *cur = entries + count;
            cur->index = idx;
            snprintf(cur->name, sizeof(cur->name), "%s", name_buf);
            count++;
        }
    }
    fclose(fp);
    int status = 0; waitpid(pid, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) exit(1);
    return count;
}

static void save_selected_node_name(const char *node_name) {
    FILE *fp = fopen(NODE_META_FILE, "w");
    if (!fp) exit(1);
    fprintf(fp, "%s\n", node_name);
    fclose(fp);
}

static void extract_mtd_payload(const target_info_t *info, const char *dst_file) {
    FILE *in = fopen(info->path, "rb");
    FILE *out = fopen(dst_file, "wb");
    if (!in || !out) { if (in) fclose(in); if (out) fclose(out); exit(1); }
    uint8_t buf[LINE_BUF_SIZE]; uint32_t rem = info->fdt_totalsize;
    while (rem > 0) {
        size_t chunk = (rem > sizeof(buf)) ? sizeof(buf) : (size_t)rem;
        size_t n = fread(buf, 1, chunk, in);
        if (n == 0 || fwrite(buf, 1, n, out) != n) { fclose(in); fclose(out); exit(1); }
        rem -= (uint32_t)n;
    }
    fclose(in); fclose(out);
}

void imag_list(const char *explicit_path) {
    target_info_t info;
    if (!detect_target(explicit_path, &info, 0)) { fprintf(stderr, "Error: no FIT uImage or DTB detected.\n"); exit(1); }
    printf("Detected: %s (%s)\n", target_mode_str(info.mode), info.path);
    if (info.mode == TARGET_BOOT_RAW_DTB || info.mode == TARGET_SPI_MTD_DTB) {
        printf("Standalone raw DTB (%u bytes) — no sub-nodes.\n", info.fdt_totalsize);
        return;
    }
    const char *fit_src = info.path;
    if (info.mode == TARGET_SPI_MTD_FIT) { extract_mtd_payload(&info, TMP_PROBE_FILE); fit_src = TMP_PROBE_FILE; }
    fdt_entry_t entries[MAX_FDT_ENTRIES];
    int count = parse_fdt_entries(fit_src, entries, MAX_FDT_ENTRIES);
    if (info.mode == TARGET_SPI_MTD_FIT) unlink(TMP_PROBE_FILE);
    for (int i = 0; i < count; i++) {
        fdt_entry_t *cur = entries + i;
        printf("  Image %-2d : %-24s [%s]%s\n", cur->index, cur->name,
               strstr(cur->name, "overlay") ? "overlay" : "base DTB", (i == IDX_FIRST) ? " (default)" : "");
    }
}

void imag_repack(const char *explicit_path, const char *node_name) {
    target_info_t info;
    if (!detect_target(explicit_path, &info, 0)) { fprintf(stderr, "Error: could not detect FIT or DTB.\n"); exit(1); }
    printf("[1/3] %s\n      Target: %s | Backup: %s\n", target_mode_str(info.mode), info.path, info.backup_path);
    if (info.mode == TARGET_BOOT_FIT || info.mode == TARGET_BOOT_RAW_DTB) {
        if (access(info.backup_path, F_OK) != 0) copy_file_or_exit(info.path, info.backup_path, NULL);
    } else if (access(info.backup_path, F_OK) != 0) {
        extract_mtd_payload(&info, info.backup_path);
    }
    unlink(NODE_META_FILE);
    if (info.mode == TARGET_BOOT_RAW_DTB) copy_file_or_exit(info.path, BASE_DTB, NULL);
    else if (info.mode == TARGET_SPI_MTD_DTB) copy_file_or_exit(info.backup_path, BASE_DTB, NULL);
    else {
        const char *fit_src = (info.mode == TARGET_SPI_MTD_FIT) ? info.backup_path : info.path;
        fdt_entry_t entries[MAX_FDT_ENTRIES];
        int count = parse_fdt_entries(fit_src, entries, MAX_FDT_ENTRIES);
        if (count == 0) exit(1);
        int selected_idx = (entries + IDX_FIRST)->index;
        const char *selected_name = (entries + IDX_FIRST)->name;
        if (node_name && *node_name) {
            selected_idx = -1;
            for (int i = 0; i < count; i++) {
                fdt_entry_t *cur = entries + i;
                if (strcmp(cur->name, node_name) == 0) { selected_idx = cur->index; selected_name = cur->name; break; }
            }
            if (selected_idx < 0) { fprintf(stderr, "Error: node '%s' not found.\n", node_name); exit(1); }
        }
        printf("[2/3] Selected node: %s (Image %d)\n", selected_name, selected_idx);
        save_selected_node_name(selected_name);
        char idx_str[IDX_STR_SIZE];
        snprintf(idx_str, sizeof(idx_str), "%d", selected_idx);
        char *argv_ext[] = {"dumpimage", "-T", "flat_dt", "-p", idx_str, "-o", BASE_DTB, (char *)fit_src, NULL};
        run_argv_or_exit(argv_ext, NULL);
    }
    printf("[3/3] Decompiling to %s...\n", TMP_DTS);
    char *argv_dtc[] = {"dtc", "-q", "-I", "dtb", "-O", "dts", "-o", TMP_DTS, BASE_DTB, NULL};
    run_argv_or_exit(argv_dtc, NULL);
    unlink(SYMBOLS_DTS);
    FILE *dts_in = fopen(TMP_DTS, "r"), *dts_clean = fopen(TMP_DTS ".clean", "w"), *sym_out = NULL;
    if (!dts_in || !dts_clean) exit(1);
    int in_sym = 0, sym_depth = 0, in_comment = 0, found_symbols = 0;
    char line[LINE_BUF_SIZE];
    while (fgets(line, sizeof(line), dts_in)) {
        int delta = count_braces(line, &in_comment);
        if (!in_sym && is_symbols_start(line)) {
            in_sym = 1; sym_depth = delta; found_symbols = 1;
            if (!sym_out) sym_out = fopen(SYMBOLS_DTS, "w");
            fputs(line, sym_out);
            if (sym_depth <= 0) in_sym = 0;
            continue;
        }
        if (in_sym) {
            fputs(line, sym_out); sym_depth += delta;
            if (sym_depth <= 0) in_sym = 0;
            continue;
        }
        fputs(line, dts_clean);
    }
    fclose(dts_in); fclose(dts_clean);
    if (sym_out) fclose(sym_out);
    if (found_symbols) rename(TMP_DTS ".clean", TMP_DTS);
    else unlink(TMP_DTS ".clean");
    printf("Done! Edit %s and run 'boot-config dts-dtb' (or 'pack').\n", TMP_DTS);
}
