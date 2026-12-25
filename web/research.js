// Only anonymous, read-only JSON requests. No downloaded markup or code runs.
function pulseResearch() {
  const compact=s=>String(s||'').replace(/[\u0000-\u001f\u202a-\u202e\u2066-\u2069]/g,' ').replace(/\s+/g,' ').trim();
  const key=s=>compact(s).toLowerCase().replace(/[?؟!.]+$/,'').replace(/^(?:(?:what|where|who|when|how|why|is|are|do|does|can|please|explain|describe|tell me about|look up|search for|a|an|the)\s+)+/i,'').trim();
  const privateQuery=s=>s.length>175 || /@|(?:https?:|www\.|\bfile:)|\b(?:i|my|me|mine|our|home address|email|address|phone|passw\w*|token|pin|secret|confidential|private|bank|account|card|iban|ssn|username|key|login|recipient|credential|medical record|patient id)\b|(?:\d[ .()+-]*){7}|[a-z0-9_-]{32,}/i.test(s.replace(/^(?:tell me about|show me|find me)\s+/i,'')) || /[\r\n]/.test(s);
  const words=s=>[...new Set(s.toLowerCase().match(/[\p{L}\p{M}\d]+/gu)||[])].filter(x=>x.length>1);
  const safeUrl=raw=>{
    try {
      const u=new URL(raw);
      if(u.protocol!=='https:' || u.username || u.password || u.port || u.href.length>500 ||
        !/^[a-z0-9.-]+\.[a-z]{2,}$/i.test(u.hostname) || /(?:^|\.)(?:local|localhost|internal)$/.test(u.hostname)) return '';
      return u.href;
    } catch {return '';}
  };
  function result(title,url,body) {
    const href=safeUrl(url);
    const excerpt=compact(body).replace(/<[^>]*>/g,'').trim();
    if(!href || !title || excerpt.length<25) return null;
    const short=excerpt.split(/(?<=[.!?])\s/)[0];
    const limit=short.length>=45?short:excerpt;
    return {title:compact(title).slice(0,116),url:href,
      text:limit.length<=310?limit:limit.slice(0,307).replace(/\s+\S*$/,'')+'…'};
  }
  const retry=new Map();
  async function json(url,signal) {
    const host=new URL(url).hostname;
    if(retry.get(host)>Date.now()) throw Error('Provider cooling down');
    const r=await fetch(url,{signal,mode:'cors',redirect:'error',cache:'no-store',credentials:'omit',referrerPolicy:'no-referrer'});
    if(r.status===429 || r.status===503) {
      const after=r.headers.get('retry-after');
      const until=after && (/^\d+$/.test(after)?Date.now()+Number(after)*1000:Date.parse(after));
      retry.set(host,until>Date.now()?until:Date.now()+3600000);
    }
    if(!r.ok || !r.headers.get('content-type')?.includes('json')) throw Error('Search unavailable');
    const reader=r.body.getReader(),decoder=new TextDecoder();
    let raw='',size=0;
    for(;;) {
      const {done,value}=await reader.read();
      if(done) break;
      if((size+=value.length)>400000) {await reader.cancel();throw Error('Response too large');}
      raw+=decoder.decode(value,{stream:true});
    }
    return JSON.parse(raw+decoder.decode());
  }
  let last=0;
  async function web(term,signal) {
    if(Date.now()-last<1100) throw Error('Rate limit');
    last=Date.now();
    const data=await json('https://api.mwmbl.org/api/v2/search/?q='+encodeURIComponent(term),signal);
    return data.results.slice(0,24).map(x=>result(x.title,x.url,x.content));
  }
  async function wiki(term,signal,explore) {
    const host=/[\u0600-\u06ff]/.test(term)?'ar.wikipedia.org':'en.wikipedia.org';
    const props=explore?'extracts%7Clinks&plnamespace=0&pllimit=150':'extracts';
    const data=await json('https://'+host+'/w/api.php?action=query&generator=search&gsrsearch='+encodeURIComponent(term)+'&gsrlimit=3&prop='+props+'&exintro=1&explaintext=1&exchars=600&exlimit=3&format=json&formatversion=2&origin=*',signal);
    if(data.error) throw Error('Encyclopedia unavailable');
    return (data.query?.pages||[]).sort((a,b)=>a.index-b.index).map(x=>{
      const source=result(x.title,'https://'+host+'/wiki/'+encodeURIComponent(x.title.replaceAll(' ','_')),x.extract);
      if(source&&explore) source.related=(x.links||[]).filter(a=>a.ns===0&&typeof a.title==='string').map(a=>a.title);
      return source;
    });
  }
  async function search(term,signal,explore=false,wider=true) {
    if(privateQuery(term)||!key(term)) throw Error('Private or empty query');
    const settled=await Promise.allSettled([wider?web(term,signal):[],wiki(term,signal,explore)]);
    const query=words(term).filter(w=>!['the','an','of','for','to','and','on','in','is','was','by'].includes(w));
    const scored=settled.flatMap(x=>x.status==='fulfilled'?x.value:[]).filter(Boolean).map((x,i)=>{
      const title=words(x.title),body=words(x.text);
      const overlap=query.filter(w=>title.includes(w)||body.includes(w)).length;
      const score=overlap*2+query.filter(w=>title.includes(w)).length+
        (x.title.toLowerCase()===term.toLowerCase()?3:0)+(/[.!?]$/.test(x.text)?.75:0)-i*.009-
        (/\b(?:posts about|click here|sign in|log in|subscribe|privacy policy)\b/i.test(x.text)?2:0);
      return {...x,overlap,score:score+(x.related?.length ? 0.9 : 0)};
    }).filter(x=>!query.length || x.overlap>=Math.ceil(query.length*.5)).sort((a,b)=>b.score-a.score);
    const sources=[],domains=new Set();
    for(const x of scored) {
      const host=new URL(x.url).hostname.replace(/^www\./,'');
      if(domains.has(host)||sources.some(s=>s.text===x.text)) continue;
      domains.add(host);
      sources.push({title:x.title,url:x.url,text:x.text,...(x.related?{related:x.related}:{})});
      if(sources.length===3) break;
    }
    return {term,at:Date.now(),sources,failed:settled.filter(x=>x.status==='rejected').length};
  }
  const valid=x=>x && typeof x.term==='string' && x.term.length<=175 && Number.isFinite(x.at) &&
    Array.isArray(x.sources) && x.sources.length>0 && x.sources.length<=3 &&
    x.sources.every(s=>s && safeUrl(s.url) && typeof s.text==='string' && typeof s.title==='string');
  function recall(cache,term) {
    const meaningful=t=>words(t).filter(w=>!['work','works','meaning','please','information','about','explain','definition','overview','define'].includes(w));
    const q=meaningful(term);
    if(!q.length) return null;
    const found=cache.filter(item=>{
      const subject=meaningful(item.term);
      return subject.length>0&&subject.every(t=>q.includes(t))&&q.every(t=>subject.includes(t));
    });
    return found.length===1?found[0]:null;
  }
  function common(entry) {
    const counts=new Map(),exclude=words(entry.term);
    for(const s of entry.sources) {
      for(const w of words(s.text)) if(w.length>=5 && !exclude.includes(w) &&
        !['where','there','other','their','these','those','which','about','while','through','being','would','could','using','after','within','during'].includes(w))
        counts.set(w,(counts.get(w)||0)+1);
    }
    return [...counts].filter(x=>x[1]>=2).sort((a,b)=>b[1]-a[1]).slice(0,4).map(x=>x[0]);
  }
  return {key,privateQuery,search,valid,recall,common,readyIn:()=>Math.max(0,1100-(Date.now()-last))};
}

function pulseConvert(message) {
  const m=message.toLowerCase().match(/^(?:convert\s+|what is\s+)?(-?\d{1,12}(?:\.\d{1,8})?)\s*°?([a-z]+)\s+(?:to|in|into)\s+°?([a-z]+)[?.]?$/);
  if(!m) return null;
  const groups=[{mm:.001,cm:.01,m:1,km:1000,mi:1609.344,ft:.3048,in:.0254,yd:.9144},
    {g:1,kg:1000,mg:.001,oz:28.349523125,lb:453.59237},
    {s:1,min:60,h:3600,day:86400},{b:1,kb:1000,kib:1024,mb:1e6,mib:1048576,gb:1e9,gib:1073741824},
    {c:1,f:1,k:1}];
  const names={meters:'m',metres:'m',miles:'mi',kilometers:'km',kilometres:'km',inches:'in',feet:'ft',grams:'g',kilograms:'kg',pounds:'lb',lbs:'lb',hours:'h',days:'day',minutes:'min',seconds:'s',celsius:'c',fahrenheit:'f',kelvin:'k'};
  const a=names[m[2]]||m[2],b=names[m[3]]||m[3],x=Number(m[1]);
  const g=groups.find(t=>Object.hasOwn(t,a)&&Object.hasOwn(t,b));
  if(!g) return null;
  let y=x*g[a]/g[b];
  if(g.c) {
    const c=a==='c'?x:a==='f'?(x-32)*5/9:x-273.15;
    if(c< -273.15) return 'That temperature is below absolute zero.';
    y=b==='c'?c:b==='f'?c*9/5+32:c+273.15;
  }
  return x+' '+a+' ≈ '+Number(y.toPrecision(10))+' '+b;
}
