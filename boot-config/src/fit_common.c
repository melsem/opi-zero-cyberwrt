#include "include/fit_engine.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <errno.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>

static int is_mounted(const char *path) {
    struct stat st_dir, st_parent;
    char parent_path[PATH_MAX];
    if (stat(path, &st_dir) != 0) return 0;
    if (snprintf(parent_path, sizeof(parent_path), "%s/..", path) >= (int)sizeof(parent_path)) return 0;
    if (stat(parent_path, &st_parent) != 0) return 0;
    return (st_dir.st_dev != st_parent.st_dev);
}

void ensure_boot_mounted(const char *uimage_path, int verbose) {
    if (!uimage_path) return;
    if (strncmp(uimage_path, "/boot/", 6) != 0 && strcmp(uimage_path, "/boot") != 0) return;
    if (verbose) printf("Ensuring %s is mounted...\n", BOOT_DIR);
    if (mkdir(BOOT_DIR, 0755) != 0 && errno != EEXIST) return;
    if (!is_mounted(BOOT_DIR)) {
        char *argv_fstab[] = {"mount", BOOT_DIR, NULL};
        if (run_argv(argv_fstab) != 0) {
            char *argv_dev[] = {"mount", BOOT_DEV, BOOT_DIR, NULL};
            (void)run_argv(argv_dev);
        }
    }
}

void cleanup_temp_files(void) {
    unlink(TMP_DTS); unlink(TMP_DTS ".work"); unlink(TMP_DTS ".check"); unlink(TMP_DTS ".clean");
    unlink(SYMBOLS_DTS); unlink(ERR_DTS); unlink(NODE_META_FILE); unlink(BASE_DTB);
    unlink(NEW_DTB); unlink(FIT_DTS); unlink(FIT_NEW_DTS); unlink(UIMAGE_NEW); unlink(TMP_PROBE_FILE);
}

int copy_file(const char *src, const char *dst) {
    FILE *in = fopen(src, "rb");
    if (!in) { perror("open src"); return -1; }
    char tmp_dst[PATH_MAX];
    if (snprintf(tmp_dst, sizeof(tmp_dst), "%s.tmp.%d", dst, (int)getpid()) >= (int)sizeof(tmp_dst)) { fclose(in); return -1; }
    FILE *out = fopen(tmp_dst, "wb");
    if (!out) { perror("open dst"); fclose(in); return -1; }
    char buf[LINE_BUF_SIZE]; size_t n;
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) { fclose(in); fclose(out); unlink(tmp_dst); return -1; }
    }
    if (ferror(in) || fflush(out) != 0 || fsync(fileno(out)) != 0) { fclose(in); fclose(out); unlink(tmp_dst); return -1; }
    fclose(in);
    if (fclose(out) != 0 || rename(tmp_dst, dst) != 0) { unlink(tmp_dst); return -1; }
    return 0;
}

void copy_file_or_exit(const char *src, const char *dst, void (*on_error)(void)) {
    if (copy_file(src, dst) != 0) { if (on_error) on_error(); exit(1); }
}

int run_argv(char *const argv[]) {
    fflush(stdout); fflush(stderr);
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) { execvp(*(argv + ARGV_PROG_IDX), argv); _exit(127); }
    int status = 0;
    if (waitpid(pid, &status, 0) < 0) return -1;
    return (WIFEXITED(status) && WEXITSTATUS(status) == 0) ? 0 : -1;
}

void run_argv_or_exit(char *const argv[], void (*on_error)(void)) {
    if (run_argv(argv) != 0) {
        fprintf(stderr, "Error executing: %s\n", *(argv + ARGV_PROG_IDX));
        if (on_error) on_error();
        exit(1);
    }
}

const char *skip_ws(const char *s) {
    while (*s && isspace((unsigned char)*s)) s++;
    return s;
}

int count_braces(const char *line, int *in_block_comment) {
    int delta = 0, in_string = 0;
    for (const char *p = line; *p; p++) {
        if (*in_block_comment) {
            if (*p == '*' && *(p + 1) == '/') { *in_block_comment = 0; p++; }
            continue;
        }
        if (in_string) {
            if (*p == '\\' && *(p + 1) != '\0') p++;
            else if (*p == '"') in_string = 0;
            continue;
        }
        if (*p == '/' && *(p + 1) == '*') { *in_block_comment = 1; p++; continue; }
        if (*p == '/' && *(p + 1) == '/') break;
        if (*p == '"') { in_string = 1; continue; }
        if (*p == '{') delta++;
        else if (*p == '}') delta--;
    }
    return delta;
}

int is_closing_brace_line(const char *line) {
    const char *p = skip_ws(line);
    if (strncmp(p, "};", 2) != 0) return 0;
    p = skip_ws(p + 2);
    return (*p == '\0' || (*p == '/' && (*(p + 1) == '/' || *(p + 1) == '*')));
}
