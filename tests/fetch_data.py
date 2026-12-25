"""Exercise the study-data downloader without network access or real study files."""
import hashlib
import io
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch
from urllib.error import HTTPError, URLError

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import fetch_data


class FetchTests(unittest.TestCase):
    def setUp(self):
        work = tempfile.TemporaryDirectory()
        self.addCleanup(work.cleanup)
        self.directory = Path(work.name)
        self.output = self.directory / 'chapters.json'
        self.payload = b'fixture'
        digest = hashlib.sha256(self.payload).hexdigest()
        self.start_mock(patch.dict(fetch_data.manifest, {'sha256': {self.output.name: digest}}))
        self.request = self.start_mock(patch('urllib.request.urlopen'))
        self.sleep = self.start_mock(patch('time.sleep'))

    def start_mock(self, patcher):
        self.addCleanup(patcher.stop)
        return patcher.start()

    def test_service_unavailable(self):
        self.request.side_effect = [
            HTTPError('source', 503, 'busy', {'Retry-After': '5'}, io.BytesIO()), io.BytesIO(self.payload)]
        fetch_data.fetch(self.directory)
        urls = [c.args[0] for c in self.request.call_args_list]
        revision = fetch_data.manifest['corpus'].split('/tree/')[1].split('/')[0]
        self.assertIn('raw.githubusercontent.com/', urls[0])
        self.assertIn(f'cdn.jsdelivr.net/gh/kaisdukes/quranic-corpus-api@{revision}/', urls[1])
        self.assertTrue(urls[1].endswith('/data/chapters.json'))
        self.sleep.assert_called_once_with(5)
        self.assertEqual(self.output.read_bytes(), self.payload)
        fetch_data.fetch(self.directory)
        self.assertEqual(self.request.call_count, 2)

    def test_bad_mirror_bytes_never_published(self):
        self.request.side_effect = [TimeoutError(), io.BytesIO(b'corrupt')]
        with self.assertRaisesRegex(SystemExit, 'failed verification'):
            fetch_data.fetch(self.directory)
        self.assertEqual(list(self.directory.iterdir()), [])

    def test_unavailable_is_bounded(self):
        self.request.side_effect = URLError('offline')
        with self.assertRaises(URLError):
            fetch_data.fetch(self.directory)
        self.assertEqual(self.request.call_count, 4)
        self.assertEqual(self.sleep.call_count, 3)
        self.assertFalse(self.output.exists())

    def test_bad_local_file_preserved(self):
        self.output.write_bytes(b'local')
        with self.assertRaisesRegex(SystemExit, 'Move it aside'):
            fetch_data.fetch(self.directory)
        self.request.assert_not_called()
        self.assertEqual(self.output.read_bytes(), b'local')

    def test_permanent_error(self):
        self.request.side_effect = HTTPError('source', 404, 'missing', {}, io.BytesIO())
        with self.assertRaises(HTTPError):
            fetch_data.fetch(self.directory)
        self.sleep.assert_not_called()


if __name__ == '__main__':
    unittest.main()
