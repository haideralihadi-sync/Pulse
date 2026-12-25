// Simulate more than a full day of accepted evidence in a real, offline browser.
const {chromium}=require('playwright');
const {resolve}=require('node:path');
const {pathToFileURL}=require('node:url');
const assert=require('node:assert/strict');
(async()=>{
  const browser=await chromium.launch({headless:true});
  try {
    const ctx=await browser.newContext({offline:true,viewport:{width:390,height:844}});
    const p=await ctx.newPage(),requests=[],errors=[];
    p.setDefaultTimeout(7000);
    p.on('pageerror',e=>errors.push(e.message));
    p.on('request',r=>{if(/^https?:/.test(r.url())) requests.push(r.url());});
    await p.goto(pathToFileURL(resolve('dist/Pulse-Chat.html')).href);
    const results=await p.evaluate(async()=>{
      const network=pulseResearch();
      const archive=pulseArchive(network);
      await archive.restore([]);
      let clock=Date.UTC(2026,1,1),saved,resolveStep,first;
      const fake={...network,readyIn:()=>0,search:async term=>{
        const title=term;
        const text=first?'Other subjects discuss the passing of the seasons and the phases of the moon.':
          'Photosynthesis converts light energy into chemical energy in plants.';
        const item={term,at:clock,failed:0,sources:[{url:'https://example.org/data',title,text}]};
        if(!first) first=item;
        return item;
      }};
      const l=pulseExplorer({internet:fake,archive,storage:{read:()=>null,write:x=>{saved=x;return true;}},
         now:()=>clock,online:()=>true,visible:()=>true,random:()=>0,changed:()=>{
           if(l.state().status==='Next topic'||!l.state().running) resolveStep();
         }});
      for(let i=0;i<155;i++) {
        await new Promise(done=>{resolveStep=done;if(i) l.wake();else l.start('photosynthesis');});
        if(!l.state().running) throw Error(l.state().lastError);
        clock+=600100;
      }
      l.pause();
      localStorage.setItem('mote.learn.1',JSON.stringify(saved));
      const count=archive.count;
      const hasOld=(await archive.read('browser','',144)).some(x=>x.sources[0].text.includes('chemical energy'));
      const early=await archive.find('Which process converts light energy into chemical energy?');
      const after=await archive.read('browser','photosynthesis');
      return {count,hasOld,term:early?.entry.term,revisions:after.length,cache:l.state().entries.length};
    });
    assert.equal(results.count,155);assert.ok(results.hasOld);assert.equal(results.term,'photosynthesis');
    assert.ok(results.revisions>=2);assert.equal(results.cache,24);
    await p.reload();
    await p.fill('#mcInput','Which process converts light energy into chemical energy?');
    await p.press('#mcInput','Enter');
    await p.locator('.mc-research a').first().waitFor();
    assert.match(await p.innerText('#mcFeed'),/chemical energy in plants/);
    await p.click('#mcLearn');await p.click('#mcFind');
    await p.waitForFunction(()=>document.querySelectorAll('#mcOlder summary').length===12);
    await p.click('#mcNext');
    await p.waitForFunction(()=>document.getElementById('mcArchiveNotice').textContent.includes('13–24'));
    await p.fill('#mcFilter','photosynthesis');await p.click('#mcFind');
    await p.locator('#mcOlder summary').first().click();
    await p.locator('#mcOlder button').getByText('Forget topic').first().click();
    await p.waitForFunction(()=>!document.querySelector('#mcArchiveCount').textContent.startsWith('155 '));
    await p.reload();await p.click('#mcLearn');
    await p.fill('#mcFilter','photosynthesis');await p.click('#mcFind');
    await p.waitForFunction(()=>document.getElementById('mcArchiveNotice').textContent.includes('No matching'));
    // An interrupted topic deletion must remove every revision and preserve
    // unrelated lessons when the archive opens again.
    const recovery=await p.evaluate(async()=>{
      const archive=pulseArchive(pulseResearch());
      await archive.restore([]);
      const before=archive.count;
      const [row]=await archive.read('browser');
      for(const at of [1,2]) await archive.save({...row,at,term:'testsubject'});
      const original=IDBIndex.prototype.openKeyCursor;
      let interrupted=false;
      try {
        IDBIndex.prototype.openKeyCursor=function(...args) {
          const request=original.apply(this,args);
          this.objectStore.transaction.abort();
          return request;
        };
        await archive.remove('testsubject');
      } catch {interrupted=true;}
      finally {IDBIndex.prototype.openKeyCursor=original;}
      const reopened=pulseArchive(pulseResearch());
      await reopened.restore([]);
      return {interrupted,before,after:reopened.count,left:(await reopened.read('browser','testsubject')).length};
    });
    assert.ok(recovery.interrupted&&recovery.before>0);
    assert.equal(recovery.after,recovery.before);
    assert.equal(recovery.left,0);
    assert.deepEqual(errors,[]);assert.deepEqual(requests,[]);
    console.log('155 lessons retained, including earlier versions, with 24 recent in memory. Offline chat, paging, and explicit deletion passed.');
  } finally {await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
