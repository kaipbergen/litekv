#!/usr/bin/env python3
"""Integration test: EXPIRE/PEXPIRE must propagate to replicas as an absolute
PEXPIREAT deadline, not the raw relative command.

If the master forwarded the literal "EXPIRE key 100", a replica would start
that 100-second countdown from whenever *it* gets around to processing the
command, not from when the master did - any propagation delay (network,
backlog replay after a partial resync, etc.) makes the replica's expiry
later than the master's. Propagating a PEXPIREAT with the absolute deadline
instead means both sides expire the key at the same instant regardless of
when the command is applied.

This test acts as a bare-bones fake replica: it does the REPLCONF PSYNC
handshake directly and then inspects the raw RESP bytes the master streams
afterward, rather than spinning up a second litekv process and racing
against real propagation timing (which would be flaky to assert on).

Usage: python3 tests/integration_expire_propagation.py [path-to-litekv-binary]
Exits 0 on success, 1 on failure. Requires the litekv binary to be built
(see build/litekv after `cmake .. && make`).
"""
import os
import socket
import subprocess
import sys
import time

PORT = 16393
AOF_PATH = "/tmp/litekv_it_expire_propagation.aof"


def send_command(sock, *args):
    cmd = f"*{len(args)}\r\n"
    for arg in args:
        cmd += f"${len(str(arg))}\r\n{arg}\r\n"
    sock.sendall(cmd.encode())
    return sock.recv(4096).decode()


def wait_for_port(port, timeout=5.0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        try:
            with socket.create_connection(("127.0.0.1", port), timeout=0.2):
                return True
        except OSError:
            time.sleep(0.05)
    return False


def parse_resp_commands(buf):
    """Parse as many complete top-level RESP arrays as possible out of buf.
    Returns (commands, bytes_consumed); each command is a list of strings.
    """
    commands = []
    pos = 0
    while True:
        if pos >= len(buf) or buf[pos:pos + 1] != b"*":
            break
        end = buf.find(b"\r\n", pos)
        if end == -1:
            break
        count = int(buf[pos + 1:end])
        cursor = end + 2
        args = []
        complete = True
        for _ in range(count):
            if buf[cursor:cursor + 1] != b"$":
                complete = False
                break
            len_end = buf.find(b"\r\n", cursor)
            if len_end == -1:
                complete = False
                break
            length = int(buf[cursor + 1:len_end])
            start = len_end + 2
            if start + length + 2 > len(buf):
                complete = False
                break
            args.append(buf[start:start + length].decode())
            cursor = start + length + 2
        if not complete:
            break
        commands.append(args)
        pos = cursor
    return commands, pos


def read_propagated_commands(sock, deadline):
    buf = b""
    commands = []
    while time.time() < deadline:
        sock.settimeout(max(0.05, deadline - time.time()))
        try:
            chunk = sock.recv(4096)
        except socket.timeout:
            break
        if not chunk:
            break
        buf += chunk
        parsed, consumed = parse_resp_commands(buf)
        commands.extend(parsed)
        buf = buf[consumed:]
        if any(c and c[0] == "PEXPIREAT" for c in commands):
            break
    return commands


def main():
    binary = sys.argv[1] if len(sys.argv) > 1 else "build/litekv"
    if not os.path.isfile(binary):
        print(f"FAIL: litekv binary not found at {binary}")
        return 1

    if os.path.exists(AOF_PATH):
        os.remove(AOF_PATH)

    proc = subprocess.Popen(
        [binary, "--port", str(PORT), "--aof", AOF_PATH],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    try:
        if not wait_for_port(PORT):
            print("FAIL: server did not start listening")
            return 1

        conn = socket.create_connection(("127.0.0.1", PORT))

        # Act as a bare-bones replica: do the PSYNC handshake, then just read
        # whatever the master streams afterward.
        fake_replica = socket.create_connection(("127.0.0.1", PORT))
        handshake = f"*3\r\n$8\r\nREPLCONF\r\n$5\r\nPSYNC\r\n$1\r\n0\r\n"
        fake_replica.sendall(handshake.encode())
        fake_replica.settimeout(2.0)
        fake_replica.recv(4096)  # +FULLRESYNC/+CONTINUE line (+ empty dump, DB is empty)

        resp = send_command(conn, "SET", "foo", "bar")
        assert resp == "+OK\r\n", f"expected SET OK, got {resp!r}"

        before_ms = int(time.time() * 1000)
        resp = send_command(conn, "EXPIRE", "foo", "1000")
        assert resp == ":1\r\n", f"expected EXPIRE to return 1, got {resp!r}"
        after_ms = int(time.time() * 1000)

        commands = read_propagated_commands(fake_replica, time.time() + 3.0)

        for c in commands:
            assert c[0] != "EXPIRE", (
                f"raw EXPIRE was propagated instead of an absolute PEXPIREAT: {commands!r}"
            )

        pexpireat = [c for c in commands if c and c[0] == "PEXPIREAT"]
        assert len(pexpireat) == 1, (
            f"expected exactly one propagated PEXPIREAT, got {commands!r}"
        )
        assert pexpireat[0][1] == "foo", f"expected PEXPIREAT for 'foo', got {pexpireat[0]!r}"
        propagated_at_ms = int(pexpireat[0][2])

        # The propagated deadline must be ~1000s out from when EXPIRE actually ran on
        # the master, not from whenever the replica happens to apply it.
        expected_low = before_ms + 1000 * 1000
        expected_high = after_ms + 1000 * 1000
        assert expected_low <= propagated_at_ms <= expected_high + 50, (
            f"propagated PEXPIREAT deadline {propagated_at_ms} outside expected "
            f"window [{expected_low}, {expected_high}]"
        )

        conn.close()
        fake_replica.close()
        print("PASS: EXPIRE propagates as an absolute PEXPIREAT deadline")
        return 0
    finally:
        proc.terminate()
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            proc.kill()
        if os.path.exists(AOF_PATH):
            os.remove(AOF_PATH)


if __name__ == "__main__":
    sys.exit(main())
