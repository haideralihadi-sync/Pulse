/* Read the same MLN1 int8 model as the freestanding C implementation. */
function loadPulseLanguage(encoded) {
  const data=Uint8Array.from(atob(encoded),c=>c.charCodeAt(0)), view=new DataView(data.buffer);
  if(data.length!==7632||view.getUint32(0)!==0x4d4c4e31) throw Error('Invalid language model');
  const letters=Array.from({length:112},(_,i)=>String.fromCharCode(view.getUint16(8+i*2,true)));
  const ids=new Map(letters.map((c,i)=>[c,i]));
  let pos=232;
  function block(n) {
    const k=view.getFloat32(pos,true);pos+=4;
    const bytes=new Int8Array(data.buffer,pos,n);pos+=n;
    return {k,bytes};
  }
  const e=block(896),w=block(2304),b=block(36),v=block(4032),c=block(112);
  function logits(text,field) {
    const ctx=new Uint8Array(8).fill(field), h=new Float32Array(36), out=new Float32Array(112);
    const tail=Array.from(text.toLowerCase()).slice(-8);
    tail.forEach((a,i)=>ctx[8-tail.length+i]=ids.get(a)||0);
    for(let j=0;j<36;j++) {
      let z=0;
      for(let t=0;t<64;t++) z+=e.bytes[ctx[t>>3]*8+t%8]*w.bytes[t*36+j];
      h[j]=Math.max(0,z*e.k*w.k+b.k*b.bytes[j]);
    }
    for(let i=0;i<112;i++) {
      let z=0;
      for(let j=0;j<36;j++) z+=h[j]*v.bytes[j*112+i];
      out[i]=z*v.k+c.bytes[i]*c.k;
    }
    return out;
  }
  function score(prefix,word,field=1,adapter=null) {
    let total=0, n=0;
    for(const ch of word.toLowerCase()) {
      const z=logits(prefix,field);
      if(adapter) adapter.adjust(z,prefix);
      const peak=Math.max(...z);
      let sum=0;
      for(const val of z) sum+=Math.exp(val-peak);
      total+=(z[ids.get(ch)||0]-peak)-Math.log(sum);
      prefix+=ch; n++;
    }
    return total/Math.max(n,1);
  }
  function next(prefix,field=1) {
    const values=logits(prefix,field);
    let winner=4;
    for(let j=5;j<112;j++) if(values[j]>values[winner]) winner=j;
    return letters[winner];
  }
  // A bounded additive layer over the neural logits. Learn with one
  // quantized cross-entropy gradient step per observed character.
  function personal() {
    const weights=new Int8Array(4096);
    let seen=0;
    function adjust(z,prefix) {
      const keys=[];
      let h=17;
      for(let n=1;n<=4 && n<=prefix.length;++n) {
        h=(Math.imul(h,16777619)^prefix.charCodeAt(prefix.length-n))>>>0;
        if(n!==3) keys.push((h^(h>>>16))&4095);
      }
      for(const k of keys) for(let j=4;j<112;j++) z[j]+=weights[(k+j*131)&4095]/32;
      return keys;
    }
    function observe(text) {
      let prefix='';
      for(const ch of text.toLowerCase()) {
        const y=ids.get(ch);
        if(y>=4 && prefix) {
          const z=logits(prefix,3),keys=adjust(z,prefix),peak=Math.max(...z);
          let sum=0;
          for(let j=0;j<112;j++) sum+=(z[j]=Math.exp(z[j]-peak));
          for(let j=4;j<112;j++) {
            const delta=Math.round(10*((j===y?1:0)-z[j]/sum));
            if(delta) for(const key of keys) {
              const at=(key+131*j)&4095;
              weights[at]=Math.min(127,Math.max(-127,weights[at]+delta));
            }
          }
          seen++;
        }
        prefix=(prefix+ch).slice(-8);
      }
    }
    function restore(n,bytes) {
      if(!Number.isSafeInteger(n)||n<0||bytes.length!==weights.length) return false;
      weights.set(bytes);seen=n;
      return true;
    }
    return {observe,restore,get bytes(){return new Uint8Array(weights.buffer);},get seen(){return seen;},
      score:(prefix,word)=>score(prefix.toLowerCase(),word.toLowerCase(),3,{adjust})};
  }
  return {next,score,personal};
}

// Assemble only paths attested by the user's own adjacent words. The
// character model breaks ties. Require a new sentence and a matching topic.
function composePulseSentence(items,topic,adapter) {
  const words=t=>t.match(/[\p{L}\p{M}]+(?:['’-][\p{L}\p{M}]+)*/gu)||[];
  const edges=new Map(),originals=new Set(),forms=new Map();
  const query=words(topic.toLowerCase());
  for(const item of items) {
    if(item.kind!==3 && item.kind!==4) continue;
    const tokens=words(item.value);
    if(tokens.length<3) continue;
    originals.add(tokens.join(' ').toLowerCase());
    let prev='';
    for(const token of [...tokens,'']) {
      const key=token.toLowerCase();
      if(!forms.has(key)) forms.set(key,token);
      if(!edges.has(prev)) edges.set(prev,new Map());
      const choices=edges.get(prev);
      choices.set(key,(choices.get(key)||0)+1);
      prev=key;
    }
  }
  let beam=[{seq:[],score:0}],best=null;
  for(let depth=0;depth<=16 && beam.length;depth++) {
    const next=[];
    for(const {seq,score} of beam) {
      const options=edges.get(seq.at(-1)||'');
      if(!options) continue;
      const total=[...options.values()].reduce((a,b)=>a+b,0);
      const prefix=seq.length?seq.join(' ')+' ':'';
      for(const [token,n] of options) {
        if(!token) {
          if(seq.length<3 || originals.has(seq.join(' ')) || !query.every(t=>seq.includes(t))) continue;
          const quality=(score+Math.log(n/total))/seq.length;
          if(!best || quality>best.quality) best={seq,quality};
        } else if(!seq.includes(token)) {
          const value=score+Math.log(n/total)+.23*adapter.score(prefix.slice(-8),token);
          next.push({seq:[...seq,token],score:value,rank:value+(query.includes(token)?4:0)});
        }
      }
    }
    beam=next.sort((a,b)=>b.rank-a.rank).slice(0,10);
  }
  if(!best) return '';
  const line=best.seq.map(w=>forms.get(w)).join(' ');
  return line[0].toUpperCase()+line.slice(1)+'.';
}

// Retrieve a likely answer for a reworded question by sparse token cosine.
// Two overlapping terms and a clear lead are required. Never auto-confirm.
function relatedAnswer(items,message) {
  const tokens=s=>new Set(s.toLowerCase().match(/[\p{L}\p{M}\p{N}]+/gu)||[]);
  const q=tokens(message);
  if(q.size<2||/\b(?:not|never|wrong|don't|forget|actually|no)\b/i.test(message)) return null;
  const rows=items.filter(x=>x.kind===3||x.kind===4).map(item=>({item,t:tokens(item.key)}));
  const counts=new Map();
  for(const {t} of rows) for(const k of t) counts.set(k,(counts.get(k)||0)+1);
  function weight(k) {
    return (1+Math.log((rows.length+1)/(1+(counts.get(k)||0))))**2;
  }
  const length=t=>Math.sqrt([...t].reduce((a,k)=>a+weight(k),0));
  const guesses=[];
  for(const {item,t} of rows) {
    const common=[...t].filter(k=>q.has(k));
    if(common.length<2 || common.length<t.size*.65) continue;
    if([...new Set([...t,...q])].some(k=>/\d/.test(k) && !(t.has(k)&&q.has(k)))) continue;
    const score=common.reduce((a,k)=>a+weight(k),0)/(length(t)*length(q));
    guesses.push({item,score});
  }
  guesses.sort((a,b)=>b.score-a.score);
  if(!guesses.length || guesses[0].score<.60 || guesses[0].score-(guesses[1]?.score||0)<.10) return null;
  return guesses[0].item;
}
