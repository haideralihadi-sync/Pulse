"""Check the single-runtime policy and output verification with no Google account."""

import hashlib
import json
from pathlib import Path
import sys
import tempfile
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools/v4"))
import colab
import continue_colab as continuation


class Tests(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.out = Path(temp.name)
        for key, value in [("OUT", self.out), ("STATE", self.out / "runtime.json")]:
            manager = patch.object(colab, key, value)
            manager.start()
            self.addCleanup(manager.stop)
        self.job = {
            "name": "runtimes/one",
            "session": "runtimes/one/sessions/ours",
            "id": "pulse4-" + "a" * 32,
            "gpu": "L4",
        }
        self.key = {"variant": "VARIANT_GPU", "accelerator": "L4", "shape": "SHAPE_STANDARD"}

    def test_continuation_checks_source_before_network(self):
        with self.assertRaises(ValueError):
            continuation.inputs("unreviewed")

    def test_continuation_rejects_mismatched_download(self):
        report = {"base_sha256": "not the source checkpoint"}
        with patch.object(colab, "connection", return_value={}), patch.object(
            continuation, "transfer", return_value=json.dumps(report).encode()
        ) as receive:
            with self.assertRaises(ValueError):
                continuation.download(None, self.job, 100)
            self.assertEqual(receive.call_count, 1)
            self.assertNotIn("saved", self.job)

    def test_continuation_cleanup_only_own_session(self):
        present = {"runtimes": [{"name": "runtimes/one"}]}
        with patch.object(
            continuation, "rpc", side_effect=[present, {"sessions": [self.job["session"], "other"]}]
        ) as calls:
            with self.assertRaises(RuntimeError):
                continuation.cleanup(None, self.job)
            self.assertEqual(
                [c.args[1] for c in calls.call_args_list], ["list_runtimes", "list_sessions"]
            )
        with patch.object(
            continuation,
            "rpc",
            side_effect=[present, {"sessions": [self.job["session"]]}, {}, {}, {}, {}],
        ) as calls:
            continuation.cleanup(None, self.job)
            self.assertTrue(self.job["released"])
            self.assertEqual(calls.call_args_list[4].kwargs, {"name": "runtimes/one"})

    def test_no_reuse(self):
        with patch.object(
            colab,
            "rpc",
            side_effect=[
                {"runtimeSpecs": [{"key": self.key, "eligible": True}]},
                {"runtimes": [{"name": "runtimes/other"}]},
            ],
        ) as rpc:
            with self.assertRaises(ValueError):
                colab.allocate(None, ["L4"])
            self.assertEqual(rpc.call_count, 2)

    def test_one_runtime(self):
        with patch.object(
            colab,
            "rpc",
            side_effect=[
                {"runtimeSpecs": [{"key": self.key, "eligible": True}]},
                {},
                {"name": "runtimes/one"},
            ],
        ) as rpc:
            result = colab.allocate(None, ["A100", "L4", "T4"])
            self.assertEqual(result["gpu"], "L4")
            self.assertEqual(rpc.call_count, 3)
            with self.assertRaises(ValueError):
                colab.allocate(None, ["L4"])
            self.assertEqual(rpc.call_count, 3)

    def test_verification_first(self):
        with patch.object(colab, "rpc") as rpc:
            with self.assertRaises(FileNotFoundError):
                colab.release(None, self.job)
            rpc.assert_not_called()

    def test_scoped_release(self):
        raw = b"checked"
        (self.out / "report.json").write_bytes(raw)
        self.job["verified"] = hashlib.sha256(raw).hexdigest()
        with patch.object(colab, "verify"), patch.object(colab, "rpc") as rpc:
            rpc.return_value = {"sessions": [{"name": self.job["session"]}, {"name": "other"}]}
            with self.assertRaises(ValueError):
                colab.release(None, self.job)
            self.assertEqual(rpc.call_count, 1)
            rpc.reset_mock()
            rpc.side_effect = [{"sessions": [{"name": self.job["session"]}]}, {}, {}, {}, {}]
            colab.release(None, self.job)
            self.assertEqual(
                [x.args[1] for x in rpc.call_args_list],
                [
                    "list_sessions",
                    "delete_session",
                    "list_sessions",
                    "delete_runtime",
                    "list_runtimes",
                ],
            )
            self.assertEqual(rpc.call_args_list[1].kwargs["name"], self.job["session"])
            self.assertEqual(rpc.call_args_list[3].kwargs["name"], self.job["name"])
            self.assertTrue(json.loads(colab.STATE.read_text())["released"])


if __name__ == "__main__":
    unittest.main()
