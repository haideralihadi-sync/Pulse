// The in-memory classifier is a cache. Keep accepted evidence and revisions on disk.
function pulseArchive(internet) {
  const model=pulseTopicModel(), mac=!!document.querySelector('meta[name="pulse-desktop"]') &&
    location.protocol==='http:' && location.hostname==='127.0.0.1';
  let token='',opened,localCount=0,ready=Promise.resolve();
  if(mac) {
    const incoming=location.hash.match(/^#pulse-([a-f0-9]{64})$/);
    if(incoming) {
      token=incoming[1];history.replaceState(null,'',location.pathname);
      try {sessionStorage.setItem('pulse.access',token);} catch {}
    } else try {token=sessionStorage.getItem('pulse.access')||'';} catch {}
  }
  async function desktop(action,terms='',offset=0) {
    if(!mac||!token) throw Error('Open the Mac launcher to connect.');
    const controller=new AbortController(),timer=setTimeout(()=>controller.abort(),7000);
    try {
      const r=await fetch('/library',{method:'POST',credentials:'omit',redirect:'error',cache:'no-store',
        referrerPolicy:'no-referrer',headers:{'Content-Type':'application/json','X-Pulse':token},
        body:JSON.stringify({action,terms,offset}),signal:controller.signal});
      if(!r.ok) throw Error('Mac archive unavailable');
      return await r.json();
    } finally {clearTimeout(timer);}
  }
  function open() {
    if(!opened) opened=new Promise((resolve,reject)=>{
      const request=indexedDB.open('mote.lessons',1);
      request.onupgradeneeded=()=>{
        const store=request.result.createObjectStore('history',{keyPath:['at','term']});
        store.createIndex('term','term');
        store.createIndex('tokens','tokens',{multiEntry:true});
      };
      request.onsuccess=()=>resolve(request.result);
      request.onerror=()=>reject(request.error);
      request.onblocked=()=>reject(Error('Archive blocked'));
    });
    return opened;
  }
  async function transaction(write,action) {
    const db=await open();
    return new Promise((resolve,reject)=>{
      const tx=db.transaction('history',write?'readwrite':'readonly');
      const store=tx.objectStore('history');
      tx.onabort=()=>reject(tx.error);
      tx.oncomplete=resolve;
      action(store);
    });
  }
  function indexed(row) {
    const text=row.sources.map(s=>s.title+' '+s.text).join(' ');
    return {...row,tokens:model.words(row.term+' '+text)};
  }
  async function count() {
    await transaction(false,s=>{s.count().onsuccess=e=>{localCount=e.target.result;};});
  }
  // The recent cache is cleared synchronously, but a navigation can abort the
  // IndexedDB commit. Keep the intent until commit and replay it before reads.
  const pendingKey='mote.lessons.removing';
  function pending() {
    try {
      const terms=JSON.parse(localStorage.getItem(pendingKey));
      if(Array.isArray(terms)&&terms.every(t=>t===null||typeof t==='string')) return terms;
    } catch { /* IndexedDB may still be available without localStorage. */ }
    return [];
  }
  async function erase(terms) {
    await transaction(true,s=>{
      if(terms.includes(null)) {s.clear();return;}
      for(const term of terms) {
        const request=s.index('term').openKeyCursor(IDBKeyRange.only(term));
        request.onsuccess=()=>{
          const cursor=request.result;
          if(cursor) {s.delete(cursor.primaryKey);cursor.continue();}
        };
      }
    });
    try {
      if(localStorage.getItem(pendingKey)===JSON.stringify(terms)) localStorage.removeItem(pendingKey);
    } catch { /* Replaying a completed deletion is safe. */ }
  }
  function restore(rows) {
    ready=(async()=>{
      const terms=pending();
      if(rows.length) await transaction(true,s=>{for(const row of rows) s.put(indexed(row));});
      if(terms.length) await erase(terms);
      await count();
    })();
    return ready;
  }
  async function save(row) {
    await ready;
    await transaction(true,s=>s.put(indexed(row)));
    await count();
  }
  async function merge(rows) {
    await ready;
    if(!rows.every(internet.valid)) throw Error('Invalid archive page');
    await transaction(true,s=>{for(const row of rows) s.put(indexed(clean(row,'browser')));});
    await count();
  }
  function remove(term) {
    const previous=pending();
    const terms=term&&!previous.includes(null)?[...new Set([...previous,term])]:[null];
    try {localStorage.setItem(pendingKey,JSON.stringify(terms));}
    catch { /* Still attempt the actual deletion if storage is full. */ }
    ready=ready.then(()=>erase(terms)).then(count);
    return ready;
  }
  function clean(row,origin) {
    const {term,at,sources,parent,next,rating}=row;
    return {term,at,sources,parent:typeof parent==='string'?parent:'',next:Array.isArray(next)?next:[],rating,origin};
  }
  async function read(origin,query='',offset=0) {
    if(origin==='mac') return (await desktop('read',query,offset)).filter(internet.valid).map(x=>clean(x,origin));
    await ready;
    const rows=[],words=model.words(query),exact=query.trim().toLowerCase();
    // A single index lookup handles one word. A chronological cursor can page
    // through multiword matches without materializing the archive.
    await transaction(false,store=>{
      const one=words.length===1;
      const source=one?store.index('tokens'):store;
      source.openCursor(one?IDBKeyRange.only(words[0]):null,'prev').onsuccess=e=>{
        const c=e.target.result;
        if(!c) return;
        const r=c.value;
        if(internet.valid(r)&&(!exact||r.term===exact||words.length&&words.every(w=>r.tokens.includes(w)))) {
          if(offset>0) offset--;else rows.push(clean(r,origin));
        }
        if(rows.length<12) c.continue();
      };
    });
    return rows;
  }
  async function candidates(text) {
    await ready;
    if(!localCount) return [];
    const matches=new Map();
    await transaction(false,store=>{
      const terms=model.words(text).slice(0,12);
      for(const word of terms) {
        let n=0;
        store.index('tokens').openCursor(IDBKeyRange.only(word),'prev').onsuccess=e=>{
          const c=e.target.result;
          if(!c) return;
          const row=c.value, id=JSON.stringify(c.primaryKey);
          if(internet.valid(row)) matches.set(id,row);
          if(++n<12) c.continue();
        };
      }
      store.index('term').openCursor(IDBKeyRange.only(text.toLowerCase()),'prev').onsuccess=e=>{
        const c=e.target.result;
        if(c&&internet.valid(c.value)) matches.set(JSON.stringify(c.primaryKey),c.value);
      };
    });
    const words=model.words(text);
    const score=r=>words.filter(w=>r.tokens.includes(w)).length+(r.term===text.toLowerCase()?20:0);
    return [...matches.values()].sort((a,b)=>score(b)-score(a)||b.at-a.at).slice(0,12).map(x=>clean(x,'browser'));
  }
  async function find(query) {
    const groups=await Promise.allSettled([candidates(query),...(mac?[read('mac',query)]:[])]);
    const seen=new Set(),rows=[];
    for(const group of groups) if(group.status==='fulfilled') for(const row of group.value) {
      if(!seen.has(row.term)) {seen.add(row.term);rows.push(row);}
    }
    const classifier=pulseTopicModel();
    classifier.rebuild(rows);
    const match=classifier.predict(query);
    if(!match && !rows.length && groups.some(g=>g.status==='rejected')) throw Error('Archive unavailable');
    return match;
  }
  return {mac,desktop,restore,save,merge,remove,find,read,get count(){return localCount;}};
}
