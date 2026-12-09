/*
 * SPDX-License-Identifier: GPL-2.0-only
 */

#define _LGPL_SOURCE
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <popt.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <lttng/lttng.h>

#include "../command.h"

#ifdef LTTNG_EMBED_HELP
static const char help_msg[] =
#include <lttng-app-command.1.h>
;
#endif

static char *opt_pid;
static char *opt_provider_id;
static char *opt_command_id;
static char *opt_request_hex;

enum {
	OPT_HELP = 1,
	OPT_LIST_OPTIONS,
};

static struct poptOption long_options[] = {
	/* { longName, shortName, argInfo, argPtr, value, descrip, argDesc, } */
	{ "help",          'h', POPT_ARG_NONE,   0, OPT_HELP, 0, 0, },
	{ "pid",           'p', POPT_ARG_STRING, &opt_pid, 0, 0, 0, },
	{ "provider-id",     0, POPT_ARG_STRING, &opt_provider_id, 0, 0, 0, },
	{ "command-id",      0, POPT_ARG_STRING, &opt_command_id, 0, 0, 0, },
	{ "request-hex",     0, POPT_ARG_STRING, &opt_request_hex, 0, 0, 0, },
	{ "list-options",    0, POPT_ARG_NONE, NULL, OPT_LIST_OPTIONS, 0, 0, },
	{ 0, 0, 0, 0, 0, 0, 0, },
};

/* Parse a decimal unsigned 32-bit value without accepting trailing text. */
static int parse_u32(const char *str, uint32_t *value)
{
	unsigned long long parsed;
	char *end = NULL;
	size_t i;
	int ret = -1;

	if (!str || str[0] == '\0') {
		goto end;
	}
	for (i = 0; str[i] != '\0'; i++) {
		if (!isdigit((unsigned char) str[i])) {
			goto end;
		}
	}

	errno = 0;
	parsed = strtoull(str, &end, 10);
	if (errno || !end || *end != '\0' || parsed > UINT32_MAX) {
		goto end;
	}

	*value = parsed;
	ret = 0;
end:
	return ret;
}

/* Convert one hexadecimal digit to its numeric value. */
static int hex_value(char c)
{
	if (c >= '0' && c <= '9') {
		return c - '0';
	}
	if (c >= 'a' && c <= 'f') {
		return c - 'a' + 10;
	}
	if (c >= 'A' && c <= 'F') {
		return c - 'A' + 10;
	}
	return -1;
}

/* Parse exactly output_len bytes from a hexadecimal string. */
static int parse_hex(const char *hex, uint8_t *output, size_t output_len)
{
	size_t i;
	int ret = -1;

	if (!hex || strlen(hex) != output_len * 2) {
		goto end;
	}
	for (i = 0; i < output_len; i++) {
		const int high = hex_value(hex[i * 2]);
		const int low = hex_value(hex[i * 2 + 1]);

		if (high < 0 || low < 0) {
			goto end;
		}
		output[i] = (uint8_t) ((high << 4) | low);
	}
	ret = 0;
end:
	return ret;
}

/* Parse the optional request payload, including its length bound. */
static int parse_request_data(const char *hex,
		struct lttng_app_command_request *request)
{
	size_t hex_len;
	int ret = -1;

	if (!hex) {
		request->data_len = 0;
		ret = 0;
		goto end;
	}

	hex_len = strlen(hex);
	if ((hex_len % 2) != 0 ||
			hex_len > LTTNG_APP_COMMAND_DATA_MAX_LEN * 2) {
		goto end;
	}
	request->data_len = hex_len / 2;
	ret = parse_hex(hex, request->data, request->data_len);
end:
	return ret;
}

/* Run the app-command command line action. */
int cmd_app_command(int argc, const char **argv)
{
	struct lttng_app_command_request request = {
		.version = LTTNG_APP_COMMAND_VERSION,
	};
	struct lttng_app_command_reply reply = {};
	poptContext pc;
	uint32_t pid;
	uint32_t command_id;
	const char *leftover;
	size_t i;
	int opt;
	int ret = CMD_SUCCESS;

	pc = poptGetContext(NULL, argc, argv, long_options, 0);
	poptReadDefaultConfig(pc, 0);

	while ((opt = poptGetNextOpt(pc)) != -1) {
		switch (opt) {
		case OPT_HELP:
			SHOW_HELP();
			goto end;
		case OPT_LIST_OPTIONS:
			list_cmd_options(stdout, long_options);
			goto end;
		default:
			ERR("Invalid option: %s", poptBadOption(pc, 0));
			ret = CMD_UNDEFINED;
			goto end;
		}
	}

	leftover = poptGetArg(pc);
	if (leftover) {
		ERR("Unknown argument: %s", leftover);
		ret = CMD_UNDEFINED;
		goto end;
	}
	if (lttng_opt_mi) {
		ERR("Machine interface output is not supported by the app-command command");
		ret = -LTTNG_ERR_MI_NOT_IMPLEMENTED;
		goto end;
	}
	if (!opt_pid || !opt_provider_id || !opt_command_id) {
		ERR("The --pid, --provider-id, and --command-id options are required");
		ret = -LTTNG_ERR_INVALID;
		goto end;
	}
	if (parse_u32(opt_pid, &pid) || pid == 0 || pid > INT_MAX) {
		ERR("Invalid target PID: %s", opt_pid);
		ret = -LTTNG_ERR_INVALID;
		goto end;
	}
	if (parse_u32(opt_command_id, &command_id)) {
		ERR("Invalid command ID: %s", opt_command_id);
		ret = -LTTNG_ERR_INVALID;
		goto end;
	}
	if (parse_hex(opt_provider_id, request.provider_id,
			sizeof(request.provider_id))) {
		ERR("The provider ID must contain exactly 32 hexadecimal digits");
		ret = -LTTNG_ERR_INVALID;
		goto end;
	}
	if (parse_request_data(opt_request_hex, &request)) {
		ERR("The request payload must be even-length hexadecimal data of at most 128 bytes");
		ret = -LTTNG_ERR_INVALID;
		goto end;
	}
	request.command_id = command_id;

	ret = lttng_app_command((pid_t) pid, &request, &reply);
	if (ret < 0) {
		ERR("%s", lttng_strerror(ret));
		goto end;
	}

	printf("application_status=%" PRId32 "\n", reply.application_status);
	printf("reply_hex=");
	for (i = 0; i < reply.data_len; i++) {
		printf("%02x", reply.data[i]);
	}
	printf("\n");
	ret = CMD_SUCCESS;

end:
	poptFreeContext(pc);
	return ret;
}
