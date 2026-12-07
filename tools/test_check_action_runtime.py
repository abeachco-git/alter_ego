import unittest
from pathlib import Path
from tempfile import TemporaryDirectory
from check_action_runtime import declared_runtime, references, verify_local


class ActionRuntimeTests(unittest.TestCase):
    def test_reviewed_references(self):
        self.assertEqual(references("steps:\n  - uses: actions/checkout@v7.0.1\n"
                                    "  - uses: 'actions/cache/restore@v5' # cache\n",
                                    "fixture"),
                         {"actions/checkout@v7.0.1", "actions/cache/restore@v5"})

    def test_unqualified_versions_and_syntax_fail_closed(self):
        for ref in ("actions/checkout@v4", "actions/cache@v4", "unknown/action@v99",
                    "actions/checkout@main"):
            with self.subTest(ref=ref), self.assertRaises(ValueError):
                references(f"  - uses: {ref}\n", "fixture")
        with self.assertRaises(ValueError):
            references("  - {uses: actions/checkout@v4}\n", "fixture")

    def test_explicit_local_action_checks_actual_manifest_and_entry(self):
        ref = "./tools/wiki_checkpoint_action"
        self.assertEqual(references(f"  - uses: {ref}\n", "fixture"), {ref})
        with self.assertRaises(ValueError):
            references("  - uses: ./tools/unknown_action\n", "fixture")
        with TemporaryDirectory() as tmp:
            root = Path(tmp)
            folder = root / "tools/wiki_checkpoint_action"
            folder.mkdir(parents=True)
            manifest = folder / "action.yml"
            entry = folder / "index.cjs"
            entry.write_text("// reviewed entry")
            manifest.write_text("runs:\n  using: node24\n  main: index.cjs\n")
            self.assertEqual(verify_local(root, ref), "node24")
            for bad in ("runs:\n  using: node20\n  main: index.cjs\n",
                        "runs:\n  using: node24\n  main: other.cjs\n",
                        "runs:\n  using: node24\n  main: index.cjs\n  post: other.cjs\n"):
                manifest.write_text(bad)
                with self.assertRaises(ValueError):
                    verify_local(root, ref)
            manifest.write_text("runs:\n  using: node24\n  main: index.cjs\n")
            entry.unlink()
            with self.assertRaises(ValueError):
                verify_local(root, ref)

    def test_node20_manifest_rejected_even_for_reviewed_ref(self):
        for runtime in ("node20", "node16", "node12", "composite"):
            with self.subTest(runtime=runtime), self.assertRaises(ValueError):
                declared_runtime(f"runs:\n  using: '{runtime}'\n  main: index.js\n",
                                 "actions/checkout@v7.0.1")
        self.assertEqual(declared_runtime("runs:\r\n  using: node24\r\n  main: index.js\r\n",
                                          "fixture"), "node24")

    def test_insecure_runtime_override(self):
        for name in ("ACTIONS_ALLOW_USE_UNSECURE_NODE_VERSION",
                     "FORCE_JAVASCRIPT_ACTIONS_TO_NODE20"):
            with self.subTest(name=name), self.assertRaises(ValueError):
                references(f"env:\n  {name}: true\n", "fixture")

    def test_missing_or_ambiguous_metadata(self):
        for manifest in ("name: test\n", "runs:\n  main: index.js\n",
                         "runs:\n  using: node24\n  using: node20\n"):
            with self.subTest(manifest=manifest), self.assertRaises(ValueError):
                declared_runtime(manifest, "fixture")


if __name__ == "__main__":
    unittest.main()
