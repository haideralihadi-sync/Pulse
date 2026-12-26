"""Train Pulse's character GRU from random weights. Run in a folder containing public.json."""
import hashlib
import json
import math
from pathlib import Path
import random
import struct
import time

V, E, H = 96, 32, 96
SIZES = [V*E,3*H*E,3*H*H,3*H,3*H,V*H,V]
SIZE = 8+sum(SIZES)+4*len(SIZES)
HEADER = b'PGR1'+bytes((V,E,H,1))
SEED = 7601

def sha(data):
    return hashlib.sha256(data).hexdigest()

def unpack(raw):
    if len(raw)!=SIZE or raw[:8]!=HEADER:
        raise ValueError('Unexpected Pulse GRU shape')
    at = 8
    for n in SIZES:
        k = struct.unpack_from('<f',raw,at)[0]
        if not 0 < k <= 0.25: raise ValueError('Invalid tensor scale')
        yield k,raw[at+4:at+4+n]
        at += n+4

def verify(raw,report):
    list(unpack(raw))
    if sha(raw)!=report['sha256'] or not (0<report['test']['bpc']<report['unigram_bpc']<7):
        raise ValueError('Model checksum or baseline comparison failed')

def split(docs):
    parts=[[],[],[]]
    stats={}
    for source,text in docs:
        if not text.isascii() or not all(c=='\n' or ' '<=c<='~' for c in text):
            raise ValueError('Invalid text')
        # Split whole documents before shuffling or producing any context windows.
        n=int(sha(text.encode())[:8],16)%100
        ix=0 if n<92 else 1 if n<96 else 2
        stats.setdefault(source,[0,0,0])[ix]+=1
        parts[ix].append(text)
    return parts,stats

def train(epochs=6,limit=465):
    import torch as t
    from torch import nn
    t.manual_seed(SEED)
    t.set_num_threads(2)
    rng=random.Random(SEED)
    device='cuda' if t.cuda.is_available() else 'cpu'
    class Pulse(nn.Module):
        def __init__(self):
            super().__init__()
            self.embedding=nn.Embedding(V,E)
            self.gru=nn.GRU(E,H)
            self.head=nn.Linear(H,V)
        def forward(self,x,h):
            out,h=self.gru(self.embedding(x),h)
            return self.head(out),h
    net=Pulse().to(device)
    opt=t.optim.AdamW(net.parameters(),lr=.006,weight_decay=.005)
    inputs=Path('public.json').read_bytes()
    (fit,dev,test),stats=split(json.loads(inputs))
    def stream(docs,batch):
        data=('\n\n'+'\n\n'.join(docs)+'\n').encode()
        ids=data.translate(bytes([max(0,i-31) for i in range(256)]))
        arr=t.frombuffer(bytearray(ids),dtype=t.uint8).long()
        return arr[:len(arr)//batch*batch].reshape(batch,-1).T.contiguous().to(device)
    def epoch(seq, learn=False):
        h=None
        count=correct=0
        bits=0.
        with t.set_grad_enabled(learn):
            for i in range(0,len(seq)-1,80):
                targets=seq[i+1:i+81]
                y=targets.reshape(-1)
                logits,h=net(seq[i:i+len(targets)],h)
                h=h.detach()
                logits=logits.reshape(-1,V)
                loss=nn.functional.cross_entropy(logits,y)
                if learn:
                    opt.zero_grad(set_to_none=True)
                    loss.backward()
                    nn.utils.clip_grad_norm_(net.parameters(),1.)
                    opt.step()
                count+=len(y)
                bits+=loss.item()*len(y)/math.log(2)
                correct+=int((logits.argmax(1)==y).sum())
        return dict(bpc=round(bits/count,5),accuracy=round(correct/count,5),characters=count)
    def pack():
        out=bytearray(HEADER)
        for p,n in zip(net.parameters(),SIZES):
            assert p.numel()==n
            scale=max(float(p.detach().abs().max())/127,1e-8)
            out.extend(struct.pack('<f',scale))
            out.extend((p.detach()/scale).round().clamp(-127,127).to(t.int8).cpu().numpy().tobytes())
        return bytes(out)
    def load(blob):
        for (scale,values),p in zip(unpack(blob),net.parameters()):
            p.data.copy_(t.frombuffer(bytearray(values),dtype=t.int8).reshape_as(p)*scale)
    start=time.monotonic()
    valid=stream(dev,16)
    result=dict(seed=SEED,device=device,torch=str(t.__version__),sources=stats,
                corpus_sha256=sha(inputs),parameters=sum(SIZES),initial=epoch(valid),epochs=[])
    best=math.inf
    for i in range(epochs):
        rng.shuffle(fit)
        if i>0: opt.param_groups[0]['lr']*=.83
        scores=epoch(stream(fit,128),True)
        selection=epoch(valid)
        result['epochs'].append(dict(train=scores,validation=selection))
        if selection['bpc']<best:
            chosen=pack()
            best=selection['bpc']
            result['chosen']=i+1
        print(i+1,scores,selection,round(time.monotonic()-start,2),flush=True)
        if (time.monotonic()-start)*(i+2)/(i+1)>limit: break
    load(chosen)
    result['validation_quantized']=epoch(valid)
    held=stream(test,16)
    freq=t.bincount(stream(fit,1).flatten(),minlength=V).float()+1
    result['unigram_bpc']=round(float(-t.log2(freq/freq.sum())[held[1:]].mean()),5)
    result['test']=epoch(held)
    # Independent implementation in C must reproduce this prefix probability.
    x=t.tensor([ord(c)-31 for c in 'The sky is'],device=device).view(-1,1)
    with t.no_grad():
        result['probe']=float(net(x,None)[0][-1,0].softmax(0)[1])
    result['sha256']=sha(chosen)
    verify(chosen,result)
    Path('PulseGRU.bin').write_bytes(chosen)
    Path('PulseGRU.json').write_text(json.dumps(result,indent=2)+'\n')

if __name__=='__main__':
    train()
