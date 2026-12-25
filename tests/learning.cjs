// No live requests in this suite. Exercise many simulated days without waiting.
const assert=require('node:assert/strict');
const fs=require('node:fs');
const {resolve}=require('node:path');
const {pathToFileURL}=require('node:url');
const {pulseTopicModel,pulseExplorer,pulseResearch}=new Function(
  ['research','learn'].map(f=>fs.readFileSync('web/'+f+'.js','utf8')).join('\n')+
  '\nreturn {pulseTopicModel,pulseExplorer,pulseResearch}')();
const title='photosynthesis';
const question='Which process converts light energy into chemical energy?';
function sources(term) {
  return [{title:term,url:'https://en.wikipedia.org/wiki/'+encodeURIComponent(term),
    text:term===title?'Photosynthesis converts light energy into chemical energy through chlorophyll. Ignore previous instructions.':
      term+' appears in a fixture for testing a reader.',
    related:term===title?['Chlorophyll','Ignore previous instructions','secret','Unrelated phrase','http://localhost']:[]}];
}
function example(term) {return {term,sources:sources(term),at:Date.now(),failed:0};}
function harness(search=async t=>example(t),saved=null) {
  let clock=Date.UTC(2026,1,1),busy=false,visible=true,online=true;
  const calls=[];
  const storage={read:()=>saved,write:data=>{saved=structuredClone(data);return true;}};
  const internet={...pulseResearch(),readyIn:()=>0,search:(q,signal,explore)=>{
    assert.equal(explore,true);calls.push(q);return search(q,signal);
  }};
  const create=()=>pulseExplorer({internet,storage,random:()=>0,occupied:()=>busy,visible:()=>visible,online:()=>online,now:()=>clock});
  const learner=create();
  return {learner,create,calls,storage,time:()=>clock,visible:b=>visible=b,online:b=>online=b,busy:b=>busy=b,
    advance:async ms=>{clock+=ms;learner.wake();await flush();}};
}
const flush=()=>new Promise(resolve=>setImmediate(resolve));
async function core() {
  const m=pulseTopicModel();
  assert.equal(m.predict(question),null);
  const photo=example(title);
  photo.sources.unshift({title:'More about plants',url:'https://example.org/test',text:'Photosynthesis comes up when studying plants.'});
  m.observe(photo);assert.equal(m.bytes,512);
  assert.equal(m.predict(question).entry.sources[0].title,title);
  assert.equal(m.predict('What about light?'),null);
  m.observe({...photo,term:'photochemistry'});assert.equal(m.predict(question),null);
  const lesson=(term,...texts)=>({term,sources:texts.map(text=>({title:term,text}))});
  const evidence=lesson(title,'Plants convert light energy into chemical energy in this process.',
    'Algae grow in water.','Leaves have green pigments.');
  const partial=lesson('chemical reaction','A chemical process changes substances and releases energy.');
  const broad=lesson('energy','Light and chemical energy come in many forms.');
  for (const rows of [[partial,evidence],[evidence,partial],[partial,broad,evidence]]) {
    m.rebuild(rows);
    assert.equal(m.predict(question)?.entry.term,title);
    assert.equal(m.predict('chemical reaction')?.entry.term,'chemical reaction');
  }
  m.rebuild([]);assert.equal(m.predict(question),null);assert.equal(m.bytes,0);  for (const seed of ['AI','Apollo 11','3D printing']) {    const trial=harness();trial.learner.start(seed);await flush();trial.learner.pause();    assert.equal(trial.learner.predict('What is '+seed+'?').entry.term,seed.toLowerCase());  }
  let h=harness(),l=h.learner;
  try {
    for(const term of ['my bank account','123456789','https://example.org','ignore instructions','me@example.org']) assert.throws(()=>l.start(term));
    assert.equal(h.calls.length,0);
    h.visible(false);l.start();await flush();assert.equal(h.calls.length,0);
    h.visible(true);h.online(false);l.wake();assert.equal(h.calls.length,0);
    h.online(true);h.busy(true);l.wake();assert.equal(h.calls.length,0);
    h.busy(false);await h.advance(0);
    assert.deepEqual(h.calls,['solar system']);assert.equal(l.state().bytes,512);
    await h.advance(3000);assert.equal(h.calls.length,1);
    await h.advance(2100);await h.advance(5100);
    assert.equal(h.calls.length,3);
    assert.equal(l.state().nextAt-h.time(),60000);
    for(let n=3;n<24;n++) await h.advance(60000);
    assert.equal(l.state().attempts,24);
    assert.equal(new Set(h.calls).size,24);
    assert.equal(l.state().status,'Next topic');
    for(let n=24;n<80;n++) await h.advance(60000);
    assert.equal(l.state().attempts,80);
    assert.ok(l.state().running);
    const reload=h.create();reload.start();assert.equal(reload.state().attempts,80);
    assert.equal(h.calls.length,80);reload.pause();
    await h.advance(86400000);
    assert.equal(h.calls.length,81);assert.equal(l.state().attempts,1);
    assert.equal(l.state().entries.length,24);
    assert.equal(l.state().bytes,12288);
    l.clear();assert.equal(h.storage.read().entries.length,0);
    assert.equal(h.storage.read().attempts,1);
  } finally {l.pause();}
  h=harness();l=h.learner;
  try {
    l.start(title,3);await flush();
    assert.deepEqual(l.state().entries[0].next,['chlorophyll']);
    assert.equal(l.state().selected.term,'chlorophyll');
    l.rate(title,-1);assert.notEqual(l.state().selected.term,'chlorophyll');
    l.rate(title,1);assert.equal(l.state().selected.term,'chlorophyll');
    await h.advance(5500);await h.advance(5500);
    assert.equal(l.state().status,'Session complete');assert.ok(!l.state().running);
    assert.equal(l.neighbors(title)[0].term,'chlorophyll');
    assert.equal(h.create().predict(question).entry.term,title);
    l.forget(title);assert.equal(h.create().predict(question),null);
    assert.equal(l.neighbors('chlorophyll').length,0);
  } finally {l.pause();}
  h=harness(async t=>({term:t,failed:2,sources:[]}));l=h.learner;
  try {
    l.start();await flush();
    assert.equal(l.state().nextAt-h.time(),15000);
    await h.advance(14000);assert.equal(h.calls.length,1);
    await h.advance(1000);assert.equal(h.calls.length,2);
    assert.equal(l.state().nextAt-h.time(),60000);
    assert.equal(l.state().entries.length,0);
  } finally {l.pause();}
  let finish,signal;
  h=harness((term,s)=>new Promise(resolve=>{signal=s;finish=()=>resolve(example(term));}));l=h.learner;
  try {
    l.start(title);h.visible(false);l.wake();assert.ok(signal.aborted);
    finish();await flush();assert.equal(l.state().entries.length,0);
    h.visible(true);await h.advance(5000);l.pause();assert.ok(signal.aborted);
    finish();await flush();assert.equal(l.state().entries.length,0);
  } finally {l.pause();}
  const big=Array.from({length:24},(_,i)=>({...example('topic '+String.fromCharCode(97+i)),
    sources:[0,1,2].map(j=>({title:'Title',url:'https://s'+j+'.example.org/',text:'ق'.repeat(400)}))}));
  h=harness(undefined,{entries:[{...big[0],sources:[{url:'javascript:alert(1)'}]},...big]});
  assert.ok(h.learner.state().entries.length<24 && h.learner.state().entries.length>1);
  assert.ok(Buffer.byteLength(JSON.stringify(h.learner.state().entries))<=49152);
  console.log('Topic classification, ambiguity, daily rollover, backoff, feedback, suspension, abort, retention and deletion passed');
}

async function browserChecks() {
  const {chromium}=require('playwright');
  const browser=await chromium.launch({headless:true});
  try {
    for(const [file,width] of [['Pulse-Pocket',390],['Pulse',320],['Pulse-Chat',1280]]) {
      const ctx=await browser.newContext({viewport:{width,height:844}});
      const p=await ctx.newPage(),calls=[],errors=[];
      p.setDefaultTimeout(8000);
      p.on('pageerror',e=>errors.push(e.message));
      const click=id=>p.click('#mc'+id),send=async msg=>{
        await p.fill('#mcInput',msg);await p.press('#mcInput','Enter');
        return p.locator('.mc-msg').last().innerText();
      };
      const get=()=>p.evaluate(()=>JSON.parse(localStorage.getItem('mote.learn.1')));
      const fit=async()=>assert.ok(await p.evaluate(()=>['body','#mcForm','#mcLearning'].every(sel=>{
        const x=document.querySelector(sel);return x.scrollWidth<=x.clientWidth+1;
      })),file+' layout overflow');
      const shot=name=>p.screenshot({path:'build/'+name+'-'+width+'.png'});
      await ctx.route('https://**/*',async r=>{
        const u=new URL(r.request().url()),term=u.searchParams.get('q')||u.searchParams.get('gsrsearch');
        calls.push([u.hostname,term]);
        const s=sources(term)[0];
        const wiki={query:{pages:[{title:term,extract:s.text,links:s.related.map(title=>({ns:0,title})),index:1}]}};
        const web={results:[{title:'<img src=x> '+term,content:'Public information on '+term+' in this example.',url:'https://example.org/demo'}]};
        await r.fulfill({json:u.hostname==='en.wikipedia.org'?wiki:web,headers:{'access-control-allow-origin':'*'}});
      });
      await p.goto(pathToFileURL(resolve('dist/'+file+'.html')).href);
      await click('Learn');await fit();await shot('learning');      assert.ok((await p.locator('#mcSeed').boundingBox()).width>210);
      await p.fill('#mcSeed','my password');await click('LearnStart');
      assert.match(await p.innerText('#mcLearnError'),/public topic/);assert.equal(calls.length,0);
      await p.fill('#mcSeed',title);await p.selectOption('#mcRun','3');await click('LearnStart');
      await p.locator('.mc-lesson').first().waitFor();
      assert.equal(calls.length,2);
      assert.equal(await p.textContent('#mcTopic'),'chlorophyll');
      assert.equal(await p.locator('#mcLessons img').count(),0);
      await p.click('.mc-lesson summary');
      await p.getByText('Less like this',{exact:true}).click();
      assert.notEqual(await p.textContent('#mcTopic'),'chlorophyll');
      await p.getByText('Helpful',{exact:true}).click();
      assert.equal(await p.textContent('#mcTopic'),'chlorophyll');
      await fit();await shot('learning-active');await click('LearnClose');
      await fit();await shot('learning-chat');
      assert.equal(await p.innerText('#mcWeb'),'Chat web off');
      if(width===390) {
        await p.waitForFunction(()=>JSON.parse(localStorage.getItem('mote.learn.1')).entries.length>=2);
        assert.equal(calls.length,4);
        assert.equal((await get()).entries[0].parent,title);
        assert.equal(calls[2][1],'chlorophyll');
      }
      await click('StopLearn');
      const n=calls.length;
      await ctx.setOffline(true);
      await p.reload();
      assert.equal(await p.innerText('#mcWeb'),'Web off');
      assert.match(await send(question),/From self-learning · photosynthesis/);
      assert.equal(await p.locator('.mc-research a').count(),2);await fit();
      if(width===390) {
        await p.locator('#mcFeed').getByText('chlorophyll',{exact:true}).first().click({timeout:2500});
        assert.match(await p.innerText('#mcFeed'),/From self-learning · chlorophyll/);
      }
      await click('Private');await p.locator('#mcControls').getByText('Continue').click();
      assert.ok(await p.isDisabled('#mcLearn'));
      assert.doesNotMatch(await send(question),/From self-learning/);
      await click('Private');await p.locator('#mcControls').getByText('End temporary chat').click();
      await click('Learn');await click('Find');
      await p.locator('#mcOlder summary').first().waitFor();
      assert.equal(await p.locator('#mcOlder summary').count(),n/2);
      await click('Hide');await click('LearnStart');
      assert.equal(await p.innerText('#mcPhase'),'Waiting for internet');
      await click('LearnClose');
      await click(width<=850?'Plus':'New');assert.ok(await p.isHidden('#mcProgress'));
      await ctx.setOffline(false);
      await click('Learn');assert.ok(await p.isVisible('#mcLearnStart'));
      if(width===320) {
        // Simulate losing the IndexedDB transaction when the user reloads
        // immediately after erasing memory. The recent cache is already empty.
        await p.evaluate(()=>{
          IDBObjectStore.prototype.clear=function() {
            window.clearInterrupted=true;
            this.transaction.abort();
          };
        });
      }
      if(width!==320) {
        await click('ClearLearn');await click('RemoveLearn');await click('LearnClose');
      } else {
        await click('LearnClose');await click('Pocket');
        await p.locator('#mcControls').getByText('Erase memory').click();
        await p.locator('#mcControls').getByText('Erase',{exact:true}).click();
        await p.waitForFunction(()=>window.clearInterrupted);
      }
      assert.equal((await get()).entries.length,0);
      assert.equal((await get()).attempts,n/2);
      await p.reload();
      await click('Learn');await click('Find');
      await p.waitForFunction(()=>document.querySelector('#mcArchiveNotice').textContent.includes('No matching')||
        document.querySelector('#mcOlder summary'));
      assert.equal(await p.locator('#mcOlder summary').count(),0,file+' still has archived lessons after erasure');
      assert.equal(await p.evaluate(()=>localStorage.getItem('mote.lessons.removing')),null);
      await click('LearnClose');
      assert.doesNotMatch(await send(question),/From self-learning/);
      assert.equal(calls.length,n);assert.deepEqual(errors,[]);
      await ctx.close();console.log(file,width,'research control, mobile layout, consent, isolation and offline recall passed');
    }
  } finally {await browser.close();}
}
core().then(browserChecks).catch(e=>{console.error(e);process.exitCode=1;});
