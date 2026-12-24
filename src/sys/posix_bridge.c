// SPDX-FileCopyrightText: 2022-2025 const-void
// SPDX-FileCopyrightText: 2026 Phosphor Works Team
// SPDX-License-Identifier: GPL-3.0-or-later
//
// Minimal POSIX primitives for doomfire-stria: write(2) retry loop, monotonic
// clock, TIOCGWINSZ ioctl, getenv copy, file write, and async-signal-safe flags.

#include "posix_bridge.h"

#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t df_stop_signal = 0;
static volatile sig_atomic_t df_signal_count = 0;

static void df_on_signal(int sig) {
    df_stop_signal = sig;
    if (df_signal_count < 2) {
        df_signal_count++;
    }
}

static bool df_write_all_const(int32_t fd, const uint8_t *data, size_t len) {
    while (len > 0) {
        ssize_t n = write((int)fd, data, len);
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

bool df_write_bytes(int32_t fd, uint8_t *data, size_t len) {
    return df_write_all_const(fd, data, len);
}

bool df_write_cstr(int32_t fd, const char *text) {
    if (text == NULL) {
        return true;
    }
    return df_write_all_const(fd, (const uint8_t *)text, strlen(text));
}

int32_t df_write_env_file(const char *env_name, uint8_t *data, size_t len) {
    if (env_name == NULL) {
        return -1;
    }
    const char *path = getenv(env_name);
    if (path == NULL || path[0] == '\0') {
        return 0;
    }
    if (len > 0 && data == NULL) {
        return -1;
    }
    int fd;
    do {
        fd = open(path, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    } while (fd < 0 && errno == EINTR && df_signal_count < 2);
    if (fd < 0) {
        return -1;
    }
    bool ok = df_write_all_const((int32_t)fd, data, len);
    close(fd);
    return ok ? 0 : -1;
}

void df_monotonic_time(int64_t *out_sec, int64_t *out_nsec) {
    struct timespec ts = {0};
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) {
        *out_sec = 0;
        *out_nsec = 0;
        return;
    }
    *out_sec = (int64_t)ts.tv_sec;
    *out_nsec = (int64_t)ts.tv_nsec;
}

int32_t df_tty_size(size_t *out_cols, size_t *out_rows) {
    struct winsize ws = {0};
    if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) < 0 || ws.ws_row == 0 || ws.ws_col == 0) {
        *out_cols = 0;
        *out_rows = 0;
        return -1;
    }
    *out_cols = (size_t)ws.ws_col;
    *out_rows = (size_t)ws.ws_row;
    return 0;
}

// Copies an environment variable value into buf.
// Returns 0 when present and copied, 1 when unset, or -1 when buffer is too small.
int32_t df_getenv_copy(const char *name, uint8_t *buf, size_t len, size_t *out_len) {
    if (name == NULL || out_len == NULL) {
        return -1;
    }
    const char *val = getenv(name);
    if (val == NULL) {
        *out_len = 0;
        return 1;
    }
    size_t n = strlen(val);
    *out_len = n;
    if (n > len) {
        return -1;
    }
    if (n > 0) {
        if (buf == NULL) {
            return -1;
        }
        memcpy(buf, val, n);
    }
    return 0;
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
