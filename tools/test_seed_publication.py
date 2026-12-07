"""Exercise the real recovery block against a disposable fake asset registry."""
from pathlib import Path
import subprocess
import tempfile
import unittest
import json
import shutil
from seed_publication_verify import baseline_assets
from reuse_d2_seed_pair import check_age, RUN_STARTED, LEGACY, LEGACY_GENERATION, verify_legacy_release, checked_digest
from datetime import timedelta
import hashlib

PUBLISHER = Path(__file__).with_name('publish_seed_release.sh')
FULL = 'public-seed-full.zip'
STANDARD = 'public-seed-standard.zip'
SUFFIX = '123-1'


def publisher_shell():
    return PUBLISHER.read_text()


class PublicationRecoveryTest(unittest.TestCase):
    def test_reused_pair_age_and_exact_legacy_pin(self):
        check_age(RUN_STARTED)
        check_age(RUN_STARTED + timedelta(days=7, seconds=-1))
        for when in (RUN_STARTED - timedelta(seconds=1), RUN_STARTED + timedelta(days=7)):
            with self.assertRaises(ValueError):
                check_age(when)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / 'release.json'
            body = {'id': 463866783, 'tag_name': 'public-seed-v1', 'draft': False,
                    'body': f'Seed generation: {LEGACY_GENERATION}.',
                    'assets': [{'name': f'public-seed-{p}.zip', 'id': a,
                                'digest': 'sha256:' + d, 'size': n}
                               for p, (a, d, n) in LEGACY.items()]}
            path.write_text(json.dumps(body))
            verify_legacy_release(path)
            body['assets'][0]['digest'] = 'sha256:' + '0' * 64
            path.write_text(json.dumps(body))
            with self.assertRaises(ValueError):
                verify_legacy_release(path)
            path.write_bytes(b'test')
            checked_digest(path, hashlib.sha256(b'test').hexdigest(), 16)
            with self.assertRaises(ValueError):
                checked_digest(path, '0' * 64, 16)

    def test_shell_syntax(self):
        subprocess.run(['bash', '-n'], input=publisher_shell(), text=True, check=True)

    def test_exact_public_byte_retry(self):
        script = publisher_shell()
        begin = script.index('fetch_equal_public() {')
        end = script.index('# Validate bytes served by GitHub', begin)
        helper = script[begin:end]
        fake = r'''
set -euo pipefail
cd "$1"
GITHUB_REPOSITORY=fixture/repo
tag=public-seed-v1
count=0
sleep() { :; }
curl() {
    local output='' url=''
    while [[ $# -gt 0 ]]; do
        case "$1" in
            -o) output="$2"; shift 2;;
            https://*) url="$1"; shift;;
            *) shift;;
        esac
    done
    [[ "$url" == 'https://github.com/fixture/repo/releases/download/public-seed-v1/public-seed-full.zip' ]]
    count=$((count+1))
    printf '%s' "$count" > attempts
    if [[ "$count" -lt 3 || -f always-stale ]]; then printf old > "$output"; else cp expected "$output"; fi
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            (root / 'expected').write_bytes(b'new')
            def invoke():
                return subprocess.run(['bash', '-s', '--', str(root)],
                    input=fake + helper + '\nfetch_equal_public public-seed-full.zip expected received 67108864\n',
                    text=True, capture_output=True, timeout=10)
            result = invoke()
            self.assertEqual(result.returncode, 0, result.stderr)
            self.assertEqual((root / 'attempts').read_text(), '3')
            self.assertEqual((root / 'received').read_bytes(), b'new')
            (root / 'always-stale').touch()
            result = invoke()
            self.assertNotEqual(result.returncode, 0)
            self.assertEqual((root / 'attempts').read_text(), '5')
            self.assertIn('did not converge', result.stderr)

    def recovery(self, entries, committed_body='', success=True):
        script = publisher_shell()
        begin = script.index('recover_interrupted() {')
        end = script.index('\nrecover_interrupted\n', begin)
        recovery = script[begin:end]
        with tempfile.TemporaryDirectory() as tmp:
            directory = Path(tmp)
            registry = directory / 'assets'
            registry.write_text(''.join(f'{name}\t{id}\n' for name, id in entries.items()))
            body = directory / 'body'
            body.write_text(committed_body)
            fake = '''
set -euo pipefail
profile_names=(full standard)
asset_prefix=public-seed
registry="$1"
body_file="$2"
assets() { cat "$registry"; }
committed() { cat "$body_file"; }
asset_id() { assets | awk -F '\\t' -v n="$1" '$1==n {print $2}'; }
rename_asset() {
    test -z "$(asset_id "$2")"
    awk -F '\\t' -v OFS='\\t' -v id="$1" -v n="$2" '$2==id {$1=n} {print}' "$registry" > "$registry.tmp"
    mv "$registry.tmp" "$registry"
}
delete_asset() {
    awk -F '\\t' -v id="$1" '$2!=id' "$registry" > "$registry.tmp"
    mv "$registry.tmp" "$registry"
}
'''
            result = subprocess.run(
                ['bash', '-s', '--', str(registry), str(body)],
                input=fake + recovery + '\nrecover_interrupted\n', text=True,
                capture_output=True, timeout=10,
            )
            if success:
                self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
            else:
                self.assertNotEqual(result.returncode, 0)
            return dict(line.split('\t') for line in registry.read_text().splitlines())

    def test_interrupted_between_profiles(self):
        self.assertEqual(self.recovery({
            FULL + '.previous-' + SUFFIX: '1',
            FULL: '3',
            STANDARD: '2',
            STANDARD + '.staged-' + SUFFIX: '4',
        }), {FULL: '1', STANDARD: '2'})

    def test_interrupted_between_renames(self):
        self.assertEqual(self.recovery({
            FULL + '.previous-' + SUFFIX: '1',
            FULL + '.staged-' + SUFFIX: '3',
            STANDARD: '2',
            STANDARD + '.staged-' + SUFFIX: '4',
        }), {FULL: '1', STANDARD: '2'})

    def test_commit_then_interruption(self):
        self.assertEqual(self.recovery({
            FULL + '.previous-' + SUFFIX: '1',
            FULL: '3',
            STANDARD + '.previous-' + SUFFIX: '2',
            STANDARD: '4',
        }, 'Seed generation: 123-1.'), {FULL: '3', STANDARD: '4'})

    def test_interrupted_before_swap(self):
        self.assertEqual(self.recovery({
            FULL: '1', STANDARD: '2', FULL + '.staged-' + SUFFIX: '3',
        }), {FULL: '1', STANDARD: '2'})

    def test_multiple_generations_fail_closed(self):
        entries = {
            FULL: '3', STANDARD: '4',
            FULL + '.previous-' + SUFFIX: '1',
            STANDARD + '.previous-456-1': '2',
        }
        self.assertEqual(self.recovery(entries, success=False), entries)

    def test_missing_committed_asset_retains_backups(self):
        entries = {
            FULL: '3', FULL + '.previous-' + SUFFIX: '1',
            STANDARD + '.previous-' + SUFFIX: '2',
        }
        self.assertEqual(self.recovery(entries, 'Seed generation: 123-1.', success=False), entries)

    def test_baseline_reads_committed_generation_during_interrupted_swap(self):
        proof = 'public-seed-full.manifest-122-1.json'
        old_full = FULL + '.previous-' + SUFFIX
        names = [FULL, old_full, STANDARD, proof, 'public-seed-full.manifest-123-1.json']
        release = {'body': 'Seed generation: 122-1.', 'assets': [{'name': n} for n in names]}
        self.assertEqual(baseline_assets(release), ('122-1', old_full, proof))
        release['body'] = 'Seed generation: 123-1.'
        self.assertEqual(baseline_assets(release), ('123-1', FULL, names[-1]))
        release['assets'].pop()
        with self.assertRaisesRegex(ValueError, 'No durable baseline manifest'):
            baseline_assets(release)

    def test_different_release_has_independent_baseline(self):
        proof = 'wiki-seed-reference.manifest-321-1.json'
        archive = 'wiki-seed-reference.zip'
        release = {'body': 'Seed generation: 321-1.', 'assets': [{'name': n} for n in (archive, proof)]}
        with self.assertRaises(ValueError):
            baseline_assets(release)
        self.assertEqual(baseline_assets(release, prefix='wiki-seed', profiles=('reference',), primary='reference'),
                         ('321-1', archive, proof))

    @unittest.skipUnless(shutil.which('jq'), 'publisher requires jq')
    def test_optional_difference_report_is_bound_to_committed_generation(self):
        script = publisher_shell()
        begin = script.index('publish_difference_report() {')
        end = script.index('\nfor profile in "', begin)
        function = script[begin:end]
        fake = '''
set -euo pipefail
cd "$1"
asset_prefix=public-seed
suffix=123-1
profile_names=(full standard)
tag=public-seed-v1
GITHUB_REPOSITORY=fixture/repo
AE_SEED_VERIFIER=./contract
AE_DIFFERENCE_REPORT=report.json
assets() { cat assets.txt; }
committed() { cat body.txt; }
upload_asset() {
    [[ ! -f fail-upload ]] || return 1
    printf '%s\\t3\\n' "$2" >> assets.txt
    printf '3\\n'
}
delete_asset() {
    awk -F '\\t' -v id="$1" '$2!=id' assets.txt > next.txt
    mv next.txt assets.txt
}
curl() {
    while [[ $# -gt 0 ]]; do
        if [[ "$1" == "-o" ]]; then
            if [[ -f fail-download ]]; then printf 'wrong' > "$2"; else cp report.json "$2"; fi
            return 0
        fi
        shift
    done
    return 1
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            contract = root / 'contract'
            contract.write_text('#!/bin/sh\nprintf \'%s\\n\' \'{"database":"public_anet.db"}\'\n')
            contract.chmod(0o755)
            for profile in ('full', 'standard'):
                dest = root / 'verified-manifests' / profile
                dest.mkdir(parents=True)
                (dest / 'manifest.json').write_text(json.dumps({'sha256': profile}))
            registry = root / 'assets.txt'
            old = 'public-seed-difference-122-1.json\t1\npublic-seed-full.zip\t2\n'
            report = {'format': 1, 'owner': 'public_anet.db', 'outcome': 'candidate',
                      'profiles': {'full': 'full', 'standard': 'standard'}}
            def invoke(body, data, failure=None):
                registry.write_text(old)
                (root / 'body.txt').write_text(body)
                (root / 'report.json').write_text(json.dumps(data))
                for flag in ('fail-upload', 'fail-download'):
                    (root / flag).unlink(missing_ok=True)
                if failure:
                    (root / failure).touch()
                result = subprocess.run(['bash', '-s', '--', str(root)],
                    input=fake + function + '\npublish_difference_report\n', text=True,
                    capture_output=True, timeout=10)
                return result.returncode, registry.read_text()
            for body, data, failure in (
                ('Seed generation: 122-1.', report, None),
                ('Seed generation: 123-1.', dict(report, outcome='failed'), None),
                ('Seed generation: 123-1.', dict(report, profiles={'full': 'wrong'}), None),
                ('Seed generation: 123-1.', report, 'fail-upload'),
                ('Seed generation: 123-1.', report, 'fail-download'),
            ):
                status, entries = invoke(body, data, failure)
                self.assertNotEqual(status, 0)
                self.assertEqual(entries, old)
            status, entries = invoke('Seed generation: 123-1.', report)
            self.assertEqual(status, 0)
            self.assertEqual(entries, 'public-seed-full.zip\t2\npublic-seed-difference-123-1.json\t3\n')

    @unittest.skipUnless(shutil.which('jq'), 'publisher requires jq')
    def test_initial_wiki_release_commit_and_rollback(self):
        script = publisher_shell()
        begin = script.index('initial_publish() {')
        end = script.index('\nif [[ "${AE_INITIAL_PUBLICATION', begin)
        function = script[script.index('fetch_equal_public() {'):script.index('# Validate bytes served by GitHub')] + script[begin:end]
        fake = r'''
set -euo pipefail
cd "$1"
tag=wiki-reference-v1
asset_prefix=wiki
profile_names=(reference)
suffix=123-1
notes='Wiki seed. Seed generation: 123-1.'
GITHUB_REF=refs/heads/main
GITHUB_SHA=fixture
GITHUB_REPOSITORY=fixture/repo
AE_RELEASE_CANDIDATE=true
AE_BASELINE_GENERATION=
AE_SEED_DOWNLOAD_VERIFIER=fixture
AE_SEED_VERIFIER=fixture
base=https://example.invalid
release_id=
python3() { return 0; }
committed() { cat body.txt; }
api() {
    local method=GET payload='' endpoint=''
    while [[ $# -gt 0 ]]; do
        case "$1" in
            -X) method="$2"; shift 2;;
            -H) shift 2;;
            -d) payload="$2"; shift 2;;
            *) endpoint="$1"; shift;;
        esac
    done
    case "$method" in
        GET)
            if [[ "$endpoint" == *'per_page=100' ]]; then
                if [[ -f body.txt ]]; then echo '[{"tag_name":"wiki-reference-v1","id":1}]'; else echo '[]'; fi
            else
                jq -nc '{draft:false,tag_name:"wiki-reference-v1",assets:[]}'
            fi;;
        POST) jq -r .body <<< "$payload" > body.txt; echo '{"id":1}';;
        PATCH)
            if jq -e 'has("body")' <<< "$payload" >/dev/null; then
                jq -r .body <<< "$payload" > body.txt
            else
                touch exposed
            fi;;
        DELETE) rm -f body.txt exposed; rm -rf uploaded;;
    esac
}
upload_asset() {
    mkdir -p uploaded
    cp "$1" "uploaded/$2"
}
curl() {
    local out='' url=''
    while [[ $# -gt 0 ]]; do
        case "$1" in
            -o) out="$2"; shift 2;;
            https://*) url="$1"; shift;;
            *) shift;;
        esac
    done
    cp "uploaded/${url##*/}" "$out"
}
verify_download() {
    [[ -f exposed ]]
    [[ "$(cat body.txt)" == "Uncommitted initial Wiki seed: "* ]]
    [[ ! -f fail-download ]] || return 1
    cmp "$2" "uploaded/$1"
}
'''
        for tag in ('wiki-reference-v1', 'wiki-reference-v2'):
            with self.subTest(tag=tag):
                with tempfile.TemporaryDirectory() as tmp:
                    root = Path(tmp)
                    (root / 'packages').mkdir()
                    (root / 'packages/wiki-reference.zip').write_bytes(b'fixture')
                    (root / 'verified-manifests/reference').mkdir(parents=True)
                    (root / 'verified-manifests/reference/manifest.json').write_text('{}')
                    def invoke():
                        return subprocess.run(['bash', '-s', '--', str(root)],
                            input=fake.replace('wiki-reference-v1', tag) + function + '\ninitial_publish\n', text=True, capture_output=True, timeout=10)
                    (root / 'fail-download').touch()
                    failed = invoke()
                    self.assertNotEqual(failed.returncode, 0)
                    self.assertFalse((root / 'body.txt').exists())
                    (root / 'fail-download').unlink()
                    digest = hashlib.sha256(b'fixture').hexdigest()
                    (root / 'body.txt').write_text(f'Uncommitted initial Wiki seed: {digest}.')
                    result = invoke()
                    self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
                    body = (root / 'body.txt').read_text()
                    self.assertIn('Seed generation: 123-1.', body)
                    self.assertIn('Verified publication UTC epoch:', body)
                    self.assertNotEqual(invoke().returncode, 0)
                    self.assertEqual((root / 'body.txt').read_text(), body)

if __name__ == '__main__':
    unittest.main()
