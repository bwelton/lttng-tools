/*
 * SPDX-License-Identifier: LGPL-2.1-only
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <lttng/app-command.h>
#include <popt.h>

#include "command.h"

int lttng_opt_quiet;
int lttng_opt_verbose;
int lttng_opt_mi;

static int transport_calls;
static int request_ok;

void lttng_abort_on_error(void)
{
}

/* Validate the parsed request and return a fixed application reply. */
int lttng_app_command(pid_t pid,
		const struct lttng_app_command_request *request,
		struct lttng_app_command_reply *reply)
{
	size_t i;

	transport_calls++;
	request_ok = pid == 123 && request->version == 1 &&
			request->command_id == 42;
	if (request->data_len == 1) {
		request_ok = request_ok && request->data[0] == 0x5a;
	} else if (request->data_len == 3) {
		request_ok = request_ok && request->data[0] == 0xaa &&
				request->data[1] == 0xbb && request->data[2] == 0xcc;
	} else if (request->data_len == 128) {
		for (i = 0; i < request->data_len; i++) {
			request_ok = request_ok && request->data[i] == i;
		}
	} else {
		request_ok = request_ok && request->data_len == 0;
	}
	for (i = 0; i < sizeof(request->provider_id); i++) {
		request_ok = request_ok && request->provider_id[i] == i;
	}
	memset(reply, 0, sizeof(*reply));
	reply->version = 1;
	reply->application_status = -19;
	reply->data_len = 3;
	reply->data[0] = 0x00;
	reply->data[1] = 0xff;
	reply->data[2] = 0x10;
	return 0;
}

const char *lttng_strerror(int code)
{
	static char message[64];

	snprintf(message, sizeof(message), "scripted transport error %d", code);
	return message;
}

int show_cmd_help(const char *cmd_name, const char *help_msg)
{
	return 0;
}

void list_cmd_options(FILE *ofp, struct poptOption *options)
{
}

int main(int argc, const char **argv)
{
	const char *mi = getenv("APP_COMMAND_TEST_MI");
	int ret;

	if (mi && !strcmp(mi, "1")) {
		lttng_opt_mi = LTTNG_MI_XML;
	}
	ret = cmd_app_command(argc, argv);
	fprintf(stderr, "transport_calls=%d request_ok=%d\n",
			transport_calls, request_ok);
	return ret < 0 ? -ret : ret;
}
