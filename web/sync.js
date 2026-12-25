// Only public research travels to the device. Conversations never enter the feed.
function pulseSync({$,archive,isTemp,totals}) {
  const cloud=!!document.querySelector('meta[name="pulse-cloud"]');
  const snapshot=document.getElementById('pulse-lessons');
  if(!cloud&&!snapshot) return;
  const cursorKey='pulse.cursor.'+(cloud?'cloud':snapshot.dataset.version);
  let busy=false,installed=false;
  const status=$('SyncStatus'),panel=$('SyncPanel'),run=$('SyncNow');
  function say(text) {status.textContent=text;}
  panel.hidden=false;
  async function install() {
    if(!cloud||!('serviceWorker' in navigator)) return;
    try {
      await navigator.serviceWorker.register('/sw.js',{scope:'/'});
      await navigator.serviceWorker.ready;
      installed=true;$('SyncReady').textContent='App saved for offline use';
    } catch {$('SyncReady').textContent='Offline installation unavailable. Check this browser’s site permissions.';}
  }
  async function sync() {
    if(busy||isTemp()||document.hidden) return;
    busy=true;run.disabled=true;
    try {
      if(cloud&&!navigator.onLine) {say('Offline · '+archive.count+' lessons on device');return;}
      let cursor=Number(localStorage.getItem(cursorKey))||0;
      if(!archive.count) cursor=0;
      do {
        let page;
        if(cloud) {
          const r=await fetch('/api/feed?after='+cursor,{cache:'no-store',redirect:'error',credentials:'same-origin',signal:AbortSignal.timeout(20000)});
          if(!r.ok||!r.headers.get('content-type')?.includes('json')) throw Error();
          page=await r.json();
        } else {
          const rows=JSON.parse(snapshot.textContent);
          page={rows:rows.slice(cursor),after:rows.length,last:rows.length};
        }
        if(isTemp()) return;
        if(!Array.isArray(page.rows)||!Number.isSafeInteger(page.after)||!Number.isSafeInteger(page.last)
          ||page.after<cursor||page.after>page.last||page.after===cursor&&page.last>cursor) throw Error();
        if(page.rows.length) await archive.merge(page.rows);
        cursor=page.after;localStorage.setItem(cursorKey,String(cursor));totals();
        say(archive.count+' lessons on device');
        if(cursor>=page.last) break;
      } while(!document.hidden&&!isTemp());
    } catch {say('Sync paused · '+archive.count+' saved. Check connection, sign-in and storage.');}
    finally {busy=false;run.disabled=false;}
  }
  if(!cloud) $('SyncReady').textContent='Local lesson snapshot';
  run.onclick=()=>{if(!installed) install();sync();};
  if(cloud) {
    window.addEventListener('online',sync);window.addEventListener('offline',sync);
    document.addEventListener('visibilitychange',sync);
    setInterval(sync,60000);
    install();
  }
  sync();
}
