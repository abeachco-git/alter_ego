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
