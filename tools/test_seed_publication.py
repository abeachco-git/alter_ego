"""Exercise the real recovery block against a disposable fake asset registry."""
from pathlib import Path
import subprocess
import tempfile
import unittest
from seed_publication_verify import baseline_assets

PUBLISHER = Path(__file__).with_name('publish_seed_release.sh')
FULL = 'public-seed-full.zip'
STANDARD = 'public-seed-standard.zip'
SUFFIX = '123-1'


def publisher_shell():
    return PUBLISHER.read_text()


class PublicationRecoveryTest(unittest.TestCase):
    def test_shell_syntax(self):
        subprocess.run(['bash', '-n'], input=publisher_shell(), text=True, check=True)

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


if __name__ == '__main__':
    unittest.main()
