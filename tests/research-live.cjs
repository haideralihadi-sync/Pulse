// Optional live test. Only the generic term photosynthesis leaves the browser.
const {chromium}=require('playwright');
const {resolve}=require('node:path');
const {pathToFileURL}=require('node:url');
const assert=require('node:assert/strict');
(async()=>{
  const browser=await chromium.launch({headless:true});
  try {
    const context=await browser.newContext({viewport:{width:1280,height:920}});
    const page=await context.newPage();
    page.on('pageerror',console.error);
    page.on('response',r=>{if(r.url().startsWith('https:'))console.log(new URL(r.url()).hostname,r.status());});
    page.on('requestfailed',r=>console.log(r.failure()?.errorText));
    await page.goto(pathToFileURL(resolve('dist/Pulse-Pocket.html')).href);
    await page.click('#mcWeb');
    await page.getByText('Enable for chat',{exact:true}).click();
    await page.fill('#mcInput','What is photosynthesis?');
    await page.press('#mcInput','Enter');
    await page.waitForFunction(()=>document.querySelectorAll('.mc-research a').length||/couldn.t reach|unavailable|timed out|no reliable/.test(document.getElementById('mcFeed').innerText),null,{timeout:13000});
    const n=await page.locator('.mc-research a').count();
    console.log('Live search links',n);
    await page.screenshot({path:'build/online-test.png'});
    assert.ok(n>0);
    await context.setOffline(true);
    await page.reload();
    await page.fill('#mcInput','What is photosynthesis?');
    await page.press('#mcInput','Enter');
    assert.match(await page.innerText('#mcFeed'),/Saved web research/);
    console.log('Live results reused offline');
  } finally {await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
