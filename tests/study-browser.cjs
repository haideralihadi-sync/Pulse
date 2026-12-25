const {chromium}=require('playwright');
const {resolve}=require('node:path');
const {pathToFileURL}=require('node:url');
const assert=require('node:assert/strict');
const fs=require('node:fs');

(async()=>{
  const browser=await chromium.launch({headless:true});
  try {
    for(const width of [1280,390,320]) {
      const context=await browser.newContext({viewport:{width,height:865},offline:true});
      const p=await context.newPage(),errors=[];
      p.setDefaultTimeout(6000);
      p.on('pageerror',e=>errors.push(e.message));
      p.on('request',r=>{if(/^https?:/.test(r.url())) errors.push('External request '+r.url());});
      p.on('console',m=>{if(m.type()==='error') errors.push(m.text());});
      const shot=name=>p.screenshot({path:'build/'+name+'-'+width+'.png'});
      const fit=async()=>assert.ok(await p.evaluate(()=>document.body.scrollWidth<=innerWidth),'overflow at '+width);
      const submit=async s=>{await p.fill('#mcInput',s);await p.press('#mcInput','Enter');};
      const chat=async(s,re)=>{await submit(s);assert.match(await p.locator('#mcFeed .mc-msg').last().innerText(),re);};
      const search=async s=>{await p.fill('#qInput',s);await p.press('#qInput','Enter');};
      await p.goto(pathToFileURL(resolve(width===1280?'web/chat.html':'dist/Pulse.html')).href);
      await p.waitForURL(/dist\/Pulse\.html$/);
      await p.click('#mcQuran');
      await p.waitForFunction(()=>document.getElementById('qStatus').innerText!=='Opening the offline corpus…');
      assert.match(await p.innerText('#qStatus'),/77,429/);
      assert.equal(await p.textContent('#qArabic'),'بِسْمِ ٱللَّهِ ٱلرَّحْمَٰنِ ٱلرَّحِيمِ');
      assert.equal(await p.locator('.qtoken').count(),4);
      assert.match(await p.innerText('#qInspector'),/Preposition/);
      assert.match(await p.innerText('#qInspector'),/Possessive construction/);
      assert.match(await p.innerText('#qChar'),/U\+0628/);
      await shot('study');await fit();
      await p.click('#qRelated summary');
      await p.waitForSelector('#qSimilar button');
      assert.equal(await p.locator('#qSimilar button').count(),6);
      await p.click('#qRelated summary');
      await p.locator('.qletters button').last().click();
      assert.match(await p.innerText('#qChar'),/U\+0645/);
      await p.click('#qPractice');
      assert.equal(await p.locator('#qPanel button').count(),4);
      await p.locator('#qPanel button').filter({hasText:'ٱللَّهِ'}).click();
      assert.match(await p.innerText('#qPanel'),/Correct\./);
      await p.click('#qClose');
      await p.click('#qSource');
      assert.match(await p.innerText('#qPanel'),/Kais Dukes/);
      await p.click('#qClose');
      await search('37:130:3');
      assert.equal(await p.textContent('.qword'),'إِلْ يَاسِينَ');
      await search('20:94:2');
      assert.equal(await p.locator('#qInspector button').filter({hasText:'Root'}).count(),2);
      assert.match(await p.innerText('#qInspector'),/implied first-person/);
      await search('114:6:3');assert.equal(await p.isDisabled('#qNext'),true);
      assert.match(await p.innerText('#qInspector'),/Joins expressions/);
      await search('115:1');assert.match(await p.innerText('#qResults'),/outside/);
      await search('2:1');assert.match(await p.innerText('#qInspector'),/Interpretations differ/);
      await search('سورة الفاتحة');assert.match(await p.innerText('#qReference'),/^1:1/);
      await search('surah 2 verse 3 word 2');assert.match(await p.innerText('#qInspector'),/Third person/);
      await search('٢:٢٥٥:٣');assert.match(await p.innerText('#qInspector'),/2:255:3/);
      await p.click('[data-q="Al-Ikhlas"]');
      assert.match(await p.innerText('#qReference'),/^112:1/);
      await search('root:رحم');
      assert.match(await p.innerText('#qResults'),/matching word locations/);
      await p.locator('#qHits button').first().click();
      assert.match(await p.innerText('#qInspector'),/Root .?رحم/);
      await fit();
      await p.click('#qBack');await submit('What does the Quran say about patience?');
      await p.locator('.mc-ref').filter({hasText:'2:153'}).first().waitFor();
      await p.click('#mcStudy:visible, #mcPocket:visible');
      if(width<=850) await p.locator('#mcControls').getByText('Quran study').click();
      await search('What does the Quran say about patience?');
      assert.match(await p.innerText('#qResults'),/verses across/);
      await shot('search');await fit();
      await p.click('#qBack');await submit('2:255');
      assert.match(await p.innerText('#qReference'),/^2:255/);
      await p.click('#qBack');await chat('Teach greet Mira = Welcome, Mira',/remember/);
      await chat('Teach greet Noor = Welcome, Noor',/remember/);
      await chat('Greet Ada?',/Welcome, Ada/);
      await chat('Why?',/Welcome, Mira/);
      await chat('Teach atlas launch checklist = Review the map first',/remember/);
      await chat('Checklist for atlas launch?',/Possible match/);
      await p.getByText('Use this answer',{exact:true}).click();
      await p.press('#mcInput','Enter');
      await chat('Checklist for atlas launch?',/From memory/);
      await chat('Remember We walk through green fields',/remember/);
      await chat('Remember They walk through quiet streets',/remember/);
      await chat('Draft a sentence about fields',/They walk through green fields/);
      const stored=()=>p.evaluate(()=>localStorage.getItem('mote.chat.1.personal'));
      const adaptation=await stored();
      assert.ok(adaptation.length>5400);
      await chat('password quran',/skipped learning/);
      assert.equal(await stored(),adaptation);
      await p.reload();
      assert.equal(await stored(),adaptation);
      await chat('Draft a sentence about streets',/We walk through quiet streets/);
      if(width===1280){
        const model=fs.readFileSync('models/Pulse-Language.bin').toString('base64');
        const fixture=JSON.parse(fs.readFileSync('build/language-fixtures.json'));
        const result=await p.evaluate(({model,fixture})=>{
          const ml=loadPulseLanguage(model);
          let matches=0,n=0;
          for(const [f,s] of fixture.rows) {
            let prefix='';
            for(const ch of s) {
              if(ml.next(prefix,f+1).charCodeAt(0)===fixture.predictions[n++]) ++matches;
              prefix=(prefix+ch).slice(-8);
            }
          }
          const a=ml.personal(),sample='we walk through green fields';
          const before=a.score('',sample);
          for(let i=0;i<3;i++) a.observe(sample);
          return {n,matches,before,after:a.score('',sample),fresh:ml.personal().score('',sample)};
        },{model,fixture});
        assert.equal(result.matches,result.n);
        assert.equal(result.before,result.fresh);
        assert.ok(result.after>result.before);
        console.log('C / JS and repeated example',result);
      }
      assert.deepEqual(errors,[]);
      await context.close();
      console.log('Offline study and personal learning',width,'passed');
    }
  } finally {await browser.close();}
})().catch(e=>{console.error(e);process.exitCode=1;});
