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
            if ref not in APPROVED:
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
        print(f"Qualified action: {ref}")
    if args.verify_upstream:
        with concurrent.futures.ThreadPoolExecutor(max_workers=5) as pool:
            for ref, runtime in zip(sorted(refs), pool.map(verify_upstream, sorted(refs))):
                print(f"Verified {ref}: {runtime}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError) as error:
        raise SystemExit(str(error))
