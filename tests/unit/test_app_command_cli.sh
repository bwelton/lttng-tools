#!/bin/bash
# SPDX-License-Identifier: GPL-2.0-only

set -u
CLI=${APP_COMMAND_CLI:-./test_app_command_cli}
PROVIDER=000102030405060708090a0b0c0d0e0f
failures=0
checks=0

expect_invalid() {
	local name=$1
	local stdout stderr status
	shift
	checks=$((checks + 1))
	stdout=$(mktemp "${TMPDIR:-/tmp}/app-command-stdout.XXXXXX")
	stderr=$(mktemp "${TMPDIR:-/tmp}/app-command-stderr.XXXXXX")
	set +e
	"$CLI" "$@" >"$stdout" 2>"$stderr"
	status=$?
	set -e
	if [ "$status" -eq 0 ] || ! grep -q 'transport_calls=0' "$stderr"; then
		echo "not ok $checks - $name (status=$status)"
		cat "$stdout" "$stderr"
		failures=$((failures + 1))
	else
		echo "ok $checks - $name"
	fi
	rm -f "$stdout" "$stderr"
}

expect_valid() {
	local name=$1
	local stdout stderr status
	shift
	checks=$((checks + 1))
	stdout=$(mktemp "${TMPDIR:-/tmp}/app-command-valid-out.XXXXXX")
	stderr=$(mktemp "${TMPDIR:-/tmp}/app-command-valid-err.XXXXXX")
	set +e
	"$CLI" "$@" >"$stdout" 2>"$stderr"
	status=$?
	set -e
	if [ "$status" -eq 0 ] && \
			[ "$(cat "$stdout")" = $'application_status=-19\nreply_hex=00ff10' ] && \
			grep -q 'transport_calls=1 request_ok=1' "$stderr"; then
		echo "ok $checks - $name"
	else
		echo "not ok $checks - $name (status=$status)"
		cat "$stdout" "$stderr"
		failures=$((failures + 1))
	fi
	rm -f "$stdout" "$stderr"
}

set -e
expect_valid 'valid request and stable output' --pid 123 --provider-id "$PROVIDER" --command-id 42 --request-hex aabbcc
expect_valid 'omitted request payload' --pid 123 --provider-id "$PROVIDER" --command-id 42
expect_valid 'empty request payload' --pid 123 --provider-id "$PROVIDER" --command-id 42 --request-hex ""
expect_valid 'one-byte request payload' --pid 123 --provider-id "$PROVIDER" --command-id 42 --request-hex 5a
expect_valid 'maximum request payload' --pid 123 --provider-id "$PROVIDER" --command-id 42 --request-hex "$(python3 -c 'print(bytes(range(128)).hex())')"

expect_invalid 'odd request hex' --pid 123 --provider-id "$PROVIDER" --command-id 42 --request-hex a
expect_invalid 'invalid request hex' --pid 123 --provider-id "$PROVIDER" --command-id 42 --request-hex 0g
expect_invalid 'oversize request hex' --pid 123 --provider-id "$PROVIDER" --command-id 42 --request-hex "$(python3 -c 'print("ab" * 129)')"
expect_invalid 'short provider ID' --pid 123 --provider-id 00 --command-id 42
expect_invalid 'long provider ID' --pid 123 --provider-id "${PROVIDER}00" --command-id 42
expect_invalid 'invalid provider ID' --pid 123 --provider-id 000102030405060708090a0b0c0d0e0g --command-id 42
expect_invalid 'zero PID' --pid 0 --provider-id "$PROVIDER" --command-id 42
expect_invalid 'negative PID' --pid -1 --provider-id "$PROVIDER" --command-id 42
expect_invalid 'nonnumeric PID' --pid abc --provider-id "$PROVIDER" --command-id 42
expect_invalid 'PID overflow' --pid 2147483648 --provider-id "$PROVIDER" --command-id 42
expect_invalid 'negative command ID' --pid 123 --provider-id "$PROVIDER" --command-id -1
expect_invalid 'command ID overflow' --pid 123 --provider-id "$PROVIDER" --command-id 4294967296
expect_invalid 'nonnumeric command ID' --pid 123 --provider-id "$PROVIDER" --command-id abc
expect_invalid 'missing required options' --pid 123
expect_invalid 'unexpected positional argument' --pid 123 --provider-id "$PROVIDER" --command-id 42 extra

checks=$((checks + 1))
stdout=$(mktemp "${TMPDIR:-/tmp}/app-command-mi-out.XXXXXX")
stderr=$(mktemp "${TMPDIR:-/tmp}/app-command-mi-err.XXXXXX")
set +e
APP_COMMAND_TEST_MI=1 "$CLI" --pid 123 --provider-id "$PROVIDER" --command-id 42 >"$stdout" 2>"$stderr"
status=$?
set -e
if [ "$status" -eq 93 ] && ! grep -q 'application_status=' "$stdout" && \
		grep -q 'Machine interface output is not supported' "$stderr" && \
		grep -q 'transport_calls=0' "$stderr"; then
	echo "ok $checks - MI/XML is rejected before sending a command"
else
	echo "not ok $checks - MI/XML is rejected before sending a command (status=$status)"
	cat "$stdout" "$stderr"
	failures=$((failures + 1))
fi
rm -f "$stdout" "$stderr"

echo "1..$checks"
if [ "$failures" -ne 0 ]; then
	echo "$failures CLI checks failed"
	exit 1
fi
