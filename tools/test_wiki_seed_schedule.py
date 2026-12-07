#!/usr/bin/env python3
"""Exercise actual Wiki replay, approved admission, packaging and fallback."""
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import tempfile
from time import time
import unittest

import wiki_resources
from wiki_seed_schedule import ARCHIVE, DATABASE, GENERATION_INTERVAL, generate, native_manifest

ROOT = Path(__file__).resolve().parents[1]


def event_replay(stamp, duplicate=False):
    segments = {
        '0': {'name': 'Inactive'},
        '1': {'name': 'Fire Elemental', 'chatlink': '[&BEgAAAA=]'},
        '2': {'name': 'Megadestroyer', 'chatlink': '[&BEgAAAA=]'},
        '3': {'name': 'Claw of Jormag', 'chatlink': '[&BEgAAAA=]'},
    }
    if duplicate:
        segments[''] = {'name': 'Fire Elemental'}
    raw = {'events': {'core-wb': {'segments': segments,
           'sequences': {'partial': [], 'pattern': [
               {'r': 0, 'd': 7}, {'r': 2, 'd': 4}, {'r': 1, 'd': 1}, {'r': 0, 'd': 108}
           ]}}}}
    page = {'title': 'Widget:Event timer/data.json', 'pageid': 386688, 'ns': 274,
            'revisions': [{'revid': 3217039 + int(duplicate),
                           'slots': {'main': {'content': json.dumps(raw)}}}]}
    return [{'scope': 'revisions', 'observed_at': stamp, 'response': {'query': {'pages': [page]}}}]


class ScheduledWikiSeed(unittest.TestCase):
    def test_offline_lifecycle(self):
        with tempfile.TemporaryDirectory(prefix='wiki-schedule-test-') as tmp:
            root = Path(tmp)
            baseline = root / 'baseline'
            approved = root / 'reviewed-replay'
            approved.mkdir()
            replay = approved / 'observations.json'
            checksum = approved / 'observations.json.sha256'
            stamp = int(time()) - 20

            def approve(records):
                replay.write_text(json.dumps(records), encoding='utf-8')
                checksum.write_text(f'{hashlib.sha256(replay.read_bytes()).hexdigest()}  observations.json\n', encoding='ascii')

            def run_schedule(name, now, report=False):
                return generate(TOOL, baseline, approved, root / name, now=now, report=report)

            self.assertEqual(run_schedule('missing-baseline', stamp), 'unavailable')
            approve(event_replay(stamp))
            subprocess.run([TOOL, '--replay', replay, baseline], check=True)
            meta = native_manifest(TOOL, baseline / DATABASE, baseline / 'manifest.json')
            due = meta['generated_at'] + GENERATION_INTERVAL
            self.assertEqual(run_schedule('not-due', due - 1), 'not_due')
            published = meta['generated_at'] + 600
            self.assertEqual(generate(TOOL, baseline, approved, root / 'publication-not-due',
                now=due, publication_at=published), 'not_due')
            with self.assertRaisesRegex(ValueError, 'publication age'):
                generate(TOOL, baseline, approved, root / 'publication-fabricated',
                    now=due, publication_at=meta['generated_at'] - 1)
            with self.assertRaisesRegex(ValueError, 'generation age'):
                run_schedule('too-early', meta['generated_at'] - 1)
            manifest_path = baseline / 'manifest.json'
            manifest_path.write_text(json.dumps({**meta, 'generated_at': stamp - 86400}), encoding='utf-8')
            with self.assertRaises(subprocess.CalledProcessError):
                run_schedule('fabricated-old-generation', due)
            manifest_path.write_text(json.dumps(meta), encoding='utf-8')
            checksum.unlink()
            self.assertEqual(run_schedule('missing-approval', due), 'unavailable')
            approve([])
            replay.write_bytes(replay.read_bytes() + b' ')
            with self.assertRaisesRegex(ValueError, 'checksum mismatch'):
                run_schedule('tampered-replay', due)
            # A correctly checksummed large replay reaches native evidence
            # admission, not the obsolete 15 MiB Python wrapper limit.
            approve([])
            with replay.open('ab') as stream:
                stream.write(b' ' * (16 * 1024 * 1024))
            checksum.write_text(f'{hashlib.sha256(replay.read_bytes()).hexdigest()}  observations.json\n', encoding='ascii')
            with self.assertRaisesRegex(ValueError, 'generation failed'):
                run_schedule('large-unqualified-replay', due)
            approve([{'scope': 'unapproved', 'observed_at': stamp, 'response': None}])
            with self.assertRaisesRegex(ValueError, 'generation failed'):
                run_schedule('unapproved-scope', due)
            approve([])
            self.assertEqual(run_schedule('empty', due, report=True), 'unavailable')
            self.assertFalse((root / 'empty').exists())
            report = root / 'empty.diagnostics' / 'report.json'
            self.assertEqual(json.loads(report.read_text())['outcome'], 'baseline_retained')

            approve(event_replay(stamp))
            self.assertEqual(run_schedule('unchanged', due), 'unchanged')
            self.assertFalse((root / 'unchanged').exists())
            self.assertFalse((root / 'unchanged.diagnostics').exists())
            with (baseline / DATABASE).open('ab') as stream:
                stream.write(b'x')
            with self.assertRaises(subprocess.CalledProcessError):
                run_schedule('tampered-baseline', due)
            with (baseline / DATABASE).open('r+b') as stream:
                stream.truncate(meta['bytes'])

            approve(event_replay(stamp + 1, duplicate=True))
            (root / 'candidate.diagnostics').mkdir()  # optional report cannot hold up a candidate
            self.assertEqual(run_schedule('candidate', due, report=True), 'candidate')
            self.assertTrue((root / 'candidate' / ARCHIVE).is_file())
            self.assertFalse((root / 'candidate.diagnostics' / 'report.json').exists())
            self.assertEqual(native_manifest(TOOL, baseline / DATABASE, baseline / 'manifest.json'), meta)

    def test_partial_fallback(self):
        with tempfile.TemporaryDirectory(prefix='wiki-fallback-test-') as tmp:
            root = Path(tmp)
            replay = root / 'input.json'
            seed = root / 'seed'
            stamp = int(time()) - 5
            replay.write_text(json.dumps(event_replay(stamp, duplicate=True)), encoding='utf-8')
            subprocess.run([TOOL, '--replay', replay, seed], check=True)
            original = wiki_resources.load(wiki_resources.SEED)
            projected = wiki_resources.project_seed(wiki_resources.load(wiki_resources.SEED),
                seed / DATABASE, seed / 'manifest.json', TOOL)
            events = projected['datasets']['event_timers']
            old = original['datasets']['event_timers']
            self.assertEqual(events['last_success'], old['last_success'])
            self.assertFalse(events['complete'])
            self.assertEqual(events['phase_evidence']['Fire Elemental'], old['phase_evidence']['Fire Elemental'])
            self.assertEqual(events['data']['Fire Elemental'], old['data']['Fire Elemental'])
            self.assertEqual(events['data']['Megadestroyer'][:2], [7, 127])
            self.assertEqual(events['phase_evidence']['Megadestroyer']['verified'], stamp)
            self.assertEqual(events['data']['Claw of Jormag'], old['data']['Claw of Jormag'])
            self.assertEqual(events['phase_evidence']['Claw of Jormag']['verified'],
                             old['phase_evidence']['Claw of Jormag']['verified'])
            self.assertEqual(events['phase_evidence']['Claw of Jormag']['destination_verified'], stamp)
            self.assertEqual(events['chatlinks']['Claw of Jormag'], '[&BEgAAAA=]')
            self.assertEqual(set(events['data']), set(old['data']))
            for name in ('raid_bounties', 'fractals', wiki_resources.VAULT_FACTS):
                self.assertEqual(projected['datasets'][name], original['datasets'][name])
            state = root / 'projected.json'
            subprocess.run([sys.executable, ROOT / 'tools/wiki_resources.py', '--qualified-seed',
                seed / DATABASE, seed / 'manifest.json', TOOL, '--write-state', state,
                '--generate', root / 'includes'], check=True)
            self.assertEqual(json.loads(state.read_text())['datasets']['event_timers'], events)


if __name__ == '__main__':
    TOOL = Path(sys.argv.pop(1)).resolve()
    unittest.main()
