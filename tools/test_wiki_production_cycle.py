import hashlib
import json
from pathlib import Path
import shutil
import tempfile
import unittest
from zipfile import ZipFile

from wiki_production_cycle import (HEADER, INTERVAL, publication, restore, snapshot,
                                   validate_snapshot, phase_after_capture, extract_checked)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def make_journal(root, values):
    (root / 'pages').mkdir(parents=True)
    (root / 'header.json').write_bytes(HEADER)
    for i, value in enumerate(values):
        page = root / 'pages' / f'{i:08d}'
        page.mkdir()
        (page / 'record.json').write_bytes(value)
        (page / 'record.sha256').write_text(sha(value))


class CycleTest(unittest.TestCase):
    def test_clock_uses_verified_publication_not_generation_or_restart(self):
        body = 'Seed generation: 123-1. Verified publication UTC epoch: 1000000.'
        release = {'tag_name': 'wiki-reference-v1', 'draft': False, 'body': body}
        self.assertEqual(publication(release, 1000000 + INTERVAL - 1), ('123-1', 1000000, False))
        self.assertEqual(publication(release, 1000000 + INTERVAL), ('123-1', 1000000, True))
        for bad in ({**release, 'draft': True}, {**release, 'body': 'Uncommitted initial Wiki seed: x.'},
                    {**release, 'body': body + ' ' + body}):
            with self.assertRaises(ValueError):
                publication(bad, 1000000 + INTERVAL)
        with self.assertRaises(ValueError):
            publication(release, 999999)

    def test_phase_admission(self):
        self.assertEqual(phase_after_capture({'last_stop': None, 'plan_traversed': True}, 0), 'collected')
        self.assertEqual(phase_after_capture({'last_stop': {'retryable': True}, 'plan_traversed': False}, 3), 'collect')
        self.assertEqual(phase_after_capture({'last_stop': {'retryable': False}, 'plan_traversed': False}), 'blocked')
        self.assertEqual(phase_after_capture({'last_stop': None, 'plan_traversed': False}, 5), 'blocked')
        with self.assertRaises(ValueError):
            phase_after_capture({'last_stop': None, 'plan_traversed': False}, 1)

    def test_cumulative_state_and_runner_loss_ranges(self):
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            journal = root / 'initial'
            make_journal(journal, [b'one'])
            collected = root / 'assembled'
            collected.mkdir()
            (collected / 'observations.json').write_bytes(b'[]')
            state = root / 'state'
            snapshot('collect', '123-1', 'a'*64, journal, collected, state)
            # A later runner uploaded the exact next range but died before its
            # cumulative snapshot. A third runner must not start from zero.
            chunk = root / 'chunk'
            make_journal(chunk, [b'two'])
            (chunk / 'pages/00000000').rename(chunk / 'pages/00000001')
            manifest = {'format': 1, 'run': '456-1', 'base': '123-1', 'start': 1, 'end': 2,
                        'previous': None, 'header_sha256': sha(HEADER), 'records': [sha(b'two')]}
            raw = json.dumps(manifest).encode()
            (chunk / 'checkpoint.json').write_bytes(raw)
            (chunk / 'checkpoint.sha256').write_text(sha(raw))
            def fetch(artifact, target):
                shutil.copytree(artifact['path'], target)
            entries = [((1, 1), 'state', 'collect', {'path': state}),
                       ((2, 1), 'range', (1, 2), {'path': chunk, 'name': 'Wiki-Cycle-123-1-range-456-1-00000001-00000002'})]
            scratch = root / 'scratch'
            scratch.mkdir()
            output = root / 'recovered'
            self.assertIsNone(restore(entries, '123-1', 'a'*64, output, root/'candidate', scratch, fetch))
            self.assertEqual((output/'pages/00000001/record.json').read_bytes(), b'two')
            # A lost range must never silently reset collection.
            bad = [((2, 1), 'range', (1, 2), entries[1][3])]
            (root/'bad-scratch').mkdir()
            with self.assertRaises(ValueError):
                restore(bad, '123-1', 'a'*64, root/'bad', root/'none', root/'bad-scratch', fetch)
            # A completed phase cannot acquire again.
            completed = root/'completed'
            snapshot('collected', '123-1', 'a'*64, journal, collected, completed)
            (root/'late-scratch').mkdir()
            with self.assertRaises(ValueError):
                restore([((1,1),'state','collected',{'path':completed}), entries[1]],
                        '123-1','a'*64',root/'late',root/'never',root/'late-scratch',fetch)
            with self.assertRaises(ValueError):
                validate_snapshot(state,'999-1','a'*64)

    def test_candidate_is_durable_and_checksum_bound(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            make_journal(root/'journal',[b'one'])
            (root/'assembled').mkdir()
            (root/'assembled/observations.json').write_bytes(b'[]')
            (root/'candidate').mkdir()
            (root/'candidate/wiki-reference.zip').write_bytes(b'archive')
            (root/'candidate/manifest.json').write_bytes(b'{}')
            state=root/'state'
            snapshot('candidate','123-1','a'*64,root/'journal',root/'assembled',state,root/'candidate')
            self.assertEqual(validate_snapshot(state,'123-1','a'*64)['phase'],'candidate')
            (state/'candidate/wiki-reference.zip').write_bytes(b'corrupt')
            with self.assertRaises(ValueError):
                validate_snapshot(state,'123-1','a'*64)

    def test_checkpoint_zip_rejects_escape(self):
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            with ZipFile(root/'bad.zip','w') as archive:
                archive.writestr('../escape','bad')
            with self.assertRaises(ValueError):
                extract_checked(root/'bad.zip',root/'extracted')
            self.assertFalse((root/'escape').exists())


if __name__=='__main__':
    unittest.main()
