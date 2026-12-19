#!/usr/bin/env python3
"""Conservative consumer verification admission; preprocess, never compile."""
import argparse
from concurrent.futures import ThreadPoolExecutor
from functools import partial
import json
import os
from pathlib import Path
import re
import shlex
import subprocess
import tempfile

CODE_SUFFIXES = {'.c', '.cc', '.cpp', '.cxx', '.h', '.hh', '.hpp', '.hxx', '.inc', '.inl', '.ipp'}
CODE_ROOTS = {'src', 'include', 'lib', 'tests', 'tools'}
# Only known host seed orchestration and its isolated build module qualify
# for reverse isolation. All shared/unknown inputs remain conservative.
SEED_EXCLUSIVE_CANDIDATES = {
    'tools/public_seed_items.cpp', 'tools/public_seed_cli.cpp',
    'tools/public_seed_cli.h', 'tools/public_seed_runner.h',
    'tools/public_seed_http.h', 'tests/public_seed_regression.cpp',
    'tests/public_seed_regression.h', 'cmake/SeedTargets.cmake',
    'tools/anet_seed_refresh.cpp', 'tools/anet_seed_refresh.h', 'tools/seed_candidate_stage.h', 'tools/seed_refresh_evidence.h',
    'tools/anet_seed_difference.h', 'tools/seed_difference_report.h',
    'cmake/ArenaNetSeedTargets.cmake', 'cmake/WikiSeedTargets.cmake',
    'tools/wiki_seed_cli.cpp', 'tools/wiki_seed_cli.h', 'tools/wiki_seed_main.cpp', 'tools/wiki_seed_http.h', 'tests/wiki_seed_regression.cpp',
    'tools/wiki_seed_retry.h', 'tools/wiki_seed_collection_journal.h', 'tools/wiki_vendor_partition.h',
}

# These exact host publication/reporting inputs must still run seed verification
# (including the publisher fixtures); runtime exclusion is conditional on both
# actual compiler/configure graphs. Classifier changes themselves stay conservative.
SEED_PUBLICATION_CANDIDATES = {
    'tools/publish_seed_release.sh', 'tools/test_seed_publication.py',
    'tools/wiki_seed_schedule.py', 'tools/test_wiki_seed_schedule.py',
    '.github/workflows/public-seed-candidate.yml', '.github/workflows/wiki-seed-candidate.yml', 'tools/README.md',
}

SEED_SOURCE_TARGETS = {
    'anet': {'tools/public_seed_items.cpp', 'tools/public_seed_cli.cpp', 'tests/public_seed_regression.cpp'},
    'wiki': {'tools/wiki_seed_cli.cpp', 'tests/wiki_seed_regression.cpp'},
}
SEED_SOURCE_BUILD_MODULES = {'anet': 'cmake/ArenaNetSeedTargets.cmake', 'wiki': 'cmake/WikiSeedTargets.cmake'}

# Explicit runtime-only build entry/modules. Admission still requires actual
# before/after configure AND compiler closures to exclude every changed input.
RUNTIME_BUILD_CANDIDATES = {
    'CMakeLists.txt', 'cmake/RuntimeTargets.cmake',
    'cmake/RuntimeTests.cmake', 'cmake/RuntimeDataCore.cmake',
}


# Known non-compiler inputs from the runtime quick-access artwork owner.
# Exact paths only; new assets/scripts remain conservative. These candidates
# still require both actual seed compiler/configure graphs to exclude them.
RUNTIME_ASSET_CANDIDATES = {
    'assets/quick-access/README.md',
    'assets/quick-access/split-mask.png',
    'assets/quick-access/split-mask.svg',
    'tools/gen_qa_alert.py',
    'tools/README.md',  # human tool inventory, not a generator input
}


# These database owners and runtime-local repositories must never enter a
# seed-only compiler closure. Shared pure value codecs and public SQL remain
# canonical and are not excluded by name.
PRIVATE_DATABASE_INPUTS = {
    'src/AccountCacheSchema.cpp',
    'src/NativeLibrarySchema.cpp',
    'src/MarketStore.cpp',
    'src/SettingsStore.cpp',
    'src/CharacterIdentityStore.cpp',
    'src/CacheDatabase.cpp',
    'src/NativeLibrary.cpp',
    'src/NativeLibraryStore.cpp',
    'src/SkinOwnershipCache.cpp',
    'src/SettingsStore.h', 'src/AccountCacheSchema.h',
    'src/CharacterIdentityStore.h', 'src/NativeLibrarySchema.h',
    'src/NativeLibraryStore.h', 'src/MarketStore.h',
    'src/CacheMaintenance.h', 'src/CacheDatabase.h',
}


# Runtime-only policy, projection and presentation headers must not leak into
# either actual seed configuration. Shared item/timing/definition primitives
# remain legitimate compiler dependencies.
WIKI_PORTABLE_INPUTS = {
    'src/WikiCacheSchema.cpp', 'src/WikiDatabase.h', 'src/WikiEventSchema.h',
    'src/WikiEventSchema.cpp', 'src/WikiReferenceStore.h', 'src/WikiReferenceStore.cpp',
    'src/WikiReferenceParser.cpp', 'src/WikiEventInterpreter.cpp',
    'src/WikiEventStore.h', 'src/WikiEventStore.cpp', 'src/WikiSeed.h', 'src/WikiSeed.cpp',
}
RUNTIME_ONLY_SEED_INPUTS = {
    'src/RefreshPolicy.h', 'src/RefreshEngine.h', 'src/NativeInventoryCore.h',
    'src/PrivateObservationCore.h', 'src/TooltipCore.h', 'src/SkinSearchCore.h',
    'src/ApiActivity.h', 'src/BackgroundWorkers.h',
    'src/WikiCacheSchema.h', 'src/WikiCacheOwner.cpp', 'src/WikiMetadataCache.h',
    'src/WikiEventRuntime.h', 'src/WikiConsumerRuntime.h', 'src/WikiSeedStartup.h',
} | WIKI_PORTABLE_INPUTS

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


# Exact known root prose documents; license/notice changes still require
# runtime distribution verification, but do not affect the seed generator.
ROOT_DOCUMENTS = {
    'AGENTS.md', 'CHANGELOG.md', 'CLAUDE.md', 'CONTRIBUTING.md',
    'PRIVACY.md', 'README.md', 'SECURITY.md',
}
SEED_ONLY_DOCUMENTS = {'LICENSE', 'THIRD_PARTY_NOTICES.txt'}


def docs_only(path, consumer='seed'):
    p = Path(path)
    return (path in ROOT_DOCUMENTS
            or (consumer == 'seed' and path in SEED_ONLY_DOCUMENTS)
            or (p.parts[0] == 'docs' and p.suffix == '.md'))


def include_trace_edges(trace, source, cwd, root):
    """Observed repository include edges from GCC -H (diagnostics only)."""
    stack = [source]
    edges = set()
    for line in trace.splitlines():
        match = re.fullmatch(r'(\.+) (.+)', line)
        if not match:
            continue
        depth = len(match.group(1))
        if depth > len(stack):
            raise ValueError('unexpected compiler include trace depth')
        child = (cwd / match.group(2)).resolve(strict=True)
        stack = stack[:depth]
        parent = stack[-1]
        stack.append(child)
        if parent.is_relative_to(root) and child.is_relative_to(root):
            edges.add((parent.relative_to(root).as_posix(),
                       child.relative_to(root).as_posix()))
    return edges


def dependency_paths(entry, root, generated_root=None, *, trace_edges=None):
    cwd = Path(entry['directory'])
    args = entry.get('arguments') or shlex.split(entry['command'])
    # CMake's Windows Makefiles can use generated include response files.
    # Expand only files inside the newly configured build directory, never
    # arbitrary repository/user response files or nested response options.
    if generated_root is not None:
        expanded = []
        for arg in args:
            if arg.startswith('@'):
                response = Path(arg[1:])
                if not response.is_absolute():
                    response = cwd / response
                response = response.resolve(strict=True)
                if not response.is_relative_to(generated_root):
                    raise ValueError('response file outside configured build')
                expanded.extend(shlex.split(response.read_text(encoding='utf-8')))
            else:
                expanded.append(arg)
        args = expanded
    # Fresh CMake compiler commands; never execute shell commands.
    if not args or '-c' not in args or args.count('-o') != 1:
        raise ValueError('unrecognized compile command')
    unsupported = [x for x in args[1:] if x.startswith(('@', '-M', '-Wp,'))]
    if unsupported:
        raise ValueError(f'unrecognized dependency/compiler options for {entry["file"]}: {unsupported}')
    out = args.index('-o')
    args = args[:out] + args[out+2:]
    args.remove('-c')
    command = args + ['-M', '-MT', 'ae-dependencies']
    if trace_edges is None:
        raw = run(command, cwd).decode('utf-8')
    else:
        result = subprocess.run(command + ['-H'], cwd=cwd, check=True,
                                stdout=subprocess.PIPE, stderr=subprocess.PIPE,
                                text=True, encoding='utf-8')
        raw = result.stdout
    prefix = 'ae-dependencies:'
    if not raw.startswith(prefix):
        raise ValueError('unrecognized dependency output')
    body = raw[len(prefix):].replace('\\\n', ' ')
    # Reject unusual make escaping rather than risk a false negative.
    if '$' in body or '\\#' in body or '\\:' in body or '\\' in body:
        raise ValueError('complex make dependency escaping')
    deps = set()
    source = Path(entry['file'])
    if not source.is_absolute():
        source = cwd / source
    source = source.resolve(strict=True)
    source_seen = False
    for value in body.split():
        if ':' in value:
            raise ValueError('unexpected make rule')
        p = Path(value)
        if not p.is_absolute():
            p = cwd / p
        lexical = Path(os.path.abspath(p))
        resolved = lexical.resolve(strict=True)
        source_seen |= resolved == source
        for candidate in (lexical, resolved):
            if candidate.is_relative_to(root):
                deps.add(candidate.relative_to(root).as_posix())
    if not source_seen or not (source.is_relative_to(root) or
                              (generated_root is not None and source.is_relative_to(generated_root))):
        raise ValueError('dependency scan omitted or unexpected translation unit')
    if trace_edges is not None:
        trace_edges.update(include_trace_edges(result.stderr, source, cwd, root))
    return deps


def configure_cmake(root, source, build, options):
    """Collect CMake's actual configure inputs, not a guessed include tree."""
    query = build / '.cmake/api/v1/query'
    query.mkdir(parents=True)
    (query / 'cmakeFiles-v1').touch()
    run(['cmake', '-S', str(source), '-B', str(build),
         '-DCMAKE_EXPORT_COMPILE_COMMANDS=ON', *options], root)
    reply = build / '.cmake/api/v1/reply'
    indexes = list(reply.glob('index-*.json'))
    if len(indexes) != 1:
        raise ValueError('missing or ambiguous CMake file API index')
    index = json.loads(indexes[0].read_text())
    entry = index['reply']['cmakeFiles-v1']
    name = entry['jsonFile']
    if (entry['kind'] != 'cmakeFiles' or entry['version']['major'] != 1 or
            not re.fullmatch(r'cmakeFiles-v1-[A-Za-z0-9]+\.json', name)):
        raise ValueError('unrecognized CMake file API response')
    model = json.loads((reply / name).read_text())
    if (model['kind'] != 'cmakeFiles' or model['version']['major'] != 1 or
            Path(model['paths']['source']).resolve() != source.resolve() or
            Path(model['paths']['build']).resolve() != build.resolve()):
        raise ValueError('CMake file API source/build identity mismatch')
    inputs = model['inputs']
    if not isinstance(inputs, list) or not inputs:
        raise ValueError('missing CMake configure inputs')
    deps = set()
    for item in inputs:
        path = Path(item['path'])
        if not path.is_absolute():
            path = source / path
        lexical = Path(os.path.abspath(path))
        resolved = lexical.resolve()
        for candidate in (lexical, resolved):
            if candidate.is_relative_to(root):
                if not candidate.is_file():
                    raise ValueError(f'missing repository configure input: {candidate}')
                deps.add(candidate.relative_to(root).as_posix())
    expected = (source / 'CMakeLists.txt').relative_to(root).as_posix()
    if expected not in deps:
        raise ValueError('configure graph omitted CMake entry point')
    return deps


def seed_graph(root, scratch, *, source='anet', include_startup=False):
    deps = set()
    modes = [('OFF', False), ('ON', False)]
    if source == 'wiki' and include_startup:
        # Admission covers the actual startup regression configuration too.
        # Keep it out of the strict standalone generator isolation check.
        modes.append(('OFF', True))
    for mode, startup in modes:
        build = scratch / ('startup' if startup else mode)
        mode_deps = configure_cmake(root, root / 'tests', build,
                                    ['-DCMAKE_BUILD_TYPE=Release',
                                     '-DAE_SEED_ONLY=ON', '-DAE_SEED_LIVE_HTTP=' + mode,
                                     '-DAE_SEED_SOURCE=' + source,
                                     '-DAE_WIKI_STARTUP_REGRESSION=' + ('ON' if startup else 'OFF')])
        entries = json.loads((build / 'compile_commands.json').read_text())
        if not isinstance(entries, list) or not entries:
            raise ValueError('missing compiler dependency baseline')
        # Seed-only CMake exports all generator, regression and Data Core TUs.
        for entry in entries:
            mode_deps.update(dependency_paths(entry, root))
        if not (SEED_SOURCE_TARGETS[source] | {'lib/sqlite/sqlite3.c'}) <= mode_deps:
            raise ValueError('seed-only graph missing required build targets')
        deps.update(mode_deps)
    return deps


def runtime_graph(root, scratch):
    """Windows DLL and native runtime regression compiler closures, plus ASan."""
    deps = set()
    for name, source, options, expected in (
        ('windows', root, ['-DCMAKE_BUILD_TYPE=Release',
                           '-DCMAKE_CXX_STANDARD=17',
                           '-DCMAKE_CXX_FLAGS=' + ('' if os.environ.get('AE_WINDOWS_NATIVE_THREADS') == '1' else '-mcrtdll=ucrtbase'),
                           '-DCMAKE_C_FLAGS=' + ('' if os.environ.get('AE_WINDOWS_NATIVE_THREADS') == '1' else '-mcrtdll=ucrtbase')],
         {'src/dllmain.cpp', 'lib/sqlite/sqlite3.c'}),
        ('native', root / 'tests', ['-DCMAKE_BUILD_TYPE=Debug',
                                   '-DAE_RUNTIME_ONLY=ON'],
         {'tests/library_backup.cpp', 'lib/sqlite/sqlite3.c'}),
    ):
        build = scratch / name
        mode_deps = configure_cmake(root, source, build, options)
        entries = json.loads((build / 'compile_commands.json').read_text())
        if not isinstance(entries, list) or not entries:
            raise ValueError('missing runtime compiler commands')
        for entry in entries:
            # Generated RC commands have no C/C++ dependency protocol; all
            # resource inputs are outside the narrow seed-only candidate set.
            source_file = Path(entry['file'])
            if not source_file.is_absolute():
                source_file = Path(entry['directory']) / source_file
            if name == 'windows' and source_file.resolve().parent == build and source_file.name in {
                    'embedded_icons.rc', 'BuildVersion.rc'}:
                continue
            mode_deps.update(dependency_paths(entry, root, generated_root=build))
        if not expected <= mode_deps:
            raise ValueError('runtime graph missing required build targets')
        deps.update(mode_deps)
    # Match the standalone sanitizer workflow's actual compiler closure.
    flags = shlex.split('-std=c++17 -O1 -g -fno-omit-frame-pointer -fno-pie '
                        '-fsanitize=address,undefined -fno-sanitize-recover=all -Ilib')
    for unit in ('tests/untrusted_fuzz.cpp', 'src/ChatLink.cpp', 'src/WikiReferenceParser.cpp'):
        deps.update(dependency_paths({'directory': str(root), 'file': unit,
                                      'arguments': ['g++', *flags, '-c', unit,
                                                    '-o', 'unused.o']}, root))
    return deps


def classify(root, base, head, *, force=False, consumer='seed', graph=None,
             preflight_only=False, jobs=1, seed_source='anet'):
    """Return (verification_required, reason); uncertainty requires verification."""
    if consumer not in {'seed', 'runtime'}:
        raise ValueError('unknown consumer')
    if jobs not in (1, 2):
        raise ValueError('dependency graph jobs must be 1 or 2')
    if graph is None:
        graph = partial(seed_graph, source=seed_source, include_startup=(seed_source == 'wiki')) if consumer == 'seed' else runtime_graph
    if force:
        return True, 'explicit verification'
    try:
        changes = changed_paths(root, base, head)
        if not changes or all(docs_only(p, consumer) for p in changes):
            return False, 'no build inputs changed'
        if preflight_only:
            return True, 'compiler/configure evidence or other verification required'
        if consumer == 'runtime' and any(p not in (SEED_EXCLUSIVE_CANDIDATES | SEED_PUBLICATION_CANDIDATES)
                                         and not docs_only(p, consumer) for p in changes):
            return True, 'not exclusively known host-seed compiler inputs'
        # Only explicitly partitioned opposite-consumer CMake modules qualify
        # through actual configure evidence. Unknown scripts, fixtures, shared
        # build definitions and other non-compiler inputs stay conservative.
        config_candidates = ((RUNTIME_BUILD_CANDIDATES | RUNTIME_ASSET_CANDIDATES)
                             | set(SEED_SOURCE_BUILD_MODULES.values()) if consumer == 'seed' else
                             ({'cmake/SeedTargets.cmake', *SEED_SOURCE_BUILD_MODULES.values()} | SEED_PUBLICATION_CANDIDATES))
        unknown = sorted(p for p in changes if not ordinary_code(p) and not docs_only(p, consumer)
                         and p not in config_candidates)
        if unknown:
            return True, 'non-compiler/build inputs: ' + ', '.join(unknown)
        with tempfile.TemporaryDirectory(prefix='ae-seed-deps-') as tmp:
            scratch = Path(tmp)
            old = scratch / 'base'
            run(['git', 'worktree', 'add', '--detach', str(old), base], root)
            try:
                if jobs == 1:
                    deps = graph(root, scratch / 'head-build') | graph(old, scratch / 'base-build')
                else:
                    # Separate worktrees and build trees. Join both tasks before
                    # cleaning up either tree, even if one scan fails.
                    # Missing evidence cannot be inferred from its sibling.
                    with ThreadPoolExecutor(max_workers=2) as pool:
                        current = pool.submit(graph, root, scratch / 'head-build')
                        previous = pool.submit(graph, old, scratch / 'base-build')
                        deps = current.result() | previous.result()
            finally:
                run(['git', 'worktree', 'remove', '--force', str(old)], root)
        affected = sorted(changes & deps)
        if affected:
            return True, 'compiler/configure dependency changed: ' + ', '.join(affected)
        return False, f'both {consumer} graphs exclude all changed compiler/configure and qualified non-compiler inputs'
    except (OSError, ValueError, KeyError, TypeError, subprocess.SubprocessError) as exc:
        return True, f'dependency evidence unavailable: {exc}'


def verify_seed_closure(deps, source='anet'):
    opposite = 'wiki' if source == 'anet' else 'anet'
    # Wiki persistence and source qualification stay outside the ArenaNet
    # closure. Package C can move canonical Wiki codecs to a portable target.
    wiki_seed_allowed = WIKI_PORTABLE_INPUTS
    runtime_only = RUNTIME_ONLY_SEED_INPUTS if source == 'anet' else RUNTIME_ONLY_SEED_INPUTS - wiki_seed_allowed
    forbidden = (PRIVATE_DATABASE_INPUTS | RUNTIME_BUILD_CANDIDATES | runtime_only |
                 SEED_SOURCE_TARGETS[opposite] | {SEED_SOURCE_BUILD_MODULES[opposite]})
    unexpected = forbidden & deps
    if unexpected:
        raise ValueError('runtime-only inputs in seed graph: ' + ', '.join(sorted(unexpected)))
    print(f'Seed dependency graph verified: {len(deps)} repository inputs; no private database owner or runtime build inputs')


def classify_and_verify_seed(root, base, head, *, force=False, jobs=1, graph=None, seed_source='anet'):
    """Reuse only a complete HEAD graph from this invocation, never a cached result."""
    if graph is None and seed_source == 'wiki':
        # Admission includes the startup harness, whose runtime adapter must
        # not be mistaken for a standalone generator dependency.
        required, reason = classify(root, base, head, force=force, jobs=jobs, seed_source=seed_source)
        if required:
            with tempfile.TemporaryDirectory(prefix='ae-seed-graph-') as tmp:
                verify_seed_closure(seed_graph(root, Path(tmp), source=seed_source), seed_source)
        return required, reason
    observed = None
    if graph is None:
        graph = partial(seed_graph, source=seed_source)

    def observe(source, scratch):
        nonlocal observed
        deps = graph(source, scratch)
        if source == root:
            observed = deps
        return deps

    required, reason = classify(root, base, head, force=force, jobs=jobs, graph=observe, seed_source=seed_source)
    if required:
        if observed is not None:
            # The scan was run on the same checkout with the same options,
            # toolchain, generated inputs and classifier implementation.
            if run(['git', 'rev-parse', 'HEAD'], root).decode().strip() != head:
                raise ValueError('checkout changed during dependency verification')
            verify_seed_closure(observed, seed_source)
            print('Reused complete in-process HEAD seed dependency graph')
        else:
            # Explicit, uncertain or failed admission still requires a fresh
            # actual closure. Failure here prevents successful verification.
            with tempfile.TemporaryDirectory(prefix='ae-seed-graph-') as tmp:
                verify_seed_closure(graph(root, Path(tmp)), seed_source)
    return required, reason


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--base', default='')
    parser.add_argument('--head', default='')
    parser.add_argument('--force', action='store_true')
    parser.add_argument('--preflight', action='store_true', help='skip only unambiguous docs-only changes')
    parser.add_argument('--runtime', action='store_true')
    parser.add_argument('--seed-source', choices=SEED_SOURCE_TARGETS, default='anet')
    parser.add_argument('--jobs', type=int, choices=(1, 2), default=1,
                        help='independent base/head graph scans (default: 1)')
    parser.add_argument('--verify-runtime-graph', action='store_true')
    parser.add_argument('--verify-seed-graph', action='store_true')
    parser.add_argument('--verify-required-seed-graph', action='store_true',
                        help='verify required seed closure using fresh in-process evidence')
    parser.add_argument('--root', type=Path, default=Path.cwd())
    args = parser.parse_args()
    if args.verify_seed_graph:
        with tempfile.TemporaryDirectory(prefix='ae-seed-graph-') as tmp:
            deps = seed_graph(args.root.resolve(), Path(tmp), source=args.seed_source)
        verify_seed_closure(deps, args.seed_source)
        return
    if args.verify_runtime_graph:
        with tempfile.TemporaryDirectory(prefix='ae-runtime-graph-') as tmp:
            deps = runtime_graph(args.root.resolve(), Path(tmp))
        unexpected = SEED_EXCLUSIVE_CANDIDATES & deps
        if unexpected:
            raise ValueError('host seed inputs in runtime graph: ' + ', '.join(sorted(unexpected)))
        print(f'Runtime dependency graph verified: {len(deps)} repository inputs; no host seed source or build inputs')
        return
    consumer = 'runtime' if args.runtime else 'seed'
    if args.verify_required_seed_graph:
        if args.runtime or args.preflight:
            parser.error('--verify-required-seed-graph requires seed classification')
        required, reason = classify_and_verify_seed(
            args.root.resolve(), args.base, args.head, force=args.force, jobs=args.jobs, seed_source=args.seed_source)
    else:
        required, reason = classify(args.root.resolve(), args.base, args.head,
                                    force=args.force, consumer=consumer,
                                    preflight_only=args.preflight, jobs=args.jobs, seed_source=args.seed_source)
    print(f'{consumer.capitalize()} verification required: {str(required).lower()} ({reason})')
    if output := os.environ.get('GITHUB_OUTPUT'):
        with open(output, 'a', encoding='utf-8') as f:
            f.write(f'required={str(required).lower()}\n')
            if args.verify_required_seed_graph and required:
                f.write('closure_verified=true\n')


if __name__ == '__main__':
    main()
