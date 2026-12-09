/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#include <errno.h>

#include "lttng-ust-error.h"
#include "ust-app-command.h"

/* Translate one UST transport result and decide whether to disconnect. */
enum lttng_error_code ust_app_command_status(int ust_ret, bool *disconnect)
{
	enum lttng_error_code status;

	*disconnect = false;
	switch (ust_ret) {
	case 0:
		status = LTTNG_OK;
		break;
	case -ENOENT:
	case -LTTNG_UST_ERR_NOENT:
		status = LTTNG_ERR_APP_COMMAND_UNKNOWN;
		break;
	case -ENOSYS:
	case -LTTNG_UST_ERR_NOSYS:
		status = LTTNG_ERR_NOT_SUPPORTED;
		break;
	case -EPERM:
	case -LTTNG_UST_ERR_PERM:
		status = LTTNG_ERR_EPERM;
		break;
	case -EIO:
	case -EINVAL:
	case -LTTNG_UST_ERR_INVAL:
		status = LTTNG_ERR_INVALID_PROTOCOL;
		*disconnect = true;
		break;
	default:
		status = LTTNG_ERR_FATAL;
		*disconnect = true;
		break;
	}
	return status;
}
