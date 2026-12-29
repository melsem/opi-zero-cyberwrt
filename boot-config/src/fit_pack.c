#include "include/fit_engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>

static void cleanup_on_error(void) {
    if (access(TMP_DTS, F_OK) == 0 && copy_file(TMP_DTS, ERR_DTS) == 0)
        fprintf(stderr, "Error! Problematic DTS saved to %s\n", ERR_DTS);
}

static void print_dts_error_context(const char *filepath, int error_line) {
    if (error_line <= 0) return;
    FILE *fp = fopen(filepath, "r");
    if (!fp) return;
    int start = (error_line > 3) ? (error_line - 3) : 1, end = error_line + 3, cur = 0;
    char buf[LINE_BUF_SIZE];
    fprintf(stderr, "\n--- Context in %s (line %d) ---\n", filepath, error_line);
    while (fgets(buf, sizeof(buf), fp)) {
        cur++;
        if (cur >= start && cur <= end) {
            size_t l = strlen(buf);
            if (l > 0 && *(buf + l - 1) == '\n') *(buf + l - 1) = '\0';
            fprintf(stderr, "%s %4d | %s\n", (cur == error_line) ? ">>>" : "   ", cur, buf);
        }
        if (cur > end) break;
    }
    fclose(fp);
}

static void run_dtc_with_context(const char *dts_path, const char *dtb_path) {
    int pipefd[PIPE_FDS_COUNT];
    if (pipe(pipefd) != 0) exit(1);
    fflush(stdout); fflush(stderr);
    pid_t pid = fork();
    if (pid == 0) {
        close(*(pipefd + PIPE_READ_END));
        dup2(*(pipefd + PIPE_WRITE_END), STDOUT_FILENO);
        dup2(*(pipefd + PIPE_WRITE_END), STDERR_FILENO);
        close(*(pipefd + PIPE_WRITE_END));
        execlp("dtc", "dtc", "-q", "-@", "-I", "dts", "-O", "dtb", "-o", dtb_path, dts_path, (char *)NULL);
        _exit(127);
    }
    close(*(pipefd + PIPE_WRITE_END));
    FILE *fp = fdopen(*(pipefd + PIPE_READ_END), "r");
    char line[LINE_BUF_SIZE]; int err_line = -1;
    size_t dts_len = strlen(dts_path);
    while (fp && fgets(line, sizeof(line), fp)) {
        fputs(line, stderr);
        const char *pos = strstr(line, dts_path);
        if (err_line < 0 && pos && *(pos + dts_len) == ':') sscanf(pos + dts_len + 1, "%d", &err_line);
    }
    if (fp) fclose(fp); else close(*(pipefd + PIPE_READ_END));
    int status = 0; waitpid(pid, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        cleanup_on_error();
        if (err_line > 0) print_dts_error_context(ERR_DTS, err_line);
        exit(1);
    }
}

static int line_ends_with_semicolon(const char *line) {
    size_t len = strlen(line);
    while (len > 0 && isspace((unsigned char)*(line + len - 1))) len--;
    return (len > 0 && *(line + len - 1) == ';');
}

static int is_target_fdt_node_start(const char *line, const char *target_node) {
    const char *p = skip_ws(line);
    if (target_node && *target_node) {
        size_t nlen = strlen(target_node);
        if (strncmp(p, target_node, nlen) != 0) return 0;
        p += nlen;
        if (*p != '{' && !isspace((unsigned char)*p)) return 0;
        return (*skip_ws(p) == '{');
    }
    if (strncmp(p, "fdt", 3) != 0) return 0;
    p += 3;
    if (*p != '-' && *p != '@') return 0;
    p++;
    if (!isdigit((unsigned char)*p)) return 0;
    while (isdigit((unsigned char)*p)) p++;
    return (*skip_ws(p) == '{');
}

static int is_hash_node_start(const char *line) {
    const char *p = skip_ws(line);
    if (strncmp(p, "hash", 4) != 0) return 0;
    p += 4;
    if (*p != '-' && *p != '@') return 0;
    p++;
    if (!isdigit((unsigned char)*p)) return 0;
    while (isdigit((unsigned char)*p)) p++;
    return (*skip_ws(p) == '{');
}

static int is_prop_start(const char *line, const char *prop_name) {
    const char *p = skip_ws(line);
    size_t len = strlen(prop_name);
    if (strncmp(p, prop_name, len) != 0) return 0;
    return (*skip_ws(p + len) == '=');
}

static void prepare_work_dts_with_symbols(const char *src_dts, const char *dst_dts) {
    if (access(SYMBOLS_DTS, F_OK) != 0) { copy_file_or_exit(src_dts, dst_dts, cleanup_on_error); return; }
    FILE *in = fopen(src_dts, "r"); if (!in) exit(1);
    long last_close = -1, no = 0; char line[LINE_BUF_SIZE];
    while (fgets(line, sizeof(line), in)) { no++; if (is_closing_brace_line(line)) last_close = no; }
    rewind(in);
    FILE *out = fopen(dst_dts, "w"); if (!out) { fclose(in); exit(1); }
    no = 0;
    while (fgets(line, sizeof(line), in)) {
        no++;
        if (no == last_close) {
            FILE *sym = fopen(SYMBOLS_DTS, "r");
            if (sym) {
                char sym_line[LINE_BUF_SIZE];
                while (fgets(sym_line, sizeof(sym_line), sym)) fputs(sym_line, out);
                fclose(sym);
            }
        }
        fputs(line, out);
    }
    fclose(in); fclose(out);
}

static int patch_fit_dts(const char *target_node) {
    FILE *in = fopen(FIT_DTS, "r"), *out = fopen(FIT_NEW_DTS, "w");
    if (!in || !out) exit(1);
    char line[LINE_BUF_SIZE];
    int in_fdt = 0, fdt_depth = 0, in_hash = 0, hash_depth = 0, in_comment = 0, skip_semi = 0, matched = 0;

    while (fgets(line, sizeof(line), in)) {
        int delta = count_braces(line, &in_comment);

        if (skip_semi) {
            if (in_hash) { hash_depth += delta; if (hash_depth <= 0) in_hash = 0; }
            if (in_fdt) { fdt_depth += delta; if (fdt_depth <= 0) in_fdt = 0; }
            if (line_ends_with_semicolon(line)) skip_semi = 0;
            continue;
        }

        if (!in_fdt && is_target_fdt_node_start(line, target_node)) {
            in_fdt = 1; fdt_depth = delta; matched++; fputs(line, out);
            if (fdt_depth <= 0 || (!target_node && matched > 1)) in_fdt = 0;
            continue;
        }

        if (in_fdt) {
            if (!in_hash && is_hash_node_start(line)) {
                in_hash = 1; hash_depth = delta; fdt_depth += delta;
                if (hash_depth <= 0) in_hash = 0;
                if (fdt_depth <= 0) in_fdt = 0;
                continue;
            }
            if (in_hash) {
                hash_depth += delta; fdt_depth += delta;
                if (hash_depth <= 0) in_hash = 0;
                if (fdt_depth <= 0) in_fdt = 0;
                continue;
            }
            if (is_prop_start(line, "data")) {
                fprintf(out, "\t\t\tdata = /incbin/(\"%s\");\n", NEW_DTB);
                if (!line_ends_with_semicolon(line)) skip_semi = 1;
                continue;
            }
            fdt_depth += delta; fputs(line, out);
            if (fdt_depth <= 0) in_fdt = 0;
            continue;
        }
        fputs(line, out);
    }
    fclose(in); fclose(out);
    return matched;
}

static void verify_mtd_size_fits(const char *blob_path, const target_info_t *info) {
    struct stat st;
    if (stat(blob_path, &st) != 0) exit(1);
    if ((uint64_t)st.st_size > (uint64_t)info->mtd_size) {
        fprintf(stderr, "Error: size (%llu) exceeds MTD '%s' (%u bytes)!\n",
                (unsigned long long)st.st_size, info->mtd_name, info->mtd_size);
        cleanup_on_error(); exit(1);
    }
}

void save_dts(void) {
    if (access(TMP_DTS, F_OK) != 0) {
        fprintf(stderr, "Error: %s not found.\n", TMP_DTS);
        exit(1);
    }
    const char *tmp_dtb = "/tmp/t-dtb";

    char *a_to_dtb[] = {"dtc", "-q", "-I", "dts", "-O", "dtb", "-o", (char *)tmp_dtb, TMP_DTS, NULL};
    run_argv_or_exit(a_to_dtb, NULL);

    char *a_to_dts[] = {"dtc", "-q", "-I", "dtb", "-O", "dts", "-o", TMP_DTS, (char *)tmp_dtb, NULL};
    run_argv_or_exit(a_to_dts, NULL);

    unlink(tmp_dtb);
    printf("Saved %s successfully.\n", TMP_DTS);
}

void pack_imag(const char *explicit_path, const char *node_name, int dry_run) {
    if (access(TMP_DTS, F_OK) != 0) { fprintf(stderr, "Error: %s not found.\n", TMP_DTS); exit(1); }
    target_info_t info;
    if (!detect_target(explicit_path, &info, 0)) { fprintf(stderr, "Error: target not detected.\n"); exit(1); }
    const char *work_dts = dry_run ? (TMP_DTS ".check") : (TMP_DTS ".work");
    prepare_work_dts_with_symbols(TMP_DTS, work_dts);
    printf("[1/4] Compiling DTB...\n");
    run_dtc_with_context(work_dts, NEW_DTB);
    unlink(work_dts);

    if (info.mode == TARGET_BOOT_RAW_DTB || info.mode == TARGET_SPI_MTD_DTB) {
        if (info.mode == TARGET_SPI_MTD_DTB) verify_mtd_size_fits(NEW_DTB, &info);
        if (dry_run) { unlink(NEW_DTB); printf("[4/4] Dry-run passed!\n"); return; }
        if (info.mode == TARGET_BOOT_RAW_DTB) copy_file_or_exit(NEW_DTB, info.path, cleanup_on_error);
        else { char *a[] = {"mtd", "write", NEW_DTB, info.mtd_name, NULL}; run_argv_or_exit(a, cleanup_on_error); }
        sync(); cleanup_temp_files(); printf("Successfully written to %s!\n", info.path); return;
    }

    char saved_node[NODE_NAME_MAX] = {0};
    const char *eff_node = node_name;
    if (!eff_node || !*eff_node) {
        FILE *fp = fopen(NODE_META_FILE, "r");
        if (fp && fgets(saved_node, sizeof(saved_node), fp)) {
            *(saved_node + strcspn(saved_node, "\r\n")) = '\0';
            if (*saved_node != '\0') eff_node = saved_node;
        }
        if (fp) fclose(fp);
    }

    const char *fit_src = info.path;
    if (info.mode == TARGET_SPI_MTD_FIT) {
        if (access(info.backup_path, F_OK) != 0) {
            FILE *in = fopen(info.path, "rb"), *out = fopen(info.backup_path, "wb");
            if (!in || !out) exit(1);
            uint8_t buf[LINE_BUF_SIZE]; uint32_t rem = info.fdt_totalsize;
            while (rem > 0) {
                size_t ch = (rem > sizeof(buf)) ? sizeof(buf) : (size_t)rem;
                size_t n = fread(buf, 1, ch, in);
                if (n == 0 || fwrite(buf, 1, n, out) != n) exit(1);
                rem -= (uint32_t)n;
            }
            fclose(in); fclose(out);
        }
        fit_src = info.backup_path;
    }

    printf("[2/4] Patching FIT container...\n");
    char *a_dec[] = {"dtc", "-q", "-I", "dtb", "-O", "dts", "-o", FIT_DTS, (char *)fit_src, NULL};
    run_argv_or_exit(a_dec, cleanup_on_error);
    if (patch_fit_dts(eff_node) == 0) { fprintf(stderr, "Error: FDT node not found.\n"); cleanup_on_error(); exit(1); }

    printf("[3/4] Building FIT image...\n");
    char *a_dtc[] = {"dtc", "-q", "-I", "dts", "-O", "dtb", "-o", UIMAGE_NEW, FIT_NEW_DTS, NULL};
    run_argv_or_exit(a_dtc, cleanup_on_error);

    char *a_ver[] = {"dumpimage", "-l", UIMAGE_NEW, NULL};
    run_argv_or_exit(a_ver, cleanup_on_error);
    if (info.mode == TARGET_SPI_MTD_FIT) verify_mtd_size_fits(UIMAGE_NEW, &info);

    if (dry_run) {
        unlink(NEW_DTB); unlink(FIT_DTS); unlink(FIT_NEW_DTS); unlink(UIMAGE_NEW);
        printf("[4/4] Dry-run check passed!\n"); return;
    }

    printf("[4/4] Writing to %s...\n", info.path);
    if (info.mode == TARGET_BOOT_FIT) copy_file_or_exit(UIMAGE_NEW, info.path, cleanup_on_error);
    else { char *a_mtd[] = {"mtd", "write", UIMAGE_NEW, info.mtd_name, NULL}; run_argv_or_exit(a_mtd, cleanup_on_error); }
    sync(); cleanup_temp_files(); printf("Successfully written to %s!\n", info.path);
}

