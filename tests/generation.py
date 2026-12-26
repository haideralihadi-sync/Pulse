"""Real GRU inference, adaptation, serialization and isolation. No network or credentials."""
import json
import os
from pathlib import Path
import re
import sqlite3
import subprocess
import sys
import tempfile

root=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(root/'tools'))
from train_lm import verify, split, SIZE

binary=Path(sys.argv[1]).resolve()
report=json.loads((root/'models/PulseGRU.json').read_text())
raw=(root/'models/PulseGRU.bin').read_bytes()
verify(raw,report)
assert len(raw)==SIZE and len(report['sources'])>=10
broken=bytearray(raw)
broken[-1]^=1
try:
    verify(broken,report)
    raise AssertionError('Damaged checkpoint accepted')
except ValueError:
    pass
parts,_=split([('fixture',f'Test document {i}') for i in range(200)])
assert all(parts) and len(set().union(*parts))==200

with tempfile.TemporaryDirectory() as td:
    state=Path(td).resolve()/'profile'
    env=dict(os.environ,HOME=td,PULSE_HOME=str(state),PULSE_LLAMA_SERVER='/invalid',PULSE_GGUF='/invalid')
    def chat(*lines,flags=()):
        r=subprocess.run([binary,'--compact',*flags],input='\n'.join(lines)+'\n',check=False,timeout=45,
                         capture_output=True,env=env,text=True)
        assert not r.returncode and not r.stderr,(r.stdout,r.stderr)
        return r.stdout
    def value(text,pattern):
        match=re.search(pattern,text)
        assert match,text
        return match[1]
    tmp=['--temporary']
    before=chat('/lm',flags=tmp)
    assert not state.exists()
    assert abs(float(value(before,r'probe ([\d.]+)'))-report['probe'])<.00003,before
    assert 'no external model' in chat('/model')
    assert 'disabled' in chat('/generate hello',flags=['--core'])
    assert 'Experimental text' in chat('/complete The weather',flags=tmp)
    assert 'Experimental text' in chat('/generate Write a note',flags=tmp)
    assert '36' in chat('/solve What is 15% of 240?',flags=tmp)
    proof=chat('A robin is a bird.', 'A bird can fly.', 'Pip is a robin.',
               'Explain why Pip can fly.', '/why', '/facts',flags=tmp)
    assert 'pip is a robin, a robin is a bird, and a bird can fly.' in proof and '#4 ' not in proof,proof
    assert 'No supported answer' in chat('Explain qwpxj', '/why',flags=tmp)
    assert 'solar garden' in chat('I am building a solar garden.', '/reflect',flags=tmp).splitlines()[-1]
    assert '3 turns' in chat('My name is Ada.', 'Pip is a finch.', 'Can Pip swim?', '/lm',flags=tmp)
    assert '0 turns' in chat('/generate Do not remember private.', 'My password is hidden.', '/lm')
    assert before==chat('/lm')
    phrase='The saffron shuttle circles the violet valley.'
    def score(s=phrase):
        return float(value(chat('/score '+s),r'character ([\d.]+)'))
    unrelated='Where will the weather be sunny tomorrow?'
    general=score(unrelated)
    initial=score()
    chat(phrase)
    changed=chat('/lm')
    assert '1 turns' in changed and score()<initial,changed
    assert chat('/lm',flags=tmp)==before
    assert chat('/lm')==changed
    chat(*([phrase]*15))
    final=score()
    summary=chat('/lm')
    print(summary,'Repeated example bits/character',initial,'->',final)
    assert final<initial*.85
    assert score(unrelated)<general+.025
    assert int(value(summary,r'(\d+) added'))>0,summary
    assert '16 turns' in summary and '16 turns' in chat('/new','/lm')
    assert before==chat('/lm',flags=tmp)
    assert '0 turns' in chat('/forget-patterns','/lm')
    assert score()==initial
    chat('What is the beacon color?','/correct copper.')
    assert '2 turns' in chat('/lm')
    assert 'copper' in chat('What is the beacon color?')
    assert 'Related correction' in chat('/solve What was the beacon color?', '/why')
    assert 'copper' not in chat('/solve What was the beacon number?')
    assert '0 turns' in chat('/forget-correction 1','/lm')
    chat('An ordinary example.')
    with sqlite3.connect(state/'memory.db') as db:
        blob=db.execute('SELECT params FROM personal_gru').fetchone()[0]
        assert len(blob)<65536 and b'ordinary example' not in blob
        db.execute('UPDATE personal_gru SET params=?',(blob[:42],))
    result=subprocess.run([binary,'/lm'],text=True,capture_output=True,env=env,timeout=5)
    assert 'Invalid personal GRU' in result.stderr
    print('Native weight parity, learning, architecture, privacy, rollback and recovery passed.')
