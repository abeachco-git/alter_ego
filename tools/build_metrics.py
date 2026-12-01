#!/usr/bin/env python3
"""Compiler-cache snapshots and optional per-invocation timing for Linux CI."""
import json
import os
from pathlib import Path
import re
import resource
import subprocess
import sys
import tempfile
import time

ROOT = Path(os.environ.get("GITHUB_WORKSPACE", Path.cwd())).resolve()
OUT = ROOT / "build-metrics"


def snapshot(workload):
    counters = {}
    for line in subprocess.check_output(["ccache", "--print-stats"], text=True).splitlines():
        key, value = line.split()
        counters[key] = int(value)
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / (workload + ".json")).write_text(json.dumps({
        "workload": workload, "commit": os.environ.get("GITHUB_SHA"),
        "ccache_version": subprocess.check_output(["ccache", "--version"], text=True).splitlines()[0],
        "max_size": os.environ.get("CCACHE_MAXSIZE"), "counters": counters,
    }, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    subprocess.run(["ccache", "--show-stats"], check=True)


def profile(command):
    work = os.environ.get("AE_PROFILE_WORKLOAD", "manual")
    if not re.fullmatch(r"[a-zA-Z0-9_-]+", work):
        raise ValueError("invalid workload label")
    directory = OUT / "translation-units" / work
    directory.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="ae-compiler-") as tmp:
        stats = Path(tmp) / "stats"
        start = time.monotonic()
        result = subprocess.run(command, env=dict(os.environ, CCACHE_STATSLOG=str(stats)))
        elapsed = time.monotonic() - start
        source = None
        if "-c" in command:
            index = command.index("-c") + 1
            if index < len(command):
                path = Path(command[index]).resolve()
                if path.is_relative_to(ROOT):
                    source = path.relative_to(ROOT).as_posix()
        # Keep only counter names, not compiler commands or arbitrary log text.
        counters = []
        if stats.exists():
            counters = [line.strip() for line in stats.read_text(errors="replace").splitlines()
                        if re.fullmatch(r"[a-z][a-z0-9_]*", line.strip())]
        with tempfile.NamedTemporaryFile(mode="w", suffix=".json", prefix="compile-",
                                         dir=directory, delete=False, encoding="utf-8") as out:
            json.dump({"source": source, "seconds": elapsed,
                       "peak_child_rss_kib": resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss,
                       "ccache_counters": counters, "returncode": result.returncode}, out)
            out.write("\n")
        return result.returncode


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "snapshot":
        snapshot(sys.argv[2])
    elif len(sys.argv) >= 4 and sys.argv[1] == "compile":
        sys.exit(profile(sys.argv[2:]))
    else:
        raise SystemExit("usage: build_metrics.py snapshot WORKLOAD | compile ccache COMPILER ...")
