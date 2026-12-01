#!/usr/bin/env python3
"""Compiler-cache snapshots and optional per-invocation timing for Linux CI."""
import json
import os
from pathlib import Path
import re
import resource
import shlex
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
        object_file = None
        if "-o" in command:
            index = command.index("-o") + 1
            if index < len(command):
                path = Path(command[index]).resolve()
                if path.is_relative_to(ROOT):
                    object_file = path.relative_to(ROOT).as_posix()
        # Keep only counter names, not compiler commands or arbitrary log text.
        counters = []
        if stats.exists():
            counters = [line.strip() for line in stats.read_text(errors="replace").splitlines()
                        if re.fullmatch(r"[a-z][a-z0-9_]*", line.strip())]
        with tempfile.NamedTemporaryFile(mode="w", suffix=".json", prefix="compile-",
                                         dir=directory, delete=False, encoding="utf-8") as out:
            json.dump({"source": source, "object": object_file, "seconds": elapsed,
                       "peak_child_rss_kib": resource.getrusage(resource.RUSAGE_CHILDREN).ru_maxrss,
                       "ccache_counters": counters, "returncode": result.returncode}, out)
            out.write("\n")
        return result.returncode


def dependencies(workload, build_dir):
    from classify_seed_dependencies import dependency_paths
    build = Path(build_dir).resolve()
    entries = json.loads((build / "compile_commands.json").read_text())
    tracked = set(subprocess.check_output(["git", "-c", f"safe.directory={ROOT}", "ls-files", "-z"], cwd=ROOT)
                  .decode("utf-8").split("\0"))
    units = []
    for entry in entries:
        cwd = Path(entry["directory"])
        source = (cwd / entry["file"]).resolve()
        if source.suffix.lower() not in {".c", ".cc", ".cpp", ".cxx"}:
            continue
        edges = set()
        deps = dependency_paths(entry, ROOT, generated_root=build, trace_edges=edges)
        args = entry.get("arguments") or shlex.split(entry["command"])
        output = (cwd / args[args.index("-o") + 1]).resolve()
        units.append({
            "source": source.relative_to(ROOT).as_posix() if source.is_relative_to(ROOT) else None,
            "object": output.relative_to(build).as_posix() if output.is_relative_to(build) else None,
            "dependencies": sorted(deps & tracked),
            "observed_include_edges": [list(edge) for edge in sorted(edges)
                                       if all(path in tracked for path in edge)],
        })
    if not units:
        raise ValueError("no C/C++ translation units in compiler evidence")
    OUT.mkdir(parents=True, exist_ok=True)
    (OUT / (workload + "-dependencies.json")).write_text(json.dumps({
        "workload": workload, "commit": os.environ.get("GITHUB_SHA"),
        "units": units,
    }, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(f"Compiler dependency evidence: {workload}, {len(units)} translation units")


def cache_probe(build_dir):
    """Compare direct and instrumented launchers for one real TU in a private cache."""
    build = Path(build_dir).resolve()
    entries = json.loads((build / "compile_commands.json").read_text())
    entry = next(item for item in entries
                 if Path(item["file"]).name == "ChatLink.cpp")
    args = list(entry.get("arguments") or shlex.split(entry["command"]))
    if args.count("-o") != 1 or "-c" not in args or any(
            arg.startswith(("@", "-M", "-Wp,")) for arg in args[1:]):
        raise ValueError("unexpected compile command for isolated cache probe")
    with tempfile.TemporaryDirectory(prefix="ae-cache-probe-") as tmp:
        tmp = Path(tmp)
        obj = tmp / "probe.o"
        args[args.index("-o") + 1] = str(obj)
        env = dict(os.environ, CCACHE_DIR=str(tmp / "cache"), CCACHE_MAXSIZE="64M",
                   AE_PROFILE_WORKLOAD="native-cache-probe")
        results = []
        direct = ["ccache", *args]
        profiled = [sys.executable, str(Path(__file__).resolve()), "compile", *direct]
        for label, command in (("direct-cold", direct), ("profile-warm", profiled),
                               ("direct-warm", direct)):
            obj.unlink(missing_ok=True)
            subprocess.run(["ccache", "--zero-stats"], env=env, check=True)
            start = time.monotonic()
            subprocess.run(command, env=env, cwd=entry["directory"], check=True)
            elapsed = time.monotonic() - start
            counters = dict(line.split() for line in subprocess.check_output(
                ["ccache", "--print-stats"], env=env, text=True).splitlines())
            results.append({"phase": label, "seconds": elapsed,
                            "counters": {k: int(v) for k, v in counters.items()}})
        OUT.mkdir(parents=True, exist_ok=True)
        (OUT / "native-cache-probe.json").write_text(json.dumps({
            "source": "ChatLink.cpp", "commit": os.environ.get("GITHUB_SHA"),
            "phases": results,
        }, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        print("Isolated native cache probe: " + ", ".join(
            f"{row['phase']}={row['counters'].get('direct_cache_hit', 0)} direct hits, "
            f"{row['counters'].get('cache_miss', 0)} misses" for row in results))


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "snapshot":
        snapshot(sys.argv[2])
    elif len(sys.argv) == 3 and sys.argv[1] == "cache-probe":
        cache_probe(sys.argv[2])
    elif len(sys.argv) == 4 and sys.argv[1] == "dependencies":
        dependencies(sys.argv[2], sys.argv[3])
    elif len(sys.argv) >= 4 and sys.argv[1] == "compile":
        sys.exit(profile(sys.argv[2:]))
    else:
        raise SystemExit("usage: build_metrics.py snapshot WORKLOAD | cache-probe BUILD | dependencies WORKLOAD BUILD | compile ccache COMPILER ...")
