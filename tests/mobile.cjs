const assert=require('node:assert/strict');
const {chromium}=require('playwright');
const {randomBytes}=require('node:crypto');
(async()=>{
  const {serve,database}=await import('../cloud/server.mjs');
  const db=database(':memory:'),password=randomBytes(24).toString('hex');
  const server=serve(db,password);
  await new Promise(resolve=>server.listen(0,'127.0.0.1',resolve));
  const url='http://127.0.0.1:'+server.address().port+'/';
  const browser=await chromium.launch();
  try {
    const put=i=>{
      const term=i?'subject '+i:'photosynthesis';
      const text=i?'A sample topic from a classroom.':'Plants convert light energy into chemical energy during photosynthesis.';
      const data={term,at:1000+i,next:[],parent:'',sources:[{title:term,url:'https://example.org/source',text}]};
      db.prepare('INSERT INTO lessons(subject,collected,payload) VALUES(?,?,?)').bind(term,data.at,JSON.stringify(data)).run();
    };
    for(let i=0;i<57;i++) put(i);
    assert.equal((await fetch(url+'api/feed')).status,401);
    const ctx=await browser.newContext({viewport:{width:390,height:844},httpCredentials:{username:'pulse',password}});
    const page=await ctx.newPage();
    page.setDefaultTimeout(12000);
    const external=[],errors=[];
    page.on('request',r=>{if(r.url().startsWith('https://')) external.push(r.url());});
    page.on('pageerror',e=>errors.push(e.message));
    await page.goto(url);
    const wait=async n=>page.waitForFunction(v=>document.getElementById('mcSyncStatus')?.textContent.includes(v+' lessons'),n);
    await wait(57);
    await page.waitForFunction(()=>document.getElementById('mcSyncReady').textContent.startsWith('App saved'));
    put(57);await page.click('#mcLearn');await page.click('#mcSyncNow');await wait(58);
    await page.screenshot({path:'build/pulse-sync.png'});
    await ctx.setOffline(true);await page.close();
    const phone=await ctx.newPage();
    await phone.goto(url);
    await phone.fill('#mcInput','What is photosynthesis?');await phone.press('#mcInput','Enter');
    await phone.locator('.mc-research a').first().waitFor({timeout:5500});
    assert.match(await phone.innerText('#mcFeed'),/chemical energy/);
    await phone.screenshot({path:'build/pulse-offline.png'});
    assert.deepEqual(errors,[]);assert.deepEqual(external,[]);
    console.log('Authenticated 58-lesson sync, paging, offline relaunch and chat passed');
  } finally {await browser.close();server.close();db.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
