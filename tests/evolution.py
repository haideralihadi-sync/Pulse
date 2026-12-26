"""Offline checks for the adaptive topology and the release selection log."""
import copy
import hashlib
import sys
import unittest
from pathlib import Path
from unittest.mock import patch
import tempfile

sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'tools'))
import architecture
import evolve
import train_reader as base

try:
    import numpy as np
except ImportError:
    np=None

folder = base.ROOT/'models'
parent = hashlib.sha256((folder/'Reader.bin').read_bytes()).hexdigest()
raw = (folder/'Architecture.json').read_bytes()
state = architecture.decode(raw,parent)


class ArchitectureTests(unittest.TestCase):
    def test_offline(self):
        with tempfile.TemporaryDirectory() as d, patch.object(base,'DATA',Path(d)), \
                patch('urllib.request.urlopen') as remote:
            with self.assertRaises(FileNotFoundError):
                base.dataset('train',offline=True)
            remote.assert_not_called()

    def test_invalid_architectures(self):
        with self.assertRaises(ValueError):
            architecture.decode(raw,'different-parent')
        with self.assertRaises(ValueError):
            architecture.decode(raw.replace(b'"format": 3',b'"format": 4'),parent)
        for key,value in [('width',99),('activation','code'),('indices',[0]*8),
                          ('indices',list(range(84,92))),('offset',101.)]:
            broken = copy.deepcopy(state)
            broken['layers'][0][key]=value
            with self.assertRaises(ValueError):
                architecture.decode(architecture.encode(broken),parent)
        broken=copy.deepcopy(state)
        broken['layers']*=5
        with self.assertRaises(ValueError):
            architecture.decode(architecture.encode(broken),parent)

    def test_selected_paths(self):
        initial = current = state['search'][0]['parent']
        depth=0
        for entry in state['search']:
            self.assertEqual(entry['parent_depth'],depth)
            self.assertEqual(current,entry['parent'])
            eligible=[]
            for j,item in enumerate(entry['proposals']):
                metrics=item['gate']
                if evolve.eligible(current,metrics) and evolve.eligible(initial,metrics):
                    size=item['width']*(item['inputs']+2)
                    eligible.append((base.quality(metrics)-size*.000002,-j))
            if not eligible:
                self.assertIsNone(entry['chosen'])
                break
            winner=-max(eligible)[1]
            self.assertEqual(winner,entry['chosen'])
            trial=entry['proposals'][winner]
            self.assertEqual(state['layers'][depth]['width'],trial['width'])
            current=trial['gate']
            depth+=1
        self.assertEqual(depth,len(state['layers']))
        self.assertGreaterEqual(depth,1)

    @unittest.skipUnless(np is not None,'NumPy needed for gradient test')
    def test_fitted_block(self):
        x=np.random.default_rng(22).normal(size=(256,91)).astype('f')
        hit=x[:,0]>0
        scores=np.zeros(len(hit),'f')
        scores[-1]=-100
        data=(x,scores,hit,hit,hit)
        block=evolve.propose(data,4,8,'tanh',96,False)
        self.assertIn(0,block['indices'])
        y,s,*_=evolve.advance(data,block)
        self.assertEqual(y.shape[1],95)
        self.assertEqual(s[-1],-100)
        self.assertGreater(float(((s>=0)==hit).mean()),.70)
        self.assertTrue((scores[:-1]==0).all())


if __name__=='__main__':
    unittest.main()
