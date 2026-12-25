/* Local input analysis. The decoder never executes a file or contacts a URL. */
function pulseSeries(v,bits) {
  const last=v.length-1,near=(a,b)=>a===b || Math.abs(a-b)<=1e-10*Math.max(Math.abs(a),Math.abs(b));
  function prediction(n,rule) {
    return Number.isFinite(n) && Math.abs(n)<=Number.MAX_SAFE_INTEGER?
      'Possible next value '+Number(n.toPrecision(12))+' · '+rule:'';
  }
  for(let period=1;period<=Math.min(128,v.length/2);period++) {
    if(v.every((x,i)=>i<period||x===v[i-period])) return prediction(v[v.length%period],'repeats every '+period);
  }
  if(!bits && v.length>=3) {
    const step=v[1]-v[0],ratio=v[1]/v[0];
    if(v.every((x,i)=>!i||near(x-v[i-1],step))) return prediction(v[last]+step,'constant difference');
    if(v[0] && v.every((x,i)=>!i||near(x,v[i-1]*ratio))) return prediction(v[last]*ratio,'constant ratio');
    if(v.length>=5 && v.every((x,i)=>i<2||near(x,v[i-1]+v[i-2])))
      return prediction(v[last]+v[last-1],'sum of the last two');
    const change=v[2]-2*v[1]+v[0];
    if(v.length>=4 && v.every((x,i)=>i<2||near(x-2*v[i-1]+v[i-2],change)))
      return prediction(2*v[last]-v[last-1]+change,'constant second difference');
  }
  return 'No simple repeating or numeric rule found.';
}

function pulseWav(bytes) {
  const view=new DataView(bytes.buffer,bytes.byteOffset,bytes.length);
  const u=i=>view.getUint32(i,true),short=i=>view.getUint16(i,true);
  let fmt=0,data=0,length=0;
  const end=u(4)+8;
  if(end>bytes.length) throw Error('Incomplete WAV file.');
  for(let i=12;i+8<=end;) {
    const size=u(i+4),at=i+8;
    if(at+size>end) throw Error('Invalid WAV chunk.');
    if(u(i)===0x20746d66 && size>=16) fmt=at;
    if(u(i)===0x61746164) {data=at;length=size;break;}
    i=at+size+(size%2);
  }
  if(!fmt||!data||short(fmt)!==1) throw Error('Use a PCM WAV recording.');
  const channels=short(fmt+2),rate=u(fmt+4),bits=short(fmt+14),stride=channels*bits/8;
  if(![8,16].includes(bits)||![1,2].includes(channels)||rate<8000||rate>96000||
    stride!==short(fmt+12)||length%stride) throw Error('Use 8 or 16-bit mono or stereo PCM WAV at 8–96 kHz.');
  const seconds=length/stride/rate;
  const pcm=new Uint8Array(Math.min(16000,Math.floor(seconds*8000)));
  if(pcm.length<512) throw Error('Choose at least 64 ms of sound.');
  let power=0,cross=0;
  for(let i=0;i<pcm.length;i++) {
    const first=Math.floor(i*rate/8000),last=Math.floor((i+1)*rate/8000);
    let sum=0;
    for(let j=first*channels;j<last*channels;j++)
      sum+=bits===8?bytes[data+j]:128+view.getInt16(data+2*j,true)/256;
    pcm[i]=Math.min(255,Math.round(sum/((last-first)*channels)));
    if(i && (pcm[i]>=128)!==(pcm[i-1]>=128)) cross++;
    power+=(pcm[i]-128)**2;
  }
  const level=Math.sqrt(power/pcm.length)/128;
  return {kind:2,bytes:pcm,plot:pcm,facts:seconds.toFixed(2)+' s · '+rate+' Hz · '+(channels===1?'mono':'stereo')+
    '\nFirst '+(pcm.length/8000).toFixed(2)+' s · '+(level?Math.round(20*Math.log10(level))+' dBFS':'silence')+
    ' · '+Math.round(cross*8000/pcm.length)+' zero crossings/s\nAcoustic patterns only. Speech is not transcribed.'};
}

function pulseImageSize(b) {
  const view=new DataView(b.buffer,b.byteOffset,b.length);
  if(b.length>=24 && view.getUint32(0)===0x89504e47 && view.getUint32(4)===0x0d0a1a0a)
    return [view.getUint32(16),view.getUint32(20),'image/png'];
  if(b[0]===255 && b[1]===216) {
    let i=2;
    while(i+8<b.length && b[i]===255) {
      const marker=b[i+1],n=view.getUint16(i+2);
      if(marker===255) {i++;continue;}
      if(n<2||i+2+n>b.length||marker===218) break;
      if([192,193,194].includes(marker) && n>=8) return [view.getUint16(i+7),view.getUint16(i+5),'image/jpeg'];
      i+=2+n;
    }
    throw Error('Could not read the JPEG header.');
  }
  return null;
}

async function pulseInspect(b,format,route,limit) {
  if(!b.length) throw Error('Choose a nonempty file or paste a sample.');
  if(format==='auto') {
    const dim=pulseImageSize(b);
    if(dim) {
      const [w,h,type]=dim;
      if(!w || !h || w*h>limit*4 || Math.max(w,h)>16384) throw Error('Choose a smaller image for this device.');
      if(typeof createImageBitmap!=='function') throw Error('This browser lacks bitmap decoding.');
      const image=await createImageBitmap(new Blob([b],{type}),{resizeWidth:8,resizeHeight:8,resizeQuality:'high'});
      const c=document.createElement('canvas');c.width=c.height=8;
      const ctx=c.getContext('2d',{alpha:false});
      ctx.fillStyle='white';ctx.fillRect(0,0,8,8);
      try {ctx.drawImage(image,0,0,8,8);} finally {image.close();}
      const pixels=ctx.getImageData(0,0,8,8).data;
      const rgb=Uint8Array.from(pixels.filter((_,i)=>i%4!==3)),avg=[0,0,0];
      rgb.forEach((x,i)=>avg[i%3]+=x/64);
      const hex='#'+avg.map(x=>Math.round(x).toString(16).padStart(2,'0')).join('');
      const light=Math.round((avg[0]*.213+avg[1]*.715+avg[2]*.072)/2.55);
      return {kind:1,bytes:rgb,plot:rgb,facts:w+' × '+h+' · '+(w===h?'square':w>h?'landscape':'portrait')+
        '\nMean color '+hex+' · brightness '+light+'% · 8 × 8 sample'};
    }
    if(b.length>=12 && String.fromCharCode(...b.subarray(0,4))==='RIFF' &&
        String.fromCharCode(...b.subarray(8,12))==='WAVE') return pulseWav(b);
  }
  const bytes=b.subarray(0,16384);
  const note=b.length>bytes.length?' · first 16 KiB only':'';
  let text;
  try {text=new TextDecoder('utf-8',{fatal:true}).decode(bytes,{stream:b.length>bytes.length});} catch {}
  if(format==='bytes'||!text||/[\x00-\x08\x0b\x0e-\x1f]/.test(text)) {
    if(!['auto','bytes'].includes(format)) throw Error('Use UTF-8 or select raw bytes.');
    const bin=new Uint32Array(256);
    for(const x of bytes) bin[x]++;
    let entropy=0;
    for(const n of bin) if(n) entropy-=n/bytes.length*Math.log2(n/bytes.length);
    const header=Array.from(bytes.slice(0,8),x=>x.toString(16).padStart(2,'0')).join(' ');
    return {kind:5,bytes,facts:b.length+' bytes'+note+' · '+bin.filter(n=>n).length+
      ' distinct values\nByte entropy '+entropy.toFixed(2)+' bits · header '+header};
  }
  const s=text.trim();
  if(!s) throw Error('Paste a nonempty sample.');
  const bits=/^[01][01\s,]*$/.test(s);
  if(format==='bits'||(format==='auto'&&bits)) {
    const line=s.replace(/[\s,]/g,'');
    if(!bits) throw Error('Enter bits using only 0 and 1.');
    const v=Uint8Array.from(line,Number),ones=v.reduce((a,b)=>a+b,0);
    let decoded='';
    if(line.length%8===0 && line.length<=512) {
      const chars=String.fromCharCode(...line.match(/.{8}/g).map(x=>parseInt(x,2)));
      if(/^[ -~]+$/.test(chars)) decoded=' · ASCII “'+chars+'”';
    }
    const total=v.length===1?'1 bit · value '+line:v.length+' bits · '+ones+' ones';
    return {kind:6,bytes:v,facts:total+decoded+note+'\n'+pulseSeries(v,true)};
  }
  const list=s.split(/[\s,]+/);
  if(format==='series'||(format==='auto'&&list.length>=3&&/^[+\d.,\seE-]+$/.test(s))) {
    if(list.length<2||list.some(t=>!/^[-+]?(?:\d+\.?\d*|\.\d+)(?:e[+-]?\d+)?$/i.test(t)))
      throw Error('Separate numbers with spaces or commas.');
    const data=list.map(Number);
    if(data.some(x=>!Number.isFinite(x)||Math.abs(x)>1e12)) throw Error('Use finite numbers between −10¹² and 10¹².');
    const lo=Math.min(...data),hi=Math.max(...data);
    const points=Uint8Array.from(data,x=>hi===lo?128:Math.round((x-lo)*255/(hi-lo)));
    return {kind:7,bytes:points,plot:points,facts:data.length+' values · range '+lo+' to '+hi+note+'\n'+pulseSeries(data,false)};
  }
  const pred=route(s);
  const code=format==='code'||(format==='auto'&&pred.index!==0&&pred.score>=.7);
  const guess=pred.score>=.7?'Likely '+pred.name+'.':'Format is uncertain.';
  const count=(s.match(/[\p{L}_][\p{L}\p{M}\d_]*/gu)||[]).length;
  const extra=code?'\n'+(s.match(/\b(?:while|for|do)\b/g)||[]).length+' loop keywords · '+
    (s.match(/\b(?:if|switch|elif)\b/g)||[]).length+' branch keywords. Static text only.':'';
  return {kind:code?4:3,bytes,facts:'Attention model · '+guess+'\n'+text.split(/\r?\n/).length+' lines · '+count+' word-like tokens'+note+extra};
}

function setupInspector({$,button,el,log,isTemp,decode}) {
  const kinds=['','Image','Audio','Text','Code','Bytes','Bits','Numbers'];
  const route=pulseRouter(decode('__ROUTE__'));
  const key='pulse.labels.1',lab=$('Lab'),paste=$('Paste'),file=$('Sample');
  const threads=navigator.hardwareConcurrency,ram=navigator.deviceMemory;
  const lean=!threads||threads<=2||ram<=2,cap=lean?1048576:4194304;
  const device=()=>[
    'WebAssembly available · '+(threads?threads+' reported CPU threads':'thread count unavailable'),
    (ram?'Approximate memory '+ram+' GiB':'Memory size unavailable')+' · '+(lean?'small':'standard')+' input budget',
    cap/1048576+' MiB per file · '+cap/262144+' megapixels max · '+(typeof createImageBitmap==='function'?'image decoder available':'image decoder unavailable'),
    '64 KiB Wasm page on demand · 67 bytes per label before names and storage encoding.',
    'Hardware access goes through this browser. Microphone access requires the Record button.'
  ].join('\n');
  let engine,mem,bank,selected,current,serial=0,stopMic;
  function init() {
    if(engine) return;
    engine=new WebAssembly.Instance(new WebAssembly.Module(decode('__SENSE_WASM__'))).exports;
    mem=new Uint8Array(engine.memory.buffer);
    bank=mem.subarray(engine.bank_ptr(),engine.bank_ptr()+32*engine.slot_size());
  }
  function read() {
    const result=JSON.parse(localStorage.getItem(key)||'[]');
    if(!Array.isArray(result)||result.length>32||result.some(r=>!r||typeof r.name!=='string'||
      !r.name||r.name.length>32||typeof r.data!=='string'||r.data.length>96||decode(r.data).length!==67||
      !Number.isInteger(r.kind)||r.kind<1||r.kind>7||decode(r.data)[64]!==r.kind||!decode(r.data)[66]))
      throw Error('Saved labels are unreadable.');
    return result;
  }
  function write(rows) {
    if(isTemp()) throw Error('Teaching is disabled in temporary chat.');
    if(rows.length) localStorage.setItem(key,JSON.stringify(rows));else localStorage.removeItem(key);
  }
  function load(rows) {
    bank.fill(0);
    rows.forEach((r,i)=>{bank.set(decode(r.data),i*67);bank[i*67+65]=i+1;});
  }
  function notice(s='') {$('LabNotice').textContent=s;}
  function summary() {
    $('LabelList').replaceChildren();
    $('LabMemory').hidden=isTemp();
    $('LabPrivacy').textContent=isTemp()?'Temporary chat cannot read or change learned labels.':
      'Teaching saves a numeric summary and label in this browser. Keep private samples out of shared profiles.';
    $('Teach').disabled=$('Label').disabled=isTemp();
    if(isTemp()) return;
    try {
      const rows=read();
      $('LabCount').textContent='Learned labels · '+rows.length+' / 32';
      rows.forEach(r=>{
        const row=el('div','','mc-row');
        row.append(el('span',r.name+' · '+kinds[r.kind]+' × '+decode(r.data)[66]),
          button('Forget',()=>{
            try {
              write(read().filter(a=>a.name!==r.name||a.kind!==r.kind));
              summary();if(current) decide();notice('Removed label for '+kinds[r.kind].toLowerCase()+'.');
            } catch {notice('Could not update local storage.');}
          }));
        $('LabelList').append(row);
      });
    } catch {notice('Saved labels unavailable. Inspection still works.');}
  }
  function decide() {
    let s='Temporary inspection · no saved labels used.';
    if(!isTemp()) {
      try {
        const rows=read();
        load(rows);
        const result=engine.match(32,current.kind),label=result&255,distance=(result>>8)&255;
        const found=rows[label-1];
        s=found?'Closest label “'+found.name+'” · distance '+distance+'/100':
          distance===101?'No examples for this format yet.':'Uncertain match. Try teaching a clearer example.';
        if(found) {
          const linked=rows.filter(r=>r.name===found.name&&r.kind!==current.kind).map(r=>kinds[r.kind]);
          if(linked.length) s+='\nAlso taught as '+linked.join(', ')+'.';
        }
      } catch {s='Labels unavailable on this device.';}
    }
    $('Decision').textContent=s;
    return s;
  }
  function draw(data) {
    const c=$('Plot'),g=c.getContext('2d'),n=64;
    g.clearRect(0,0,c.width,c.height);
    for(let j=0;j<n;j++) {
      if(current.kind===1) {
        g.fillStyle='rgb('+data.slice(3*j,3*j+3).join(',')+')';
        g.fillRect(188+j%8*10,Math.floor(j/8)*10,10,10);continue;
      }
      let high=0,low=255;
      const start=Math.floor(j*data.length/n),end=Math.max(start+1,Math.floor((j+1)*data.length/n));
      for(let i=start;i<end;i++){high=Math.max(high,data[i]);low=Math.min(low,data[i]);}
      g.fillStyle=j%8===0?'#479c63':'#176448';
      g.fillRect(j*7+4,75-high*.27,5,Math.max(3,(high-(current.kind===2?low:0))*.27));
    }
  }
  function reset() {
    serial++;
    if(stopMic) stopMic();
    current=null;
    if(mem) mem.fill(0,engine.data_ptr(),engine.data_ptr()+16384);
    if(bank) bank.fill(0);
    if(engine) mem.fill(0,engine.vector_ptr(),engine.vector_ptr()+64);
    $('Observation').hidden=true;
    $('Label').value='';$('Facts').textContent=$('Decision').textContent='';
    $('Plot').getContext('2d').clearRect(0,0,456,80);
    notice();
  }
  function clearFile() {
    file.value='';selected=null;
    $('FileNote').textContent='Drop a file · up to '+cap/1048576+' MiB';
  }
  function close() {
    reset();clearFile();paste.value='';$('Format').value='auto';
    $('LabelList').replaceChildren();$('LabCount').textContent='Learned labels';
    $('LabDevice').open=$('LabMemory').open=false;
  }
  function open() {
    close();summary();$('Hardware').textContent=device();lab.showModal();
  }
  function explain() {
    const facts=current.facts,decision=$('Decision').textContent,kind=kinds[current.kind];
    if(lab.open) lab.close();
    log('Pulse',facts+'\n\n'+decision,'Local inspection · '+kind);
    close();
  }
  async function analyze(chat=false) {
    reset();
    const id=serial,mode=$('Format').value;
    try {
      if(selected?.size>cap) throw Error('File exceeds the local limit. Choose a smaller sample.');
      const b=selected?new Uint8Array(await selected.arrayBuffer()):new TextEncoder().encode(paste.value);
      if(id!==serial) return;
      const value=await pulseInspect(b,mode,route,cap);
      if(id!==serial) return;
      init();current=value;
      mem.set(value.bytes,engine.data_ptr());
      if(!engine.encode(value.kind,value.bytes.length)) throw Error('Unsupported sample size.');
      mem.fill(0,engine.data_ptr(),engine.data_ptr()+value.bytes.length);
      $('Kind').textContent=kinds[value.kind].toUpperCase()+' / LOCAL ANALYSIS';
      $('Facts').textContent=value.facts;
      draw(value.plot||mem.slice(engine.vector_ptr(),engine.vector_ptr()+64));
      decide();
      $('Observation').hidden=false;
      if(chat) explain();else $('Observation').scrollIntoView({block:'nearest'});
    } catch(e) {
      if(id!==serial) return;
      reset();
      const message=e.name==='Error'?e.message:'Could not decode this file. Try another sample.';
      if(chat){close();log('Pulse',message,'Local inspection');}else notice(message);
    }
  }
  function choose(f) {
    if(!f) return;
    reset();selected=f;paste.value='';
    $('FileNote').textContent=f.name+' · '+f.size+' bytes';
    analyze();
  }
  $('Teach').onclick=()=>{
    if(!current||isTemp()) return;
    const name=$('Label').value.trim().normalize('NFC');
    if(!name||name.length>32||/[\x00-\x1f\u202a-\u202e\u2066-\u2069]/.test(name)) return notice('Enter a short, visible label.');
    try {
      const rows=read(),kind=current.kind;
      let index=rows.findIndex(r=>r.name===name&&r.kind===kind);
      if(index===-1) index=rows.length;
      if(index>=32) return notice('All labels are in use. Forget a label to add another.');
      load(rows);
      if(!engine.teach(32,kind,index+1)) throw Error();
      const data=btoa(String.fromCharCode(...bank.slice(index*67,index*67+67)));
      rows[index]={name,kind,data};write(rows);summary();decide();
      $('Label').value='';notice('Learned “'+name+'” on this device.');
    } catch {notice('Could not save this example. Check browser storage.');}
  };
  // A recording is possible only after a user gesture and browser permission.
  // Convert the short, local recording to the same PCM representation as files.
  const mic=$('Mic');
  mic.hidden=!(navigator.mediaDevices?.getUserMedia && window.MediaRecorder && window.OfflineAudioContext);
  mic.onclick=async()=>{
    if(stopMic) {reset();return;}
    reset();clearFile();paste.value='';$('Format').value='auto';
    const id=serial;
    let stream,rec,timer;
    const stop=()=>{
      clearTimeout(timer);
      if(rec?.state==='recording') rec.stop();
      stream?.getTracks().forEach(t=>t.stop());
      if(stopMic===stop) {
        stopMic=null;mic.textContent='Record 2 s';mic.setAttribute('aria-pressed','false');
      }
    };
    stopMic=stop;mic.textContent='Cancel';mic.setAttribute('aria-pressed','true');
    notice('Waiting for microphone permission…');
    try {
      stream=await navigator.mediaDevices.getUserMedia({audio:true,video:false});
      if(id!==serial||!lab.open||document.hidden) {stop();return;}
      rec=new MediaRecorder(stream);
      const pieces=[];
      const data=new Promise((resolve,reject)=>{
        rec.ondataavailable=e=>pieces.push(e.data);
        rec.onerror=reject;
        rec.onstop=()=>resolve(new Blob(pieces));
      });
      rec.start();timer=setTimeout(stop,2000);
      notice('Recording up to two seconds on this device…');
      const clip=await data;
      stop();
      if(id!==serial) return;
      const ctx=new OfflineAudioContext(1,16000,8000);
      const audio=await ctx.decodeAudioData(await clip.arrayBuffer());
      if(id!==serial) return;
      const n=Math.min(16000,audio.length);
      const bytes=new Uint8Array(44+n),view=new DataView(bytes.buffer);
      const put=(i,s)=>bytes.set(new TextEncoder().encode(s),i);
      put(0,'RIFF');view.setUint32(4,n+36,true);put(8,'WAVEfmt ');
      view.setUint32(16,16,true);view.setUint16(20,1,true);view.setUint16(22,1,true);
      view.setUint32(24,8000,true);view.setUint32(28,8000,true);
      view.setUint16(32,1,true);view.setUint16(34,8,true);put(36,'data');view.setUint32(40,n,true);
      const samples=audio.getChannelData(0);
      for(let i=0;i<n;i++) bytes[i+44]=Math.max(0,Math.min(255,Math.round(128+127*samples[i])));
      choose(new File([bytes],'Recording.wav',{type:'audio/wav'}));
    } catch {
      if(id===serial) notice('Microphone unavailable. You can choose a PCM WAV file instead.');
    } finally {stop();}
  };
  document.addEventListener('visibilitychange',()=>{if(document.hidden && stopMic) reset();});
  window.addEventListener('pagehide',()=>{if(stopMic) reset();});
  $('Inspect').onclick=open;
  $('Pick').onclick=()=>file.click();
  file.onchange=()=>choose(file.files[0]);
  $('Drop').ondragover=e=>e.preventDefault();
  $('Drop').ondrop=e=>{e.preventDefault();choose(e.dataTransfer.files[0]);};
  $('Format').onchange=()=>reset();
  paste.oninput=()=>{reset();clearFile();};
  $('Analyze').onclick=()=>analyze();
  $('LabClose').onclick=()=>lab.close();
  lab.onclose=close;
  $('Explain').onclick=explain;
  function handle(s) {
    if(/^\/device$|^(?:check|show) (?:my )?hardware[?.]?$/i.test(s)) {
      log('Pulse',device(),'Device report');return true;
    }
    if(/^\/inspect$/i.test(s)) {open();return true;}
    const m=s.match(/^\/(inspect|bits|series|code|bytes|text)\s+([\s\S]+)$/i)||
      s.match(/^(?:what comes next|continue the pattern)\s*[:?]?\s*()([-+\d.,\s]+)\??$/i);
    if(!m) return false;
    close();paste.value=m[2];$('Format').value=m[1]?m[1].toLowerCase().replace('inspect','auto'):'series';
    analyze(true);return true;
  }
  return {handle,clear:()=>{close();if(!isTemp()) localStorage.removeItem(key);}};
}
