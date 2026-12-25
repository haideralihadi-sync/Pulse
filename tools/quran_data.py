"""Position-preserving ingestion. Never derive the verse string from a model."""
from collections import Counter, defaultdict
from pathlib import Path
import hashlib
import json
import xml.etree.ElementTree as ET

ROOT = Path(__file__).resolve().parents[1]
DATA = ROOT / 'data/quran'
DIST = ROOT / 'dist'


def lines(name):
    return (DATA / name).read_text(encoding='utf8').splitlines()


def load():
    manifest = json.loads((DATA / 'manifest.json').read_text())
    for name, digest in manifest['sha256'].items():
        if hashlib.sha256((DATA / name).read_bytes()).hexdigest() != digest:
            raise ValueError('Unexpected bytes in ' + name)
    chapters = json.loads((DATA / 'chapters.json').read_text())
    xml = ET.parse(DATA / 'quran-uthmani.xml').getroot()
    gloss = lines('word-by-word.txt')
    raw = lines('morphology.txt')
    english = lines('pickthall.txt')
    assert len(chapters)==len(xml)==114 and len(gloss)==len(raw)==77429
    assert all(english[:6236]) and not english[6236] and all(gloss) and all(raw)
    parts = defaultdict(list)
    for line in lines('segments.tsv'):
        loc, form, pos, attrs = line.split('\t')
        sura,aya,idx,part = map(int,loc.split(':'))
        entry=parts[sura,aya,idx]
        assert part==len(entry)+1 and attrs and (form or attrs=="PRON|SUFF|1S")
        entry.append((form,pos,attrs))
    assert len(parts)==len(gloss)
    result=[]
    offset=0
    for i,chapter in enumerate(xml,1):
        assert i==int(chapter.get('index'))==chapters[i-1]['chapterNumber']
        for j,verse in enumerate(chapter,1):
            assert j==int(verse.get('index'))
            text=verse.get('text')
            words=[]
            while (i,j,len(words)+1) in parts:
                seg=parts.pop((i,j,len(words)+1))
                word=''.join(p[0] for p in seg)
                words.append((word,gloss[offset],seg,raw[offset]))
                offset+=1
            # QAC 37:130:3 includes an internal space. Preserve it exactly.
            if text!=' '.join(w[0] for w in words):
                raise ValueError(f'Unaligned verse {i}:{j}')
            result.append((i,j,text,english[len(result)],words))
    assert not parts and offset==77429 and len(result)==6236
    return chapters,result


if __name__=='__main__':
    chapters,verses=load()
    print(len(chapters),'chapters',len(verses),'verses',sum(len(v[4]) for v in verses),'word locations')
