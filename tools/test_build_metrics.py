import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import build_metrics
from classify_seed_dependencies import classify, dependency_paths


class BuildMetricsTests(unittest.TestCase):
    def test_actual_include_edges(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp).resolve()
            (root / "unit.cpp").write_text('#include "a.h"\nint main(){}\n')
            (root / "a.h").write_text('#pragma once\n#include "b.h"\n')
            (root / "b.h").write_text('#pragma once\n')
            entry = {"directory": str(root), "file": "unit.cpp",
                     "arguments": ["g++", "-c", "unit.cpp", "-o", "unit.o"]}
            edges = set()
            deps = dependency_paths(entry, root, trace_edges=edges)
            self.assertEqual(deps, {"unit.cpp", "a.h", "b.h"})
            self.assertEqual(edges, {("unit.cpp", "a.h"), ("a.h", "b.h")})
            self.assertEqual(deps, dependency_paths(entry, root))

    def test_preflight_never_skips_uncertainty(self):
        with patch("classify_seed_dependencies.changed_paths", return_value={"docs/test.md"}):
            self.assertFalse(classify(Path.cwd(), "", "", preflight_only=True)[0])
        with patch("classify_seed_dependencies.changed_paths", return_value={"src/file.cpp"}):
            self.assertTrue(classify(Path.cwd(), "", "", preflight_only=True)[0])
        with patch("classify_seed_dependencies.changed_paths", side_effect=ValueError("unknown")):
            self.assertTrue(classify(Path.cwd(), "", "", preflight_only=True)[0])
        self.assertTrue(classify(Path.cwd(), "", "", preflight_only=True, force=True)[0])

    def test_profile_propagates_failure(self):
        with tempfile.TemporaryDirectory() as tmp:
            with patch.object(build_metrics, "OUT", Path(tmp)):
                result = build_metrics.profile(["/bin/false"])
                self.assertEqual(result, 1)
                records = list(Path(tmp).rglob("*.json"))
                self.assertEqual(len(records), 1)
                self.assertEqual(json.loads(records[0].read_text())["returncode"], 1)


    def test_cache_save_admission_is_conservative(self):
        counters = {"cache_miss": 0, "local_storage_write": 0, "cleanups_performed": 0,
                    "cache_size_kibibyte": 100, "max_cache_size_kibibyte": 1000}
        self.assertFalse(build_metrics.cache_should_save(counters))
        for key in ("cache_miss", "local_storage_write", "cleanups_performed"):
            self.assertTrue(build_metrics.cache_should_save(dict(counters, **{key: 1})))
        self.assertTrue(build_metrics.cache_should_save(dict(counters, cache_size_kibibyte=900)))
        self.assertTrue(build_metrics.cache_should_save(dict(counters, max_cache_size_kibibyte=0)))
        self.assertTrue(build_metrics.cache_should_save({}))

    def test_cache_keys_do_not_retain_raw_log(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "log"
            path.write_text("prefix Manifest key: abc123\nprivate path /secret\nprefix Result key: xyz789\n")
            self.assertEqual(build_metrics.sanitized_cache_keys(path),
                             {"Manifest key": "abc123", "Result key": "xyz789"})

    def test_decomposition_marker_and_mutation(self):
        from build_decomposition_metrics import parse_marker, mutated, affected
        sha = "a" * 40
        self.assertEqual(parse_marker(f"[build-decomposition:{sha}]"), sha)
        for message in ("", "[build-decomposition:abc]",
                        f"[build-decomposition:{sha}] [build-decomposition:{sha}]"):
            with self.assertRaises(ValueError):
                parse_marker(message)
        source = b"namespace A {\nint Test::Read() { return 7; }\n}\n"
        changed = mutated(source, "Test::Read(", "test")
        self.assertEqual(changed.replace(b'static_assert(true, "AE paired decomposition test");\n', b""), source)
        with self.assertRaises(ValueError):
            mutated(source, "Missing(", "test")
        self.assertEqual(affected([{"deps": {"a.cpp"}}, {"deps": {"b.cpp"}}], "a.cpp"),
                         [{"deps": {"a.cpp"}}])
