#!/usr/bin/env python3
"""Package C: paired, isolated UCRT source-boundary measurements.

Both revisions are configured and compiled sequentially on the same runner.
Only disposable worktrees, objects and ccache directories are mutated. This
measures the selected objects, not a full cold build, incremental Make rebuild
or linker cost. No production cache or runtime policy is changed.
"""
import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile

from build_scenarios import CONFIG, ROOT, counter_snapshot, git, unit_records
from classify_seed_dependencies import configure_cmake

# Each scenario is the same logical implementation change before/after.
SCENARIOS = {
    "api-character": ("src/GW2API.cpp", "src/GW2API.cpp", "GW2API::ParseVerifiedCore("),
    "api-public-metadata": ("src/GW2API.cpp", "src/GW2APIMetadata.cpp", "std::shared_ptr<const ItemInfo> GW2API::GetItemInfo("),
    "api-library": ("src/GW2API.cpp", "src/GW2APILibrary.cpp", "GW2API::AddSavedBuild("),
    "character-identity": ("src/dllmain.cpp", "src/CharacterCoordination.cpp", "CharacterAddressFor("),
    "addon-render": ("src/dllmain.cpp", "src/dllmain.cpp", "void AddonRender() {"),
    "account-credential": ("src/NativeAccounts.cpp", "src/NativeAccountCredentials.cpp", "std::string ReadKey("),
    "account-request": ("src/NativeAccounts.cpp", "src/NativeAccounts.cpp", "bool RequestPrivateAccountData("),
}
HEADERS = (
    "src/GW2API.h", "src/GW2APILibraryState.h", "src/GW2APIMetadataState.h",
    "src/CharacterCoordination.h", "src/CharacterSelectionCore.h",
    "src/NativeAccountCredentials.h", "src/NativeAccounts.h",
    "src/NativeLibraryEditing.h", "src/ProfessionMetadataCore.h",
    "src/AddonShared.h",
)


def parse_marker(message):
    matches = re.findall(r"\[build-decomposition:([0-9a-f]{40})\]", message)
    if len(matches) != 1:
        raise ValueError("expected exactly one full baseline commit in marker")
    return matches[0]


def mutated(original, anchor, scenario):
    # Put a preprocessor-visible, behavior-neutral assertion immediately
    # before the corresponding implementation definition, not a comment.
    text = original.decode("utf-8")
    matches = [m for m in re.finditer(r"(?m)^[ \t]*[^\n]*" +
               re.escape(anchor) + r"[^\n]*", text)
               if not m.group().lstrip().startswith("//")]
    # The identity anchor also occurs in call sites; require a definition
    # line, not a call. All configured anchors identify definitions.
    if anchor == "CharacterAddressFor(":
        matches = [m for m in matches if "std::optional<" in m.group()
                   and "Character& ch" in m.group()]
    if len(matches) != 1:
        raise ValueError(f"missing or ambiguous scenario anchor: {scenario}")
    start = matches[0].start()
    assertion = f'static_assert(true, "AE paired decomposition {scenario}");\n'
    return (text[:start] + assertion + text[start:]).encode("utf-8")


def affected(units, path):
    return [u for u in units if path in u["deps"]]


def measure(unit, env, root, label):
    output = unit["output"]
    output.parent.mkdir(parents=True, exist_ok=True)
    output.unlink(missing_ok=True)
    subprocess.run(["ccache", "--zero-stats"], env=env, check=True)
    profile_dir = root / "build-metrics" / "translation-units" / label
    previous = set(profile_dir.glob("*.json"))
    subprocess.run(
        [sys.executable, str(ROOT / "tools/build_metrics.py"), "compile",
         "ccache", *unit["args"]],
        cwd=unit["cwd"], env=dict(env, GITHUB_WORKSPACE=str(root),
                                  AE_PROFILE_WORKLOAD=label), check=True)
    created = set(profile_dir.glob("*.json")) - previous
    if len(created) != 1 or not output.is_file():
        raise ValueError("expected one compiler profile and output object")
    profile = json.loads(created.pop().read_text())
    stats = counter_snapshot(env)
    return {"source": unit["source"], "object": unit["object"],
            "seconds": profile["seconds"],
            "peak_child_rss_kib": profile["peak_child_rss_kib"],
            "object_bytes": output.stat().st_size,
            "misses": stats.get("cache_miss", 0),
            "direct_hits": stats.get("direct_cache_hit", 0),
            "preprocessed_hits": stats.get("preprocessed_cache_hit", 0)}


def totals(rows):
    return {"object_count": len(rows),
            "compiler_seconds_sum": sum(row["seconds"] for row in rows),
            "object_bytes_sum": sum(row["object_bytes"] for row in rows),
            "peak_child_rss_kib_max": max((row["peak_child_rss_kib"] for row in rows), default=0),
            "cache_misses": sum(row["misses"] for row in rows),
            "cache_hits": sum(row["direct_hits"] + row["preprocessed_hits"] for row in rows)}


def run_revision(commit, revision, tmp):
    root, build = tmp / "source", tmp / "build"
    git("worktree", "add", "--detach", str(root), commit)
    try:
        directory, options = CONFIG["ucrt"]
        configure_cmake(root, root / directory, build, options)
        units = unit_records(root, build)
        paths = sorted({pair[revision] for pair in SCENARIOS.values()})
        selected = {}
        for path in paths:
            candidates = [u for u in units if u["source"] == path]
            if len(candidates) != 1:
                raise ValueError(f"expected exactly one configured object: {path}")
            selected[path] = candidates[0]
        env = dict(os.environ, CCACHE_DIR=str(tmp / f"ccache-{revision}"),
                   CCACHE_MAXSIZE="256M", CCACHE_COMPILERCHECK="content")
        cold = [measure(selected[p], env, root, "paired-cold") for p in paths]
        warm = [measure(selected[p], env, root, "paired-warm") for p in paths]
        if any(row["misses"] != 1 for row in cold):
            raise ValueError("cold measurement did not produce one compiler miss per object")
        if any(row["misses"] != 0 or row["direct_hits"] + row["preprocessed_hits"] != 1
               for row in warm):
            raise ValueError("warm measurement did not produce one compiler hit per object")
        scenarios = {}
        for scenario, pair in SCENARIOS.items():
            path, anchor = pair[revision], pair[2]
            changed = root / path
            original = changed.read_bytes()
            touched = affected(units, path)
            if not touched or selected[path]["object"] not in {u["object"] for u in touched}:
                raise ValueError("dependency graph omitted mutated source")
            try:
                changed.write_bytes(mutated(original, anchor, scenario))
                samples = [measure(u, env, root, "paired-mutation") for u in touched]
            finally:
                changed.write_bytes(original)
            if any(row["misses"] != 1 for row in samples):
                raise ValueError("mutation did not invalidate each affected compiler object")
            scenarios[scenario] = {"changed": path, "affected_objects": sorted(u["object"] for u in touched),
                                   "measured": samples, "aggregate": totals(samples)}
        return {"commit": commit, "repository_objects": len(units),
                "cold": cold, "cold_aggregate": totals(cold),
                "warm": warm, "warm_aggregate": totals(warm),
                "header_fanout": {path: sorted(u["object"] for u in affected(units, path))
                                  for path in HEADERS},
                "scenarios": scenarios}
    finally:
        git("worktree", "remove", "--force", str(root))
        if build.exists():
            shutil.rmtree(build)



def run_tooltip_revision(commit, revision, tmp):
    """Profile a bounded common sample plus the extracted implementation."""
    root, build = tmp / "source", tmp / "build"
    git("worktree", "add", "--detach", str(root), commit)
    try:
        directory, options = CONFIG["ucrt"]
        configure_cmake(root, root / directory, build, options)
        units = unit_records(root, build)
        headers = ("src/TooltipCore.h", "src/AddonShared.h",
                   "src/ItemPresentation.h", "src/UIControls.h")
        path = ("src/TooltipCore.h", "src/TooltipCore.cpp")[revision]
        common = ["src/ItemPresentation.cpp", "src/StatisticsView.cpp",
                  "src/SettingsView.cpp"]
        selected_paths = common + (["src/TooltipCore.cpp"] if revision else [])
        selected = []
        for source in selected_paths:
            matches = [u for u in units if u["source"] == source]
            if len(matches) != 1:
                raise ValueError(f"expected one tooltip sample object: {source}")
            selected.append(matches[0])
        touched = affected(units, path)
        touched_objects = {u["object"] for u in touched}
        env = dict(os.environ, CCACHE_DIR=str(tmp / f"ccache-{revision}"),
                   CCACHE_MAXSIZE="256M", CCACHE_COMPILERCHECK="content")
        cold = [measure(u, env, root, "tooltip-cold") for u in selected]
        warm = [measure(u, env, root, "tooltip-warm") for u in selected]
        if any(row["misses"] != 1 for row in cold):
            raise ValueError("tooltip cold sample did not produce one miss per object")
        if any(row["misses"] or row["direct_hits"] + row["preprocessed_hits"] != 1
               for row in warm):
            raise ValueError("tooltip warm sample did not produce one hit per object")
        changed = root / path
        original = changed.read_bytes()
        try:
            changed.write_bytes(mutated(original, "std::string InstalledUpgradeDescription(",
                                        "tooltip-implementation"))
            samples = [measure(u, env, root, "tooltip-mutation") for u in selected]
        finally:
            changed.write_bytes(original)
        for row in samples:
            expected = int(row["object"] in touched_objects)
            if row["misses"] != expected or row["direct_hits"] + row["preprocessed_hits"] != 1 - expected:
                raise ValueError("tooltip sample cache result disagrees with compiler dependency evidence")
        return {"commit": commit, "repository_objects": len(units),
                "header_fanout": {p: sorted(u["object"] for u in affected(units, p))
                                  for p in headers},
                "changed": path, "affected_objects": sorted(touched_objects),
                "cold": cold, "warm": warm, "mutation": samples,
                "mutation_aggregate": totals(samples),
                "common_sample_aggregate": totals([r for r in samples if r["source"] in common])}
    finally:
        git("worktree", "remove", "--force", str(root))
        if build.exists():
            shutil.rmtree(build)


def run_tooltip(base):
    head = git("rev-parse", "HEAD").strip()
    if not re.fullmatch(r"[0-9a-f]{40}", base) or base == head:
        raise ValueError("expected a distinct full baseline commit")
    if git("merge-base", base, head).strip() != base:
        raise ValueError("measurement baseline must be an ancestor of HEAD")
    with tempfile.TemporaryDirectory(prefix="ae-paired-tooltip-") as tmp:
        root = Path(tmp).resolve()
        baseline = run_tooltip_revision(base, 0, root)
        candidate = run_tooltip_revision(head, 1, root)
    report = {"workload": "ucrt", "baseline": baseline, "candidate": candidate,
              "limitation": "Full compiler graph; measured serial object sample only, not full parallel build or link timing."}
    out = ROOT / "build-metrics"
    out.mkdir(parents=True, exist_ok=True)
    (out / "ucrt-tooltip-paired.json").write_text(
        json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    for label, row in (("baseline", baseline), ("candidate", candidate)):
        print(json.dumps({"revision": label,
                          "tooltip_header_objects": len(row["header_fanout"]["src/TooltipCore.h"]),
                          "mutation_affected_objects": len(row["affected_objects"]),
                          "mutation": row["mutation_aggregate"],
                          "common_sample": row["common_sample_aggregate"]}, sort_keys=True))

def run(base):
    head = git("rev-parse", "HEAD").strip()
    if not re.fullmatch(r"[0-9a-f]{40}", base) or base == head:
        raise ValueError("expected a distinct full baseline commit")
    if git("merge-base", base, head).strip() != base:
        raise ValueError("measurement baseline must be an ancestor of HEAD")
    with tempfile.TemporaryDirectory(prefix="ae-paired-decomposition-") as tmp:
        root = Path(tmp).resolve()
        baseline = run_revision(base, 0, root)
        result = run_revision(head, 1, root)
    report = {"workload": "ucrt", "baseline": baseline, "candidate": result,
              "comparison": {
                  name: {"baseline_seconds": baseline["scenarios"][name]["aggregate"]["compiler_seconds_sum"],
                         "candidate_seconds": result["scenarios"][name]["aggregate"]["compiler_seconds_sum"],
                         "baseline_objects": baseline["scenarios"][name]["aggregate"]["object_count"],
                         "candidate_objects": result["scenarios"][name]["aggregate"]["object_count"]}
                  for name in SCENARIOS},
              "limitation": "Selected object compilation only; no controlled full-build or link timing."}
    out = ROOT / "build-metrics"
    out.mkdir(parents=True, exist_ok=True)
    (out / "ucrt-decomposition-paired.json").write_text(
        json.dumps(report, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(json.dumps(report["comparison"], indent=2, sort_keys=True))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    group = parser.add_mutually_exclusive_group(required=True)
    group.add_argument("--baseline")
    group.add_argument("--from-commit-marker", action="store_true")
    args = parser.parse_args()
    message = os.environ["AE_COMMIT_MESSAGE"] if args.from_commit_marker else ""
    base = parse_marker(message) if args.from_commit_marker else args.baseline
    (run_tooltip if "[tooltip-isolation]" in message else run)(base)
