"""Exercise the real recovery block against a disposable fake asset registry."""
from pathlib import Path
import subprocess
import tempfile
import textwrap
import unittest

WORKFLOW = Path(__file__).resolve().parents[1] / '.github/workflows/public-seed-candidate.yml'
FULL = 'public-seed-full.zip'
STANDARD = 'public-seed-standard.zip'
SUFFIX = '123-1'


def publisher_shell():
    lines = WORKFLOW.read_text().splitlines()
    step = lines.index('      - name: Publish verified pair')
    run = lines.index('        run: |', step)
    end = next((i for i in range(run + 1, len(lines)) if lines[i].startswith('      - name:')), len(lines))
    return textwrap.dedent('\n'.join(lines[run + 1:end])) + '\n'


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


if __name__ == '__main__':
    unittest.main()
