// Optional integration test for an installed Mac agent. All browser requests stay on loopback.
const {chromium}=require('playwright');
const {homedir}=require('node:os');
const {join}=require('node:path');
const {pathToFileURL}=require('node:url');
const assert=require('node:assert/strict');
(async()=>{
  const browser=await chromium.launch({headless:true});
  try {
    const ctx=await browser.newContext({viewport:{width:390,height:844}});
    for(const [shortcut,route] of [['Open Pulse.html','/'],['Pulse Mini.html','/mini'],['Pulse Pocket.html','/pocket']]) {
    const p=await ctx.newPage(),errors=[],external=[];
    p.setDefaultTimeout(12000);
    p.on('pageerror',e=>errors.push(e.message));
    await ctx.route('https://**/*',r=>{external.push(new URL(r.request().url()).hostname);return r.abort();});
    const file=join(homedir(),'Library/Application Support/Pulse',shortcut);
    await p.goto(pathToFileURL(file).href,{waitUntil:'commit'});
    await p.waitForSelector('meta[name=pulse-desktop]',{state:'attached'});
    await p.click('#mcLearn');
    await p.waitForSelector('#mcMacToggle:visible');
    assert.equal(new URL(p.url()).hash,'');assert.equal(new URL(p.url()).pathname,route);
    console.log('Reader',await p.innerText('#mcMacCount'),await p.innerText('#mcArchiveCount'));
    await p.screenshot({path:'build/mac-reader.png'});
    await p.fill('#mcFilter','photosynthesis');await p.click('#mcFind');
    await p.locator('#mcOlder .mc-lesson summary').first().click();
    assert.ok(await p.locator('#mcOlder a').count());
    await p.click('#mcLearnClose');
    await p.reload();
    await p.fill('#mcInput','Which process converts light energy into chemical energy?');
    await p.press('#mcInput','Enter');
    await p.locator('#mcFeed .mc-research a').first().waitFor();
    assert.match(await p.innerText('#mcFeed'),/Mac archive · photosynthesis/);
    await p.screenshot({path:'build/mac-recall.png'});
    const base=new URL(p.url()).origin;
    const denied=await ctx.request.post(base+'/library',{headers:{'Origin':base,'X-Pulse':'invalid'},data:{action:'status'}});
    assert.equal(denied.status(),403);
    assert.equal((await ctx.request.get(base+'/library')).status(),404);
    assert.equal((await ctx.request.get(base+'/library.sqlite3')).status(),404);
    assert.deepEqual(external,[]);assert.deepEqual(errors,[]);
    await p.close();
    console.log(shortcut,'Mac archive answered a reworded question without public web requests. Unauthorized requests rejected.');
    }
  } finally {await browser.close();}
})().catch(e=>{console.error(e.message.replace(/#pulse-[a-f0-9]+/g,'#redacted'));process.exitCode=1;});
