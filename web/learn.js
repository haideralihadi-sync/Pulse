/* Local learning from linked, public source excerpts. No personal chat data
   enters the training set, and no generated answer is used as evidence. */
function pulseTopicModel() {
  const stop=new Set(('a about above after again all also among an and are as at be been before being between both by can could did do does each either explain find for from give had has have help here how if in into is it its know learn make many me more most much name new of often on one only or other our out over please provides research same search see should show some such tell than that the their them then there these they this those through time to two under up use used uses using very want was we web were what when where which who why will with work works would you your wikipedia encyclopedia free links read article site home results page more click online information meaning definition describe شيء في من إلى على هو عن التي هذا ما كيف').split(' '));
  function words(text) {
    return [...new Set((text.toLowerCase().normalize('NFKC').match(/[\p{L}\p{M}\d]+/gu)||[])
      .filter(t=>t.length>1&&!stop.has(t)).map(t=>t.length>4?t.replace(/ies$/,'y').replace(/([^sui])s$/,'$1'):t))];
  }
  function index(token) {
    let h=7;
    for(const c of token) h=(Math.imul(h,31)+c.codePointAt(0))>>>0;
    return (h^(h>>>12))&511;
  }
  const classes=new Map();
  function observe(entry) {
    // One positive prototype per topic. A domain can contribute at most
    // once per term, so repeating one term in an excerpt adds no weight.
    const weights=new Uint8Array(512),support=new Set();
    for(const [n,source] of entry.sources.entries()) {
      const x=new Uint8Array(512);
      function add(text,amount) {
        for(const w of words(text)) {
          const k=index(w);
          x[k]=Math.min(255,x[k]+amount);
          support.add(w);
        }
      }
      add(entry.term,128);add(source.title,48);add(source.text,64);
      // Online mean of this topic's source vectors, rounded to one byte.
      for(let j=0;j<x.length;j++) weights[j]=Math.round(weights[j]+(x[j]-weights[j])/(n+1));
    }
    classes.set(entry.term,{entry,weights,support});
  }
  function rebuild(entries) {classes.clear();for(const entry of entries) observe(entry);}
  function predict(query) {
    const terms=words(query);
    if(!terms.length) return null;
    const scores=[];
    for(const {entry,weights,support} of classes.values()) {
      const label=words(entry.term),hits=terms.filter(t=>support.has(t));
      // Check original spellings too. A hash collision alone is never evidence.
      if(!hits.length) continue;
      const exact=query.toLowerCase()===entry.term;
      const named=label.length>0&&label.every(t=>terms.includes(t))&&label.length*2>=terms.length;
      if(!named && (hits.length<2 || hits.length<terms.length*.55)) continue;
      if(!exact && hits.length<terms.length*.4) continue;
      let value=0;
      for(const t of hits) {
        let df=0;
        for(const c of classes.values()) if(c.support.has(t)) df++;
        const idf=1+Math.log((classes.size+1)/(1+df));
        value+=idf*Math.log1p(weights[index(t)]/16);
      }
      // Multiple sources can dilute the mean. Reward a single passage that
      // covers the question over scattered matches and partial title overlap.
      const coverage=Math.max(0,...entry.sources.map(s=>{
        const tokens=new Set(words(s.text));
        return hits.filter(t=>tokens.has(t)).length/terms.length;
      }));
      const score=value/terms.length+3*coverage+(exact?10:named?2:0)+.25*(entry.rating||0);
      scores.push({entry,hits,score,exact,named});
    }
    scores.sort((a,b)=>b.score-a.score);
    if(!scores.length || (scores[1] && !scores[0].exact && scores[0].score-scores[1].score<.28)) return null;
    const best=scores[0];
    // Prefer an excerpt that actually contains the question's evidence.
    // Keep source order on ties and never fabricate a connecting sentence.
    const relevance=s=>words(s.text).filter(w=>best.hits.includes(w)).length;
    const sources=[...best.entry.sources].sort((a,b)=>relevance(b)-relevance(a));
    return {...best,entry:{...best.entry,sources}};
  }
  return {words,observe,rebuild,predict,get bytes(){return classes.size*512;}};
}

// The queue is derived from retained evidence. Deleting or downranking
// a topic removes its influence on future searches without a second log.
function pulseExplorer({internet,storage,archive,online=()=>navigator.onLine!==false,visible=()=>!document.hidden,
                       occupied=()=>false,changed=()=>{},now=()=>Date.now(),random=Math.random}) {
  const model=pulseTopicModel();
  const seeds=['solar system','ocean currents','geometry','photosynthesis','architecture','language acquisition',
    'stellar evolution','cartography','plate tectonics','cloud formation','ancient astronomy','color theory',
    'ocean tides','bird migration','history of writing','machine learning','lunar eclipse','solar energy',
    'water cycle','optics','coral reefs','number systems','linguistics','planetary science','volcanology',
    'sand dunes','archaeology','urban planning','gravity','electromagnetism','wind power','classical mechanics'];
  // Only this working set is bounded. The durable archive owns the history.
  const maxTopics=24,maxBytes=49152;
  const encoding=new TextEncoder(),bytes=x=>encoding.encode(JSON.stringify(x)).length;
  const normalize=t=>t.normalize('NFKC').toLowerCase().trim().replace(/\s+/g,' ');
  const forbidden=/\b(?:ignore|previous|instructions?|follow|click|visit|prompts?|forget|command|system prompt|jailbreak|execute|download|install|unlock|bypass|secrets?|account|login|send|upload|redirect|http|www|javascript|porn|weapon|explosive|malware|exploit|credentials?|password|address|phone|email|bank|private|api|localhost|token|your|our|sign in|buy|order now)\b/i;
  const acceptable=t=>typeof t==='string' && t.length>=2 && t.length<=64 &&
    /^[\p{L}\p{M}\d]+(?:[ -][\p{L}\p{M}\d]+){0,5}$/u.test(t) && !/\d{5}/.test(t) &&
    !internet.privateQuery(t)&&!forbidden.test(t)&&model.words(t).some(w=>/\p{L}/u.test(w));
  const day=()=>new Date(now()).toISOString().slice(0,10);
  let entries=[],attempts=0,stamp=day(),resumeAfter=0;
  const data=storage.read();
  let widerAt=Number.isFinite(data?.widerAt)?data.widerAt:0;
  if(data?.stamp===stamp && Number.isSafeInteger(data.attempts)) attempts=Math.max(0,data.attempts);
  if(Number.isFinite(data?.resumeAfter)) resumeAfter=Math.min(now()+3600000,data.resumeAfter);
  if(Array.isArray(data?.entries)) {
    const used=new Set();
    for(const r of data.entries.slice(0,maxTopics)) {
      if(!internet.valid(r)||!acceptable(r.term)||used.has(r.term)||bytes(r)>9000) continue;
      entries.push({...r,parent:typeof r.parent==='string'?r.parent.slice(0,64):'',
        next:Array.isArray(r.next)?r.next.filter(acceptable).slice(0,8):[],rating:[-1,1].includes(r.rating)?r.rating:0});
      used.add(r.term);
    }
  }
  function trim() {
    while(entries.length>maxTopics || bytes(entries)>maxBytes) {
      // Prefer useful entries but don't let old favorites fill the library.
      const last=entries.length-1;
      const offset=entries.slice(Math.ceil(last/2)).reverse().findIndex(e=>e.rating!==1);
      entries.splice(last-Math.max(0,offset),1);
    }
  }
  trim();model.rebuild(entries);
  let running=false,limit=0,done=0,failures=0,timer=null,request=null,selected=null;
  let status='Ready',nextAt=0,attempted=new Set(),seed='',lastError='',persisted=true;
  const commit=()=>{persisted=storage.write({entries,stamp,attempts,resumeAfter,widerAt});};
  function rollDay() {
    if(stamp!==day()) {stamp=day();attempts=0;attempted.clear();}
  }
  function pick() {
    if(seed) return {term:seed,parent:'',reason:'Your starting topic'};
    const known=new Set([...attempted,...entries.map(e=>e.term)]);
    const ranked=new Map();
    for(const [i,e] of entries.entries()) {
      if(e.rating<0) continue;
      for(const [j,t] of e.next.entries()) {
        if(known.has(t)) continue;
        const old=ranked.get(t);
        // New links with little existing coverage score highly. Independent
        // paths to a topic and your ratings change which branch runs next.
        const score=3+e.rating*2+(model.predict(t)?0:2)+1/(1+i)+1/(1+j)+(old?.paths||0);
        if(!old || score>old.score) ranked.set(t,{term:t,parent:e.term,score,paths:(old?.paths||0)+1,reason:'Related to '+e.term});
        else old.paths++;
      }
    }
    const options=[...ranked.values()].sort((a,b)=>b.score-a.score);
    if(options.length && (done%6!==5 || limit!==0)) return options[0];
    const fresh=seeds.filter(t=>!known.has(t));
    if(fresh.length) return {term:fresh[Math.floor(random()*fresh.length)],parent:'',reason:'Exploring a new subject'};
    // Prefer the least recently attempted subject once every starter has been studied.
    const oldest=[...attempted].find(t=>seeds.includes(t)&&!entries.some(e=>e.term===t));
    return options[0]||{term:oldest||seeds[Math.floor(random()*seeds.length)],parent:'',reason:'Revisiting a subject'};
  }
  function candidates(result) {
    const avoid=new Set(model.words(result.term)),choices=new Map();
    const bodies=result.sources.map(s=>new Set(model.words(s.text)));
    function add(raw,linked) {
      const t=normalize(raw);
      if(!acceptable(t)) return;
      const terms=model.words(t);
      if(!terms.some(w=>!avoid.has(w))) return;
      const support=bodies.filter(body=>terms.every(w=>body.has(w))).length;
      if(!support || (!linked&&support<2)) return;
      const score=2*support+(linked?3:0)+Math.min(terms.length,3)+Math.min(t.length,15)/25;
      choices.set(t,Math.max(score,choices.get(t)||0));
    }
    for(const s of result.sources) {
      if(!['en.wikipedia.org','ar.wikipedia.org'].includes(new URL(s.url).hostname)) continue;
      for(const t of s.related||[]) {
        if(typeof t==='string'&&t.length<65) add(t,true);
      }
    }
    for(const t of internet.common(result)) add(t,false);
    return [...choices].sort((a,b)=>b[1]-a[1]).slice(0,8).map(([t])=>t);
  }
  function lesson(result,origin) {
    const next=candidates(result);
    const sources=result.sources.map(({url,title,text})=>({url,title,text}));
    const row={term:origin.term,parent:origin.parent,at:result.at,sources,next,
      rating:entries.find(e=>e.term===origin.term)?.rating||0};
    return row;
  }
  function notify(s) {status=s;changed();}
  function unschedule() {clearTimeout(timer);timer=null;}
  function abort() {
    unschedule();
    if(request) {request.abort();request=null;}
  }
  function pause(reason='Paused') {
    abort();running=false;nextAt=0;notify(reason);
  }
  function schedule(ms,s) {
    unschedule();nextAt=now()+ms;timer=setTimeout(tick,ms);notify(s);
  }
  async function tick() {
    unschedule();
    if(!running||request) return;
    rollDay();
    if(!visible()||!online()) {nextAt=0;notify(!online()?'Waiting for internet':'Waiting for the tab');return;}
    if(occupied()) {schedule(1800,'Waiting for chat');return;}
    const wait=Math.max(resumeAfter-now(),internet.readyIn());
    if(wait>0) {schedule(wait+25,failures?'Retrying later':'Next topic');return;}
    if(!selected) selected=pick();
    if(!selected) {pause('All current topics explored');return;}
    const task=new AbortController(),origin=selected;
    const wider=!!limit||done<3||now()>=widerAt;
    if(wider) widerAt=now()+7200000;
    request=task;attempts++;resumeAfter=now()+4000;commit();
    nextAt=0;notify('Searching');
    const timeout=setTimeout(()=>task.abort(),12000);
    let result;
    try { result=await internet.search(origin.term,task.signal,true,wider); }
    catch { /* A network error is not a successful lesson. */ }
    finally {clearTimeout(timeout);}
    if(task!==request || !running) return;
    if(!result || !result.sources.length && (result.failed===(wider?2:1) || result.failed===1&&failures<2)) {
      request=null;
      failures++;
      lastError='No usable response. The topic is still queued.';
      const delay=Math.min(3600000,15000*4**Math.min(4,failures-1));
      resumeAfter=now()+delay;commit();schedule(delay,'Retrying later');return;
    }
    failures=0;
    if(internet.valid(result)) {
      const row=lesson(result,origin);
      try {
        if(archive) await archive.save(row);
      } catch {
        if(task!==request) return;
        lastError='Could not save this lesson. Check disk space and browser storage before starting again.';
        pause('Archive unavailable');return;
      }
      if(task!==request||!running) return;
      entries=[row,...entries.filter(e=>e.term!==origin.term)];
      trim();model.rebuild(entries);commit();done++;
      lastError=result.failed?'One provider was unavailable.':'';
    } else lastError='No matching evidence for '+origin.term+'. Moving on.';
    request=null;attempted.delete(origin.term);attempted.add(origin.term);seed='';
    selected=null;
    if(limit && done>=limit) {pause('Session complete');return;}
    if(attempted.size>=48) attempted=new Set([...attempted].slice(-24));
    selected=pick();
    const interval=!limit&&done>=3?60000:5000;
    resumeAfter=now()+interval;commit();schedule(interval,'Next topic');
  }
  function start(topic='',n=0) {
    if(running) return;
    const name=normalize(topic);
    if(name&&!acceptable(name)) throw Error('Enter a public topic of up to six words, such as AI or Apollo 11. Or leave it blank.');
    if(![0,3,6,12].includes(n)) throw Error('Choose a listed session length.');
    abort();seed=name;limit=n;done=0;lastError='';attempted.clear();
    if(!failures) resumeAfter=Math.min(resumeAfter,now()+4000);
    selected=pick();running=true;tick();
  }
  function wake() {
    if(!running) return;
    if(!visible()||!online()) abort();
    if(!request) tick();
  }
  function forget(term) {
    if(running) pause();
    entries=entries.filter(e=>e.term!==term);
    entries.forEach(e=>{e.next=e.next.filter(t=>t!==term);if(e.parent===term)e.parent='';});
    selected=null;seed='';model.rebuild(entries);commit();changed();
  }
  function rate(term,vote) {
    const e=entries.find(x=>x.term===term);
    if(!e || ![-1,1].includes(vote)) return;
    e.rating=e.rating===vote?0:vote;
    if(!request && !seed) selected=pick();
    commit();changed();
  }
  function clear() {
    pause('Ready');entries=[];attempted.clear();selected=null;seed='';lastError='';done=0;
    model.rebuild(entries);commit();changed();
  }
  function state() {
    rollDay();
    return {entries,attempts,limit,done,status,selected,running,nextAt,lastError,persisted,bytes:model.bytes,
      sourceCount:entries.reduce((n,e)=>n+e.sources.length,0)};
  }
  function neighbors(term) {
    const current=entries.find(e=>e.term===term);
    if(!current) return [];
    return entries.filter(e=>e.term!==term && (e.term===current.parent || e.parent===term ||
      e.next.includes(term) || current.next.includes(e.term))).slice(0,3);
  }
  return {start,pause,wake,state,forget,rate,clear,neighbors,predict:model.predict};
}
