#!/usr/bin/env python3
"""Compiler-cache snapshots and optional per-invocation timing for Linux CI."""
import json
import hashlib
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


def cache_should_save(counters):
    """Publish new useful content; preserve LRU evidence near capacity.

    Unknown or incomplete counters conservatively require a save.
    """
    required = ("cache_miss", "local_storage_write", "cleanups_performed",
                "cache_size_kibibyte", "max_cache_size_kibibyte")
    if any(key not in counters or counters[key] < 0 for key in required):
        return True
    size, limit = counters["cache_size_kibibyte"], counters["max_cache_size_kibibyte"]
    return (any(counters[key] > 0 for key in required[:3]) or
            limit <= 0 or size * 10 >= limit * 9)


def sanitized_cache_keys(log):
    keys = {}
    if log.exists():
        for line in log.read_text(errors="replace").splitlines():
            match = re.search(r"(Manifest key|Result key): ([a-zA-Z0-9]+)$", line)
            if match:
                keys[match.group(1)] = match.group(2)
    return keys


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
    save = cache_should_save(counters)
    print(f"Compiler cache snapshot save recommended: {str(save).lower()}")
    if output := os.environ.get("GITHUB_OUTPUT"):
        with open(output, "a", encoding="utf-8") as stream:
            stream.write(f"save={str(save).lower()}\n")


def profile(command):
    work = os.environ.get("AE_PROFILE_WORKLOAD", "manual")
    if not re.fullmatch(r"[a-zA-Z0-9_-]+", work):
        raise ValueError("invalid workload label")
    directory = OUT / "translation-units" / work
    directory.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="ae-compiler-") as tmp:
        stats = Path(tmp) / "stats"
        log = Path(tmp) / "ccache.log"
        start = time.monotonic()
        result = subprocess.run(command, env=dict(os.environ, CCACHE_STATSLOG=str(stats),
                                                  CCACHE_LOGFILE=str(log)))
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
                       "ccache_counters": counters, "returncode": result.returncode,
                       "command_sha256": hashlib.sha256(json.dumps(command[1:]).encode()).hexdigest(),
                       "cache_keys": sanitized_cache_keys(log)}, out)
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


def cache_identity(workload, build_dir):
    """Read-only representative probe; only sanitized hashes leave the runner."""
    build = Path(build_dir).resolve()
    entries = json.loads((build / "compile_commands.json").read_text())
    entry = next(e for e in entries if Path(e["file"]).name == "ChatLink.cpp")
    args = list(entry.get("arguments") or shlex.split(entry["command"]))
    if args.count("-o") != 1 or "-c" not in args:
        raise ValueError("unexpected representative compiler invocation")
    with tempfile.TemporaryDirectory(prefix="ae-cache-identity-") as tmp:
        tmp = Path(tmp)
        log = tmp / "ccache.log"
        compiler = Path(args[0]).resolve()
        # Do not publish raw logs, source, command lines or absolute paths.
        command_digest = hashlib.sha256(json.dumps(args).encode()).hexdigest()
        compiler_digest = hashlib.sha256(compiler.read_bytes()).hexdigest()
        args[args.index("-o") + 1] = str(tmp / "probe.o")
        subprocess.run(["ccache", *args], cwd=entry["directory"],
                       env=dict(os.environ, CCACHE_READONLY="1", CCACHE_LOGFILE=str(log)),
                       check=True)
        keys = sanitized_cache_keys(log)
        counters = dict(line.split() for line in subprocess.check_output(
            ["ccache", "--print-stats"], text=True).splitlines())
        OUT.mkdir(parents=True, exist_ok=True)
        (OUT / (workload + "-cache-identity.json")).write_text(json.dumps({
            "commit": os.environ.get("GITHUB_SHA"), "source": "ChatLink.cpp",
            "compiler_sha256": compiler_digest, "command_sha256": command_digest,
            "cache_keys": keys, "counters": {k: int(v) for k, v in counters.items()},
        }, indent=2, sort_keys=True) + "\n", encoding="utf-8")
        subprocess.run(["ccache", "--zero-stats"], check=True)


if __name__ == "__main__":
    if len(sys.argv) == 3 and sys.argv[1] == "snapshot":
        snapshot(sys.argv[2])
    elif len(sys.argv) == 3 and sys.argv[1] == "cache-probe":
        cache_probe(sys.argv[2])
    elif len(sys.argv) == 4 and sys.argv[1] == "cache-identity":
        cache_identity(sys.argv[2], sys.argv[3])
    elif len(sys.argv) == 4 and sys.argv[1] == "dependencies":
        dependencies(sys.argv[2], sys.argv[3])
    elif len(sys.argv) >= 4 and sys.argv[1] == "compile":
        sys.exit(profile(sys.argv[2:]))
    else:
        raise SystemExit("usage: build_metrics.py snapshot WORKLOAD | cache-probe BUILD | dependencies WORKLOAD BUILD | compile ccache COMPILER ...")
