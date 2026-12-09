/*
 * SPDX-License-Identifier: LGPL-2.1-only
 */

#define _LGPL_SOURCE
#include <stdlib.h>
#include <string.h>

#include <common/sessiond-comm/sessiond-comm.h>
#include <lttng/app-command.h>
#include <lttng/lttng-error.h>

#include "lttng-ctl-helper.h"

/*
 * Send one application command and return its reply separately from the
 * transport status.
 */
int lttng_app_command(pid_t pid,
		const struct lttng_app_command_request *request,
		struct lttng_app_command_reply *reply)
{
	struct lttcomm_session_msg lsm = {
		.cmd_type = LTTNG_APP_COMMAND,
	};
	struct lttng_app_command_reply *reply_payload = NULL;
	struct lttng_app_command_request canonical_request;
	int ret;

	if (pid <= 0 || !request || !reply ||
			request->version != LTTNG_APP_COMMAND_VERSION ||
			request->data_len > LTTNG_APP_COMMAND_DATA_MAX_LEN) {
		ret = -LTTNG_ERR_INVALID;
		goto end;
	}

	lsm.u.app_command.pid = pid;
	lttcomm_app_command_canonicalize_request(&canonical_request, request);
	memcpy(&lsm.u.app_command.request, &canonical_request,
			sizeof(canonical_request));

	ret = lttng_ctl_ask_sessiond(&lsm, (void **) &reply_payload);
	if (ret < 0) {
		goto end;
	}
	if (ret != sizeof(*reply)) {
		ret = -LTTNG_ERR_INVALID_PROTOCOL;
		goto end;
	}
	if (reply_payload->version != LTTNG_APP_COMMAND_VERSION ||
			reply_payload->data_len > LTTNG_APP_COMMAND_DATA_MAX_LEN) {
		ret = -LTTNG_ERR_INVALID_PROTOCOL;
		goto end;
	}

	lttcomm_app_command_canonicalize_reply(reply, reply_payload);
	ret = 0;

end:
	free(reply_payload);
	return ret;
}
