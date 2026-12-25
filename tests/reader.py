"""Offline release, validation and self-improvement tests."""
import hashlib
import json
from pathlib import Path
import struct
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]/'tools'))
import train_reader as reader

try:
    import numpy as np
except ImportError:
    np = None

folder = reader.ROOT/'models'
blob = (folder/'Reader.bin').read_bytes()
report = json.loads((folder/'Reader.json').read_text())


class ReaderTests(unittest.TestCase):
    def test_release(self):
        params, memory = reader.validate(blob, report)
        self.assertEqual(len(blob), 17952)
        self.assertEqual(len(params), 3464)
        self.assertEqual(len(memory), report['terms'])
        self.assertLessEqual(len(memory), 256)
        self.assertEqual(report['bytes'], len(blob))
        self.assertEqual(report['dev']['questions'], 11873)
        self.assertEqual(report['training_questions']+report['selection_questions']+
                         report['calibration_questions'], 130319)
        history = report['rounds']
        selected = history[0]
        for trial in history[1:]:
            ok = (reader.accept(selected['gate'], trial['gate']) and
                  reader.accept(history[0]['gate'], trial['gate']))
            self.assertEqual(ok, trial['accepted'])
            if ok:
                selected = trial
        self.assertEqual(selected['round'], report['selected_round'])
        self.assertAlmostEqual(selected['threshold'], params[-1], places=6)

    def test_fail_closed(self):
        for bad in (blob[:-1], blob+b'x', bytes(len(blob))):
            with self.assertRaises(ValueError):
                reader.validate(bad, report)
        for position, payload in [(0, struct.pack('<f', float('nan'))),
                                  (reader.FLOATS*4, b'"'),
                                  (reader.FLOATS*4+12, struct.pack('<f', 2))]:
            bad = blob[:position]+payload+blob[position+len(payload):]
            with self.assertRaises(ValueError):
                reader.validate(bad, dict(report, sha256=hashlib.sha256(bad).hexdigest()))

    def test_gate(self):
        old = dict(questions=200, answerable=100, model_top1=85, supported=60, unanswerable_rejected=60)
        self.assertTrue(reader.accept(old, dict(old, supported=61)))
        self.assertFalse(reader.accept(old, old))
        self.assertFalse(reader.accept(old, dict(old, supported=57, unanswerable_rejected=85)))
        self.assertFalse(reader.accept(old, dict(old, supported=71, model_top1=81)))
        with self.assertRaises(ValueError):
            reader.accept(old, dict(old, questions=180))

    def test_disjoint_articles(self):
        fixture = [dict(title=str(i)) for i in range(83)]
        fit, tune, gate = reader.split(fixture)
        self.assertEqual(len(fit+tune+gate), len(fixture))
        self.assertEqual(len({a['title'] for a in fit+tune+gate}), len(fixture))
        with self.assertRaises(ValueError):
            reader.split(fixture+fixture)


@unittest.skipUnless(np is not None, 'training fixtures require NumPy')
class TrainingTests(unittest.TestCase):
    def test_checkpoint_roundtrip(self):
        self.assertEqual(reader.pack(*reader.resume(folder)), blob)

    def test_replay_and_zero_overlap(self):
        x = np.zeros((4, reader.DIM), 'f')
        x[:3, 1] = 1
        labels = np.array([0,1,0,1], 'f')
        groups = [(0,2,True),(2,3,False),(3,4,True),(4,4,False)]
        data = x, labels, groups, [()] * 4
        ranker, check, cutoff, memory = reader.resume(folder)
        pooled = reader.pool(data, ranker)
        self.assertEqual(pooled[4].tolist(), [True, True, False, False])
        self.assertEqual(pooled[5][0], 0)  # Stable ties.
        self.assertEqual(reader.predict(pooled, check, memory)[0][-1], -100)
        weights, wrong, missed = reader.replay(data, pooled, np.ones(4), cutoff)
        self.assertEqual((wrong, missed), (2,0))
        self.assertGreater(weights[0], 1)
        self.assertGreater(weights[1], 1)
        self.assertGreater(weights[2], 1)
        self.assertEqual(weights[3], 1)
        np.testing.assert_equal(labels, [0,1,0,1])

    def test_rare_terms_do_not_turn_into_rules(self):
        pooled = (None, np.zeros(30), None, None, np.ones(30), None, None,
                  [(b'always',b'rare')]+[(b'always',)]*29)
        memory = reader.refine_memory(pooled, np.ones(30), {})
        self.assertNotIn(b'rare', memory)
        self.assertLess(memory[b'always'], 0)
        self.assertGreaterEqual(memory[b'always'], -1.5)


if __name__ == '__main__':
    unittest.main()
