import hashlib
import json
import os
import subprocess
import time
from pathlib import Path
import shutil
import tempfile
import unittest
from zipfile import ZipFile

from wiki_production_cycle import (HEADER, INTERVAL, publication, restore, snapshot,
                                   validate_snapshot, phase_after_capture, extract_checked,
                                   next_collection_clock, collection_due, prepare_restart)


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
        self.assertEqual(phase_after_capture({'last_stop': None, 'plan_traversed': False, 'journal_capacity_exhausted': True}, 5), 'capacity-blocked')
        with self.assertRaises(ValueError):
            phase_after_capture({'last_stop': None, 'plan_traversed': False}, 1)

    def test_retained_disposition_restarts_at_next_interval_and_survives_runner_loss(self):
        # Simulate multiple 30-day intervals against the same published generation.
        for phase in ('unchanged', 'unavailable'):
            with self.subTest(phase=phase), tempfile.TemporaryDirectory() as tmp:
                root = Path(tmp)
                generation, baseline = '123-1', 'a'*64
                def fetch(artifact, target):
                    if 'zip' in artifact:
                        extract_checked(artifact['zip'], target)
                    else:
                        shutil.copytree(artifact['path'], target)
                clock = 1000000 + INTERVAL
                entries = []
                for number in range(1, 4):
                    journal = root / f'journal-{number}'
                    assembled = root / f'assembled-{number}'
                    assembled.mkdir()
                    (assembled/'observations.json').write_bytes(b'[]')
                    make_journal(journal, [f'cycle-{number}'.encode()])
                    terminal = root / f'terminal-{number}'
                    next_at = next_collection_clock(phase, None, clock)
                    snapshot(phase, generation, baseline, journal, assembled, terminal,
                             next_collection_at=next_at)
                    meta = validate_snapshot(terminal, generation, baseline)
                    self.assertFalse(collection_due(meta, next_at-1))
                    self.assertTrue(collection_due(meta, next_at))
                    self.assertTrue(collection_due(meta, next_at+2*INTERVAL))
                    self.assertEqual(next_collection_clock(phase, meta, clock+86400), next_at)
                    entries.append(((number*2-1,1),'state',phase,{'path':terminal}))
                    restart = root / f'restart-{number}'
                    prepare_restart(generation, baseline, journal, assembled, restart)
                    self.assertEqual(validate_snapshot(restart,generation,baseline)['records'],0)
                    self.assertEqual(list((journal/'pages').iterdir()),[])
                    # Actual Actions artifacts omit empty folders. Store only
                    # files, not directory entries, in the restart ZIP.
                    restart_zip=root/f'restart-{number}.zip'
                    with ZipFile(restart_zip,'w') as zipped:
                        for file in restart.rglob('*'):
                            if file.is_file():
                                zipped.write(file,file.relative_to(restart).as_posix())
                    entries.append(((number*2,1),'state','restart',{'zip':restart_zip}))
                    scratch = root / f'scratch-{number}'
                    scratch.mkdir()
                    output = root / f'recovered-{number}'
                    recovered = restore(entries,generation,baseline,output,root/f'candidate-{number}',scratch,fetch)
                    self.assertEqual(recovered['phase'],'restart')
                    self.assertEqual(list((output/'pages').iterdir()),[])
                    # First range uploaded in the SAME runner as restart, then loss.
                    chunk=root/f'chunk-{number}'
                    make_journal(chunk,[f'new-{number}'.encode()])
                    manifest={'format':1,'run':f'{400+number}-1','base':generation,'start':0,'end':1,
                              'previous':None,'header_sha256':sha(HEADER),'records':[sha(f'new-{number}'.encode())]}
                    raw=json.dumps(manifest).encode()
                    (chunk/'checkpoint.json').write_bytes(raw)
                    (chunk/'checkpoint.sha256').write_text(sha(raw))
                    entries.append(((number*2,1),'range',(0,1),{'path':chunk,
                        'name':f'Wiki-Cycle-{generation}-range-{400+number}-1-00000000-00000001'}))
                    scratch2=root/f'scratch-lost-{number}'
                    scratch2.mkdir()
                    output2=root/f'recovered-lost-{number}'
                    self.assertIsNone(restore(entries,generation,baseline,output2,root/f'candidate-lost-{number}',scratch2,fetch))
                    self.assertEqual((output2/'pages/00000000/record.json').read_bytes(),f'new-{number}'.encode())
                    clock=next_at

    @unittest.skipUnless(os.environ.get('AE_WIKI_HTTP_TEST_TOOL'), 'HTTP host fixture not selected')
    def test_native_auth_stop_and_full_journal_are_durable_without_network(self):
        tool = Path(os.environ['AE_WIKI_HTTP_TEST_TOOL']).resolve()
        with tempfile.TemporaryDirectory() as tmp:
            root=Path(tmp)
            prior=root/'prior.json'
            prior.write_bytes(b'[]')
            journal=root/'journal'
            # Empty credentials intentionally reject before the first HTTP request.
            env={**os.environ,'AE_WIKI_BOT_USERNAME':'','AE_WIKI_BOT_PASSWORD':''}
            env.pop('AE_WIKI_CHECKPOINT_DIR',None)
            # This disposable local fixture has no hosted uploader. Do not
            # inherit the Actions-only supervisor requirement into this child.
            env.pop('GITHUB_ACTIONS',None)
            def resume(command='--resume-wiki-cycle'):
                return subprocess.run([tool,command,prior,journal],env=env,
                                      capture_output=True,text=True,timeout=30)
            self.assertEqual(resume('--capture-wiki-cycle').returncode,5)
            def assemble(name):
                dest=root/name
                subprocess.run([tool,'--assemble-wiki-cycle',prior,journal,dest],check=True,
                               capture_output=True,timeout=30)
                return json.loads((dest/'capture.json').read_text())
            blocked=assemble('blocked')
            stop=blocked['last_stop']
            self.assertEqual(stop['scope'],'wiki-collection-auth-blocked')
            self.assertEqual(phase_after_capture(blocked,5),'blocked')
            self.assertEqual(resume().returncode,5)
            # Same exact cursor, simulated authentication timeout with a long server deadline.
            stop.update(scope='wiki-collection-auth-retry',reason='authentication_transient',
                        retryable=True,http_status=503,not_before=int(time.time())+172800)
            raw=json.dumps(stop).encode()
            page=journal/'pages/00000001'
            (page/'record.json').write_bytes(raw)
            (page/'record.sha256').write_text(sha(raw))
            restored=assemble('transient')
            self.assertEqual(restored['last_stop'],stop)
            self.assertEqual(phase_after_capture(restored,3),'collect')
            self.assertEqual(resume().returncode,3)
            self.assertEqual(len(list((journal/'pages').iterdir())),2)
            # Fill the actual native record limit; no further request or append is possible.
            for n in range(2,4096):
                page=journal/'pages'/f'{n:08d}'
                page.mkdir()
                (page/'record.json').write_bytes(raw)
                (page/'record.sha256').write_text(sha(raw))
            full=assemble('full')
            self.assertTrue(full['journal_capacity_exhausted'])
            self.assertEqual(phase_after_capture(full,5),'capacity-blocked')
            result=resume()
            self.assertEqual(result.returncode,5)
            self.assertIn('journal capacity exhausted',result.stderr)
            self.assertEqual(len(list((journal/'pages').iterdir())),4096)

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
                        '123-1','a'*64,root/'late',root/'never',root/'late-scratch',fetch)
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
