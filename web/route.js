/* Learned attention pooling. Each head learns one logit and a value vector
   per token. Fixed queries are folded into the key table. No runtime library. */
function pulseRouter(bytes) {
  const names=['Prose','Python','JavaScript','C','JSON','Markup'];
  const tokens=('def return if else elif in for while range print import from class pass with as end lambda '+
    'const let var function async await console log export of true false null new '+
    'int float void char double unsigned include stdio printf struct main static sizeof NULL '+
    'True False None and or not < > / = => == != + - * ( ) [ ] { } ; : , . # % & | ! " \' '+
    'html div body span p svg section a href id data').split(' ');
  const heads=3,classes=names.length,width=classes+1,capacity=(tokens.length+4)*heads*width;
  function encode(s) {
    const pieces=s.slice(0,4096).match(/[\p{L}_][\p{L}_\d]*|\d+|=>|==|!=|[^\s]/gu)||[];
    return pieces.slice(0,128).map(t=>{
      const i=tokens.indexOf(t);
      return i<0?tokens.length+(/^\d/.test(t)?0:/^\p{L}/u.test(t)?1:2):i;
    }).concat(tokens.length+3);
  }
  function forward(ids,w,grad,target) {
    const scores=new Float64Array(classes),parts=[];
    for(let h=0;h<heads;h++) {
      const base=ids.map(i=>(i*heads+h)*width);
      const peak=Math.max(...base.map(i=>w[i]));
      const attention=base.map(i=>Math.exp(w[i]-peak));
      const sum=attention.reduce((a,b)=>a+b,0);
      const v=new Float64Array(classes);
      for(let t=0;t<base.length;t++) {
        attention[t]/=sum;
        for(let j=0;j<classes;j++) v[j]+=attention[t]*w[base[t]+1+j];
      }
      for(let j=0;j<classes;j++) scores[j]+=v[j];
      if(grad) parts.push({v,base,attention});
    }
    const peak=Math.max(...scores),p=scores.map(x=>Math.exp(x-peak)),sum=p.reduce((a,b)=>a+b,0);
    for(let j=0;j<classes;j++) p[j]/=sum;
    if(grad) for(const {v,base,attention} of parts) for(let t=0;t<base.length;t++) {
      const i=base[t];
      for(let j=0;j<classes;j++) {
        const g=attention[t]*(p[j]-(j===target?1:0));
        grad[i+1+j]+=g;
        grad[i]+=g*(w[i+1+j]-v[j]);
      }
    }
    const k=p.indexOf(Math.max(...p));
    return {name:names[k],index:k,score:p[k],scores:p};
  }
  if(!bytes) return {forward,capacity,encode,names};
  if(bytes.length!==capacity) throw Error('Unexpected route model length');
  const weights=Float64Array.from(new Int8Array(bytes.buffer,bytes.byteOffset,bytes.length),q=>q/32);
  return s=>forward(encode(s),weights);
}
