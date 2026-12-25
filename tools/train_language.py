"""Train a fixed-context character predictor from random weights, with manual
backpropagation, Adam and symmetric per-matrix int8 quantization. No pretrained input.
Usage: python3 tools/train_language.py. NumPy is a build-time dependency only.
"""
from quran_data import load, ROOT
DIST = ROOT / "models"
import math, struct, json, hashlib, time
import numpy as np

CONTEXT, EMBED, HIDDEN, BATCH = 8, 8, 36, 1024
SEED=1729
rng=np.random.default_rng(SEED)


def corpus(verses):
    # Keep editions independent. Each sample begins in a fresh verse context.
    docs=[(arabic, ' '.join(w[1] for w in words).lower(), english.lower())
          for _,_,arabic,english,words in verses]
    alphabet=['\0','\1','\2','\3'] + sorted(set(''.join(''.join(row) for row in docs)))
    ids={c:i for i,c in enumerate(alphabet)}
    n=sum(len(s) for doc in docs for s in doc)
    x=np.zeros((n,CONTEXT+1),dtype=np.uint8)
    labels=np.zeros(n,dtype=np.uint8)
    offset=0
    for vi,doc in enumerate(docs):
        for kind,s in enumerate(doc):
            arr=np.array([kind+1]*CONTEXT+[ids[c] for c in s],dtype=np.uint8)
            end=offset+len(s)
            x[offset:end]=np.lib.stride_tricks.sliding_window_view(arr,CONTEXT+1)
            # All three fields of every twentieth verse stay together.
            if vi%20==19: labels[offset:end]=kind+1
            offset=end
    return alphabet,x,labels


def forward(params,x):
    emb,w,b,v,c=params
    z=emb[x].reshape(len(x),-1)
    h=z@w+b
    np.maximum(h,0,out=h)
    p=h@v+c
    p-=p.max(1,keepdims=True)
    np.exp(p,out=p)
    p/=p.sum(1,keepdims=True)
    return z,h,p


def gradients(params,batch):
    x,y=batch[:,:-1],batch[:,-1]
    emb,w,b,v,c=params
    z,h,d=forward(params,x)
    d[np.arange(len(y)),y]-=1
    d/=len(y)
    dv=h.T@d
    dc=d.sum(0)
    dh=d@v.T
    dh[h<=0]=0
    dw=z.T@dh
    db=dh.sum(0)
    dz=(dh@w.T).reshape(-1,EMBED)
    flat=x.ravel()
    de=np.stack([np.bincount(flat,weights=dz[:,i],minlength=len(emb))
                 for i in range(EMBED)],axis=1).astype('f')
    return [de,dw,db,dv,dc]


def pack(params,alphabet):
    buf=bytearray(struct.pack('<4sBBBB',b'MLN1',len(alphabet),CONTEXT,EMBED,HIDDEN))
    buf+=np.array(list(map(ord,alphabet)),dtype='<u2').tobytes()
    layers=[]
    for a in params:
        scale=np.float32(max(1e-9,float(np.max(np.abs(a))))/127)
        q=np.rint(a/scale).clip(-127,127).astype(np.int8)
        buf+=struct.pack('<f',scale)+q.tobytes()
        layers.append(q.astype('f')*scale)
    assert len(buf)<=8192
    return buf,layers


def evaluate(params,data):
    hits=0
    nll=0.
    for start in range(0,len(data),2048):
        batch=data[start:start+2048]
        y=batch[:,-1]
        _,_,p=forward(params,batch[:,:-1])
        hits+=int(np.sum(p.argmax(1)==y))
        nll-=np.log2(p[np.arange(len(y)),y]+1e-30).sum(dtype='d')
    return dict(characters=len(data),correct=hits,top1=round(hits/len(data),5),
                bits_per_character=round(float(nll/len(data)),4))


def train():
    start=time.monotonic()
    chapters,verses=load()
    alphabet,x,split=corpus(verses)
    vocab=len(alphabet)
    assert vocab==112 and all(ord(c)<65536 for c in alphabet)
    def weights(rows,cols,sd):
        return rng.normal(0,sd,(rows,cols)).astype('f')
    params=[weights(vocab,EMBED,.19),weights(CONTEXT*EMBED,HIDDEN,.16),
            np.zeros(HIDDEN,'f'),weights(HIDDEN,vocab,.14),np.zeros(vocab,'f')]
    m=[np.zeros_like(p) for p in params]
    v=[np.zeros_like(p) for p in params]
    train=np.flatnonzero(split==0)
    held=np.flatnonzero(split!=0)
    print('Vocabulary',vocab,'targets',len(x),'training',len(train),'validation',len(held),flush=True)
    report=dict(seed=SEED,context=CONTEXT,embedding=EMBED,hidden=HIDDEN,vocab=vocab,
                parameters=sum(p.size for p in params),targets=len(x),training=len(train),
                validation=len(held),split='One-based verse index divisible by 20 across the entire book',
                chapters=len(chapters),verses=len(verses),words=sum(len(r[4]) for r in verses))
    report['untrained']=evaluate(params,x[held])
    step=0
    for epoch,lr in enumerate([.011,.006,.004,.0025,.0015],1):
        # Hold out the same verses through epoch 4. The last pass trains on every verse.
        order=rng.permutation(train) if epoch<5 else rng.permutation(len(x))
        for k in range(0,len(order),BATCH):
            step+=1
            grad=gradients(params,x[order[k:k+BATCH]])
            gain=lr*math.sqrt(1-.999**step)/(1-.9**step)
            for i,(a,g) in enumerate(zip(params,grad)):
                m[i]*=.9; m[i]+=.1*g
                v[i]*=.999; v[i]+=.001*g*g
                a-=gain*m[i]/(np.sqrt(v[i])+1e-8)
        buf,quant=pack(params,alphabet)
        if epoch<5:
            scores=evaluate(quant,x[held])
            print('Epoch',epoch,round(time.monotonic()-start,1),'s',scores,flush=True)
        if epoch==4:
            report['pre_final_int8']=scores
            report['by_field']={name:evaluate(quant,x[split==i]) for i,name in
                              enumerate(['Arabic','English word glosses','Pickthall'],1)}
            report['pre_final_float']=evaluate(params,x[held])
            (DIST/'Pulse-eval.bin').write_bytes(buf)
            report['eval_sha256']=hashlib.sha256(buf).hexdigest()
    report.update(final_all_verse_pass=True,epochs=5,model_bytes=len(buf),
                  sha256=hashlib.sha256(buf).hexdigest())
    (DIST/'Pulse-Language.bin').write_bytes(buf)
    (ROOT/'models/training.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report),round(time.monotonic()-start,1),'s')


if __name__=='__main__': train()
