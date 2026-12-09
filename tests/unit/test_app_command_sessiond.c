/*
 * SPDX-License-Identifier: LGPL-2.1-only
 */

#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <string.h>

#include <common/sessiond-comm/sessiond-comm.h>
#include <tap/tap.h>

#include "lttng-ust-error.h"
#include "ust-app-command.h"

#define TEST_COUNT 18

/* Check canonical request/reply copies and oversize-length safety. */
static void test_canonicalization(void)
{
	struct lttng_app_command_request request, canonical_request;
	struct lttng_app_command_reply reply, canonical_reply;
	bool zero_tail = true;
	size_t i;

	memset(&request, 0xa5, sizeof(request));
	request.version = 1;
	request.command_id = 77;
	request.data_len = 2;
	request.data[0] = 0x00;
	request.data[1] = 0xff;
	lttcomm_app_command_canonicalize_request(&canonical_request, &request);
	ok(canonical_request.version == 1 && canonical_request.command_id == 77 &&
			canonical_request.data_len == 2 &&
			canonical_request.data[0] == 0x00 &&
			canonical_request.data[1] == 0xff &&
			!memcmp(canonical_request.provider_id, request.provider_id,
				sizeof(request.provider_id)),
			"Sessiond request canonicalization preserves declared fields");
	for (i = 2; i < sizeof(canonical_request.data); i++) {
		zero_tail = zero_tail && canonical_request.data[i] == 0;
	}
	ok(zero_tail && request.data[2] == 0xa5,
			"Sessiond request canonicalization clears a nonzero tail");

	memset(&reply, 0x5c, sizeof(reply));
	reply.version = 1;
	reply.application_status = -91;
	reply.data_len = 2;
	reply.data[0] = 0x10;
	reply.data[1] = 0x20;
	lttcomm_app_command_canonicalize_reply(&canonical_reply, &reply);
	ok(canonical_reply.version == 1 &&
			canonical_reply.application_status == -91 &&
			canonical_reply.data_len == 2 &&
			canonical_reply.data[0] == 0x10 &&
			canonical_reply.data[1] == 0x20,
			"Sessiond reply canonicalization preserves status and declared payload");
	zero_tail = true;
	for (i = 2; i < sizeof(canonical_reply.data); i++) {
		zero_tail = zero_tail && canonical_reply.data[i] == 0;
	}
	ok(zero_tail && reply.data[2] == 0x5c,
			"Sessiond reply canonicalization clears a nonzero tail");

	request.data_len = LTTNG_APP_COMMAND_DATA_MAX_LEN + 1;
	lttcomm_app_command_canonicalize_request(&canonical_request, &request);
	ok(canonical_request.data_len == LTTNG_APP_COMMAND_DATA_MAX_LEN + 1 &&
			canonical_request.data[0] == 0,
			"Oversize request length is retained without copying out of bounds");
	reply.data_len = LTTNG_APP_COMMAND_DATA_MAX_LEN + 1;
	lttcomm_app_command_canonicalize_reply(&canonical_reply, &reply);
	ok(canonical_reply.data_len == LTTNG_APP_COMMAND_DATA_MAX_LEN + 1 &&
			canonical_reply.application_status == -91 &&
			canonical_reply.data[0] == 0,
			"Oversize reply length is retained without copying out of bounds");
}

/* Check a status result and whether it requires disconnect. */
static void check_status(int ust_ret, enum lttng_error_code expected_status,
		bool expected_disconnect, const char *description)
{
	enum lttng_error_code status;
	bool disconnect;

	status = ust_app_command_status(ust_ret, &disconnect);
	ok(status == expected_status && disconnect == expected_disconnect,
			"%s", description);
}

/* Check translation of UST transport and application registry results. */
static void test_translation(void)
{
	check_status(0, LTTNG_OK, false,
			"Successful UST exchange remains connected");
	check_status(-ENOENT, LTTNG_ERR_APP_COMMAND_UNKNOWN, false,
			"Raw unknown-command result remains distinct and connected");
	check_status(-LTTNG_UST_ERR_NOENT, LTTNG_ERR_APP_COMMAND_UNKNOWN, false,
			"Translated unknown-command result remains distinct and connected");
	check_status(-ENOSYS, LTTNG_ERR_NOT_SUPPORTED, false,
			"Raw empty-registry result remains not-supported and connected");
	check_status(-LTTNG_UST_ERR_NOSYS, LTTNG_ERR_NOT_SUPPORTED, false,
			"Translated empty-registry result remains not-supported and connected");
	check_status(-EPERM, LTTNG_ERR_EPERM, false,
			"Raw permission result remains distinct and connected");
	check_status(-LTTNG_UST_ERR_PERM, LTTNG_ERR_EPERM, false,
			"Translated permission result remains distinct and connected");
	check_status(-EINVAL, LTTNG_ERR_INVALID_PROTOCOL, true,
			"Raw malformed protocol result disconnects with protocol error");
	check_status(-LTTNG_UST_ERR_INVAL, LTTNG_ERR_INVALID_PROTOCOL, true,
			"Translated malformed protocol result disconnects with protocol error");
	check_status(-EIO, LTTNG_ERR_INVALID_PROTOCOL, true,
			"Short protocol exchange disconnects with protocol error");
	check_status(-EAGAIN, LTTNG_ERR_FATAL, true,
			"Timeout disconnects with transport error");
	check_status(-EPIPE, LTTNG_ERR_FATAL, true,
			"Disconnected peer remains a transport error");
}

int main(void)
{
	plan_tests(TEST_COUNT);
	test_canonicalization();
	test_translation();
	return exit_status();
}
