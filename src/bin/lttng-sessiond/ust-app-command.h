/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#ifndef UST_APP_COMMAND_H
#define UST_APP_COMMAND_H

#include <stdbool.h>

#include <lttng/lttng-error.h>

enum lttng_error_code ust_app_command_status(int ust_ret, bool *disconnect);

#endif /* UST_APP_COMMAND_H */
