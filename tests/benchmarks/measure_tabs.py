"""Sample private bytes and working sets of an editor probe and its Windows child processes."""

import argparse
import ctypes as ct
from ctypes import wintypes as wt
import json
import queue
import re
import statistics
import subprocess
import sys
import threading
import time


class ProcessEntry(ct.Structure):
    _fields_ = [
        ("dwSize", wt.DWORD), ("cntUsage", wt.DWORD), ("th32ProcessID", wt.DWORD),
        ("th32DefaultHeapID", ct.c_size_t), ("th32ModuleID", wt.DWORD),
        ("cntThreads", wt.DWORD), ("th32ParentProcessID", wt.DWORD),
        ("pcPriClassBase", wt.LONG), ("dwFlags", wt.DWORD), ("szExeFile", wt.WCHAR * 260),
    ]


class MemoryCounters(ct.Structure):
    _fields_ = [("cb", wt.DWORD), ("PageFaultCount", wt.DWORD)] + [
        (name, ct.c_size_t) for name in (
            "PeakWorkingSetSize", "WorkingSetSize", "QuotaPeakPagedPoolUsage",
            "QuotaPagedPoolUsage", "QuotaPeakNonPagedPoolUsage", "QuotaNonPagedPoolUsage",
            "PagefileUsage", "PeakPagefileUsage", "PrivateUsage",
        )
    ]


kernel = ct.WinDLL("kernel32", use_last_error=True)
psapi = ct.WinDLL("psapi", use_last_error=True)


def bind(function, result, *args):
    function.restype = result
    function.argtypes = args
    return function


snapshot = bind(kernel.CreateToolhelp32Snapshot, wt.HANDLE, wt.DWORD, wt.DWORD)
first = bind(kernel.Process32FirstW, wt.BOOL, wt.HANDLE, ct.POINTER(ProcessEntry))
next_entry = bind(kernel.Process32NextW, wt.BOOL, wt.HANDLE, ct.POINTER(ProcessEntry))
open_process = bind(kernel.OpenProcess, wt.HANDLE, wt.DWORD, wt.BOOL, wt.DWORD)
close_handle = bind(kernel.CloseHandle, wt.BOOL, wt.HANDLE)
read_memory = bind(psapi.GetProcessMemoryInfo, wt.BOOL, wt.HANDLE, ct.POINTER(MemoryCounters), wt.DWORD)


def descendants(root):
    handle = snapshot(0x2, 0)  # TH32CS_SNAPPROCESS
    if handle == wt.HANDLE(-1).value:
        raise ct.WinError(ct.get_last_error())
    children = {}
    entry = ProcessEntry()
    entry.dwSize = ct.sizeof(entry)
    try:
        if not first(handle, ct.byref(entry)):
            raise ct.WinError(ct.get_last_error())
        while True:
            children.setdefault(entry.th32ParentProcessID, []).append(entry.th32ProcessID)
            if not next_entry(handle, ct.byref(entry)):
                if ct.get_last_error() != 18:  # ERROR_NO_MORE_FILES
                    raise ct.WinError(ct.get_last_error())
                break
    finally:
        close_handle(handle)
    found = set()
    pending = [root]
    while pending:
        pid = pending.pop()
        if pid not in found:
            found.add(pid)
            pending.extend(children.get(pid, ()))
    return sorted(found)


def memory(pid):
    handle = open_process(0x0400 | 0x0010, False, pid)  # QUERY_INFORMATION | VM_READ
    if not handle:
        raise ct.WinError(ct.get_last_error())
    try:
        counters = MemoryCounters()
        counters.cb = ct.sizeof(counters)
        if not read_memory(handle, ct.byref(counters), counters.cb):
            raise ct.WinError(ct.get_last_error())
        return counters.PrivateUsage, counters.WorkingSetSize
    finally:
        close_handle(handle)


def run(executable, tabs):
    proc = subprocess.Popen([executable, "--tabs", str(tabs)], stdout=subprocess.PIPE,
                            text=True, errors="replace")
    ready = queue.Queue()

    def read_output():
        for line in proc.stdout:
            print(line, end="", file=sys.stderr, flush=True)
            if line.startswith("READY "):
                ready.put((time.monotonic(), line.strip()))
        ready.put(None)

    reader = threading.Thread(target=read_output, daemon=True)
    reader.start()
    try:
        event = ready.get(timeout=120)
        if event is None:
            raise RuntimeError("probe exited without READY")
        start, line = event
        match = re.fullmatch(r"READY tabs=(\d+) chars_per_tab=(\d+) web_views=(\d+) pid=(\d+)", line)
        if not match:
            raise RuntimeError("malformed READY record")
        actual, chars, views, pid = map(int, match.groups())
        if (actual, chars, pid) != (tabs, 10000, proc.pid):
            raise RuntimeError("READY metadata mismatch")
        samples = []
        for second in range(1, 8):
            time.sleep(max(0, start + second - time.monotonic()))
            if proc.poll() is not None:
                raise RuntimeError("probe exited before sampling completed")
            pids = descendants(pid)
            if views and len(pids) < 2:
                raise RuntimeError("WebEngine views present but no child process observed")
            readings = [memory(child) for child in pids]
            if any(private <= 0 or working <= 0 for private, working in readings):
                raise RuntimeError("invalid process memory counters")
            samples.append({
                "elapsed_s": round(time.monotonic() - start, 3),
                "process_count": len(pids), "pids": pids,
                "private_bytes": sum(row[0] for row in readings),
                "working_set_bytes": sum(row[1] for row in readings),
            })
        if proc.wait(timeout=30) != 0:
            raise RuntimeError(f"probe exited with code {proc.returncode}")
        reader.join(timeout=2)
        return {
            "tabs": tabs, "chars_per_tab": chars, "web_views": views, "root_pid": pid,
            "samples": samples,
            **{f"median_{key}": statistics.median(s[key] for s in samples)
               for key in ("private_bytes", "working_set_bytes", "process_count")},
        }
    finally:
        if proc.poll() is None:
            proc.terminate()
            proc.wait(timeout=10)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("executable")
    parser.add_argument("tabs", type=int)
    args = parser.parse_args()
    print(json.dumps(run(args.executable, args.tabs)))
