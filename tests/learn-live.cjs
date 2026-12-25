// Optional network check. Fetch one public science topic, then two autonomous choices.
const {chromium}=require('playwright');
const {resolve}=require('node:path');
const {pathToFileURL}=require('node:url');
const assert=require('node:assert/strict');
(async()=>{
  const browser=await chromium.launch({headless:true});
  try {
    const ctx=await browser.newContext({viewport:{width:390,height:844}});
    const p=await ctx.newPage(),errors=[],calls=[];
    p.on('pageerror',e=>{errors.push(e.message);console.error(e.message);});
    p.on('response',r=>{
      if(!r.url().startsWith('https:')) return;
      const u=new URL(r.url());
      calls.push([u.hostname,r.status(),u.searchParams.get('q')||u.searchParams.get('gsrsearch')]);
      console.log(...calls.at(-1));
    });
    p.on('requestfailed',r=>console.log(r.failure()?.errorText));
    await p.goto(pathToFileURL(resolve('dist/Pulse-Pocket.html')).href);
    await p.click('#mcLearn');
    await p.fill('#mcSeed','photosynthesis');await p.selectOption('#mcRun','3');
    await p.click('#mcLearnStart');
    try {
      await p.waitForFunction(()=>/Session complete|Retrying later/.test(document.querySelector('#mcPhase').textContent),null,{timeout:53000});
    } finally {
      console.log(await p.innerText('#mcLearning'));
      await p.screenshot({path:'build/learn-live.png'});
    }
    const {entries,attempts}=await p.evaluate(()=>JSON.parse(localStorage.getItem('mote.learn.1')));
    for(const entry of entries) console.log(entry.term,entry.parent,entry.next,entry.sources.map(s=>new URL(s.url).hostname));
    assert.equal(entries.length,3);
    assert.equal(attempts,3);
    assert.ok(entries.some(x=>x.parent==='photosynthesis'));
    assert.ok(calls.some(c=>c[1]===200));
    await ctx.setOffline(true);await p.reload();
    const q='Which process converts light energy into chemical energy?';
    await p.fill('#mcInput',q);await p.press('#mcInput','Enter');
    console.log((await p.innerText('#mcFeed')).slice(0,450));
    assert.match(await p.innerText('#mcFeed'),/From self-learning · photosynthesis/);
    assert.ok(await p.locator('.mc-research a').count());
    assert.deepEqual(errors,[]);
    console.log('Independent topic selection and offline recall of a differently worded question passed.');
  } finally {await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
