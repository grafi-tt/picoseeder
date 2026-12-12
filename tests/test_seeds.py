import math
import re
import subprocess
from datetime import datetime
from typing import Any

import msgpack  # type: ignore
from blake3 import blake3


def get_expected(seeds: list[Any], use_single_float: bool) -> str:
    h = blake3(derive_key_context="jp.grafi.picoseeder")
    for s in seeds:
        m = msgpack.packb(s, datetime=True, use_single_float=use_single_float)
        h.update(m)
    return h.hexdigest(length=96)


def to_line_impl(s: Any, strs: list[str]):
    if s is None:
        strs.append("null")
        return
    if s is False:
        strs.append("false")
        return
    if s is True:
        strs.append("true")
        return
    if isinstance(s, int):
        strs.append(str(s))
        return
    if isinstance(s, float):
        strs.append(str(s))
        return
    if isinstance(s, str):
        assert re.search(r"\s", s) is None
        strs.append(s)
        return
    if isinstance(s, bytes):
        strs.append("hex:" + s.hex())
        return
    if isinstance(s, list):
        strs.append("[")
        for v in s:
            to_line_impl(v, strs)
        strs.append("]")
        return
    if isinstance(s, dict):
        strs.append("{")
        for k, v in s.items():
            assert isinstance(k, str)
            to_line_impl(k, strs)
            to_line_impl(v, strs)
        strs.append("}")
        return
    if isinstance(s, datetime):
        if (s.microsecond == 0):
            v = s.strftime("%Y-%m-%dT%H:%M:%SZ")
        else:
            v = s.strftime("%Y-%m-%dT%H:%M:%S.%fZ")
        strs.append("date:" + v)
        return
    assert False


def to_line(seeds: list[Any]) -> str:
    strs: list[str] = []
    for s in seeds:
        to_line_impl(s, strs)
    return " ".join(strs)


def test_seeds(seeds: list[Any], proc: subprocess.Popen, use_single_float=False):
    expected = get_expected(seeds, use_single_float)
    line = to_line(seeds)
    proc.stdin.write(line + "\n");  # type: ignore
    proc.stdin.flush()  # type: ignore
    result = proc.stdout.readline().rstrip("\n")  # type: ignore

    def format_seeds():
        r = repr(seeds)
        if len(r) > 100:
            r = r[:100] + "..."
        return r

    assert result == expected, f"{result} != {expected}: seeds={format_seeds()}"


def run_bool_and_null_tests(proc: subprocess.Popen):
    test_seeds([None], proc)
    test_seeds([False], proc)
    test_seeds([True], proc)


def run_int_tests(proc: subprocess.Popen):
    i = 1
    while i < 2 ** 64:
        test_seeds([i], proc)
        i *= 3
    i = -1
    while i >= -2 ** 63:
        test_seeds([i], proc)
        i *= 3
    test_seeds([0], proc)
    test_seeds([2 ** 32 - 1], proc)
    test_seeds([2 ** 32], proc)
    test_seeds([2 ** 64 - 1], proc)
    test_seeds([-2 ** 31], proc)
    test_seeds([-2 ** 31 - 1], proc)
    test_seeds([-2 ** 63], proc)


def run_floating_point_tests(proc: subprocess.Popen, use_single_float=False):
    test_seeds([math.pi], proc, use_single_float=use_single_float)
    test_seeds([-math.pi], proc, use_single_float=use_single_float)


def run_str_tests(proc: subprocess.Popen):
    s = "a+c_e/g"
    s = s * (2 ** 20 // len(s))
    i = 1
    while i < len(s):
        test_seeds([s[:i]], proc)
        i *= 3


def run_bin_tests(proc: subprocess.Popen):
    buf = bytearray(2 ** 20)
    for i in range(len(buf)):
        buf[i] = i % 251
    b = bytes(buf)
    i = 1
    while i < len(b):
        test_seeds([b[:i]], proc)
        i *= 3


def run_array_tests(proc: subprocess.Popen):
    a = [None, 42, "abc", [], [True]]
    a = a * (2 ** 20 // len(a))
    i = 1
    while i < len(a):
        test_seeds([a[:i]], proc)
        i *= 3


def run_map_tests(proc: subprocess.Popen):
    d = {}
    a = [None, 42, "abc", {}, {"t": True}]
    a = a * (2 ** 20 // len(a))
    i = 1
    while i < len(a):
        d = {f"k{j}": a[j] for j in range(i)}
        test_seeds([a[:i]], proc)
        i *= 3


def run_datetime_tests(proc: subprocess.Popen):
    tests = [
        '2011-11-04T00:05:23Z',
        '2123-01-01T12:34:56Z',
        '9999-01-01T12:34:56Z',
        '1945-08-15T03:00:00Z',
        '2011-11-04T00:05:23.123Z',
        '1945-08-15T03:00:00.123Z',
    ]
    for t in tests:
        test_seeds([datetime.fromisoformat(t)], proc)


def run_tests(proc: subprocess.Popen):
    test_seeds([], proc)
    run_bool_and_null_tests(proc)
    run_int_tests(proc)
    run_floating_point_tests(proc)
    run_str_tests(proc)
    run_bin_tests(proc)
    run_array_tests(proc)
    run_map_tests(proc)
    run_datetime_tests(proc)


def main():
    import sys

    assert len(sys.argv) == 2
    exe_path = sys.argv[1]
    proc = subprocess.Popen([exe_path], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    run_tests(proc)
    proc.stdin.close()
    assert proc.wait() == 0

    proc = subprocess.Popen([exe_path, "--use-single-float"], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    run_floating_point_tests(proc, use_single_float=True)
    proc.stdin.close()
    assert proc.wait() == 0


if __name__ == "__main__":
    main()
