// SPDX-FileCopyrightText: 2022-2025 const-void
// SPDX-FileCopyrightText: 2026 Phosphor Works Team
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Minimal POSIX bridge for doomfire-stria. All fire simulation, PRNG, SGR
// table generation, frame encoding, and status formatting live in pure Stria.

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

// Public bridge prototypes (matched by @extern("C") in src/sys/posix.stria).
bool df_write_stdout(uint8_t *data, size_t len);
int64_t df_now_ms(void);
uint64_t df_read_seed(void);
int32_t df_read_seconds(double *out_seconds);
bool df_env_simd(void);
bool df_get_term_size(size_t *out_cols, size_t *out_rows);
void df_install_signals(void);
bool df_stop_requested(void);
void df_reset_signal_count(void);
void df_reraise_stop_signal(void);
void df_write_result_json(uint64_t frames, double seconds, size_t cols, size_t rows, uint64_t bytes_avg);
void df_eprint_no_tty_size(void);

static volatile sig_atomic_t df_stop_signal = 0;
static volatile sig_atomic_t df_signal_count = 0;

static void df_on_signal(int sig) {
    df_stop_signal = sig;
    if (df_signal_count < 2) {
        df_signal_count++;
    }
}

static bool df_write_all_fd(int fd, const uint8_t *data, size_t len) {
    while (len > 0) {
        ssize_t n = write(fd, data, len);
        if (n < 0) {
            if (errno == EINTR && df_signal_count < 2) {
                continue;
            }
            return false;
        }
        if (n == 0) {
            return false;
        }
        data += n;
        len -= (size_t)n;
    }
    return true;
}

bool df_write_stdout(uint8_t *data, size_t len) {
    return df_write_all_fd(STDOUT_FILENO, data, len);
}

int64_t df_now_ms(void) {
    struct timespec ts = {0};
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

uint64_t df_read_seed(void) {
    const char *text = getenv("DOOMFIRE_SEED");
    if (text != NULL) {
        return (uint64_t)strtoull(text, NULL, 0);
    }
    struct timespec ts = {0};
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        return 0;
    }
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

// Returns 0 if DOOMFIRE_SECONDS is unset, 1 if valid, -1 if invalid (and prints error).
int32_t df_read_seconds(double *out_seconds) {
    *out_seconds = 0.0;
    const char *text = getenv("DOOMFIRE_SECONDS");
    if (text == NULL) {
        return 0;
    }
    char *end = NULL;
    errno = 0;
    double val = strtod(text, &end);
    if (errno != 0 || end == text || *end != '\0' || !isfinite(val) || val < 0.0) {
        fprintf(stderr, "doomfire-stria: DOOMFIRE_SECONDS is not a number of seconds: %s\n", text);
        return -1;
    }
    *out_seconds = val;
    return 1;
}

bool df_env_simd(void) {
    const char *text = getenv("DOOMFIRE_SIMD");
    return text != NULL && strcmp(text, "1") == 0;
}

static unsigned short df_env_size(const char *name) {
    const char *text = getenv(name);
    if (text == NULL || text[0] < '0' || text[0] > '9') {
        return 0;
    }
    char *end = NULL;
    errno = 0;
    unsigned long n = strtoul(text, &end, 10);
    return (errno != 0 || *end != '\0' || n > 4096UL) ? 0 : (unsigned short)n;
}

bool df_get_term_size(size_t *out_cols, size_t *out_rows) {
    struct winsize ws = {0};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) < 0 || ws.ws_row == 0 || ws.ws_col == 0) {
        ws.ws_col = df_env_size("COLUMNS");
        ws.ws_row = df_env_size("LINES");
    }
    if (ws.ws_row == 0 || ws.ws_col == 0) {
        *out_cols = 0;
        *out_rows = 0;
        return false;
    }
    *out_cols = (size_t)ws.ws_col;
    *out_rows = (size_t)ws.ws_row;
    return true;
}

void df_install_signals(void) {
    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = df_on_signal;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);
    sigaction(SIGHUP, &sa, NULL);
}

bool df_stop_requested(void) {
    return df_stop_signal != 0;
}

void df_reset_signal_count(void) {
    df_signal_count = 0;
}

void df_reraise_stop_signal(void) {
    int sig = (int)df_stop_signal;
    if (sig != 0) {
        signal(sig, SIG_DFL);
        raise(sig);
    }
}

void df_write_result_json(uint64_t frames, double seconds, size_t cols, size_t rows, uint64_t bytes_avg) {
    const char *path = getenv("DOOMFIRE_RESULT");
    if (path == NULL) {
        return;
    }
    char text[256];
    int n = snprintf(text, sizeof(text),
                     "{\"frames\": %llu, \"seconds\": %.3f, \"cols\": %zu, \"rows\": %zu, \"bytes_avg\": %llu}\n",
                     (unsigned long long)frames, seconds, cols, rows, (unsigned long long)bytes_avg);
    if (n <= 0 || (size_t)n >= sizeof(text)) {
        return;
    }
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd >= 0) {
        (void)df_write_all_fd(fd, (const uint8_t *)text, (size_t)n);
        close(fd);
    }
}

void df_eprint_no_tty_size(void) {
    fprintf(stderr, "doomfire-stria: standard output is not a terminal with a size (or set COLUMNS and LINES)\n");
}
