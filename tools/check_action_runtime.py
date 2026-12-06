#!/usr/bin/env python3
"""Fail closed on unqualified GitHub Actions JavaScript runtimes.

The checked references are exact version selectors, not a version-number
heuristic. The independent inventory job revalidates their upstream metadata.
Workflow files use the repository's ordinary block-style uses syntax.
"""
import argparse
import concurrent.futures
from pathlib import Path
import re
import urllib.request

APPROVED = {
    "actions/checkout@v7.0.1": "actions/checkout/v7.0.1/action.yml",
    "actions/cache/restore@v5": "actions/cache/v5/restore/action.yml",
    "actions/cache/save@v5": "actions/cache/v5/save/action.yml",
    "actions/upload-artifact@v7.0.2": "actions/upload-artifact/v7.0.2/action.yml",
    "actions/download-artifact@v8": "actions/download-artifact/v8/action.yml",
}
LOCAL_APPROVED = {"./tools/wiki_checkpoint_action": ("tools/wiki_checkpoint_action/action.yml", "index.cjs")}
ALLOWED_RUNTIMES = {"node24", "node26"}
USES_TOKEN = re.compile(r"""(?<![\w-])(?:uses|["']uses["'])\s*:""")
USES_LINE = re.compile(r"""^\s*(?:-\s+)?uses:\s*(['"]?)([A-Za-z0-9_./@-]+)\1\s*(?:#.*)?$""")
OVERRIDES = re.compile(r"\b(?:ACTIONS_ALLOW_USE_UNSECURE_NODE_VERSION|FORCE_JAVASCRIPT_ACTIONS_TO_NODE20)\b", re.I)


def references(source, label):
    found = set()
    for number, line in enumerate(source.splitlines(), 1):
        if line.lstrip().startswith("#"):
            continue
        if OVERRIDES.search(line):
            raise ValueError(f"{label}:{number}: obsolete Node runtime override")
        if USES_TOKEN.search(line):
            match = USES_LINE.fullmatch(line)
            if match is None:
                raise ValueError(f"{label}:{number}: unsupported action reference syntax")
            ref = match.group(2)
            if ref not in APPROVED and ref not in LOCAL_APPROVED:
                raise ValueError(f"{label}:{number}: unqualified action {ref}; verify upstream runtime first")
            found.add(ref)
    return found


def declared_runtime(manifest, ref):
    block = re.search(r"(?m)^runs:\s*\n((?:[ \t]+[^\n]*\n|[ \t]*\n)*)",
                      manifest.replace("\r\n", "\n") + "\n")
    if block is None:
        raise ValueError(f"{ref}: missing action runs metadata")
    matches = re.findall(r"""(?m)^[ \t]+using:\s*(['"]?)([A-Za-z0-9_-]+)\1[ \t]*(?:#.*)?$""",
                         block.group(1))
    if len(matches) != 1 or matches[0][1] not in ALLOWED_RUNTIMES:
        raise ValueError(f"{ref}: unsupported or ambiguous action runtime: {matches}")
    return matches[0][1]


def verify_local(root, ref):
    # Admit only explicitly reviewed repository-local actions. Check the
    # actual manifest and exact executable on every workflow invocation.
    manifest_name, entry = LOCAL_APPROVED[ref]
    root = root.resolve()
    manifest = root / manifest_name
    if manifest.is_symlink() or manifest.resolve() != manifest or not manifest.is_file():
        raise ValueError(f"{ref}: invalid local action manifest")
    with manifest.open("rb") as stream:
        data = stream.read(131073)
    if len(data) > 131072:
        raise ValueError(f"{ref}: local action manifest exceeds size limit")
    source = data.decode("utf-8")
    runtime = declared_runtime(source, ref)
    block = re.search(r"(?m)^runs:\s*\n((?:[ \t]+[^\n]*\n|[ \t]*\n)*)",
                      source.replace("\r\n", "\n") + "\n")
    mains = re.findall(r"""(?m)^[ \t]+main:\s*(['"]?)([A-Za-z0-9_.-]+)\1[ \t]*(?:#.*)?$""",
                       block.group(1))
    if len(mains) != 1 or mains[0][1] != entry or re.search(r"(?m)^[ \t]+(?:pre|post):", block.group(1)):
        raise ValueError(f"{ref}: unexpected local action executable")
    executable = manifest.parent / entry
    if executable.is_symlink() or executable.resolve() != executable or not executable.is_file():
        raise ValueError(f"{ref}: missing or unsafe local action executable")
    return runtime


def verify_upstream(ref):
    url = "https://raw.githubusercontent.com/" + APPROVED[ref]
    request = urllib.request.Request(url, headers={"User-Agent": "AlterEgo-CI-runtime-check"})
    with urllib.request.urlopen(request, timeout=10) as response:
        data = response.read(131073)
    if len(data) > 131072:
        raise ValueError(f"{ref}: upstream action manifest exceeds size limit")
    return declared_runtime(data.decode("utf-8"), ref)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify-upstream", action="store_true")
    args = parser.parse_args()
    root = Path(__file__).resolve().parents[1]
    refs = set()
    for path in sorted((root / ".github/workflows").glob("*.y*ml")):
        refs.update(references(path.read_text(encoding="utf-8"), str(path.relative_to(root))))
    if not refs:
        raise ValueError("no workflow action references found")
    for ref in sorted(refs):
        if ref in LOCAL_APPROVED:
            print(f"Verified local {ref}: {verify_local(root, ref)}")
        else:
            print(f"Qualified action: {ref}")
    if args.verify_upstream:
        upstream = sorted(refs & APPROVED.keys())
        with concurrent.futures.ThreadPoolExecutor(max_workers=5) as pool:
            for ref, runtime in zip(upstream, pool.map(verify_upstream, upstream)):
                print(f"Verified {ref}: {runtime}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        raise SystemExit(str(error))
