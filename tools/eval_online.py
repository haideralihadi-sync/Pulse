"""Short held-phrase check for interference. Everything runs in memory."""
from pathlib import Path
import re
import subprocess
import sys

def main():
    target=Path(sys.argv[1]).resolve()
    learned='The saffron shuttle circles the violet valley.'
    probe=[learned,
           'The saffron shuttle crosses the green valley.',
           'The yellow shuttle circles the blue valley.',
           'A glass of water freezes when it gets cold enough.',
           'Which plants grow well in a shaded garden?',
           'What is the capital of France?']
    score=['/score '+x for x in probe]
    sequence=score+[learned]*16+score+['/lm']
    output=subprocess.run([target,'--compact','--temporary'],input='\n'.join(sequence)+'\n',text=True,
                          check=True,timeout=60,capture_output=True).stdout
    values=[float(v) for v in re.findall(r'Bits per character ([0-9.]+)',output)]
    assert len(values)==len(probe)*2
    for i,text in enumerate(probe):
        print(f'{values[i]:.4f} -> {values[i+len(probe)]:.4f}  {text}')
    print(output.split('Pulse GRU')[-1])

if __name__=='__main__': main()
