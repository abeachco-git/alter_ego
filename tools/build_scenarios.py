#!/usr/bin/env python3
"""Bounded real-object rebuild scenarios in an isolated detached worktree.

Uses canonical CMake configuration and compiler dependency evidence. This is
not a replacement for the ordinary consumer builds or a Make timing benchmark.
"""
import argparse
import json
import os
from pathlib import Path
import shlex
import subprocess
import tempfile
import time

from classify_seed_dependencies import configure_cmake, dependency_paths

ROOT = Path(os.environ.get("GITHUB_WORKSPACE", Path.cwd())).resolve()
SCENARIOS = {
    "runtime-ui-source": "src/SettingsView.cpp",
    "runtime-header": "src/UIControls.h",
    "chat-transport-source": "src/ChatBridge.cpp",
    "chat-link-shared-header": "src/ChatLink.h",
    "whisper-validation-header": "src/WhisperSelfValidation.h",
    "private-repository": "src/NativeLibraryStore.cpp",
    "shared-core": "src/Geography.cpp",
    "seed-only": "tools/public_seed_items.cpp",
}
CONFIG = {
    "native": ("tests", ["-DCMAKE_BUILD_TYPE=Debug", "-DAE_RUNTIME_ONLY=ON"]),
    "ucrt": (".", ["-DCMAKE_BUILD_TYPE=Release",
                   "-DCMAKE_CXX_STANDARD=17",
                   "-DCMAKE_CXX_FLAGS=" + ("" if os.environ.get("AE_WINDOWS_NATIVE_THREADS") == "1" else "-mcrtdll=ucrtbase"),
                   "-DCMAKE_C_FLAGS=" + ("" if os.environ.get("AE_WINDOWS_NATIVE_THREADS") == "1" else "-mcrtdll=ucrtbase")]),
    "seed": ("tests", ["-DCMAKE_BUILD_TYPE=Release", "-DAE_SEED_ONLY=ON",
                       "-DAE_SEED_LIVE_HTTP=ON"]),
}


def git(*args):
    return subprocess.check_output(["git", "-c", f"safe.directory={ROOT}", *args],
                                   cwd=ROOT, text=True)


def counter_snapshot(env):
    raw = subprocess.check_output(["ccache", "--print-stats"], env=env, text=True)
    return {key: int(value) for key, value in (line.split() for line in raw.splitlines())}


def unit_records(root, build):
    entries = json.loads((build / "compile_commands.json").read_text())
    records = []
    for entry in entries:
        cwd = Path(entry["directory"]).resolve()
        source = (cwd / entry["file"]).resolve()
        if source.suffix.lower() not in {".c", ".cc", ".cpp", ".cxx"}:
            continue
        if not source.is_relative_to(root):
            continue
        deps = dependency_paths(entry, root, generated_root=build)
        args = entry.get("arguments") or shlex.split(entry["command"])
        output = (cwd / args[args.index("-o") + 1]).resolve()
        if not output.is_relative_to(build) or not cwd.is_relative_to(build):
            raise ValueError("compiler output or cwd outside disposable build")
        records.append({"source": source.relative_to(root).as_posix(),
                        "object": output.relative_to(build).as_posix(),
                        "output": output, "cwd": cwd, "args": args, "deps": deps})
    if not records:
        raise ValueError("no repository compiler objects")
    return records


def compile_one(unit, env):
    output = unit["output"]
    output.parent.mkdir(parents=True, exist_ok=True)
    output.unlink(missing_ok=True)
    subprocess.run(["ccache", "--zero-stats"], env=env, check=True)
    start = time.monotonic()
    subprocess.run(["ccache", *unit["args"]], cwd=unit["cwd"], env=env, check=True)
    seconds = time.monotonic() - start
    counters = counter_snapshot(env)
    if not output.is_file():
        raise ValueError("compiler produced no expected object")
    return {"source": unit["source"], "object": unit["object"],
            "seconds": seconds, "object_bytes": output.stat().st_size,
            "direct_hits": counters.get("direct_cache_hit", 0),
            "preprocessed_hits": counters.get("preprocessed_cache_hit", 0),
            "misses": counters.get("cache_miss", 0)}


def native_debug_info_probe(units, env, scratch):
    """Compare actual native Debug compiler commands in private caches.

    -g1 retains minimal debug/line information; it is a diagnostic candidate,
    not a change to the production native flags or sanitizer configuration.
    """
    selected = []
    for source in ("tests/native_editing.cpp", "src/ChatLink.cpp", "lib/sqlite/sqlite3.c"):
        unit = next((u for u in units if u["source"] == source), None)
        if unit is not None and any(flag in ("-g", "-g2", "-ggdb", "-ggdb2")
                                    for flag in unit["args"]):
            selected.append(unit)
    rows = {}
    for label, extra in (("current", []), ("minimal_debug", ["-g1"])):
        isolated = dict(env, CCACHE_DIR=str(scratch / ("native-debug-" + label)),
                        CCACHE_MAXSIZE="512M")
        commands = [dict(unit, args=unit["args"] + extra) for unit in selected]
        cold = [compile_one(unit, isolated) for unit in commands]
        warm = [compile_one(unit, isolated) for unit in commands]
        rows[label] = {"cold": cold, "warm": warm,
                       "cache_size_kibibyte": counter_snapshot(isolated).get("cache_size_kibibyte")}
    return rows


def metadata_probe(root, build, directory, options, commit, env):
    """Measure actual generated identity changes with source bytes unchanged."""
    commands_path = build / "compile_commands.json"
    before_commands = json.loads(commands_path.read_text())
    generated = [build / "BuildInfo.cpp", build / "BuildVersion.rc"]
    before = {p.name: p.read_bytes() for p in generated}

    def build_info_record(entries):
        for entry in entries:
            cwd = Path(entry["directory"]).resolve()
            source = (cwd / entry["file"]).resolve()
            if source != generated[0]:
                continue
            args = entry.get("arguments") or shlex.split(entry["command"])
            output = (cwd / args[args.index("-o") + 1]).resolve()
            if not output.is_relative_to(build) or not cwd.is_relative_to(build):
                raise ValueError("metadata compiler output outside disposable build")
            return {"source": "generated/BuildInfo.cpp", "object": output.relative_to(build).as_posix(),
                    "output": output, "cwd": cwd, "args": args}
        raise ValueError("missing BuildInfo compiler command")

    isolated = dict(env, CCACHE_DIR=str(build.parent / "metadata-ccache"),
                    CCACHE_MAXSIZE="64M")
    original = build_info_record(before_commands)
    cold = compile_one(original, isolated)
    warm = compile_one(original, isolated)
    # Change only the disposable build identity; never publish its objects.
    metadata_env = dict(os.environ, GITHUB_ACTIONS="true", GITHUB_SHA=commit,
                        GITHUB_RUN_NUMBER="2" if os.environ.get("GITHUB_RUN_NUMBER") == "1" else "1",
                        GITHUB_RUN_ID="2" if os.environ.get("GITHUB_RUN_ID") == "1" else "1",
                        GITHUB_RUN_ATTEMPT="1")
    subprocess.run(["cmake", "-S", str(root / directory), "-B", str(build),
                    "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON", *options],
                   cwd=root, env=metadata_env, check=True)
    after_commands = json.loads(commands_path.read_text())
    changed = compile_one(build_info_record(after_commands), isolated)
    return {"generated_changed": {p.name: p.read_bytes() != before[p.name] for p in generated},
            "compiler_commands_unchanged": before_commands == after_commands,
            "original_cold": cold, "original_warm": warm, "metadata_changed": changed}


def run(workload):
    commit = git("rev-parse", "HEAD").strip()
    with tempfile.TemporaryDirectory(prefix="ae-rebuild-scenarios-") as tmp:
        tmp = Path(tmp).resolve()
        root, build = tmp / "source", tmp / "build"
        git("worktree", "add", "--detach", str(root), commit)
        try:
            directory, options = CONFIG[workload]
            configure_cmake(root, root / directory, build, options)
            units = unit_records(root, build)
            # A maximum of one representative affected object per scenario,
            # plus one unaffected control. Report every affected object from
            # compiler evidence, without claiming all were recompiled.
            affected = {name: [u for u in units if path in u["deps"]]
                        for name, path in SCENARIOS.items()}
            selected = {}
            for name, candidates in affected.items():
                if candidates:
                    preferred = sorted(candidates, key=lambda u: (
                        u["source"] != SCENARIOS[name], u["source"], u["object"]))[0]
                    selected[preferred["object"]] = preferred
            control = next((u for u in units if all(
                path not in u["deps"] for path in SCENARIOS.values())), None)
            if control is not None:
                selected[control["object"]] = control
            samples = list(selected.values())
            env = dict(os.environ, CCACHE_DIR=str(tmp / "ccache"),
                       CCACHE_MAXSIZE="256M", CCACHE_COMPILERCHECK="content")
            results = {"commit": commit, "workload": workload,
                       "total_repository_objects": len(units),
                       "cold": [compile_one(u, env) for u in samples],
                       "warm": [compile_one(u, env) for u in samples],
                       "scenarios": []}
            for index, (name, path) in enumerate(SCENARIOS.items()):
                changed = root / path
                original = changed.read_bytes()
                # A genuine preprocessor-visible C++ change, deliberately
                # behavior-neutral. The detached worktree is never committed.
                try:
                    changed.write_bytes(original + (
                        f'\nstatic_assert(true, "AE disposable scenario {index}");\n'
                    ).encode())
                    actual = [compile_one(u, env) for u in samples]
                finally:
                    changed.write_bytes(original)
                expected = {u["object"] for u in affected[name]}
                for row in actual:
                    row["affected"] = row["object"] in expected
                restored = [compile_one(u, env) for u in samples]
                results["scenarios"].append({
                    "name": name, "changed": path,
                    "affected_objects": sorted(expected),
                    "measured": actual, "restored": restored})
            if workload == "native":
                results["native_debug_info"] = native_debug_info_probe(units, env, tmp)
            elif workload == "ucrt":
                results["build_metadata"] = metadata_probe(root, build, directory, options, commit, env)
            out = ROOT / "build-metrics"
            out.mkdir(parents=True, exist_ok=True)
            (out / (workload + "-scenarios.json")).write_text(
                json.dumps(results, indent=2, sort_keys=True) + "\n", encoding="utf-8")
            print(f"{workload}: {len(samples)} representative objects, "
                  f"{len(units)} compiler dependency records, {len(SCENARIOS)} disposable scenarios")
        finally:
            git("worktree", "remove", "--force", str(root))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("workload", choices=CONFIG)
    run(parser.parse_args().workload)
