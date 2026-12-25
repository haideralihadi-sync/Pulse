// Deterministic local trainer. Use only the original snippets below.
const fs=require('node:fs');
const vm=require('node:vm');
const router=vm.runInNewContext(fs.readFileSync('web/route.js','utf8')+'\npulseRouter');
const {capacity,forward,encode,names}=router();
const train=[
  ['A quiet river crosses the valley.','The bird is in the tree and the sky is blue.',
    'Where can I get a map?','Send a message to the team','Writing in two languages is fun.',
    'نحن نتعلم من الأمثلة','It will cost 52 for the full set.', 'Hello everyone!', 'A small step, a long road.'],
  ['def f(x):\n    return x + 1','for x in range(9): print(x)','import math\nprint(math.pi)',
    'if x == 3:\n    pass\nelse:\n    print(x)','from os import path','class Box:\n    pass',
    'xs = [x for x in items if x]','while True:\n    x = None','def add(a,b): return a+b'],
  ['const f = x => x * 2;','let x = true; console.log(x);','function f(a) { return a; }',
    'export const f = (x) => x;','async function f(){ await x(); }','for (let i of xs) { log(i); }',
    'var box = new Box();','if (x) { console.log("hello"); }','const z = {item: false};'],
  ['#include <stdio.h>\nint main(void) {return 0;}','int sum(int a, int b) { return a+b; }',
    'static unsigned n = 2;','void f(char *s) {printf("%s",s);}','char x[20];','float a = 1.0;',
    'struct Point { int x; int y; };','double f(double x){return x/3;}','for(int i=0;i<9;i++) x++;'],
  ['{"key":true,"name":"sample"}','[1,2,3]','{"items":[null,3]}','[{"a":1},{"a":2}]',
    '{"x": false}', '{"name":"red"}','{"data":{"id":55}}','["hello", "there"]','{"x": -1.25}'],
  ['<div>hello</div>','<p id="name">text</p>','<article><a href="/">item</a></article>',
    '<span>hey</span>','<body><section>Hi</section></body>','<svg/>','<b>text</b>',
    '<node data="a"/>','<html><h2>title</h2></html>']
];
const held=[
  ['Take the train home tomorrow.','Ideas grow when we share them','Is it raining outside?','How far is the moon?'],
  ['def square(v):\n    return v*v','from collections import deque','for n in range(12):\n    print(n*n)','if active:\n    print("ready")'],
  ['let total = items.length;','const cube = (n) => n**3','function run(){console.log(42)}','export async function read(){return await load()}'],
  ['int main(){printf("ok");return 0;}','static float rate = 3.2;','void reset(void);','unsigned char buffer[32];'],
  ['{"answer":42}', '[true,false,null]', '{"id":7,"valid":false}', '{"samples":[2,4,6]}'],
  ['<h1>Good morning</h1>', '<main><i>news</i></main>', '<img src="a.png"/>', '<section id="top">42</section>']
];
let seed=150;
const rand=()=>((seed=(Math.imul(seed,1664525)+1013904223)>>>0)/4294967296);
const inputs=train.flatMap((xs,c)=>xs.map(s=>[encode(s),c]));
// Longer contexts mix ordinary words with structural tokens. Keep these
// independent of the held-out snippets and repository evaluation files.
const comments=[
  ['A small project needs clear descriptions. We wrote these examples for you.'],
  ['# Read a local file and show the number of entries', '"""Calculate the mean of all the values in the table."""'],
  ['// Fetch the latest input and show a local result.','/* This is a small helper for the example. */'],
  ['/* Return the stored value or use the default. */','#include <stdint.h>'],
  ['',''],['','']
];
for(const [c,xs] of train.entries()) for(let j=0;j<10;j++) {
  const batch=Array.from({length:6},()=>xs[Math.floor(rand()*xs.length)]);
  const body=c===4?'['+batch.join(',')+']':batch.join('\n');
  inputs.push([encode(comments[c][j%comments[c].length]+'\n'+body),c]);
}
const w=Float64Array.from({length:capacity},()=>rand()*.2-.1);
const a=new Float64Array(capacity),b=a.slice(),g=a.slice();
for(let step=1;step<=240;step++) {
  g.fill(0);
  for(const [x,y] of inputs) forward(x,w,g,y);
  for(let i=0;i<w.length;i++) {
    const d=g[i]/inputs.length+.00005*w[i];
    a[i]=.9*a[i]+.1*d; b[i]=.999*b[i]+.001*d*d;
    w[i]-=.045*(a[i]/(1-.9**step))/(Math.sqrt(b[i]/(1-.999**step))+1e-8);
  }
}
const weights=Int8Array.from(w,x=>Math.min(127,Math.max(-127,Math.round(x*32))));
const route=router(weights);
const matrix=held.map(xs=>{
  const row=names.map(()=>0);
  for(const x of xs) row[route(x).index]++;
  return row;
});
const report={bytes:capacity,train:inputs.length,heldOut:held.flat().length,
  correct:matrix.reduce((a,row,i)=>a+row[i],0),classes:names,rowsActualColumnsPredicted:matrix};
console.log(report);
if(process.argv.includes('--check')){
  require('node:assert/strict').deepEqual(fs.readFileSync('models/Route.bin'),Buffer.from(weights));
  require('node:assert/strict').equal(fs.readFileSync('models/Route.json','utf8'),JSON.stringify(report,null,2)+'\n');
}else{
  fs.writeFileSync('models/Route.bin',weights);
  fs.writeFileSync('models/Route.json',JSON.stringify(report,null,2)+'\n');
}
