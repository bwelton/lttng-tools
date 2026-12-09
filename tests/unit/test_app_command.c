/*
 * SPDX-License-Identifier: LGPL-2.1-only
 */

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include <common/sessiond-comm/sessiond-comm.h>
#include <lttng/app-command.h>
#include <lttng/lttng-error.h>
#include <tap/tap.h>

#include "lttng-ctl-helper.h"

#define TEST_COUNT 23

static int ask_calls;
static int ask_result;
static uint32_t reply_result;
static struct lttcomm_session_msg captured_lsm;
static struct lttng_app_command_reply stub_reply;

/* Capture the one-shot sessiond request and supply a scripted reply. */
int lttng_ctl_ask_sessiond_fds_varlen(struct lttcomm_session_msg *lsm,
		const int *fds, size_t nb_fd, const void *vardata,
		size_t vardata_len, void **user_payload_buf,
		void **user_cmd_header_buf, size_t *user_cmd_header_len)
{
	struct lttng_app_command_reply *payload;

	ask_calls++;
	memcpy(&captured_lsm, lsm, sizeof(captured_lsm));
	if (ask_result < 0) {
		return ask_result;
	}

	payload = malloc(sizeof(*payload));
	if (!payload) {
		return -LTTNG_ERR_NOMEM;
	}
	memcpy(payload, &stub_reply, sizeof(*payload));
	*user_payload_buf = payload;
	return reply_result;
}

/* Reset the scripted sessiond endpoint. */
static void reset_stub(void)
{
	ask_calls = 0;
	ask_result = 0;
	reply_result = sizeof(stub_reply);
	memset(&captured_lsm, 0, sizeof(captured_lsm));
	memset(&stub_reply, 0x5c, sizeof(stub_reply));
	stub_reply.version = LTTNG_APP_COMMAND_VERSION;
}

/* Initialize a valid request with deterministic contents. */
static void init_request(struct lttng_app_command_request *request)
{
	size_t i;

	memset(request, 0xa5, sizeof(*request));
	request->version = LTTNG_APP_COMMAND_VERSION;
	request->command_id = 42;
	request->data_len = 3;
	for (i = 0; i < sizeof(request->provider_id); i++) {
		request->provider_id[i] = i;
	}
	request->data[0] = 0xaa;
	request->data[1] = 0xbb;
	request->data[2] = 0xcc;
}

/* Exercise request validation and reply handling. */
int main(void)
{
	struct lttng_app_command_request request;
	struct lttng_app_command_reply reply;
	size_t i;
	int ret;

	plan_tests(TEST_COUNT);
	reset_stub();
	init_request(&request);

	ok(sizeof(request) == 156, "Application command request is 156 bytes");
	ok(sizeof(reply) == 140, "Application command reply is 140 bytes");
	ok(offsetof(struct lttng_app_command_request, provider_id) == 12 &&
			offsetof(struct lttng_app_command_request, data) == 28,
			"Application command request fields have fixed offsets");
	ok(offsetof(struct lttng_app_command_reply, application_status) == 4 &&
			offsetof(struct lttng_app_command_reply, data) == 12,
			"Application command reply fields have fixed offsets");
	ok(sizeof(((struct lttcomm_session_msg *) 0)->u.app_command) <=
			sizeof(((struct lttcomm_session_msg *) 0)->u),
			"Application command fits in the existing session message union");

	request.version++;
	ret = lttng_app_command(123, &request, &reply);
	ok(ret == -LTTNG_ERR_INVALID && ask_calls == 0,
			"Invalid request version is rejected locally");
	init_request(&request);
	request.data_len = LTTNG_APP_COMMAND_DATA_MAX_LEN + 1;
	ret = lttng_app_command(123, &request, &reply);
	ok(ret == -LTTNG_ERR_INVALID && ask_calls == 0,
			"Oversize request is rejected locally");
	init_request(&request);
	ret = lttng_app_command(0, &request, &reply);
	ok(ret == -LTTNG_ERR_INVALID && ask_calls == 0,
			"Invalid target PID is rejected locally");
	ret = lttng_app_command(123, NULL, &reply);
	ok(ret == -LTTNG_ERR_INVALID && ask_calls == 0,
			"NULL request is rejected locally");
	ret = lttng_app_command(123, &request, NULL);
	ok(ret == -LTTNG_ERR_INVALID && ask_calls == 0,
			"NULL reply is rejected locally");

	stub_reply.application_status = -37;
	stub_reply.data_len = 3;
	stub_reply.data[0] = 0x00;
	stub_reply.data[1] = 0xff;
	stub_reply.data[2] = 0x10;
	memset(&reply, 0, sizeof(reply));
	ret = lttng_app_command(123, &request, &reply);
	ok(ret == 0 && ask_calls == 1,
			"Valid command completes without a tracing session");
	ok(captured_lsm.cmd_type == LTTNG_APP_COMMAND &&
			captured_lsm.domain.type == LTTNG_DOMAIN_NONE &&
			captured_lsm.session.name[0] == '\0' &&
			captured_lsm.fd_count == 0 &&
			captured_lsm.u.app_command.pid == 123,
			"Command message has no session, domain, or file descriptors");
	ok(captured_lsm.u.app_command.request.version == request.version &&
			captured_lsm.u.app_command.request.command_id == request.command_id &&
			captured_lsm.u.app_command.request.data_len == request.data_len &&
			!memcmp(captured_lsm.u.app_command.request.provider_id,
				request.provider_id, sizeof(request.provider_id)) &&
			!memcmp(captured_lsm.u.app_command.request.data, request.data, 3),
			"Command message preserves declared request fields and payload");
	for (i = 3; i < sizeof(captured_lsm.u.app_command.request.data); i++) {
		if (captured_lsm.u.app_command.request.data[i] != 0) {
			break;
		}
	}
	ok(i == sizeof(captured_lsm.u.app_command.request.data) &&
			request.data[3] == 0xa5,
			"Nonzero request tail is zeroed before transmission");
	ok(reply.application_status == -37 && reply.data_len == 3 &&
			reply.data[0] == 0x00 && reply.data[1] == 0xff &&
			reply.data[2] == 0x10,
			"Nonzero application status and reply bytes are returned separately");
	for (i = 3; i < sizeof(reply.data); i++) {
		if (reply.data[i] != 0) {
			break;
		}
	}
	ok(i == sizeof(reply.data) && stub_reply.data[3] == 0x5c,
			"Nonzero reply tail is zeroed at the public API boundary");

	reset_stub();
	init_request(&request);
	ask_result = -LTTNG_ERR_APP_COMMAND_UNKNOWN;
	ret = lttng_app_command(123, &request, &reply);
	ok(ret == -LTTNG_ERR_APP_COMMAND_UNKNOWN,
			"Unknown application command has a distinct transport error");
	reset_stub();
	init_request(&request);
	stub_reply.data_len = 0;
	ret = lttng_app_command(123, &request, &reply);
	ok(ret == 0 && reply.data_len == 0,
			"A valid zero-length reply succeeds after an unknown command");

	reset_stub();
	init_request(&request);
	ask_result = -LTTNG_ERR_NOT_SUPPORTED;
	ret = lttng_app_command(123, &request, &reply);
	ok(ret == -LTTNG_ERR_NOT_SUPPORTED,
			"Unsupported application command transport is propagated");

	reset_stub();
	init_request(&request);
	stub_reply.version++;
	ret = lttng_app_command(123, &request, &reply);
	ok(ret == -LTTNG_ERR_INVALID_PROTOCOL,
			"Invalid reply version is rejected");

	reset_stub();
	init_request(&request);
	stub_reply.data_len = LTTNG_APP_COMMAND_DATA_MAX_LEN + 1;
	ret = lttng_app_command(123, &request, &reply);
	ok(ret == -LTTNG_ERR_INVALID_PROTOCOL,
			"Oversize reply length is rejected");

	reset_stub();
	init_request(&request);
	reply_result = sizeof(stub_reply) - 1;
	ret = lttng_app_command(123, &request, &reply);
	ok(ret == -LTTNG_ERR_INVALID_PROTOCOL,
			"Truncated reply payload is rejected");

	reset_stub();
	init_request(&request);
	ask_result = -LTTNG_ERR_NO_SESSIOND;
	ret = lttng_app_command(123, &request, &reply);
	ok(ret == -LTTNG_ERR_NO_SESSIOND,
			"Session daemon transport errors are propagated");

	return exit_status();
}
