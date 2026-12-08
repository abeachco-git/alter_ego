#!/usr/bin/env python3
"""Exercise real compiler dependency graphs with local Git/CMake fixtures."""
from pathlib import Path
import json
import subprocess
import tempfile
import threading
import unittest
from classify_seed_dependencies import (classify, classify_and_verify_seed, configure_cmake, dependency_paths, seed_graph,
                                        PRIVATE_DATABASE_INPUTS, RUNTIME_BUILD_CANDIDATES, RUNTIME_ONLY_SEED_INPUTS,
                                        RUNTIME_ASSET_CANDIDATES, WIKI_PORTABLE_INPUTS,
                                        verify_seed_closure)


class ClassifierTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.git('init', '-q')
        self.git('config', 'user.email', 'test@example.invalid')
        self.git('config', 'user.name', 'Fixture')
        files = {
            'CMakeLists.txt': '''cmake_minimum_required(VERSION 3.20)
project(RuntimeFixture LANGUAGES C CXX)
include(cmake/RuntimeTargets.cmake)
''',
            'cmake/RuntimeTargets.cmake': 'add_library(runtime STATIC src/presentation.cpp)\n',
            'cmake/RuntimeTests.cmake': '# runtime tests only\n',
            'cmake/RuntimeDataCore.cmake': '''add_library(ae_runtime_data_core STATIC ../src/SettingsStore.cpp ../src/AccountCacheSchema.cpp ../src/MarketStore.cpp ../src/NativeLibrarySchema.cpp ../src/CharacterIdentityStore.cpp)
target_link_libraries(ae_runtime_data_core PUBLIC ae_data_core)
''',
            'cmake/DataCore.cmake': '''add_library(ae_sqlite STATIC ../lib/sqlite/sqlite3.c)
add_library(ae_data_core STATIC ../src/data.cpp)
target_link_libraries(ae_data_core PUBLIC ae_sqlite)
''',
            'cmake/SeedTargets.cmake': '''add_library(ae_public_seed_cli STATIC ../tools/public_seed_cli.cpp)
target_link_libraries(ae_public_seed_cli PUBLIC ae_data_core)
if(AE_SEED_LIVE_HTTP)
  target_compile_definitions(ae_public_seed_cli PRIVATE AE_SEED_LIVE_HTTP)
endif()
add_executable(ae_public_seed_items ../tools/public_seed_items.cpp)
target_link_libraries(ae_public_seed_items PRIVATE ae_public_seed_cli)
add_executable(ae_public_seed_regression public_seed_regression.cpp)
target_link_libraries(ae_public_seed_regression PRIVATE ae_public_seed_cli)
''',
            'tests/CMakeLists.txt': '''cmake_minimum_required(VERSION 3.20)
project(Fixture LANGUAGES C CXX)
option(AE_SEED_ONLY "" OFF)
option(AE_SEED_LIVE_HTTP "" OFF)
option(AE_RUNTIME_ONLY "" OFF)
include(../cmake/DataCore.cmake)
if(NOT AE_SEED_ONLY)
  include(../cmake/RuntimeDataCore.cmake)
  include(../cmake/RuntimeTests.cmake)
endif()
if(NOT AE_RUNTIME_ONLY)
  include(../cmake/SeedTargets.cmake)
endif()
''',
            'tools/public_seed_items.cpp': 'int main(){return 0;}\n',
            'tools/public_seed_cli.cpp': '#include "../src/shared.h"\n#ifdef AE_SEED_LIVE_HTTP\n#include "../src/live.h"\n#endif\nint seed(){return 0;}\n',
            'tests/public_seed_regression.cpp': '#include "seed_test.h"\nint main(){return 0;}\n',
            'tests/seed_test.h': '#pragma once\n',
            'tests/runtime.cpp': 'int runtime_test(){return 0;}\n',
            'src/data.cpp': '#include "core_only.h"\nint core(){return 0;}\n',
            'src/core_only.h': '#pragma once\n',
            'src/SettingsStore.cpp': 'int SettingsStore_fixture(){return 0;}\n',
            'src/AccountCacheSchema.cpp': 'int AccountCacheSchema_fixture(){return 0;}\n',
            'src/MarketStore.cpp': 'int MarketStore_fixture(){return 0;}\n',
            'src/NativeLibrarySchema.cpp': 'int NativeLibrarySchema_fixture(){return 0;}\n',
            'src/CharacterIdentityStore.cpp': 'int CharacterIdentityStore_fixture(){return 0;}\n',
            'src/shared.h': '#include "transitive.h"\n',
            'src/transitive.h': '#pragma once\n',
            'src/live.h': '#pragma once\n',
            'src/presentation.cpp': 'int ui(){return 0;}\n',
            'lib/sqlite/sqlite3.c': 'int sqlite_fixture(void){return 0;}\n',
            'tests/fixtures/public_seed.json': '{}\n',
            'docs/roadmap.md': 'Initial\n',
        }
        for path, data in files.items():
            self.write(path, data)
        self.base = self.commit()

    def git(self, *args):
        return subprocess.check_output(['git', *args], cwd=self.root, stderr=subprocess.PIPE).decode().strip()

    def write(self, path, data):
        p = self.root / path
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_text(data)

    def append(self, path, data='// edited\n'):
        with (self.root / path).open('a') as f:
            f.write(data)

    def commit(self):
        self.git('add', '-A')
        self.git('commit', '-qm', 'Fixture revision')
        return self.git('rev-parse', 'HEAD')

    def result(self, expected, base=None):
        head = self.commit()
        required, reason = classify(self.root, base or self.base, head, jobs=2)
        self.assertEqual(required, expected, reason)
        self.assertNotIn('evidence unavailable', reason)

    def test_runtime_presentation(self):
        self.append('src/presentation.cpp')
        self.result(False)

    def test_runtime_regression(self):
        self.append('tests/runtime.cpp')
        self.result(False)

    def test_runtime_extraction_and_rename(self):
        self.git('mv', 'src/presentation.cpp', 'src/extracted.cpp')
        self.write('src/new_ui.h', '#pragma once\n')
        self.result(False)

    def test_transitive_shared_and_mixed_commit(self):
        self.append('src/presentation.cpp')
        self.append('src/transitive.h')
        self.result(True)

    def test_independent_arena_net_and_wiki_workloads(self):
        self.git('mv', 'cmake/SeedTargets.cmake', 'cmake/ArenaNetSeedTargets.cmake')
        self.write('cmake/SeedTargets.cmake', '''if(AE_SEED_SOURCE STREQUAL "wiki")
  include("${CMAKE_CURRENT_LIST_DIR}/WikiSeedTargets.cmake")
else()
  include("${CMAKE_CURRENT_LIST_DIR}/ArenaNetSeedTargets.cmake")
endif()
''')
        self.write('cmake/WikiSeedTargets.cmake', '''add_library(wiki_seed STATIC ../tools/wiki_seed_cli.cpp)
target_link_libraries(wiki_seed PRIVATE ae_data_core)
add_executable(wiki_seed_fixture wiki_seed_regression.cpp)
target_link_libraries(wiki_seed_fixture PRIVATE wiki_seed)
if(AE_SEED_LIVE_HTTP)
  target_compile_definitions(wiki_seed PRIVATE WIKI_HTTP)
endif()
option(AE_WIKI_STARTUP_REGRESSION "" OFF)
if(AE_WIKI_STARTUP_REGRESSION)
  target_compile_definitions(wiki_seed_fixture PRIVATE WIKI_STARTUP)
endif()
''')
        self.write('tools/wiki_seed_cli.cpp', '''#include "../src/shared.h"
#ifdef WIKI_HTTP
#include "wiki_seed_http.h"
#endif
int wiki_fixture(){return 0;}
''')
        self.write('tools/wiki_seed_http.h', '#pragma once\n')
        self.write('tests/wiki_seed_regression.cpp', '''#ifdef WIKI_STARTUP
#include "wiki_startup_fixture.h"
#endif
int main(){return 0;}
''')
        self.write('tests/wiki_startup_fixture.h', '#pragma once\n')
        self.write('tools/seed_difference_report.h', '#pragma once\n')
        self.write('tools/anet_seed_difference.h', '#include "seed_difference_report.h"\n')
        self.append('tools/public_seed_cli.cpp', '#include "anet_seed_difference.h"\n')
        self.append('tools/wiki_seed_cli.cpp', '#include "seed_difference_report.h"\n')
        self.write('tests/public_seed_regression.h', '#include "../tools/anet_seed_difference.h"\n')
        self.append('tests/public_seed_regression.cpp', '#include "public_seed_regression.h"\n')
        self.write('tools/publish_seed_release.sh', '# host publisher\n')
        self.write('tools/test_seed_publication.py', '# host fixture\n')
        self.write('.github/workflows/public-seed-candidate.yml', '# host workflow\n')
        base = self.commit()
        for path, expected in (('src/presentation.cpp', (False, False, True)),
                               ('src/SettingsStore.cpp', (False, False, True)),
                               ('tools/public_seed_cli.cpp', (True, False, False)),
                               ('tools/wiki_seed_cli.cpp', (False, True, False)),
                               ('tools/wiki_seed_http.h', (False, True, False)),
                               ('tests/wiki_startup_fixture.h', (False, True, True)),
                               ('tools/anet_seed_difference.h', (True, False, False)),
                               ('tools/seed_difference_report.h', (True, True, False)),
                               ('tests/public_seed_regression.h', (True, False, False)),
                               ('tools/publish_seed_release.sh', (True, True, False)),
                               ('tools/test_seed_publication.py', (True, True, False)),
                               ('.github/workflows/public-seed-candidate.yml', (True, True, False)),
                               ('cmake/WikiSeedTargets.cmake', (False, True, False)),
                               ('src/shared.h', (True, True, True)),
                               ('docs/roadmap.md', (False, False, False)),
                               ('tools/unclassified-input.dat', (True, True, True))):
            with self.subTest(path=path):
                self.git('reset', '--hard', base)
                self.append(path, '# changed\n' if path.endswith('.cmake') else '// changed\n')
                head = self.commit()
                for source, affected in zip(('anet', 'wiki'), expected):
                    required, reason = classify(self.root, base, head, seed_source=source, jobs=2)
                    self.assertEqual(affected, required, reason)
                    self.assertNotIn('evidence unavailable', reason)
                required, reason = classify(self.root, base, head, consumer='runtime', graph=self.runtime_fixture_graph)
                self.assertEqual(expected[2], required, reason)
                if path == 'tests/wiki_startup_fixture.h':
                    required, reason = classify_and_verify_seed(self.root, base, head, seed_source='wiki', jobs=2)
                    self.assertTrue(required, reason)
                    with tempfile.TemporaryDirectory() as tmp:
                        self.assertNotIn(path, seed_graph(self.root, Path(tmp), source='wiki'))

    def test_core_archive_dependency(self):
        self.append('src/core_only.h')
        self.result(True)

    def test_runtime_only_database_owners(self):
        for name in ('SettingsStore', 'AccountCacheSchema', 'MarketStore', 'NativeLibrarySchema', 'CharacterIdentityStore'):
            self.append(f'src/{name}.cpp')
        self.result(False)
        with tempfile.TemporaryDirectory() as tmp:
            deps = seed_graph(self.root, Path(tmp))
        self.assertFalse((PRIVATE_DATABASE_INPUTS | RUNTIME_BUILD_CANDIDATES) & deps)

    def test_seed_orchestration(self):
        self.append('tools/public_seed_cli.cpp')
        self.result(True)

    def test_live_only_dependency(self):
        self.append('src/live.h')
        self.result(True)

    def test_seed_regression_dependency(self):
        self.append('tests/seed_test.h')
        self.result(True)

    def test_seed_fixture(self):
        self.write('tests/fixtures/public_seed.json', '{"new": true}\n')
        self.result(True)

    def test_deleted_dependency_removed_from_head(self):
        self.write('src/shared.h', '#pragma once\n')
        (self.root / 'src/transitive.h').unlink()
        self.result(True)

    def test_new_dependency(self):
        self.append('src/shared.h', '#include "new.h"\n')
        self.write('src/new.h', '#pragma once\n')
        self.result(True)

    def test_register_new_runtime_translation_unit(self):
        self.write('src/new_page.cpp', 'int page(){return 0;}\n')
        self.append('cmake/RuntimeTargets.cmake',
                    'target_sources(runtime PRIVATE src/new_page.cpp)\n')
        self.result(False)

    def test_runtime_build_modules(self):
        for path in RUNTIME_BUILD_CANDIDATES:
            self.append(path, '# runtime change\n')
        self.result(False)

    def test_quick_access_artwork_219(self):
        # Exact non-compiler paths that forced seed #219; accompanying
        # runtime source/test changes must not force seed compilation either.
        for path in sorted(RUNTIME_ASSET_CANDIDATES):
            self.write(path, 'runtime artwork fixture\n')
        for path in ('src/AlterEgoAlertArtwork.h', 'src/InventoryShortcutArtwork.h',
                     'src/LoadoutAlertCore.h', 'src/SettingsView.h'):
            self.write(path, '#pragma once\n')
        for path in ('src/SettingsView.cpp', 'src/dllmain.cpp', 'tests/build_compare_core.cpp'):
            self.write(path, '// runtime only\n')
        for path in ('docs/architecture.md', 'docs/regression-testing.md',
                     'docs/roadmap.md', 'docs/ui-components.md'):
            self.write(path, 'Runtime artwork notes\n')
        self.result(False)
        self.base = self.git('rev-parse', 'HEAD')
        self.append('tools/gen_qa_alert.py', '# updated artwork tool\n')
        self.append('src/core_only.h')
        self.result(True)

    def test_quick_access_candidate_consumed_by_seed(self):
        # A real configure dependency defeats the exception even in only
        # the HTTP-enabled graph; removal in HEAD is covered by base evidence.
        self.write('assets/quick-access/split-mask.svg', '<svg/>\n')
        self.append('cmake/SeedTargets.cmake',
                    'if(AE_SEED_LIVE_HTTP)\nconfigure_file(../assets/quick-access/split-mask.svg mask.svg COPYONLY)\nendif()\n')
        self.base = self.commit()
        self.append('assets/quick-access/split-mask.svg', '<!-- changed -->\n')
        self.result(True)
        self.base = self.git('rev-parse', 'HEAD')
        self.write('cmake/SeedTargets.cmake', self.git('show', f'{self.base}:cmake/SeedTargets.cmake').split('if(AE_SEED_LIVE_HTTP)\nconfigure_file')[0])
        self.append('assets/quick-access/split-mask.svg', '<!-- removed dependency -->\n')
        self.result(True)

    def test_unknown_noncompiler_inputs_still_require_seed(self):
        for path in ('assets/quick-access/new.png', 'assets/new.png',
                     'tools/new_tool.py', 'tools/other.md'):
            with self.subTest(path=path):
                self.write(path, 'unknown input\n')
                self.result(True)
                self.base = self.git('rev-parse', 'HEAD')

    def test_runtime_gate_quick_access_artwork(self):
        self.write('assets/quick-access/split-mask.svg', '<svg/>\n')
        self.runtime_result(True)

    def test_runtime_build_module_consumed_by_seed(self):
        # Even an indirect input read via configure_file must be in the graph.
        self.append('cmake/SeedTargets.cmake',
                    'if(AE_SEED_LIVE_HTTP)\nconfigure_file(../cmake/RuntimeTargets.cmake runtime-copy.cmake COPYONLY)\nendif()\n')
        self.base = self.commit()
        self.append('cmake/RuntimeTargets.cmake', '# consumed by seed\n')
        self.result(True)

    def test_shared_build_module(self):
        self.append('cmake/DataCore.cmake', '# shared change\n')
        self.result(True)

    def test_unknown_build_module(self):
        self.write('cmake/Unknown.cmake', '# unknown\n')
        self.result(True)

    def test_build_definition_change(self):
        self.append('tests/CMakeLists.txt', '# edited\n')
        self.result(True)

    def test_docs_only(self):
        self.write('docs/roadmap.md', 'Edited\n')
        self.result(False)

    def test_known_root_documents(self):
        # Keep root prose exact, including license/notice for seed only.
        def unexpected_graph(root, scratch):
            self.fail('known documentation must not need compiler evidence')
        for path in ('AGENTS.md', 'CHANGELOG.md', 'CLAUDE.md', 'CONTRIBUTING.md',
                     'PRIVACY.md', 'README.md', 'SECURITY.md', 'LICENSE',
                     'THIRD_PARTY_NOTICES.txt'):
            with self.subTest(path=path):
                self.write(path, 'Documentation fixture\n')
                head = self.commit()
                for preflight in (False, True):
                    self.assertFalse(classify(self.root, self.base, head,
                                              preflight_only=preflight,
                                              graph=unexpected_graph)[0])
                self.assertTrue(classify(self.root, self.base, head, force=True,
                                         preflight_only=True, graph=unexpected_graph)[0])
                if path in ('LICENSE', 'THIRD_PARTY_NOTICES.txt'):
                    self.assertTrue(classify(self.root, self.base, head,
                                             consumer='runtime', graph=unexpected_graph)[0])
                self.base = head
        self.write('unknown-root.md', 'Unqualified input\n')
        head = self.commit()
        self.assertTrue(classify(self.root, self.base, head, graph=unexpected_graph)[0])

    def test_preflight_preserves_actual_graph_admission(self):
        # No toolchain is needed for an unforced docs-only diff. Every
        # other category must continue through actual closure admission.
        def unexpected_graph(root, scratch):
            self.fail('initial preflight must not configure or preprocess')
        self.append('docs/roadmap.md')
        head = self.commit()
        self.assertFalse(classify(self.root, self.base, head, preflight_only=True,
                                  graph=unexpected_graph)[0])
        self.assertTrue(classify(self.root, self.base, head, force=True,
                                 preflight_only=True, graph=unexpected_graph)[0])
        self.assertTrue(classify(self.root, 'f' * 40, head, preflight_only=True,
                                 graph=unexpected_graph)[0])
        for path in ('src/presentation.cpp', 'src/SettingsStore.cpp',
                     'assets/quick-access/split-mask.svg', 'src/core_only.h',
                     'tools/public_seed_cli.cpp', 'src/live.h',
                     'cmake/DataCore.cmake', 'tools/new_unknown.py'):
            with self.subTest(path=path):
                self.base = head
                if (self.root / path).exists():
                    self.append(path, '# edited\n' if path.endswith('.cmake') else '// edited\n')
                else:
                    self.write(path, 'fixture\n')
                head = self.commit()
                self.assertTrue(classify(self.root, self.base, head,
                                         preflight_only=True, graph=unexpected_graph)[0])
        # Actual full classification of these categories is exercised by the
        # real Git/CMake fixtures above; do not repeat eight graph scans.

    def test_offline_and_http_runtime_named_transitive_inputs(self):
        # A header that looks like presentation code can be a legitimate
        # indirect seed input in either mode. Change ONLY that header after
        # installing the dependency, so a source-diff heuristic cannot pass.
        self.write('src/offline_presentation_fixture.h', '#pragma once\n')
        self.write('src/http_presentation_fixture.h', '#pragma once\n')
        self.write('src/mode_fixture.h',
                   '#ifdef AE_SEED_LIVE_HTTP\n'
                   '#include "http_presentation_fixture.h"\n'
                   '#else\n#include "offline_presentation_fixture.h"\n#endif\n')
        self.append('tools/public_seed_cli.cpp', '#include "../src/mode_fixture.h"\n')
        self.base = self.commit()
        for mode in ('offline', 'http'):
            with self.subTest(mode=mode):
                self.append(f'src/{mode}_presentation_fixture.h')
                head = self.commit()
                self.assertTrue(classify(self.root, self.base, head,
                                         preflight_only=True)[0])
                required, reason = classify_and_verify_seed(
                    self.root, self.base, head, jobs=2)
                self.assertTrue(required, reason)
                self.assertIn('compiler/configure dependency changed', reason)
                self.base = head

    def test_missing_baseline(self):
        self.append('src/presentation.cpp')
        head = self.commit()
        required, reason = classify(self.root, 'f' * 40, head)
        self.assertTrue(required)
        self.assertIn('evidence unavailable', reason)

    def test_broken_preprocessor(self):
        self.append('src/shared.h', '#include "does_not_exist.h"\n')
        head = self.commit()
        required, reason = classify(self.root, self.base, head, jobs=2)
        self.assertTrue(required)
        self.assertIn('evidence unavailable', reason)

    def runtime_fixture_graph(self, root, scratch):
        # A real isolated native runtime configure/compile graph stands in
        # for the UCRT and runtime regression graphs.
        deps = configure_cmake(root, root, scratch, [])
        for entry in json.loads((scratch / 'compile_commands.json').read_text()):
            deps.update(dependency_paths(entry, root))
        return deps

    def runtime_result(self, expected):
        head = self.commit()
        required, reason = classify(self.root, self.base, head, consumer='runtime',
                                    graph=self.runtime_fixture_graph, jobs=2)
        self.assertEqual(required, expected, reason)
        self.assertNotIn('evidence unavailable', reason)

    def test_runtime_gate_seed_exclusive(self):
        self.append('tools/public_seed_cli.cpp')
        self.runtime_result(False)

    def test_runtime_gate_seed_build_module(self):
        self.append('cmake/SeedTargets.cmake', '# seed configuration only\n')
        self.runtime_result(False)

    def test_runtime_gate_consumed_seed_build_module(self):
        self.append('cmake/RuntimeTargets.cmake',
                    'configure_file(cmake/SeedTargets.cmake seed-copy.cmake COPYONLY)\n')
        self.base = self.commit()
        self.append('cmake/SeedTargets.cmake', '# consumed configuration\n')
        self.runtime_result(True)

    def test_runtime_gate_shared_change(self):
        self.append('tools/public_seed_cli.cpp')
        self.append('src/core_only.h')
        self.runtime_result(True)

    def test_runtime_gate_unknown_seed_named_file(self):
        self.write('tools/public_seed_extra.cpp', 'int extra(){return 0;}')
        self.runtime_result(True)

    def test_runtime_gate_existing_dependency(self):
        self.write('tools/public_seed_cli.h', '#pragma once\n')
        self.write('src/presentation.cpp', '#include "../tools/public_seed_cli.h"\n')
        self.base = self.commit()
        self.append('tools/public_seed_cli.h')
        self.runtime_result(True)

    def test_reporting_inputs_consumed_by_runtime(self):
        self.write('tools/seed_difference_report.h', '#pragma once\n')
        self.write('src/presentation.cpp', '#include "../tools/seed_difference_report.h"\n')
        self.write('tools/publish_seed_release.sh', '# host script\n')
        self.append('cmake/RuntimeTargets.cmake',
                    'configure_file(tools/publish_seed_release.sh report-copy.sh COPYONLY)\n')
        self.base = self.commit()
        self.append('tools/seed_difference_report.h')
        self.runtime_result(True)
        self.base = self.git('rev-parse', 'HEAD')
        self.append('tools/publish_seed_release.sh', '# edited\n')
        self.runtime_result(True)

    def test_runtime_gate_missing_baseline(self):
        self.append('tools/public_seed_cli.cpp')
        head = self.commit()
        required, reason = classify(self.root, 'f' * 40, head, consumer='runtime',
                                    graph=self.runtime_fixture_graph)
        self.assertTrue(required)
        self.assertIn('evidence unavailable', reason)

    def test_parallel_graph_equivalence_and_failure(self):
        self.append('src/transitive.h')
        head = self.commit()
        self.assertEqual(classify(self.root, self.base, head, jobs=1),
                         classify(self.root, self.base, head, jobs=2))
        # A barrier establishes that independent scans really overlap.
        # Simulate either failed scan while its peer succeeds; fail closed.
        for failed in ('head-build', 'base-build'):
            barrier = threading.Barrier(2, timeout=10)
            def graph(root, scratch):
                barrier.wait()
                if scratch.name == failed:
                    raise ValueError('fixture unavailable')
                return set()
            required, reason = classify(self.root, self.base, head,
                                        graph=graph, jobs=2)
            self.assertTrue(required)
            self.assertIn('evidence unavailable', reason)
            self.assertEqual(len(self.git('worktree', 'list', '--porcelain').split('worktree ')), 2)

    def test_required_seed_closure_reuse(self):
        self.append('src/transitive.h')
        head = self.commit()
        calls = []
        def observe(root, scratch):
            calls.append(root)
            return seed_graph(root, scratch)
        required, _ = classify_and_verify_seed(self.root, self.base, head,
                                               jobs=2, graph=observe)
        self.assertTrue(required)
        self.assertEqual(calls.count(self.root), 1)
        self.assertEqual(len(calls), 2)
        calls.clear()
        self.assertTrue(classify_and_verify_seed(self.root, self.base, head,
                                                force=True, graph=observe)[0])
        self.assertEqual(calls, [self.root])

    def test_required_seed_closure_missing_or_forbidden(self):
        self.append('src/transitive.h')
        head = self.commit()
        calls = []
        def fail_head_once(root, scratch):
            if root == self.root:
                calls.append(root)
                if len(calls) == 1:
                    raise ValueError('fixture unavailable')
            return seed_graph(root, scratch)
        self.assertTrue(classify_and_verify_seed(self.root, self.base, head,
                                                jobs=2, graph=fail_head_once)[0])
        self.assertEqual(len(calls), 2)
        def forbidden(root, scratch):
            return {'src/transitive.h', 'src/SettingsStore.cpp'}
        with self.assertRaisesRegex(ValueError, 'runtime-only inputs'):
            classify_and_verify_seed(self.root, self.base, head, jobs=2, graph=forbidden)
        def missing(root, scratch):
            raise ValueError('fixture unavailable')
        with self.assertRaisesRegex(ValueError, 'fixture unavailable'):
            classify_and_verify_seed(self.root, self.base, head, jobs=2, graph=missing)

    def test_wiki_portable_partition(self):
        verify_seed_closure(WIKI_PORTABLE_INPUTS, 'wiki')
        with self.assertRaisesRegex(ValueError, 'runtime-only inputs'):
            verify_seed_closure(WIKI_PORTABLE_INPUTS, 'anet')
        # Wiki owns the portable event store and typed import. ArenaNet
        # still rejects both. The startup and runtime adapters stay private.
        for path in ('src/WikiEventStore.cpp', 'src/WikiSeed.cpp'):
            with self.subTest(path=path):
                verify_seed_closure({path}, 'wiki')
                with self.assertRaisesRegex(ValueError, 'runtime-only inputs'):
                    verify_seed_closure({path}, 'anet')
        for path in ('src/WikiCacheOwner.cpp', 'src/WikiCacheSchema.h', 'src/WikiEventRuntime.h',
                     'src/WikiConsumerRuntime.h', 'src/WikiSeedStartup.h', 'src/CacheDatabase.cpp'):
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, 'runtime-only inputs'):
                verify_seed_closure({path}, 'wiki')

    def test_runtime_policy_and_presentation_excluded(self):
        for path in RUNTIME_ONLY_SEED_INPUTS:
            with self.subTest(path=path), self.assertRaisesRegex(ValueError, 'runtime-only inputs'):
                verify_seed_closure({path})
        shared = {'src/RefreshPrimitives.h', 'src/PublicItemFields.h',
                  'src/ItemDefinitionCore.h'}
        verify_seed_closure(shared)
        # Actual compiler closure, not a path-based assumption. Runtime
        # headers are consumed by the runtime fixture only; the narrow shared
        # primitives are consumed by the seed fixture in both configurations.
        for path in sorted(RUNTIME_ONLY_SEED_INPUTS | shared):
            self.write(path, '#pragma once\n')
        for path in sorted(RUNTIME_ONLY_SEED_INPUTS):
            self.append('src/presentation.cpp', f'#include "{Path(path).name}"\n')
        for path in sorted(shared):
            self.append('src/shared.h', f'#include "{Path(path).name}"\n')
        self.base = self.commit()
        for path in sorted(RUNTIME_ONLY_SEED_INPUTS):
            self.append(path)
        self.result(False)
        self.base = self.git('rev-parse', 'HEAD')
        for path in sorted(shared):
            self.append(path)
        self.result(True)
        # A leak in only the HTTP-enabled closure must still fail.
        self.base = self.git('rev-parse', 'HEAD')
        self.write('src/TooltipCore.h', '#pragma once\ninline int runtime_tooltip_fixture(){return 1;}\n')
        self.write('src/live.h', '#pragma once\n#include "TooltipCore.h"\n')
        self.write('tools/public_seed_cli.cpp', '#include "../src/shared.h"\n'
                   '#ifdef AE_SEED_LIVE_HTTP\n#include "../src/live.h"\n'
                   'int seed(){return runtime_tooltip_fixture();}\n'
                   '#else\nint seed(){return 0;}\n#endif\n')
        head = self.commit()
        with tempfile.TemporaryDirectory() as tmp:
            deps = seed_graph(self.root, Path(tmp))
        self.assertIn('src/TooltipCore.h', deps)
        with self.assertRaisesRegex(ValueError, 'src/TooltipCore.h'):
            verify_seed_closure(deps)
        with self.assertRaisesRegex(ValueError, 'src/TooltipCore.h'):
            classify_and_verify_seed(self.root, self.base, head, jobs=2)

    def test_dispatch(self):
        self.assertTrue(classify(self.root, '', '', force=True)[0])


if __name__ == '__main__':
    unittest.main(verbosity=2)
