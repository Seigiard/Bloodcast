"""Measure a single instrumented Bloodcast process on macOS."""

import ctypes
import json
import os
import signal
import statistics
import subprocess
import sys
import time


class Usage(ctypes.Structure):
    # Darwin rusage_info_v0 (sys/resource.h). CPU counters use Mach ticks.
    _fields_ = [
        ("uuid", ctypes.c_uint8 * 16),
        ("user", ctypes.c_uint64),
        ("system", ctypes.c_uint64),
        ("wakeups", ctypes.c_uint64),
        ("interrupts", ctypes.c_uint64),
        ("pageins", ctypes.c_uint64),
        ("wired", ctypes.c_uint64),
        ("resident", ctypes.c_uint64),
        ("footprint", ctypes.c_uint64),
        ("start", ctypes.c_uint64),
        ("exit", ctypes.c_uint64),
    ]


lib = ctypes.CDLL(None, use_errno=True)
timebase = (ctypes.c_uint32 * 2)()
if lib.mach_timebase_info(ctypes.byref(timebase)) != 0:
    sys.exit("Cannot read Mach timebase")
NS_PER_TICK = timebase[0] / timebase[1]
MIB = 1024**2


def sample(pid):
    usage = Usage()
    if lib.proc_pid_rusage(pid, 0, ctypes.byref(usage)) != 0:
        error = ctypes.get_errno()
        raise OSError(error, os.strerror(error))
    if not usage.footprint:
        raise ValueError("Missing physical footprint")
    return time.monotonic_ns(), usage.user + usage.system, usage.footprint


def markers(stream):
    for line in stream:
        if not line.startswith(b"BC_"):
            sys.stderr.buffer.write(line)
            continue
        if not line.endswith(b"\n"):
            raise ValueError("Incomplete benchmark marker")
        yield line.decode("ascii").rstrip("\r\n")


def collect(child, started):
    events = markers(child.stderr)

    def expect(name):
        actual = next(events, None)
        if actual != name:
            raise ValueError(f"Expected {name}, got {actual!r}")

    def checkpoint(name):
        expect(name)
        reading = sample(child.pid)
        child.stdin.write(b"+")
        child.stdin.flush()
        return reading

    expect("BC_FIRST")
    launch_ns = time.monotonic_ns() - started
    start_ns, start_cpu, _ = checkpoint("BC_IDLE_START")
    stop_ns, stop_cpu, idle = checkpoint("BC_IDLE_END")
    elapsed_ns = stop_ns - start_ns
    if elapsed_ns < 1_000_000_000 or stop_cpu < start_cpu:
        raise ValueError("Invalid idle interval")

    samples = {"BC_OPEN": [], "BC_SEARCH": []}
    for _ in range(200):
        event = next(events, "")
        name, _, ns = event.partition(" ")
        if name not in samples or not ns.isdecimal() or int(ns) <= 0:
            raise ValueError(f"Missing or invalid latency marker {event!r}")
        samples[name].append(int(ns))

    _, _, end = checkpoint("BC_END")
    if next(events, None) is not None:
        raise ValueError("Unexpected marker after BC_END")

    values = {
        "launch_ms": launch_ns / 1e6,
        "idle_cpu_pct": 100 * (stop_cpu - start_cpu) * NS_PER_TICK / elapsed_ns,
        "idle_mib": idle / MIB,
        "end_mib": end / MIB,
        "growth_mib": (end - idle) / MIB,
    }
    for name, durations in samples.items():
        if len(durations) != 100:
            raise ValueError(f"Expected 100 {name} samples, got {len(durations)}")
        key = name[3:].lower()
        values[f"{key}_median_ms"] = statistics.median(durations) / 1e6
        values[f"{key}_p95_ms"] = sorted(durations)[94] / 1e6
    values["cycles_ns"] = samples
    return values


def timeout(signum, frame):
    raise TimeoutError("Bloodcast benchmark exceeded 60 seconds")


def measure(executable):
    signal.signal(signal.SIGALRM, timeout)
    started = time.monotonic_ns()
    with subprocess.Popen(
        [os.path.abspath(executable)],
        stdin=subprocess.PIPE,
        stdout=subprocess.DEVNULL,
        stderr=subprocess.PIPE,
    ) as child:
        signal.alarm(60)
        try:
            values = collect(child, started)
            _, status, usage = os.wait4(child.pid, 0)
            child.returncode = os.waitstatus_to_exitcode(status)
        finally:
            signal.alarm(0)
            if child.returncode is None:
                child.kill()
                child.wait()
    if child.returncode != 0:
        raise ValueError(f"Bloodcast exited with status {child.returncode}")
    if usage.ru_maxrss <= 0:
        raise ValueError("Missing peak RSS")
    values["peak_rss_mib"] = usage.ru_maxrss / MIB
    return values


if __name__ == "__main__":
    if len(sys.argv) != 2 or sys.platform != "darwin":
        sys.exit("Usage on macOS: python3 measure.py EXECUTABLE")
    try:
        print(json.dumps(measure(sys.argv[1]), sort_keys=True))
    except (OSError, ValueError) as error:
        sys.exit(f"Measurement failed: {error}")
