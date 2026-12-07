import hashlib
from pathlib import Path
import tempfile
import unittest
import warnings
import zipfile

from seed_archive import pack, verify, DATABASE, CHECKSUM


class SeedArchiveTest(unittest.TestCase):
    def test_roundtrip_and_rejections(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            db = root / DATABASE
            data = b'public seed test payload' * 100
            db.write_bytes(data)
            archive = root / 'seed.zip'
            digest = hashlib.sha256(data).hexdigest()
            checksum = f'{digest} {DATABASE}\n'
            self.assertEqual(pack(db, archive), (digest, len(data)))
            self.assertEqual(verify(archive), (digest, len(data)))
            original = archive.read_bytes()
            db.write_bytes(b'')
            with self.assertRaises(ValueError):
                pack(db, archive)
            self.assertEqual(archive.read_bytes(), original)
            for entries in (
                [(DATABASE, data)],
                [(DATABASE, data + b'x'), (CHECKSUM, checksum)],
                [(DATABASE, data), (CHECKSUM, 'x' * len(checksum))],
                [(DATABASE, data), (CHECKSUM, checksum), ('extra', b'x')],
                [(DATABASE, data), ('../public_anet.db.sha256', checksum)],
                [(DATABASE, data), (DATABASE, data)],
            ):
                with warnings.catch_warnings():
                    warnings.simplefilter('ignore', UserWarning)
                    with zipfile.ZipFile(archive, 'w') as z:
                        for name, content in entries:
                            z.writestr(name, content)
                with self.assertRaises(ValueError):
                    verify(archive)


if __name__ == '__main__':
    unittest.main()
