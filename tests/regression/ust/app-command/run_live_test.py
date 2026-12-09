#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only

import os
import select
import shutil
import signal
import subprocess
import tempfile
import time
from pathlib import Path

TEST_PATH = Path(__file__).resolve().parent
TOP_BUILD_DIR = TEST_PATH.parents[3]
LTTNG = str(TOP_BUILD_DIR / 'src/bin/lttng/lttng')
SESSIOND = str(TOP_BUILD_DIR / 'src/bin/lttng-sessiond/lttng-sessiond')
CONSUMERD = str(TOP_BUILD_DIR / 'src/bin/lttng-consumerd/lttng-consumerd')
APPLICATION = str(TEST_PATH / 'live_app_command')
PROVIDER = '00112233445566778899aabbccddeeff'
ENV = dict(os.environ)
TEST_COUNT = 13
current_test = 0


def pass_test(description):
    global current_test
    current_test += 1
    print(f'ok {current_test} - {description}', flush=True)


def run(args, check=True, timeout=20):
    result = subprocess.run(args, env=ENV, text=True,
                            capture_output=True, timeout=timeout)
    if check and result.returncode:
        raise RuntimeError(f"command failed {args}: rc={result.returncode}\n{result.stdout}\n{result.stderr}")
    return result


def start(args, stdout=subprocess.PIPE):
    env = ENV.copy()
    env['LTTNG_UST_REGISTER_TIMEOUT'] = '-1'
    return subprocess.Popen(args, env=env, stdout=stdout,
                            stderr=subprocess.STDOUT, text=True)


def ready(process):
    deadline = time.monotonic() + 10
    while time.monotonic() < deadline:
        remaining = max(0.01, deadline - time.monotonic())
        readable, _, _ = select.select([process.stdout], [], [], remaining)
        if process.stdout in readable:
            line = process.stdout.readline().strip()
            if line.startswith('READY pid='):
                return int(line.split('=')[1])
            raise RuntimeError(f'unexpected application output: {line}')
        if process.poll() is not None:
            raise RuntimeError(f'application exited {process.returncode}: {process.stdout.read()}')
    raise TimeoutError('application readiness timeout')


def stop(process):
    if process.poll() is None:
        process.send_signal(signal.SIGTERM)
    try:
        return process.wait(timeout=10)
    except subprocess.TimeoutExpired:
        process.kill()
        return process.wait(timeout=5)


def command(pid, command_id=7, request=None, check=True, timeout=20):
    args = [LTTNG, 'app-command', '--pid', str(pid), '--provider-id', PROVIDER,
            '--command-id', str(command_id)]
    if request is not None:
        args += ['--request-hex', request]
    return run(args, check=check, timeout=timeout)


def expect_valid(pid, request='0001ff'):
    result = command(pid, request=request)
    expected = f'application_status=91\nreply_hex={request}\n'
    if result.stdout != expected:
        raise RuntimeError(f'unexpected valid response: {result.stdout!r}\n{result.stderr}')
    return result


def main():
    root = Path(tempfile.mkdtemp(prefix='lttng-app-command-'))
    ENV['LTTNG_HOME'] = str(root)
    ENV['LTTNG_SESSION_CONFIG_XSD_PATH'] = str(TOP_BUILD_DIR / 'src/common/config')
    session_log = open(root / 'sessiond.log', 'w')
    sessiond = start([SESSIOND, '--no-kernel', '--consumerd64-path', CONSUMERD],
                     stdout=session_log)
    app = None
    no_callback = None
    try:
        print(f'1..{TEST_COUNT}', flush=True)
        deadline = time.monotonic() + 15
        while True:
            result = run([LTTNG, '-n', 'list'], check=False)
            if result.returncode == 0:
                break
            if sessiond.poll() is not None or time.monotonic() > deadline:
                raise RuntimeError(f'sessiond failed: {result.stdout}\n{result.stderr}')
            time.sleep(0.05)

        app = start([APPLICATION])
        pid = ready(app)
        pass_test(f'application ready pid={pid} with no tracing session')

        expect_valid(pid)
        pass_test('valid command without a tracing session')
        result = command(pid, request='')
        if result.stdout != 'application_status=91\nreply_hex=\n':
            raise RuntimeError(f'zero-length response mismatch: {result.stdout!r}')
        pass_test('zero-length request and reply')
        expect_valid(pid, 'a5' * 128)
        pass_test('maximum-size binary request and reply with poisoned tail')

        result = command(pid, command_id=6, check=False)
        if result.returncode == 0 or 'Unknown application command' not in result.stdout + result.stderr:
            raise RuntimeError(f'unknown command mismatch: {result.stdout}\n{result.stderr}')
        pass_test('unknown command has a distinct error')
        expect_valid(pid, '00ff00')
        pass_test('valid command after unknown command')

        result = command(999999, check=False)
        if result.returncode == 0:
            raise RuntimeError('nonexistent PID unexpectedly succeeded')
        pass_test('nonexistent PID rejected')

        for request in ('0', 'zz', '00' * 129):
            result = command(pid, request=request, check=False)
            if result.returncode == 0:
                raise RuntimeError(f'invalid request accepted: {request}')
        pass_test('odd, nonhex, and oversized CLI payloads rejected')

        result = run([LTTNG, '--mi', 'xml', 'app-command', '--pid', str(pid),
                      '--provider-id', PROVIDER, '--command-id', '7'], check=False)
        if result.returncode != 93 or 'application_status=' in result.stdout or \
                'Machine interface output is not supported' not in result.stderr:
            raise RuntimeError(f'MI/XML was not rejected before the command: {result.stdout}\n{result.stderr}')
        pass_test('MI/XML rejected before sending a command')

        no_callback = start([APPLICATION, '--no-callback'])
        no_callback_pid = ready(no_callback)
        result = command(no_callback_pid, check=False)
        if result.returncode == 0:
            raise RuntimeError('application without callback unexpectedly succeeded')
        pass_test('empty callback registry rejected')
        stop(no_callback)
        no_callback = None

        started = time.monotonic()
        result = command(pid, command_id=8, check=False, timeout=15)
        elapsed = time.monotonic() - started
        if result.returncode == 0 or elapsed > 12:
            raise RuntimeError(f'delayed command unexpectedly succeeded: {elapsed} {result.stdout}\n{result.stderr}')
        pass_test(f'delayed callback rejected in {elapsed:.2f}s')
        deadline = time.monotonic() + 20
        while True:
            result = command(pid, request='123456', check=False)
            if result.returncode == 0:
                if result.stdout != 'application_status=91\nreply_hex=123456\n':
                    raise RuntimeError(f'stale reply after timeout: {result.stdout}\n{result.stderr}')
                break
            if time.monotonic() > deadline:
                raise RuntimeError(f'application did not reconnect: {result.stdout}\n{result.stderr}')
            time.sleep(0.1)
        pass_test('reconnect has no stale delayed reply')

        trace = root / 'trace'
        run([LTTNG, 'create', 'app-command-live', '-o', str(trace)])
        run([LTTNG, 'enable-channel', '-u', 'channel0', '--subbuf-size', '65536', '--num-subbuf', '8'])
        run([LTTNG, 'enable-event', '-u', '-c', 'channel0', 'live_app:heartbeat'])
        run([LTTNG, 'start'])
        app.send_signal(signal.SIGUSR1)
        time.sleep(0.2)
        stopped = run([LTTNG, 'stop'])
        if 'discarded' in stopped.stdout.lower() or 'discarded' in stopped.stderr.lower():
            raise RuntimeError(f'unexpected discarded events: {stopped.stdout}\n{stopped.stderr}')
        run([LTTNG, 'destroy'])
        metadata = list(trace.rglob('metadata'))
        if not metadata:
            raise RuntimeError('no local trace metadata')
        decoded = run(['babeltrace2'] + [str(path.parent) for path in metadata])
        if decoded.stdout.count('live_app:heartbeat') != 1:
            raise RuntimeError(f'heartbeat count mismatch: {decoded.stdout}')
        pass_test('normal UST tracing after application commands')

        if stop(app) != 0:
            raise RuntimeError('test application did not exit cleanly')
        app = None
        stop(sessiond)
        sessiond = None
        print('# LIVE_APP_COMMAND_PASS', flush=True)
    finally:
        if no_callback is not None:
            stop(no_callback)
        if app is not None:
            stop(app)
        if sessiond is not None:
            stop(sessiond)
        session_log.close()
        shutil.rmtree(root, ignore_errors=True)


if __name__ == '__main__':
    main()
