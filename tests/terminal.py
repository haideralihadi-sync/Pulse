"""Native integration tests. Use isolated, invented memory and no browser."""
import os
from pathlib import Path
import json
import sqlite3
import subprocess
import sys
import tempfile
import wave

binary = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as td:
    t = Path(td).resolve()
    env = dict(os.environ, HOME=td, PULSE_HOME=str(t/'state'), PULSE_ARCHIVE=str(t/'archive.db'))

    def chat(*lines, temporary=False):
        result = subprocess.run([binary]+(['--temporary'] if temporary else []),
                                input='\n'.join(lines)+'\n', capture_output=True,
                                env=env, text=True, timeout=25, check=False)
        assert result.returncode==0 and not result.stderr, (result.stdout,result.stderr)
        return result.stdout

    assert 'temporary' in chat('/status', temporary=True)
    assert not (t/'state').exists()
    out = chat('Pip is a robin. A robin is a bird. A bird can fly.',
               'Can Pip fly?', 'Why?', 'What can it do?', '/focus')
    assert out.count('Inferred from your examples')==2 and '#3  bird can fly' in out, out
    assert 'pip can fly' in chat('Can Pip fly?')
    assert 'lack evidence' in chat('Can Pip fly?', temporary=True)
    assert 'Conflicting' in chat('Pip cannot fly.', 'Pip can fly.', 'Can Pip fly?')
    assert 'cannot fly' in chat('/forget 5', 'Can Pip fly?')
    assert 'Inferred' in chat('/forget 4', 'Can Pip fly?')
    assert 'lack evidence' in chat('A bird is a robin.', 'Can Pip swim?')
    assert 'disputed' in chat('Pip is not a robin.', 'Can Pip fly?')
    out = chat('A robin is a bird. A robin can fly. A crow is a bird.',
               'A crow can fly. A crow can fly. A hen is a bird.', 'Can a hen fly?', '/why', temporary=True)
    assert 'hen might fly' in out and '2 examples' in out and 'crow can fly' in out, out
    out = chat('A robin is a bird. A robin can fly. A crow is a bird. A crow can fly.',
               'A hen is a bird.', '/ask', 'why?', 'no', 'Can it fly?', temporary=True)
    assert 'hen might fly' in out and 'hen cannot fly. Direct observation.' in out, out
    assert 'Uncertain' in chat('A finch is a bird. A finch can fly. A duck is a bird. A duck can fly.',
                               'A kiwi is a bird. A kiwi cannot fly. A hen is a bird.', 'Can a hen fly?', temporary=True)
    assert '36' in chat('What is 15% of 240?')
    assert '33' in chat('Ride 2 = 9. Ride 4 = 15. Ride 6 = 21.', 'What is Ride 10?')
    chat('My name is Ada.')
    assert 'Ada' in chat('What is my name?')
    assert 'Ada' not in chat('What is my name?', temporary=True)
    assert 'Skipped' in chat('My password is banana.')
    assert 'banana' not in chat('/memory','/facts')
    out = chat('/goal publish','/needs publish <- release test','/needs release test <- compile',
               '/needs compile <- publish','/done release test')
    assert 'Next · compile' in out and 'cycle' in out and 'unfinished' in out
    assert 'compile' in chat('/next')
    assert 'Goal complete' in chat('/done compile','/done release test','/done publish')
    assert 'alternating' in chat('/teach alternating /bits 0101')
    assert 'Closest label alternating' in chat('/bits 010101010101')
    assert 'No examples' in chat('/unlabel 1','/bits 0101')
    assert 'Possible next value 16' in chat('/series 1 2 4 8')
    assert 'Possible next value 13' in chat('/series 1 1 2 3 5 8')
    assert 'Invalid sample' in chat('/series nan 2')
    assert 'Python' in chat('/code def square(x): return x*x')
    assert 'JavaScript' in chat('/code const cube = (n) => n**3')
    assert 'prose' in chat('/text Where is the river?')
    (t/'bits').write_bytes(bytes(range(256)))
    assert 'entropy 8.00' in chat('/bytes '+str(t/'bits'))
    (t/'raw').write_bytes(bytes([10,20,30])*64)
    assert 'Closest label sky' in chat('/teach sky /rgb '+str(t/'raw'),'/rgb '+str(t/'raw'))
    with wave.open(str(t/'sample.wav'),'wb') as f:
        f.setparams((2,2,44100,0,'NONE','not compressed'))
        f.writeframes(bytes([0,0,0,0])*44100)
    assert '44100 Hz' in chat('/inspect '+str(t/'sample.wav'))
    assert 'Invalid sample' in chat('/bits 023')
    assert 'Input too long' in chat('a'*3000)
    with sqlite3.connect(t/'archive.db') as db:
        db.executescript('CREATE TABLE history(id INTEGER PRIMARY KEY,term TEXT,item TEXT);'
                         'CREATE VIRTUAL TABLE words USING fts5(term,title,excerpt);')
        body = 'Plants convert light energy into chemical energy using a process called photosynthesis.'
        row = {'sources':[{'text':body,'url':'https://example.org/plants'}]}
        db.execute('INSERT INTO history VALUES(1,?,?)',('photosynthesis',json.dumps(row)))
        db.execute('INSERT INTO words VALUES(?,?,?)',('photosynthesis','Plants',body))
    assert 'example.org/plants' in chat('/search light energy')
    assert 'example.org/plants' not in chat('/search light energy',temporary=True)
    out = chat('/read When did the library open? | The town has a park. The library opened in 1998. It has a green roof.',
               temporary=True)
    assert 'library opened in 1998' in out and 'green roof' not in out, out
    assert 'support' in chat('/read Where is the key? | A paper clip fell into a bowl.')
    assert 'Use /read' in chat('/read No delimiter')
    assert 'support' in chat('/read what? | ')
    with sqlite3.connect(t/'state/reader.db') as db:
        db.execute('CREATE VIRTUAL TABLE passages USING fts5(title,body,paragraph UNINDEXED)')
        db.execute('INSERT INTO passages VALUES(?,?,?)',
                   ('Library', 'The town has a park. The library opened in 1998. It has a green roof.', 17))
    out = chat('/wiki When did the library open?')
    assert 'library opened in 1998' in out and 'paragraph 17' in out, out
    assert '1998' not in chat('/wiki When did the library open?',temporary=True)
    with sqlite3.connect(t/'state/study.db') as db:
        db.execute('CREATE TABLE verse(ref TEXT,ar TEXT,en TEXT)')
        db.execute("INSERT INTO verse VALUES('1:1','placeholder','example')")
    assert 'placeholder' in chat('/quran 1:1')
    assert 'No exact' in chat('/quran 1:999')
    assert (t/'state/memory.db').stat().st_mode & 0o077 == 0
    print('Terminal reasoning, memory isolation, uncertainty, planning, sensor learning, archive and study passed.')
