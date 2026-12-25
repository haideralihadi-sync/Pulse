// Standalone adapter. Run behind HTTPS for phone access. No database or SDK package required.
import {createServer} from 'node:http';
import {readFileSync, mkdirSync} from 'node:fs';
import {resolve,dirname} from 'node:path';
import {pathToFileURL} from 'node:url';
import {DatabaseSync} from 'node:sqlite';
import {timingSafeEqual} from 'node:crypto';
import worker from '../dist/worker.mjs';

export function database(file) {
  if(file!==':memory:') mkdirSync(dirname(file),{recursive:true,mode:0o700});
  const sqlite=new DatabaseSync(file);
  sqlite.exec('PRAGMA journal_mode=WAL; PRAGMA busy_timeout=5000; PRAGMA cache_size=-512');
  if(!sqlite.prepare('PRAGMA user_version').get().user_version) {
    const schema=readFileSync(new URL('drizzle/0000_pulse.sql',import.meta.url),'utf8');
    sqlite.exec('BEGIN;'+schema+';PRAGMA user_version=1;COMMIT;');
  }
  return {
    prepare(sql) {
      const stmt=sqlite.prepare(sql);
      let args=[];
      return {bind(...values){args=values;return this;},run:()=>stmt.run(...args),
        first:()=>stmt.get(...args),all:()=>({results:stmt.all(...args)})};
    },
    batch(items) {
      sqlite.exec('BEGIN IMMEDIATE');
      try {const rows=items.map(r=>r.run());sqlite.exec('COMMIT');return rows;}
      catch(error){sqlite.exec('ROLLBACK');throw error;}
    },
    close(){sqlite.close();}
  };
}

export function serve(DB,password) {
  if(!/^[\x21-\x7e]{24,128}$/.test(password||'')) throw Error('Provide a random 24–128 character password in PULSE_PASSWORD_FILE.');
  const expected=Buffer.from('Basic '+Buffer.from('pulse:'+password).toString('base64'));
  const env={DB,PULSE_OWNER_GATEWAY:'verified'};
  return createServer(async(req,res)=>{
    try {
      const auth=Buffer.from(req.headers.authorization||'');
      if(auth.length!==expected.length||!timingSafeEqual(auth,expected)) {
        res.writeHead(401,{'WWW-Authenticate':'Basic realm="Pulse"','Cache-Control':'no-store'});
        res.end();return;
      }
      if(req.method!=='GET'||!req.url.startsWith('/')||req.url.startsWith('//')) {
        res.writeHead(405);res.end();return;
      }
      const response=await worker.fetch(new Request('https://pulse.invalid'+req.url),env);
      res.writeHead(response.status,{...Object.fromEntries(response.headers),'X-Frame-Options':'DENY'});
      res.end(Buffer.from(await response.arrayBuffer()));
    } catch {res.writeHead(500);res.end();}
  });
}

if(process.argv[1]&&import.meta.url===pathToFileURL(resolve(process.argv[1])).href) {
  process.umask(0o077);
  const DB=database(process.env.PULSE_DB||'state/pulse.sqlite3');
  const secret=readFileSync(process.env.PULSE_PASSWORD_FILE||'state/password','utf8').trim();
  const server=serve(DB,secret);
  const collect=async()=>{
    try {
      const r=await worker.fetch(new Request('https://pulse.invalid/api/advance',
        {method:'POST',headers:{'X-Pulse-Task':'1'}}),{DB,PULSE_OWNER_GATEWAY:'verified'});
      console.log(new Date().toISOString(),(await r.json()).state);
    } catch {console.error('Collection delayed. Check connectivity and free space.');}
  };
  server.listen(Number(process.env.PORT||8787),process.env.PULSE_BIND||'127.0.0.1',()=>{
    console.log('Pulse ready on port',server.address().port);
    if(process.env.PULSE_COLLECT!=='off') {collect();setInterval(collect,60000);}
  });
}
