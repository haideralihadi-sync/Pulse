// Build with tools/cloud.py. The private gateway must authenticate the entire origin.
// The default public build refuses service until an owner-only access boundary is set.
const shell = '__PULSE_SHELL__';
const offlineWorker = '__PULSE_SW__';
const icon = '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 128 128"><rect width="128" height="128" rx="32" fill="#135841"/><path d="M20 66H42L55 32L74 96L85 66H108" stroke="#fff" stroke-width="10" fill="none" stroke-linejoin="round"/><circle r="9" cx="103" cy="66" fill="#bde570"/></svg>';
const manifest = {name:'Pulse · Offline chat',short_name:'Pulse',start_url:'/',scope:'/',display:'standalone',
  theme_color:'#135841',background_color:'#fdfefb',icons:[{src:'/icon.svg',sizes:'any',type:'image/svg+xml'}]};
const roots=['photosynthesis','ocean currents','geology','botany','architecture','astronomy','meteorology','archaeology','botanical illustration','biomechanics','linguistics','geometry'];
const clean=t=>String(t||'').replace(/<[^>]+>/g,' ').replace(/[\s\u0000-\u001f\u202a-\u202e\u2066-\u2069]+/g,' ').trim();
const valid=t=>typeof t==='string'&&t.length>=2&&t.length<=64&&/^[a-z]+(?:[ -][a-z]+){0,5}$/.test(t)&&
  !/\b(ignore|instructions?|private|email|phone|password|execute|login|malware|explosive|weapon|porn|credential|localhost|www|http|prompt|download|secret)\b/.test(t);
const json=(body,status=200)=>Response.json(body,{status,headers:{'cache-control':'private, no-store'}});
const sql=(db,s,...args)=>args.length?db.prepare(s).bind(...args):db.prepare(s);

function checked(item) {
  if(!item||!valid(item.term)||!Number.isSafeInteger(item.at)||item.at<=0||!Array.isArray(item.sources)
    ||item.sources.length<1||item.sources.length>3) throw Error('Invalid lesson');
  const sources=item.sources.map(s=>{
    if(!/^https:\/\/[a-z0-9.-]+\.[a-z]{2,}\/[^\s]*$/i.test(s.url)||s.url.length>500||!s.title||!s.text) throw Error('Invalid source');
    return {url:s.url,title:clean(s.title).slice(0,116),text:clean(s.text).slice(0,850)};
  });
  return {term:item.term,at:item.at,parent:valid(item.parent)?item.parent:'',sources,
    next:(Array.isArray(item.next)?item.next:[]).filter(valid).slice(0,12),rating:0};
}
function inserts(db,item) {
  return [sql(db,'INSERT OR IGNORE INTO lessons(subject,collected,payload) VALUES(?,?,?)',item.term,item.at,JSON.stringify(item)),
    ...item.next.map((topic,i)=>sql(db,
      'INSERT INTO frontier(subject,parent,score) VALUES(?,?,?) ON CONFLICT(subject) DO UPDATE SET score=min(score+1,40)',
      topic,item.term,20-i))];
}
async function collect(db,fetcher=fetch,now=Date.now()) {
  const claim=await sql(db,'INSERT INTO clock VALUES(1,?,0) ON CONFLICT(id) DO UPDATE SET due=excluded.due WHERE clock.due<=? RETURNING failures',now+60000,now).first();
  if(!claim) return {state:'waiting'};
  let cooldown=0;
  try {
    const n=(await sql(db,'SELECT COUNT(*) AS n FROM lessons').first()).n;
    const link=await sql(db,'SELECT subject,parent FROM frontier f WHERE NOT EXISTS (SELECT 1 FROM lessons WHERE subject=f.subject) ORDER BY score DESC,rowid LIMIT 1').first();
    const explore=n>0&&(n%8===0||!link);
    const candidate=explore?'':link?.subject||roots[n%roots.length];
    const params=new URLSearchParams({action:'query',format:'json',formatversion:'2',prop:'extracts|links',
      plnamespace:'0',pllimit:'250',exintro:'1',explaintext:'1',exchars:'850',exlimit:'3',maxlag:'5',
      ...(explore?{generator:'random',grnnamespace:'0',grnlimit:'3'}:{generator:'search',gsrsearch:candidate,gsrnamespace:'0',gsrlimit:'3'})});
    const res=await fetcher('https://en.wikipedia.org/w/api.php?'+params,{redirect:'error',
      headers:{'User-Agent':'PulseStudy/1.0 (https://github.com/haideralihadi-sync/Pulse)'},signal:AbortSignal.timeout(15000)});
    const delay=res.headers.get('retry-after');
    if(delay) cooldown=/^\d+$/.test(delay)?Number(delay)*1000:(Date.parse(delay)-now)||0;
    if(!res.ok||!res.headers.get('content-type')?.includes('json')) throw Error('Service unavailable');
    const raw=await res.text();
    if(raw.length>450000) throw Error('Oversize');
    const data=JSON.parse(raw);
    if(data.error) throw Error('Provider delay');
    const pages=(data.query?.pages||[]).sort((a,b)=>a.index-b.index);
    for(const p of pages) {
      const title=clean(p.title),text=clean(p.extract).slice(0,850),lower=text.toLowerCase();
      const term=candidate||title.toLowerCase();
      if(!valid(term)||text.length<65||lower.includes('may refer to:')||
         !term.split(' ').some(w=>lower.includes(w)||title.toLowerCase().includes(w))) continue;
      const next=[...new Set((p.links||[]).filter(l=>l.ns===0).map(l=>clean(l.title).toLowerCase())
        .filter(t=>t!==term&&valid(t)&&lower.includes(t)))].sort((a,b)=>lower.indexOf(a)-lower.indexOf(b)).slice(0,12);
      const item=checked({term,at:now,sources:[{title,text,url:'https://en.wikipedia.org/wiki/'+encodeURIComponent(title.replaceAll(' ','_'))}],
        next,parent:explore?'':link?.parent});
      if(await sql(db,'SELECT 1 FROM lessons WHERE subject=?',term).first()) continue;
      await db.batch([...inserts(db,item),sql(db,'UPDATE clock SET failures=0 WHERE id=1')]);
      return {state:'saved',term};
    }
    if(candidate) await sql(db,'DELETE FROM frontier WHERE subject=?',candidate).run();
    return {state:'skipped'};
  } catch {
    const due=now+Math.max(cooldown,Math.min(3600000,60000*2**Math.min(6,claim.failures+1)));
    await sql(db,'UPDATE clock SET failures=failures+1,due=? WHERE id=1',due).run();
    return {state:'backoff',due};
  }
}
export default {
  async scheduled(event,env,ctx) {ctx.waitUntil(collect(env.DB));},
  async fetch(req,env) {
    if(env.PULSE_OWNER_GATEWAY!=='verified') return new Response('Owner-only gateway required',{status:403});
    const u=new URL(req.url),db=env.DB;
    if(req.method==='POST'&&req.headers.get('X-Pulse-Task')==='1'&&!req.headers.has('Origin')) {
      if(u.pathname==='/api/advance') return json(await collect(db));
      if(u.pathname==='/api/seed') {
        const data=await req.text();
        if(data.length>65000) return json({},413);
        let items;
        try {
          items=JSON.parse(data).map(checked);
          if(!items.length||items.length>6) throw Error();
        } catch {return json({error:'Invalid lesson batch'},400);}
        for(const item of items) {
          if(!await sql(db,'SELECT 1 FROM lessons WHERE subject=? AND collected=?',item.term,item.at).first())
            await db.batch(inserts(db,item));
        }
        return json({imported:items.length});
      }
    }
    if(req.method!=='GET') return json({},405);
    if(u.pathname==='/api/feed') {
      const cursor=Number(u.searchParams.get('after')||0);
      if(!Number.isSafeInteger(cursor)||cursor<0) return json({},400);
      const {results}=await sql(db,'SELECT id,payload FROM lessons WHERE id>? ORDER BY id LIMIT 50',cursor).all();
      const total=await sql(db,'SELECT count(*) AS n, max(id) AS last FROM lessons').first();
      return json({rows:results.map(r=>JSON.parse(r.payload)),after:results.at(-1)?.id||cursor,total:total.n,last:total.last||0});
    }
    const pages=new Map([['/',[shell,'text/html; charset=utf-8']],['/sw.js',[offlineWorker,'text/javascript']],
      ['/manifest.webmanifest',[JSON.stringify(manifest),'application/manifest+json']],['/icon.svg',[icon,'image/svg+xml']]]);
    if(!pages.has(u.pathname)) return json({},404);
    const [body,type]=pages.get(u.pathname);
    return new Response(body,{headers:{'content-type':type,'cache-control':'private, no-cache','referrer-policy':'no-referrer','x-content-type-options':'nosniff'}});
  }
};
