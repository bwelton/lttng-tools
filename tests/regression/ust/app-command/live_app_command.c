/*
 * SPDX-License-Identifier: LGPL-2.1-only
 */

#define LTTNG_UST_TRACEPOINT_DEFINE
#define LTTNG_UST_TRACEPOINT_CREATE_PROBES
#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <lttng/ust-app-command.h>

#include "live_app_tp.h"

static const uint8_t provider_id[16] = {
	0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77,
	0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff,
};

/* Echo declared bytes and poison every unused reply byte. */
static int32_t echo_command(uint32_t version, const uint8_t *data,
		uint32_t data_len, uint8_t *reply_data, uint32_t reply_capacity,
		uint32_t *reply_len, void *userdata)
{
	(void) userdata;
	if (version != LTTNG_UST_APP_COMMAND_VERSION || data_len > reply_capacity) {
		return -100;
	}
	memset(reply_data, 0xa5, reply_capacity);
	if (data_len) {
		memcpy(reply_data, data, data_len);
	}
	*reply_len = data_len;
	return 91;
}

/* Reply after the socket timeout with a distinct status and payload. */
static int32_t delayed_command(uint32_t version, const uint8_t *data,
		uint32_t data_len, uint8_t *reply_data, uint32_t reply_capacity,
		uint32_t *reply_len, void *userdata)
{
	struct timespec delay = { .tv_sec = 7, .tv_nsec = 0 };

	(void) version;
	(void) data;
	(void) data_len;
	(void) userdata;
	while (nanosleep(&delay, &delay) && errno == EINTR) {
	}
	if (reply_capacity < 3) {
		return -101;
	}
	memset(reply_data, 0xdd, reply_capacity);
	reply_data[0] = 0xba;
	reply_data[1] = 0xad;
	reply_data[2] = 0x00;
	*reply_len = 3;
	return 92;
}

int main(int argc, char **argv)
{
	int no_callback = argc == 2 && strcmp(argv[1], "--no-callback") == 0;
	sigset_t signals;
	int sig;

	if (argc > 2 || (argc == 2 && !no_callback)) {
		fprintf(stderr, "usage: %s [--no-callback]\n", argv[0]);
		return 2;
	}
	if (!no_callback) {
		if (lttng_ust_app_command_register(provider_id, 7, echo_command, NULL) ||
				lttng_ust_app_command_register(provider_id, 8, delayed_command, NULL)) {
			fprintf(stderr, "callback registration failed\n");
			return 1;
		}
	}
	sigemptyset(&signals);
	sigaddset(&signals, SIGTERM);
	sigaddset(&signals, SIGINT);
	sigaddset(&signals, SIGUSR1);
	if (pthread_sigmask(SIG_BLOCK, &signals, NULL)) {
		fprintf(stderr, "pthread_sigmask failed\n");
		return 1;
	}
	printf("READY pid=%ld\n", (long) getpid());
	fflush(stdout);
	for (;;) {
		if (sigwait(&signals, &sig)) {
			fprintf(stderr, "sigwait failed\n");
			return 1;
		}
		if (sig == SIGUSR1) {
			lttng_ust_tracepoint(live_app, heartbeat, 42);
			continue;
		}
		break;
	}
	if (!no_callback) {
		if (lttng_ust_app_command_unregister(provider_id, 8) ||
				lttng_ust_app_command_unregister(provider_id, 7)) {
			fprintf(stderr, "callback unregistration failed\n");
			return 1;
		}
	}
	return 0;
}
