"""Exercise the monitor through its public TCP protocol."""

import json
import socket
import subprocess
import time


def connect(process):
    deadline = time.monotonic() + 5
    while True:
        assert process.poll() is None, "monitor stopped before accepting connections"
        try:
            return socket.create_connection(("127.0.0.1", 9892), timeout=2)
        except ConnectionRefusedError:
            if time.monotonic() >= deadline:
                raise
            time.sleep(0.05)


def snapshot(connection):
    connection.sendall(b"status")
    data = bytearray()
    while not data.endswith(b"\0"):
        chunk = connection.recv(4096)
        assert chunk, "connection closed before the JSON terminator"
        data.extend(chunk)
    return json.loads(data[:-1])


def validate(data):
    assert set(data) == {"BOARD_INFO", "CPU_INFO", "DISK_INFO", "RAM_INFO", "NETWORK_INFO"}
    assert data["BOARD_INFO"]["linux_version"]
    cpus = data["CPU_INFO"]
    assert cpus[0]["CPU_ID"] == "0"
    assert len({cpu["CPU_ID"] for cpu in cpus}) == len(cpus)
    assert all(0 <= float(cpu["usage"]) <= 100 for cpu in cpus)
    ram = data["RAM_INFO"]
    assert 0 <= int(ram["used"]) <= int(ram["total"])
    assert int(ram["total"]) > 0
    assert int(data["NETWORK_INFO"]["receive_per_second"]) >= 0
    assert int(data["NETWORK_INFO"]["transmit_per_second"]) >= 0


with subprocess.Popen(["./hwmoniter", "lo"]) as process:
    try:
        with connect(process) as connection:
            validate(snapshot(connection))
            time.sleep(1.2)
            validate(snapshot(connection))
        with connect(process) as connection:
            validate(snapshot(connection))
    finally:
        if process.poll() is None:
            process.terminate()
            process.wait(timeout=5)
    assert process.returncode == 0
