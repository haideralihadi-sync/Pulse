/* Optional end-to-end smoke test. Requires Playwright with Chromium. */
const {chromium} = require('playwright');
const assert = require('node:assert/strict');
const {execFileSync} = require('node:child_process');
const {pathToFileURL} = require('node:url');
const {resolve} = require('node:path');
const fs = require('node:fs');

async function run() {
  const browser = await chromium.launch({headless:true});
  try {
    for (const width of [1280,390,320,850]) {
      const context = await browser.newContext({viewport:{width,height:900},offline:true});
      const page = await context.newPage();
      const errors = [];
      page.on('pageerror',e=>errors.push(String(e)));
      page.on('console',m=>{if(m.type()==='error') errors.push(m.text());});
      await page.goto(pathToFileURL(resolve('dist/Pulse.html')).href);
      const openStudio = async()=>{
        if (await page.locator('#mcStudio').isVisible()) await page.locator('#mcStudio').click();
        else {
          await page.locator('#mcPocket').click();
          await page.getByRole('button',{name:'Learning studio'}).click();
        }
      };
      await openStudio();
      await page.screenshot({path:'build/studio-'+width+'.png',fullPage:true});
      console.log('Opened',width,await page.locator('#notice').textContent(),errors);
      assert.equal(await page.locator('#kib').textContent(),'7.98');
      const checkWidth = async()=>assert.equal(await page.evaluate(()=>document.body.scrollWidth<=innerWidth),true);
      const answer = async()=>page.locator('#answer').innerText();
      const button = async selector=>page.locator(selector).click({timeout:2500});
      await checkWidth();
      await button('#demo');
      assert.match(await answer(),/blue bowl/);
      await checkWidth();
      await page.fill('#lesson','Where are my keys?');
      await page.fill('#reply','In the basket');
      await button('#train button');
      await button('#test button');
      assert.match(await answer(),/basket/);
      await page.reload();
      await openStudio();
      assert.equal(await page.locator('#examples').innerText(),'3');
      await button('[data-mode="1"]');
      await button('#demo');
      assert.equal(await page.locator('.forecast b').first().innerText(),'C');
      await page.fill('#query','CA');
      await button('#test button');
      assert.equal(await page.locator('.forecast b').first().innerText(),'B');
      await checkWidth();
      await button('[data-mode="2"]');
      await button('#demo');
      assert.match(await answer(),/Group 1/);
      await page.fill('#query','115,120,100');
      await button('#test button');
      assert.match(await answer(),/Unusual/);
      await page.fill('#lesson','255,32,91');
      await page.fill('#reply','warm');
      await button('#train button');
      await button('#test button');
      assert.match(await answer(),/warm/);
      await checkWidth();
      await page.screenshot({path:'build/numbers-'+width+'.png',fullPage:true});
      await page.fill('#lesson','0,258');
      await button('#train button');
      assert.match(await page.locator('#notice').innerText(),/255/);
      await button('[data-mode="3"]');
      await button('#demo');
      assert.equal(await page.locator('#classes').innerText(),'10');
      await page.locator('#pad').scrollIntoViewIfNeeded();
      const box = await page.locator('#pad').boundingBox();
      for (let i=0;i<=48;i++) {
        const t=i*Math.PI/24;
        await page.mouse.move(box.x+box.width*(.5+.245*Math.cos(t)),box.y+box.height*(.5+.37*Math.sin(t)));
        if (i===0) await page.mouse.down();
      }
      await page.mouse.up();
      await button('#guess');
      console.log('Sketch result',await answer());
      assert.equal(await page.locator('#answer strong').textContent(),'0');
      await checkWidth();
      await page.screenshot({path:'build/sketch-'+width+'.png',fullPage:true});
      await button('#digits button:first-child');
      await button('#teachDigit');
      assert.match(await answer(),/Learned 0/);
      await button('#clear');
      await button('[data-mode="2"]');
      const downloaded = page.waitForEvent('download');
      await button('#export');
      const filePath = resolve('build/qa-'+width+'.pulse');
      await (await downloaded).saveAs(filePath);
      assert.equal(fs.statSync(filePath).size,8184);
      const cli = (...args)=>execFileSync('build/pulse',[filePath,...args],{encoding:'utf8'});
      assert.match(cli('ask','where are my keys'),/basket/);
      cli('teach','Favorite color','Orange');
      await button('#reset');
      await button('#confirm');
      await page.waitForFunction(()=>document.getElementById('centers').textContent==='0',null,{timeout:3000});
      await page.setInputFiles('#file',filePath);
      await button('#confirm');
      await page.waitForFunction(()=>document.getElementById('centers').textContent==='3');
      await button('[data-mode="0"]');
      await page.fill('#query','Favorite color');
      await button('#test button');
      assert.match(await answer(),/Orange/);
      assert.equal(await page.locator('#classes').innerText(),'10');
      await page.setInputFiles('#file',{name:'broken.pulse',mimeType:'application/octet-stream',buffer:Buffer.alloc(8184)});
      await button('#confirm');
      await page.waitForSelector('#notice.error');
      assert.equal(await page.locator('#examples').innerText(),'4');
      assert.deepEqual(errors,[]);
      await context.close();
      console.log('Offline UI and CLI interchange passed at width',width);
    }
  } finally { await browser.close(); }
}
run().catch(e=>{console.error(e);process.exitCode=1;});
