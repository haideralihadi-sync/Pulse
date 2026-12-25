"""Pack and validate the verse and annotation tables independently of the predictor."""
from collections import Counter, defaultdict
import gzip, json, unicodedata, re
import xml.etree.ElementTree as ET
from quran_data import DATA, DIST, ROOT, load

def syntax_nodes(locations):
    # Retain direct word-to-word edges only. Do not guess the head of
    # a phrase or project a missing node onto a neighboring word.
    arcs=set()
    nodes={}
    seen=set()
    for line in (DATA/'syntax.txt').read_text().splitlines():
        if line=='go':
            nodes={}
        definition=re.fullmatch(r'(n\d+(?:, n\d+)*) = (word|reference)\(([\d:]+)\)',line)
        if definition:
            names,kind,ref=definition.groups()
            index=locations[ref]
            if kind=='word': seen.add(index)
            for name in names.split(', '):
                nodes[name]=index
        edge=re.fullmatch(r'([a-z]+)\((n\d+) - (n\d+)\)',line)
        if edge:
            rel,left,right=edge.groups()
            if left in nodes and right in nodes and nodes[left]!=nodes[right]:
                arcs.add((nodes[left],nodes[right],rel))
    return sorted(arcs),len(seen)


def evaluate_glosses(verses):
    # Evaluate the form dictionary before counting the final all-verse table.
    counts=defaultdict(Counter)
    held=[]
    for index,(_,_,_,_,words) in enumerate(verses,1):
        for form,gloss,_,_ in words:
            if index%20==0: held.append((form,gloss))
            else: counts[form][gloss]+=1
    seen=sum(w in counts for w,g in held)
    correct=sum(w in counts and counts[w].most_common(1)[0][0]==g for w,g in held)
    return dict(test_positions=len(held),seen_forms_at_positions=seen,exact_gloss=correct)


def encode(data):
    return json.dumps(data,separators=(',',':'),ensure_ascii=False).encode()


def pack():
    chapters,verses=load()
    for chapter,source in zip(chapters,ET.parse(DATA/'quran-uthmani.xml').getroot()):
        chapter['arabic']=source.attrib['name']
    segments,entries=[],[]
    seg_ids,word_ids={},{}
    def index(table,lookup,key):
        if key not in lookup:
            lookup[key]=len(table)
            table.append(key)
        return lookup[key]
    docs=[]
    roots=Counter()
    lemmas=Counter()
    sequence=Counter()
    vocab=defaultdict(Counter)
    lexicon=defaultdict(list)
    for line in (DATA/'lemmas.txt').read_text().splitlines():
        lemma,meaning,*_=line.split('\t')
        lexicon[lemma].append(meaning)
    locations={}
    defined=0
    marks={str(x['chapterNumber'])+':'+str(x['verseNumber']):x['verseMark']
           for x in json.loads((DATA/'verses.json').read_text())}
    nseg=0
    implicit=0
    for chapter,verse,arabic,english,words in verses:
        ids=[]
        previous=None
        for n,(surface,meaning,parts,original) in enumerate(words,1):
            locations[f'{chapter}:{verse}:{n}']=len(locations)
            definitions=tuple(d for lemma in re.findall(r'LEM:(\S+)',original) for d in lexicon.get(lemma,[]))
            defined+=bool(definitions)
            si=tuple(index(segments,seg_ids,tuple(p)) for p in parts)
            # Surface strings and annotations survive a lossless round trip.
            assert ''.join(segments[i][0] for i in si)==surface
            ids.append(index(entries,word_ids,(meaning,si,definitions)))
            vocab[surface][meaning]+=1
            if previous is not None: sequence[previous,surface]+=1
            previous=surface
            for form,pos,features in parts:
                nseg+=1
                implicit+=not form
                for feature in features.split('|'):
                    if feature.startswith('ROOT:'): roots[feature[5:]]+=1
                    if feature.startswith('LEM:'): lemmas[feature[4:]]+=1
        docs.append([chapter,verse,arabic,english,ids])
    # Counts for the learned word-to-gloss model. Context-specific glosses
    # still come directly from the corpus, including alternate renderings.
    letters=Counter(c for _,_,s,_,_ in docs for c in s if c!=' ')
    names={c:[unicodedata.name(c).replace('ARABIC ','').replace('LETTER ','').lower(),n,
              unicodedata.category(c)] for c,n in letters.items()}
    arcs,covered=syntax_nodes(locations)
    metrics=dict(chapters=len(chapters),verses=len(docs),tokens=sum(len(d[4]) for d in docs),
      surface_forms=len(vocab),word_gloss_pairs=sum(map(len,vocab.values())),root_types=len(roots),
      lemma_types=len(lemmas),segments=nseg,implicit=implicit,root_annotations=sum(roots.values()),
      marks_and_letters=len(names),adjacent_word_pairs=sum(sequence.values()),distinct_bigrams=len(sequence),
      dictionary_positions=defined,syntax_positions=covered,direct_word_relations=len(arcs),
      gloss_validation=evaluate_glosses(verses))
    with gzip.GzipFile(filename=str(DIST/'Pulse-Words.tsv.gz'),mode='wb',mtime=0,compresslevel=9) as f:
        f.write(b'surface\tcontextual_gloss\tobservations\tform_total\n')
        for w in sorted(vocab):
            total=sum(vocab[w].values())
            for meaning,n in vocab[w].most_common():
                f.write(f'{w}\t{meaning}\t{n}\t{total}\n'.encode())
        f.write(b'# Source notices follow\n'+(DATA/'NOTICES.txt').read_bytes())
    payload=dict(chapters=chapters,verses=docs,entries=entries,segments=segments,stats=metrics,arcs=arcs,marks=marks,
          symbols=names,notices=(DATA/'NOTICES.txt').read_text(),license=(DATA/'GPL-2.0.txt').read_text())
    zipped=gzip.compress(encode(payload),compresslevel=9,mtime=0)
    # Verify the actual compressed bytes, including all word-to-verse boundaries.
    restored=json.loads(gzip.decompress(zipped))
    assert restored['arcs']==[list(t) for t in arcs] and len(verses)==len(restored['verses'])
    for (ch,ay,ar,en,ww),doc in zip(verses,restored['verses']):
        assert doc[:4]==[ch,ay,ar,en] and len(doc[4])==len(ww)
        for i,(surface,meaning,parts,raw) in zip(doc[4],ww):
            gloss,ix,definitions=restored['entries'][i]
            assert definitions==[d for lemma in re.findall(r'LEM:(\S+)',raw) for d in lexicon.get(lemma,[])]
            assert gloss==meaning and [tuple(restored['segments'][j]) for j in ix]==parts
    (ROOT/'build').mkdir(exist_ok=True)
    (ROOT/'build/study.gz').write_bytes(zipped)
    (DIST/'coverage.json').write_text(json.dumps(metrics,indent=2)+'\n')
    print('Verified round trip',len(zipped),'bytes',metrics)


if __name__=='__main__': pack()
