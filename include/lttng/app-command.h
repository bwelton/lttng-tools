/*
 * SPDX-License-Identifier: LGPL-2.1-only
 */

#ifndef LTTNG_APP_COMMAND_H
#define LTTNG_APP_COMMAND_H

#include <stdint.h>
#include <sys/types.h>

#ifdef __cplusplus
extern "C" {
#endif

#define LTTNG_APP_COMMAND_VERSION 1
#define LTTNG_APP_COMMAND_PROVIDER_ID_LEN 16
#define LTTNG_APP_COMMAND_DATA_MAX_LEN 128

struct lttng_app_command_request {
	uint32_t version;
	uint32_t command_id;
	uint32_t data_len;
	uint8_t provider_id[LTTNG_APP_COMMAND_PROVIDER_ID_LEN];
	uint8_t data[LTTNG_APP_COMMAND_DATA_MAX_LEN];
};

struct lttng_app_command_reply {
	uint32_t version;
	int32_t application_status;
	uint32_t data_len;
	uint8_t data[LTTNG_APP_COMMAND_DATA_MAX_LEN];
};

/*
 * Send one command to the application registered with the target PID.
 *
 * Returns 0 when the command round trip completes, including when the
 * application returns a nonzero application_status. Returns a negative LTTng
 * error code on validation, routing, or transport failure. The reply is only
 * valid when this function returns 0.
 */
extern int lttng_app_command(pid_t pid,
		const struct lttng_app_command_request *request,
		struct lttng_app_command_reply *reply);

#ifdef __cplusplus
}
#endif

#endif /* LTTNG_APP_COMMAND_H */
