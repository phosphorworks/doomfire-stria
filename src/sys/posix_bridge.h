// SPDX-FileCopyrightText: 2026 Phosphor Works Team
// SPDX-License-Identifier: GPL-3.0-or-later

#ifndef DOOMFIRE_POSIX_BRIDGE_H
#define DOOMFIRE_POSIX_BRIDGE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define DF_STDOUT_FD 1
#define DF_STDERR_FD 2

bool df_write_bytes(int32_t fd, uint8_t *data, size_t len);
bool df_write_cstr(int32_t fd, const char *text);
int32_t df_write_env_file(const char *env_name, uint8_t *data, size_t len);
void df_monotonic_time(int64_t *out_sec, int64_t *out_nsec);
int32_t df_tty_size(size_t *out_cols, size_t *out_rows);
int32_t df_getenv_copy(const char *name, uint8_t *buf, size_t len, size_t *out_len);
void df_install_signals(void);
bool df_stop_requested(void);
void df_reset_signal_count(void);
void df_reraise_stop_signal(void);

#endif
