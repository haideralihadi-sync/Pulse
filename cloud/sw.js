// Keep a verified app shell offline. Never cache an authentication redirect or a feed.
const name='pulse-v1-__BUILD__';
self.addEventListener('install',e=>e.waitUntil((async()=>{
  const page=await fetch('/',{redirect:'error',cache:'reload'});
  if(!page.ok||!(await page.clone().text()).includes('name="pulse-cloud"')) throw Error('App unavailable');
  const cache=await caches.open(name);
  await cache.put('/',page);
  await cache.addAll(['/manifest.webmanifest','/icon.svg']);
  await self.skipWaiting();
})()));
self.addEventListener('activate',e=>e.waitUntil((async()=>{
  for(const k of await caches.keys()) if(k.startsWith('pulse-v1-')&&k!==name) await caches.delete(k);
  await self.clients.claim();
})()));
self.addEventListener('fetch',e=>{
  const u=new URL(e.request.url);
  if(u.origin!==self.location.origin||e.request.method!=='GET'||!['/','/manifest.webmanifest','/icon.svg'].includes(u.pathname)) return;
  e.respondWith(caches.open(name).then(c=>c.match(u.pathname)).then(r=>r||fetch(e.request)));
});
