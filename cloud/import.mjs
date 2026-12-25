// Offline, idempotent import from a Mac backup. Never opens a network connection.
import {DatabaseSync} from 'node:sqlite';
import worker from '../dist/worker.mjs';
import {database} from './server.mjs';
if(!process.argv[2]) throw Error('Pass a path to a Mac library.sqlite3 backup');
process.umask(0o077);
const source=new DatabaseSync(process.argv[2],{readOnly:true});
const DB=database(process.env.PULSE_DB||'state/pulse.sqlite3');
let count=0;
try {
  for(const row of source.prepare('SELECT item FROM history ORDER BY id').iterate()) {
    const response=await worker.fetch(new Request('https://pulse.invalid/api/seed',{method:'POST',
      headers:{'X-Pulse-Task':'1'},body:JSON.stringify([JSON.parse(row.item)])}),{DB,PULSE_OWNER_GATEWAY:'verified'});
    if(!response.ok) throw Error('Rejected record '+(count+1));
    count++;
  }
  console.log('Verified',count,'records');
} finally {source.close();DB.close();}
