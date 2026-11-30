#!/usr/bin/env python3
"""Conservative seed verification admission; preprocess, never build a seed."""
import argparse
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

CODE_SUFFIXES = {'.c', '.cc', '.cpp', '.cxx', '.h', '.hh', '.hpp', '.hxx', '.inc', '.inl', '.ipp'}
CODE_ROOTS = {'src', 'include', 'lib', 'tests', 'tools'}


def run(args, cwd):
    return subprocess.check_output(args, cwd=cwd, stderr=subprocess.PIPE)


def changed_paths(root, base, head):
    if not re.fullmatch(r'[0-9a-f]{40}', base) or not re.fullmatch(r'[0-9a-f]{40}', head):
        raise ValueError('missing or invalid revision')
    if base == '0' * 40 or head == '0' * 40:
        raise ValueError('new/deleted ref has no baseline')
    if run(['git', 'rev-parse', 'HEAD'], root).decode().strip() != head:
        raise ValueError('checkout is not the requested head')
    run(['git', 'merge-base', '--is-ancestor', base, head], root)
    raw = run(['git', 'diff', '--name-status', '-z', '--no-renames', base, head, '--'], root)
    if raw and not raw.endswith(b'\0'):
        raise ValueError('incomplete diff')
    fields = raw.decode('utf-8').split('\0')[:-1]
    if len(fields) % 2:
        raise ValueError('unexpected diff structure')
    result = []
    for status, path in zip(fields[::2], fields[1::2]):
        if status not in {'M', 'A', 'D'}:
            raise ValueError(f'uncertain file change: {status} {path}')
        if not path or Path(path).is_absolute() or '..' in Path(path).parts:
            raise ValueError('unexpected repository path')
        result.append(path)
    return set(result)


def ordinary_code(path):
    p = Path(path)
    return p.parts[0] in CODE_ROOTS and p.suffix.lower() in CODE_SUFFIXES


def docs_only(path):
    p = Path(path)
    return p.parts[0] == 'docs' and p.suffix == '.md'


def dependency_paths(entry, root):
    cwd = Path(entry['directory'])
    args = entry.get('arguments') or shlex.split(entry['command'])
    # Fresh native GCC/Clang CMake commands; never execute shell commands.
    if not args or '-c' not in args or args.count('-o') != 1:
        raise ValueError('unrecognized compile command')
    if any(x.startswith(('@', '-M', '-Wp,')) for x in args[1:]):
        raise ValueError('unrecognized dependency/compiler response options')
    out = args.index('-o')
    args = args[:out] + args[out+2:]
    args.remove('-c')
    raw = run(args + ['-M', '-MT', 'ae-dependencies'], cwd).decode('utf-8')
    prefix = 'ae-dependencies:'
    if not raw.startswith(prefix):
        raise ValueError('unrecognized dependency output')
    body = raw[len(prefix):].replace('\\\n', ' ')
    # Reject unusual make escaping rather than risk a false negative.
    if '$' in body or '\\#' in body or '\\:' in body or '\\' in body:
        raise ValueError('complex make dependency escaping')
    deps = set()
    for value in body.split():
        if ':' in value:
            raise ValueError('unexpected make rule')
        p = Path(value)
        if not p.is_absolute():
            p = cwd / p
        lexical = Path(os.path.abspath(p))
        resolved = lexical.resolve(strict=True)
        for candidate in (lexical, resolved):
            if candidate.is_relative_to(root):
                deps.add(candidate.relative_to(root).as_posix())
    source = Path(entry['file'])
    if not source.is_absolute():
        source = cwd / source
    source = source.resolve(strict=True)
    if not source.is_relative_to(root) or source.relative_to(root).as_posix() not in deps:
        raise ValueError('dependency scan omitted translation unit')
    return deps


def seed_graph(root, scratch):
    deps = set()
    for mode in ('OFF', 'ON'):
        build = scratch / mode
        run(['cmake', '-S', str(root / 'tests'), '-B', str(build),
             '-DCMAKE_BUILD_TYPE=Release', '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON',
             '-DAE_SEED_ONLY=ON', '-DAE_SEED_LIVE_HTTP=' + mode], root)
        entries = json.loads((build / 'compile_commands.json').read_text())
        if not isinstance(entries, list) or not entries:
            raise ValueError('missing compiler dependency baseline')
        # Seed-only CMake exports all generator, regression and Data Core TUs.
        mode_deps = set()
        for entry in entries:
            mode_deps.update(dependency_paths(entry, root))
        if not {'tools/public_seed_items.cpp', 'tools/public_seed_cli.cpp',
                'lib/sqlite/sqlite3.c', 'tests/public_seed_regression.cpp'} <= mode_deps:
            raise ValueError('seed-only graph missing required build targets')
        deps.update(mode_deps)
    return deps


def classify(root, base, head, *, force=False):
    """Return (seed_required, reason); uncertainty requires verification."""
    if force:
        return True, 'explicit verification'
    try:
        changes = changed_paths(root, base, head)
        if not changes or all(docs_only(p) for p in changes):
            return False, 'no build inputs changed'
        # Fixtures, build definitions, scripts and other non-compiler inputs
        # are conservative; compiler dependency output cannot qualify them.
        unknown = sorted(p for p in changes if not ordinary_code(p) and not docs_only(p))
        if unknown:
            return True, 'non-compiler/build inputs: ' + ', '.join(unknown)
        with tempfile.TemporaryDirectory(prefix='ae-seed-deps-') as tmp:
            scratch = Path(tmp)
            old = scratch / 'base'
            run(['git', 'worktree', 'add', '--detach', str(old), base], root)
            try:
                deps = seed_graph(root, scratch / 'head-build') | seed_graph(old, scratch / 'base-build')
            finally:
                run(['git', 'worktree', 'remove', '--force', str(old)], root)
        affected = sorted(changes & deps)
        if affected:
            return True, 'compiler dependency changed: ' + ', '.join(affected)
        return False, 'both seed graphs exclude all changed compiler inputs'
    except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as exc:
        return True, f'dependency evidence unavailable: {exc}'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', default='')
    parser.add_argument('--head', default='')
    parser.add_argument('--force', action='store_true')
    parser.add_argument('--root', type=Path, default=Path.cwd())
    args = parser.parse_args()
    required, reason = classify(args.root.resolve(), args.base, args.head, force=args.force)
    print(f'Seed verification required: {str(required).lower()} ({reason})')
    if output := os.environ.get('GITHUB_OUTPUT'):
        with open(output, 'a', encoding='utf-8') as f:
            f.write(f'required={str(required).lower()}\n')


if __name__ == '__main__':
    main()
