#!/usr/bin/env python3
"""Main-only Wiki cycle state and verified public release inputs.

Acquisition uses the native journal and the existing hosted checkpoint action.
A state snapshot is an immutable, digest-verified Actions artifact, renewed
on each daily run. Publication is the existing shared release transaction.
No source request is made here; public downloads are committed seed archives.
"""
import argparse
from datetime import datetime, timezone
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import shutil
import stat
import subprocess
import tempfile
import time
from zipfile import ZipFile

from seed_archive import MAX_DATABASE, hash_stream
from seed_publication_verify import baseline_assets, verified_payload, prepare_baseline
from wiki_checkpoint_restore import recover

INTERVAL = 30 * 86400
MAX_STATE = 768 * 1024 * 1024
MAX_ARTIFACT = 768 * 1024 * 1024
MAX_FILES = 3 * 4096 + 128
PHASES = ('restart', 'collect', 'blocked', 'capacity-blocked', 'collected', 'unavailable', 'unchanged', 'candidate')
TERMINAL_RECOLLECT = ('unavailable', 'unchanged')
HEADER = json.dumps({'format': 1, 'prior_sha256': hashlib.sha256(b'[]').hexdigest()},
                    sort_keys=True, separators=(',', ':')).encode()
WIKI = 'wiki-reference-v1'
GEN = r'[1-9][0-9]*-[1-9][0-9]*'


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def digest(path, limit=MAX_STATE):
    require(path.is_file() and not path.is_symlink(), f'Invalid state file: {path.name}')
    with path.open('rb') as inp:
        return hash_stream(inp, limit)[0]


def read_json(path, limit=4 * 1024 * 1024):
    require(path.is_file() and not path.is_symlink() and 0 < path.stat().st_size <= limit,
            f'Invalid JSON: {path.name}')
    return json.loads(path.read_text())


def atomic_json(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    temp = path.with_suffix(path.suffix + '.tmp')
    with temp.open('x') as out:
        json.dump(data, out, sort_keys=True, separators=(',', ':'))
    temp.replace(path)


def publication(release, now):
    """Only the committed, independently verified publication advances age."""
    require(release['tag_name'] == WIKI and release.get('draft') is False and
            not release.get('immutable', False), 'Wiki production release is unavailable')
    body = release.get('body') or ''
    generations = re.findall(r'Seed generation: (' + GEN + r')\.', body)
    stamps = re.findall(r'Verified publication UTC epoch: ([0-9]+)\.', body)
    require(len(generations) == len(stamps) == 1, 'No unique verified Wiki publication')
    stamp = int(stamps[0])
    require(0 < stamp <= now, 'Invalid verified publication clock')
    return generations[0], stamp, now - stamp >= INTERVAL


def api(path, paginated=False):
    args = ['gh', 'api']
    if paginated:
        args += ['--paginate', '--slurp']
    return json.loads(subprocess.check_output(args + [path], text=True))


def repo():
    value = os.environ['GITHUB_REPOSITORY']
    require(re.fullmatch(r'[A-Za-z0-9_.-]+/[A-Za-z0-9_.-]+', value), 'Invalid repository')
    return value


def get_release(tag):
    # Auth/transport failures must not be interpreted as an absent release.
    pages = api(f'repos/{repo()}/releases?per_page=100', True)
    found = [release for page in pages for release in page if release['tag_name'] == tag]
    require(len(found) <= 1, 'Ambiguous release tag')
    return found[0] if found else None


def public_file(release, name, output, limit):
    assets = [asset for asset in release['assets'] if asset['name'] == name]
    require(len(assets) == 1, f'Missing committed asset: {name}')
    asset = assets[0]
    require(0 < asset['size'] <= limit and re.fullmatch(r'sha256:[a-f0-9]{64}', asset.get('digest') or ''),
            'Invalid release asset metadata')
    url = f"https://github.com/{repo()}/releases/download/{release['tag_name']}/{name}"
    subprocess.run(['curl', '--fail', '--silent', '--show-error', '--location',
                    '--proto', '=https', '--proto-redir', '=https', '--connect-timeout', '15',
                    '--max-time', '300', '--max-filesize', str(limit), '--retry', '2',
                    url, '-o', str(output)], check=True)
    require(output.stat().st_size == asset['size'] and 'sha256:' + digest(output, limit) == asset['digest'],
            'Served release asset differs from metadata')


def download_baseline(release, tool, output, wiki=True):
    """Resolve the committed (possibly interrupted-swap backup) archive."""
    prefix, profiles, primary, database = ('wiki', ('reference',), 'reference', 'public_wiki.db') if wiki else (
        'public-seed', ('full', 'standard'), 'full', 'public_anet.db')
    generation, archive, proof = baseline_assets(release, prefix=prefix, profiles=profiles, primary=primary)
    checksum = f'{prefix}-{primary}.archive-sha256-{generation}.txt'
    canonical = f'{prefix}-{primary}.zip'
    require(not output.exists(), 'Baseline output already exists')
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        root = Path(tmp)
        public_file(release, archive, root / 'archive.zip', 64 * 1024 * 1024)
        public_file(release, proof, root / 'manifest.json', 32 * 1024 * 1024)
        public_file(release, checksum, root / 'archive.sha256', 4096)
        require((root / 'archive.sha256').read_bytes() ==
                f"{digest(root / 'archive.zip')}  {canonical}\n".encode(),
                'Committed archive checksum mismatch')
        if wiki:
            stage = root / 'baseline'
            stage.mkdir()
            verified_payload(tool, root / 'archive.zip', root / 'manifest.json', stage,
                             'wiki-reference', database)
            shutil.copyfile(root / 'manifest.json', stage / 'manifest.json')
            stage.rename(output)
        else:
            prepare_baseline(tool, root / 'archive.zip', root / 'manifest.json', output)
    return generation


def extract_checked(archive, output):
    """Bound and safely extract immutable Actions artifacts, including journals."""
    require(not output.exists(), 'Artifact output already exists')
    output.mkdir()
    seen = set()
    total = 0
    with ZipFile(archive) as zipped:
        require(len(zipped.infolist()) <= MAX_FILES, 'Checkpoint artifact file limit')
        for member in zipped.infolist():
            name = member.filename
            path = PurePosixPath(name)
            require(name and not path.is_absolute() and '\\' not in name and
                    all(part not in ('.', '..', '') for part in path.parts) and
                    not any(ord(c) < 32 for c in name) and name not in seen and
                    not stat.S_ISLNK(member.external_attr >> 16), 'Unsafe checkpoint ZIP member')
            seen.add(name)
            total += member.file_size
            require(total <= MAX_STATE, 'Checkpoint artifact extraction limit')
            target = output.joinpath(*path.parts)
            if member.is_dir():
                target.mkdir(parents=True, exist_ok=True)
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            with zipped.open(member) as inp, target.open('xb') as out:
                shutil.copyfileobj(inp, out)


def download_artifact(artifact, output):
    require(not artifact.get('expired') and
            0 < artifact['size_in_bytes'] <= MAX_ARTIFACT and
            re.fullmatch(r'sha256:[a-f0-9]{64}', artifact.get('digest') or ''),
            'Expired, oversized or unverified cycle checkpoint')
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        archive = Path(tmp) / 'artifact.zip'
        subprocess.run(['curl', '--fail', '--silent', '--show-error', '--location',
                        '--proto', '=https', '--proto-redir', '=https', '--connect-timeout', '15',
                        '--max-time', '300', '--max-filesize', str(MAX_ARTIFACT),
                        '-H', 'Authorization: Bearer ' + os.environ['GH_TOKEN'],
                        f"https://api.github.com/repos/{repo()}/actions/artifacts/{artifact['id']}/zip",
                        '-o', str(archive)], check=True)
        require(archive.stat().st_size == artifact['size_in_bytes'] and
                'sha256:' + digest(archive, MAX_ARTIFACT) == artifact['digest'],
                'Checkpoint artifact checksum mismatch')
        extract_checked(archive, output)


def records(journal):
    header = journal / 'header.json'
    require(header.is_file() and not header.is_symlink() and header.stat().st_size == len(HEADER) and
            header.read_bytes() == HEADER, 'Wrong fresh-cycle journal header')
    entries = sorted(p for p in (journal / 'pages').iterdir() if not p.name.startswith('.public-seed-'))
    require(len(entries) <= 4096, 'Journal record limit')
    total = 0
    for i, folder in enumerate(entries):
        require(folder.name == f'{i:08d}' and folder.is_dir() and not folder.is_symlink(),
                'Journal cursor gap')
        body = folder / 'record.json'
        check = folder / 'record.sha256'
        require(check.is_file() and not check.is_symlink() and check.stat().st_size == 64 and
                check.read_text() == digest(body, 5 * 1024 * 1024), 'Journal record checksum mismatch')
        total += body.stat().st_size
    require(total <= 512 * 1024 * 1024, 'Journal resource limit')
    return len(entries)


def validate_snapshot(root, generation, baseline):
    meta = read_json(root / 'phase.json', 4096)
    # upload-artifact can omit empty directories. Only a fresh restart
    # explicitly certifies zero records; no other missing journal is accepted.
    if meta.get('phase') == 'restart' and meta.get('records') == 0:
        journal = root / 'journal'
        pages = journal / 'pages'
        require(journal.is_dir() and not journal.is_symlink() and not pages.is_symlink(),
                'Invalid fresh restart journal')
        if not pages.exists():
            pages.mkdir()
    require(meta.get('format') == 1 and meta.get('generation') == generation and
            meta.get('baseline_sha256') == baseline and meta.get('phase') in PHASES and
            type(meta.get('records')) is int and meta['records'] == records(root / 'journal') and
            re.fullmatch(r'[a-f0-9]{64}', meta.get('observations_sha256') or ''),
            'Checkpoint snapshot is not bound to this committed baseline')
    if meta['phase'] in TERMINAL_RECOLLECT:
        require(type(meta.get('next_collection_at')) is int and meta['next_collection_at'] > INTERVAL,
                'Terminal checkpoint lacks a valid next collection clock')
    if meta['phase'] == 'restart':
        require(meta['records'] == 0 and meta['observations_sha256'] == hashlib.sha256(b'[]').hexdigest(),
                'Restart checkpoint is not an empty fresh collection')
    if meta['phase'] == 'candidate':
        require(meta.get('archive_sha256') == digest(root / 'candidate' / 'wiki-reference.zip', 64 * 1024 * 1024) and
                meta.get('manifest_sha256') == digest(root / 'candidate' / 'manifest.json', 32 * 1024 * 1024),
                'Candidate checkpoint digest mismatch')
    return meta


def list_cycle_artifacts(generation, published_at):
    # Only main scheduled executions of this workflow may supply recurring state.
    date = datetime.fromtimestamp(published_at + INTERVAL, timezone.utc).strftime('%Y-%m-%d')
    pages = api(f'repos/{repo()}/actions/workflows/wiki-seed-candidate.yml/runs?event=schedule&branch=main&created=%3E%3D{date}&per_page=100', True)
    prefix = f'Wiki-Cycle-{generation}-'
    current_run, current_attempt = int(os.environ['GITHUB_RUN_ID']), int(os.environ['GITHUB_RUN_ATTEMPT'])
    entries = []
    for page in pages:
        for run in page['workflow_runs']:
            require(run['event'] == 'schedule' and run['head_branch'] == 'main', 'Unexpected checkpoint workflow')
            results = api(f'repos/{repo()}/actions/runs/{run["id"]}/artifacts?per_page=100', True)
            for result in results:
                for artifact in result['artifacts']:
                    name = artifact['name']
                    if not name.startswith(prefix) or re.fullmatch(
                            re.escape(prefix) + r'diagnostics-[1-9][0-9]*-[1-9][0-9]*', name):
                        continue
                    match = re.fullmatch(r'(state|range)-([1-9][0-9]*)-([1-9][0-9]*)-(.+)', name[len(prefix):])
                    require(match and int(match[2]) == run['id'], 'Invalid cycle artifact identity')
                    attempt = int(match[3])
                    if run['id'] == current_run and attempt >= current_attempt:
                        continue
                    order = (run['run_number'], attempt)
                    if match[1] == 'state':
                        require(match[4] in PHASES, 'Unknown cycle phase')
                        entries.append((order, match[1], match[4], artifact))
                    else:
                        cursor = re.fullmatch(r'([0-9]{8})-([0-9]{8})', match[4])
                        require(cursor, 'Invalid checkpoint range name')
                        entries.append((order, match[1], (int(cursor[1]), int(cursor[2])), artifact))
    return entries


def restore(entries, generation, baseline, journal, candidate, scratch, fetch=download_artifact):
    """Resume a cumulative snapshot, then every later confirmed range in order.

    Same-run ranges already covered by a final snapshot are not downloaded.
    The existing range-chain verifier rejects gaps, overlaps and wrong baselines.
    """
    require(not journal.exists() and not candidate.exists(), 'Restore paths already exist')
    states = sorted((e for e in entries if e[1] == 'state'),
                    key=lambda e: (e[0], PHASES.index(e[2])))
    ranges = [e for e in entries if e[1] == 'range']
    meta = None
    anchor = (-1, -1)
    if states:
        order, _, phase, artifact = states[-1]
        require(sum(1 for e in states if e[:3] == states[-1][:3]) == 1, 'Duplicate cycle snapshot')
        root = scratch / 'snapshot'
        fetch(artifact, root)
        meta = validate_snapshot(root, generation, baseline)
        require(meta['phase'] == phase, 'Cycle snapshot phase differs from artifact name')
        shutil.copytree(root / 'journal', journal)
        if phase == 'candidate':
            shutil.copytree(root / 'candidate', candidate)
        anchor = order
        if phase != 'restart':
            require(not any(e[0] == anchor and e[2][1] > meta['records'] for e in ranges),
                    'Snapshot omits a confirmed checkpoint range')
    later = sorted((e for e in ranges if e[0] > anchor or
                    (meta is not None and meta['phase'] == 'restart' and e[0] == anchor)),
                   key=lambda e: (e[0], e[2]))
    require(not later or meta is None or meta['phase'] in ('collect', 'restart'),
            'Source acquisition after a terminal or completed phase')
    if not later:
        return meta
    if not journal.exists():
        (journal / 'pages').mkdir(parents=True)
        (journal / 'header.json').write_bytes(HEADER)
    groups = sorted(set(e[0] for e in later))
    for i, order in enumerate(groups):
        chunks = []
        for n, entry in enumerate(e for e in later if e[0] == order):
            _, _, (start, end), artifact = entry
            root = scratch / f'range-{i}-{n}'
            fetch(artifact, root)
            manifest = read_json(root / 'checkpoint.json', 512 * 1024)
            require((manifest['start'], manifest['end']) == (start, end) and
                    manifest['run'] == f"{artifact['name'].split('-range-')[1].split('-')[0]}-{order[1]}",
                    'Checkpoint range name differs from manifest')
            chunks.append(root)
        recovered = scratch / f'recovered-{i}'
        recover(journal, recovered, generation, chunks)
        shutil.rmtree(journal)
        recovered.rename(journal)
    records(journal)
    return None  # later confirmed ranges supersede the old phase digest


def snapshot(phase, generation, baseline, journal, collected, output, candidate=None, next_collection_at=None):
    require(phase in PHASES and not output.exists(), 'Invalid snapshot output')
    output.mkdir()
    meta = {'format': 1, 'generation': generation, 'baseline_sha256': baseline,
            'phase': phase, 'records': records(journal),
            'observations_sha256': digest(collected / 'observations.json', 576 * 1024 * 1024)}
    shutil.copytree(journal, output / 'journal', ignore=shutil.ignore_patterns('.public-seed-*'))
    if phase == 'candidate':
        require(candidate is not None, 'Missing qualified candidate')
        target = output / 'candidate'
        target.mkdir()
        for name in ('wiki-reference.zip', 'manifest.json'):
            shutil.copyfile(candidate / name, target / name)
        meta.update(archive_sha256=digest(target / 'wiki-reference.zip'),
                    manifest_sha256=digest(target / 'manifest.json'))
    if phase in TERMINAL_RECOLLECT:
        require(type(next_collection_at) is int and next_collection_at > INTERVAL,
                'Missing next collection clock')
        meta['next_collection_at'] = next_collection_at
    atomic_json(output / 'phase.json', meta)
    validate_snapshot(output, generation, baseline)


def next_collection_clock(phase, previous, now):
    """Retained dispositions do not advance publication or postpone recollection."""
    require(phase in TERMINAL_RECOLLECT, 'Not a retained disposition')
    if previous is not None and previous['phase'] == phase:
        return previous['next_collection_at']
    return now + INTERVAL


def collection_due(meta, now):
    return meta is not None and meta['phase'] in TERMINAL_RECOLLECT and now >= meta['next_collection_at']


def prepare_restart(generation, baseline, journal, collected, state):
    # This empty restart snapshot must be uploaded before any new request.
    # It fences old ranges even if the runner dies after its first new range.
    shutil.rmtree(journal)
    shutil.rmtree(collected)
    (journal / 'pages').mkdir(parents=True)
    (journal / 'header.json').write_bytes(HEADER)
    collected.mkdir()
    (collected / 'observations.json').write_bytes(b'[]')
    snapshot('restart', generation, baseline, journal, collected, state)


def native_assemble(tool, prior, journal, output):
    subprocess.run([str(tool), '--assemble-wiki-cycle', str(prior), str(journal), str(output)], check=True)
    return read_json(output / 'capture.json')


def phase_after_capture(capture, exit_code=None):
    stop = capture.get('last_stop')
    if capture.get('journal_capacity_exhausted'):
        require(exit_code in (None, 3, 5), 'Unexpected journal capacity exit')
        return 'capacity-blocked'
    if exit_code == 5 or (stop and not stop.get('retryable', False)):
        return 'blocked'
    if capture.get('plan_traversed'):
        require(exit_code in (None, 0), 'Unexpected completed collection exit')
        return 'collected'
    require(exit_code in (None, 3), 'Collector did not durably complete a session')
    return 'collect'


def output_values(path, **values):
    with path.open('a') as out:
        for key, value in values.items():
            out.write(f'{key}={value}\n')


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('command', choices=('due', 'restore', 'capture-state', 'snapshot-candidate', 'catalogue'))
    parser.add_argument('--tool', type=Path)
    parser.add_argument('--output', type=Path)
    args = parser.parse_args()
    build = Path('build')
    build.mkdir(exist_ok=True)
    release_path = build / 'wiki-production-release.json'
    baseline_dir = build / 'wiki-production-baseline'
    prior = build / 'prior-observations.json'
    journal = build / 'wiki-journal'
    collected = build / 'wiki-collected'
    candidate = build / 'wiki-cycle-candidate'
    state = build / 'wiki-cycle-state'
    if args.command == 'due':
        release = get_release(WIKI)
        if release is None:
            output_values(args.output, due='false')
            return
        generation, stamp, due = publication(release, int(time.time()))
        atomic_json(release_path, release)
        output_values(args.output, due=str(due).lower(), generation=generation, publication_at=stamp)
        return
    release = read_json(release_path)
    generation, stamp, due = publication(release, int(time.time()))
    require(due, 'Wiki production generation not due')
    if args.command == 'catalogue':
        anet = get_release('public-seed-v1')
        require(anet is not None and not anet['draft'], 'No committed ArenaNet catalogue')
        download_baseline(anet, args.tool, build / 'wiki-identity-catalogue', wiki=False)
        return
    if args.command == 'restore':
        require(download_baseline(release, args.tool, baseline_dir) == generation, 'Publication changed')
        baseline = read_json(baseline_dir / 'manifest.json', 32 * 1024 * 1024)['sha256']
        prior.write_bytes(b'[]')
        entries = list_cycle_artifacts(generation, stamp)
        with tempfile.TemporaryDirectory(dir=build) as tmp:
            meta = restore(entries, generation, baseline, journal, candidate, Path(tmp))
        phase = 'collect'
        if journal.exists():
            capture = native_assemble(args.tool, prior, journal, collected)
            phase = phase_after_capture(capture)
            if meta:
                require(meta['observations_sha256'] == digest(collected / 'observations.json'),
                        'Recovered observation stream differs from snapshot')
                if meta['phase'] in ('collected', 'candidate', 'unchanged', 'unavailable'):
                    require(phase == 'collected', 'Completed state has an incomplete journal')
                if meta['phase'] == 'restart':
                    require(phase == 'collect', 'Restart journal is not fresh')
                elif phase == 'capacity-blocked' and meta['phase'] in ('collect', 'blocked', 'capacity-blocked'):
                    pass  # a full retained journal must not be retried
                else:
                    phase = meta['phase']
                if collection_due(meta, int(time.time())):
                    prepare_restart(generation, baseline, journal, collected, state)
                    output_values(args.output, phase='collect', generation=generation, restart='true')
                    return
                atomic_json(build / 'wiki-restored-phase.json', meta)
        output_values(args.output, phase=phase, generation=generation)
        return
    baseline = read_json(baseline_dir / 'manifest.json', 32 * 1024 * 1024)['sha256']
    if args.command == 'capture-state':
        exit_code = int((build / 'multi-logs' / 'collector-exit.txt').read_text())
        if collected.exists():
            shutil.rmtree(collected)
        phase = phase_after_capture(native_assemble(args.tool, prior, journal, collected), exit_code)
        if state.exists():
            shutil.rmtree(state)  # uploaded restart anchor remains immutable remotely
        snapshot(phase, generation, baseline, journal, collected, state)
        output_values(args.output, phase=phase)
    else:
        # Renew an already verified phase or persist the newly generated candidate.
        phase = os.environ['AE_WIKI_SNAPSHOT_PHASE']
        require(phase in PHASES and collected.is_dir(), 'Missing retained collection')
        if state.exists():
            shutil.rmtree(state)
        previous_path = build / 'wiki-restored-phase.json'
        previous = read_json(previous_path, 4096) if previous_path.exists() else None
        clock = next_collection_clock(phase, previous, int(time.time())) if phase in TERMINAL_RECOLLECT else None
        snapshot(phase, generation, baseline, journal, collected, state,
                 candidate if phase == 'candidate' else None, next_collection_at=clock)


if __name__ == '__main__':
    main()
