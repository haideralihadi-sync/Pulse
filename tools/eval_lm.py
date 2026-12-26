"""Independent NumPy replay of the quantized GRU and character count baselines."""
import json
from pathlib import Path
from train_lm import V, E, H, sha, split, unpack, verify

ROOT=Path(__file__).resolve().parents[1]

def evaluate():
    import numpy as np
    model=(ROOT/'models/PulseGRU.bin').read_bytes()
    report=json.loads((ROOT/'models/PulseGRU.json').read_text())
    verify(model,report)
    raw=(ROOT/'build/language-data/public.json').read_bytes()
    if sha(raw)!=report['corpus_sha256']: raise ValueError('Different corpus')
    (train,_,test),counts=split(json.loads(raw))
    assert counts==report['sources']
    def chars(docs):
        data=('\n\n'+'\n\n'.join(docs)+'\n').encode('ascii')
        return np.maximum(np.frombuffer(data,np.uint8),31).astype(np.int32)-31
    a,b=chars(train),chars(test)
    b=b[:len(b)//16*16].reshape(16,-1)
    unigrams=np.bincount(a,minlength=V)+1
    prior=unigrams/unigrams.sum()
    bigrams=np.bincount(a[:-1]*V+a[1:],minlength=V*V).reshape(V,V)
    bi=(bigrams+10*prior)/(bigrams.sum(1,keepdims=True)+10)
    triples=np.bincount((a[:-2]*V+a[1:-1])*V+a[2:],minlength=V**3).reshape(V,V,V)
    tri=(triples+10*bi)/(triples.sum(2,keepdims=True)+10)
    y=b[:,1:]
    def measure(p):return round(float(-np.log2(p).mean()),5)
    stats={'unigram':measure(prior[y]),'bigram':measure(bi[b[:,:-1],y]),
           'trigram':measure(np.column_stack((bi[b[:,0],b[:,1]],tri[b[:,:-2],b[:,1:-1],b[:,2:]])))}
    weights=[np.frombuffer(v,np.int8).astype(np.float32)*k for k,v in unpack(model)]
    emb,wi,wh,bi,bh,wo,bo=weights
    inputs=emb.reshape(V,E)@wi.reshape(3*H,E).T+bi
    h=np.zeros((16,H),np.float32)
    predicted=[]
    for prev,truth in zip(b.T[:-1],y.T):
        u=inputs[prev]
        v=h@wh.reshape(3*H,H).T+bh
        gates=1/(1+np.exp(-u[:,:2*H]-v[:,:2*H]))
        r,z=gates[:,:H],gates[:,H:]
        h=(1-z)*np.tanh(u[:,2*H:]+r*v[:,2*H:])+z*h
        score=h@wo.reshape(V,H).T+bo
        e=np.exp(score-score.max(1,keepdims=True))
        predicted.append(e[np.arange(16),truth]/e.sum(1))
    stats['gru']=measure(np.asarray(predicted))
    if abs(stats['gru']-report['test']['bpc'])>.0001: raise ValueError('Quantized score mismatch')
    print(json.dumps(stats,indent=2))
if __name__=='__main__': evaluate()
