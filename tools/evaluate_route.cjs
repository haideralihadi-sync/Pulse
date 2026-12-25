// Additional inputs from the repository, separate from train_route.cjs.
// Evaluate the shipped router as a format guesser, including uncertain results.
const fs=require('node:fs');
const vm=require('node:vm');
const classify=vm.runInNewContext(fs.readFileSync('web/route.js','utf8')+'\npulseRouter')(fs.readFileSync('models/Route.bin'));
const cases={
  Prose:['LICENSE','CODE_OF_CONDUCT.md','SECURITY.md','CONTRIBUTING.md'],
  Python:['tools/pack.py','tools/snapshot.py','mac/pulse.py','tools/train_language.py'],
  JavaScript:['web/archive.js','web/sync.js','web/research.js','web/learn-ui.js'],
  C:['src/sense.c','src/chat.c','src/language.c','tests/test.c'],
  JSON:['package.json','package-lock.json','data/quran/manifest.json','models/Route.json'],
  Markup:['web/index.html','web/chat.html','web/study.html','docs/assets/pulse.svg']
};
let correct=0,count=0,abstain=0;
for(const [expected,files] of Object.entries(cases)) {
  const results=[];
  for(const file of files) {
    const result=classify(fs.readFileSync(file,'utf8'));
    const name=result.score<.7?'uncertain':result.name;
    correct+=Number(expected===name);
    abstain+=Number(name==='uncertain');
    count++;
    results.push(file+' → '+name);
  }
  console.log(expected,results.join(', '));
}
console.log({correct,abstain,count});
