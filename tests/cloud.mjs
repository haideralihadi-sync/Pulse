// Node 24. SQLite shim exercises the same prepared statements as Cloudflare D1.
import assert from 'node:assert/strict';
import {DatabaseSync} from 'node:sqlite';
import {readFileSync} from 'node:fs';
import worker from '../dist/worker.mjs';
const sqlite=new DatabaseSync(':memory:');
sqlite.exec(readFileSync('cloud/drizzle/0000_pulse.sql','utf8'));
const DB={
  prepare(sql) {
    const stmt=sqlite.prepare(sql);
    let values=[];
    return {bind(...args){values=args;return this;},run(){return stmt.run(...values);},
      first(){return stmt.get(...values);},all(){return {results:stmt.all(...values)};}};
  },
  batch(items){return items.map(r=>r.run());}
};
const env={DB,PULSE_OWNER_GATEWAY:'verified'};
const call=(path,options)=>worker.fetch(new Request('https://localhost'+path,options),env);
const post=(path,data)=>call(path,{method:'POST',headers:{'X-Pulse-Task':'1'},body:JSON.stringify(data)});
assert.equal((await call('/api/advance',{method:'POST'})).status,405);
assert.equal((await call('/api/advance',{method:'POST',headers:{'X-Pulse-Task':'1',Origin:'https://bad.example'}})).status,405);
assert.equal((await post('/api/seed',[{term:'malformed'}])).status,400);
const item={term:'water cycle',at:1410,parent:'',sources:[{url:'https://example.org/lesson',title:'Water cycle',text:'Evaporation and condensation'}],next:['evaporation']};
await post('/api/seed',[item]);await post('/api/seed',[item]);
assert.equal((await (await call('/api/feed')).json()).rows.length,1);
const actual=globalThis.fetch;
globalThis.fetch=async()=>Response.json({query:{pages:[{title:'Evaporation',extract:'Evaporation is a physical process where a liquid changes into a gas at the surface of a liquid.',links:[{ns:0,title:'liquid'}]}]}});
try {
  assert.equal((await (await post('/api/advance')).json()).term,'evaporation');
  assert.equal((await (await post('/api/advance')).json()).state,'waiting');
  const response=await (await call('/api/feed?after=1')).json();
  assert.equal(response.rows.length,1);assert.equal(response.rows[0].parent,'water cycle');
  assert.equal(response.rows[0].next[0],'liquid');
  sqlite.exec('UPDATE clock SET due=0');
  globalThis.fetch=async()=>new Response('',{status:429,headers:{'retry-after':'1800'}});
  assert.ok((await (await post('/api/advance')).json()).due>=Date.now()+1799000);
} finally {globalThis.fetch=actual;}
assert.match(await (await call('/')).text(),/name="pulse-cloud"/);
console.log('D1 schema, authenticated gateway boundary, pagination, linked research, idempotence and backoff passed.');
