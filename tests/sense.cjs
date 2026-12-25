const {chromium}=require('playwright');
const {resolve}=require('node:path');
const {pathToFileURL}=require('node:url');
const assert=require('node:assert/strict');
const {readFileSync}=require('node:fs');
const pageURL=pathToFileURL(resolve('dist/Pulse-Chat.html')).href;

// Deliberately non-musical PCM test data for the local parser.
function wav(seed) {
  const a=Buffer.alloc(44+8000);
  a.write('RIFF');a.writeUInt32LE(a.length-8,4);a.write('WAVEfmt ',8);
  a.writeUInt32LE(16,16);a.writeUInt16LE(1,20);a.writeUInt16LE(1,22);
  a.writeUInt32LE(8000,24);a.writeUInt32LE(8000,28);a.writeUInt16LE(1,32);
  a.writeUInt16LE(8,34);a.write('data',36);a.writeUInt32LE(8000,40);
  for(let i=44;i<a.length;i++) {seed=(Math.imul(1664525,seed)+1013904223)>>>0;a[i]=seed>>>24;}
  return a;
}
(async()=>{
  const wasm=await WebAssembly.instantiate(readFileSync('build/sense.wasm'));
  assert.equal(wasm.instance.exports.slot_size(),67);
  const browser=await chromium.launch();
  try {
    const ctx=await browser.newContext({offline:true,viewport:{width:390,height:844},isMobile:true,hasTouch:true});
    const p=await ctx.newPage(),errors=[],requests=[];
    await p.addInitScript(()=>{
      // Feed a constant test signal into a stream, never a system device.
      window.captures=0;
      Object.defineProperty(navigator,'mediaDevices',{value:{getUserMedia:async()=>{
        window.captures++;
        window.source=new AudioContext();
        window.track=window.source.createMediaStreamDestination();
        const dc=window.source.createConstantSource();
        dc.offset.value=.03;dc.connect(window.track);dc.start();
        return window.track.stream;
      }}});
    });
    p.on('pageerror',e=>errors.push(e.message));
    p.on('request',r=>{if(/^https?:/.test(r.url())) requests.push(r.url());});
    p.setDefaultTimeout(12000);
    await p.goto(pageURL);
    const click=id=>p.click('#mc'+id),text=id=>p.textContent('#mc'+id);
    const fits=()=>p.evaluate(()=>document.body.scrollWidth<=innerWidth &&
        [...document.querySelectorAll('.mc-bar, #mcLab[open]')].every(n=>n.scrollWidth<=n.clientWidth+1));
    const inspect=async s=>{
      await p.fill('#mcPaste',s);await click('Analyze');
      await p.waitForSelector('#mcObservation:visible');
    };
    const teach=async s=>{await p.fill('#mcLabel',s);await click('Teach');assert.match(await text('LabNotice'),/Learned/);};
    const upload=async (name,buffer,mimeType)=>p.setInputFiles('#mcSample',{name,buffer,mimeType});
    const image=async color=>Buffer.from(await p.evaluate(col=>{
      const c=document.createElement('canvas');c.width=24;c.height=12;
      const g=c.getContext('2d');g.fillStyle=col;g.fillRect(0,0,24,12);
      return c.toDataURL().split(',')[1];
    },color),'base64');
    await p.screenshot({path:'build/home15.png'});
    await click('Inspect');
    assert.ok(await fits());
    assert.equal(await p.evaluate(()=>window.captures),0);
    await click('Mic');
    await p.waitForFunction(()=>document.getElementById('mcFacts').textContent.includes('8000 Hz'));
    assert.ok(await p.evaluate(()=>window.track.stream.getTracks().every(t=>t.readyState==='ended')));
    await p.evaluate(()=>window.source.close());
    await click('Mic');await click('LabClose');
    await p.waitForFunction(()=>window.captures===2 && window.track.stream.getTracks().every(t=>t.readyState==='ended'));
    await p.evaluate(()=>window.source.close());await click('Inspect');
    await inspect('3, 6, 12, 24');
    assert.match(await text('Facts'),/48 · constant ratio/);
    await teach('rising');
    await inspect('1 2 4 8');
    assert.match(await text('Decision'),/rising/);
    await inspect('1 1 2 3 5 8');
    assert.match(await text('Facts'),/13 · sum/);
    await inspect('0');assert.match(await text('Facts'),/1 bit · value 0/);
    await inspect('0, 1, 0, 1');assert.match(await text('Facts'),/repeats every 2/);
    await inspect('0100000101000010');
    assert.match(await text('Facts'),/ASCII “AB”/);
    await inspect('01010101');await teach('alternating');
    await p.screenshot({path:'build/inspect15.png'});
    await inspect('def square(x):\n    return x*x');
    assert.match(await text('Facts'),/Python/);
    await inspect('const x = 12; console.log(x);');
    assert.match(await text('Facts'),/JavaScript/);
    await inspect('We are walking home today.');
    assert.match(await text('Kind'),/TEXT/);
    await upload('bytes.dat',Buffer.from([0,255,8,2,24]),'application/octet-stream');
    await p.waitForFunction(()=>document.getElementById('mcFacts').textContent.includes('Byte entropy'));
    await upload('sample.wav',wav(1),'audio/wav');
    await p.waitForFunction(()=>document.getElementById('mcFacts').textContent.includes('8000 Hz'));
    await teach('noise');
    await upload('sample2.wav',wav(2),'audio/wav');
    await p.waitForFunction(()=>document.getElementById('mcDecision').textContent.includes('noise'));
    await upload('bad.wav',wav(3).subarray(0,60),'audio/wav');
    await p.waitForFunction(()=>document.getElementById('mcLabNotice').textContent.includes('Incomplete'));
    await upload('red.png',await image('#ee3434'),'image/png');
    await p.waitForFunction(()=>document.getElementById('mcFacts').textContent.includes('#ee3434'));
    await teach('warm');
    await upload('other.png',await image('#ec3534'),'image/png');
    await p.waitForFunction(()=>document.getElementById('mcFacts').textContent.includes('#ec3534'));
    assert.match(await text('Decision'),/warm/);
    await upload('blue.png',await image('#0088ff'),'image/png');
    await p.waitForFunction(()=>document.getElementById('mcFacts').textContent.includes('#0088ff'));
    assert.match(await text('Decision'),/Uncertain/);
    await p.reload();await click('Inspect');await inspect('0101010101010101');
    assert.match(await text('Decision'),/alternating/);
    const saved=await p.evaluate(()=>localStorage.getItem('pulse.labels.1'));
    assert.ok(!saved.includes('console.log')&&!saved.includes('01010101')&&!saved.includes('png'));
    await click('LabClose');await click('Private');await click('Inspect');await inspect('01010101');
    assert.doesNotMatch(await text('Decision'),/alternating/);
    assert.ok(await p.isDisabled('#mcTeach'));
    await click('LabClose');await p.reload();
    for (const width of [320,375,500,768,1280]) {
      await p.setViewportSize({width,height:800});assert.ok(await fits(),'width '+width);
    }
    for(const [s,re] of [['/device',/Device report/],['/bits 01010101',/alternating/],['What comes next 2, 4, 6, 8?',/10 · constant difference/]]) {
      await p.fill('#mcInput',s);await click('Send');
      assert.match(await text('Feed'),re);
    }
    await click('Inspect');await p.locator('#mcLabMemory summary').click();
    await p.locator('#mcLabelList button').first().click();
    assert.match(await text('LabCount'),/3 \//);
    await click('LabClose');await click('Manage');
    await p.locator('#mcControls').getByText('Erase memory').click();
    await p.locator('#mcControls').getByText('Erase',{exact:true}).click();
    assert.equal(await p.evaluate(()=>localStorage.getItem('pulse.labels.1')),null);
    assert.deepEqual(requests,[]);assert.deepEqual(errors,[]);
    console.log('All seven offline modes, simulated microphone shutdown, inference, reload, temporary isolation and erasure passed.');
  }finally {await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
