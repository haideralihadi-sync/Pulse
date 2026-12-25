function launchChat() {
  'use strict';
  const $=id=>document.getElementById('mc'+id), app=document.getElementById('chatApp');
  const el=(tag,text='',cls='')=>{
    const e=document.createElement(tag); e.className=cls; e.textContent=text; return e;
  };
  const warn=text=>{ $('Warn').textContent=text; $('Warn').hidden=!text; };
  const decode=data=>Uint8Array.from(atob(data),v=>v.charCodeAt(0));
  const enc=new TextEncoder(), dec=new TextDecoder();
  const model=new WebAssembly.Module(decode('__CHAT_WASM__'));
  const normal=new WebAssembly.Instance(model).exports;
  const language=loadPulseLanguage('__LANGUAGE__');
  const openStudy=document.getElementById('study')?setupStudy(language):null;
  const storage='mote.chat.1', input=$('Input'), dialog=$('Dialog');
  let engine=normal, temp=false, transient=false, suffix='', items=[];
  let adapter=language.personal(), normalAdapter=adapter;
  let tools;
  function relearn() {
    adapter=language.personal();
    if(!temp) normalAdapter=adapter;
    for(const item of items) if(item.kind!==7) adapter.observe(item.key+' '+item.value);
  }
  const mem=()=>new Uint8Array(engine.memory.buffer);
  const text=ptr=>ptr?dec.decode(mem().subarray(ptr,mem().indexOf(0,ptr))):'';
  const info=id=>engine.info(id);
  const put=(s,max=info(7))=>{
    const bytes=enc.encode(s);
    if (bytes.length>max || s.includes('\0')) return false;
    mem().set(bytes,engine.input()); mem()[engine.input()+bytes.length]=0;
    return true;
  };
  function snapshot() {
    engine.save();
    return mem().slice(engine.input(),engine.input()+info(8));
  }
  function load(bytes) {
    if (bytes.length!==info(8)) return false;
    mem().set(bytes,engine.input());
    return engine.load(bytes.length);
  }
  function persist(message='') {
    const prior=items;
    refresh();
    if(!message || prior.some(a=>a.kind!==7 && !items.some(b=>a.i===b.i && a.key===b.key && a.value===b.value))) relearn();
    else if(info(3)!==6 && info(3)!==7 && !/^forget /i.test(message)) adapter.observe(message);
    if (!temp && !transient) {
      try {
        const data=btoa(String.fromCharCode(...snapshot()));
        localStorage.setItem(storage,data);
        localStorage.setItem(storage+'.personal',[data.slice(0,16),adapter.seen,btoa(String.fromCharCode(...adapter.bytes))].join('.'));
      }
      catch { transient=true; warn('Local save unavailable. Export your memory before leaving.'); }
    }
  }
  function button(title,fn,cls='') {
    const b=el('button',title,cls);
    b.type='button'; b.onclick=fn; return b;
  }
  function record(item) {
    const btn=button(item.value || 'Answer this question',()=>edit(item));
    btn.prepend(el('small',item.key));
    btn.title=item.key+(item.value?' · '+item.value:'');
    return btn;
  }
  function refresh() {
    items=[];
    for (let i=0;i<info(1);++i) if (engine.kind(i)) {
      const kind=engine.kind(i), subject=text(engine.key(i)), value=text(engine.value(i));
      const key=kind!==7?subject:value==='where'?'Where is '+subject+'?':value==='can'?'What can '+subject+' do?':subject;
      items.push({i,kind,key,value:kind===7?'':value});
    }
    const saved=items.filter(t=>t.kind!==7), gaps=items.filter(t=>t.kind===7);
    $('Count').textContent=items.length+' / '+info(1);
    $('Size').textContent=(info(0)/1024).toFixed(2)+' KiB';
    $('Stats').textContent=info(6)+' messages · '+saved.length+' saved items';
    $('Meter').replaceChildren(...Array.from({length:info(1)},(_,i)=>el('i','',i<items.length?'used':'')));
    $('Mini').replaceChildren(...saved.slice(-4).reverse().map(record));
    if (!saved.length) $('Mini').append(el('p','Facts you share will appear here. You can edit or forget them at any time.'));
    $('GapBox').hidden=!gaps.length;
    $('Gaps').replaceChildren(...gaps.map(item=>button(item.key+' →',()=>edit(item))));
    const name=saved.find(t=>t.key.toLowerCase()==='my name')?.value;
    $('Greeting').textContent=temp?'Temporary chat':name && name.length<=24?`Hello, ${name}.`:'What’s on your mind?';
    $('Intro').textContent=temp?'This chat starts blank. Its memory is discarded when you leave temporary mode.':
      'I learn from your messages and remember what you teach me on this device.';
    $('Private').setAttribute('aria-checked',String(temp));
    $('Save').textContent=temp?'Temporary memory':transient?'Session only':'Learning on this device';
    $('Private').title=temp?'End temporary chat and return to saved memory':'Open a temporary chat with blank memory';
    complete();
  }
  function modal(title,hint,buttons) {
    $('Title').textContent=title; $('Hint').textContent=hint;
    $('Details').replaceChildren(); $('Error').textContent='';
    $('Controls').replaceChildren(...buttons);
    if (!dialog.open) dialog.showModal();
  }
  function confirmAction(title,hint,action,fn) {
    modal(title,hint,[button('Cancel',()=>dialog.close()),button(action,()=>{dialog.close();fn();},'mc-primary')]);
  }
  function edit(item) {
    const area=el('textarea');
    area.value=item.value; area.setAttribute('aria-label','Memory value');
    const save=()=>{
      const value=area.value.trim();
      if (!value || !put(value,info(2)) || !engine.edit(item.i)) {
        $('Error').textContent=`Use one line of up to ${info(2)} bytes and avoid sensitive information.`;return;
      }
      dialog.close(); persist(); invalidateActions();
      log('Pulse',`I’ll remember “${item.key}” — ${value}`,'Updated');
    };
    const forget=()=>confirmAction('Forget this item?',item.key+' will be removed. Word suggestions will also reset.','Forget',()=>{
      engine.forget(item.i); newThread(); persist();
    });
    modal(item.kind===7?'Teach an answer':'Edit memory',item.key,[
      button('Save',save,'mc-primary'),button('Forget',forget,'mc-danger'),button('All memory',manage)]);
    $('Details').append(area); area.focus();
  }
  function manage() {
    const buttons=[button('Export',download),button('Import',()=>$('Import').click())];
    if (openStudy) buttons.push(button('Quran study',()=>{dialog.close();openStudy();}));
    if (!temp) buttons.push(button('Saved research',tools.manage));
    if (!$('Studio').hidden) buttons.push(button('Learning studio',()=>{dialog.close();studio(true);}));
    buttons.push(button('Erase memory',()=>confirmAction('Erase chat memory?',
        'This clears the transcript, saved facts, questions, learned completions, inspection labels, web lessons, search cache and relevance ratings for this mode. Studio data stays.','Erase',()=>{
          engine.reset(); tools.reset(true); newThread(); relearn();
          if (!temp) {
            try { inspector.clear(); localStorage.removeItem(storage); localStorage.removeItem(storage+'.personal'); transient=false; warn(''); }
            catch { warn('Could not remove browser storage. Clear site data to remove an older copy.'); }
          }
          refresh();
        }),'mc-danger'));
    modal('Chat memory',`${items.length}/${info(1)} slots · ${info(0).toLocaleString('en-US')} bytes · ${info(6)} messages. `+
      (temp?'These items are temporary. ':'Only learned items and word patterns persist. ')+
      'The 4 KiB local model has trained on '+adapter.seen.toLocaleString('en-US')+' character predictions. It rebuilds from saved items after edits and imports. '+
      'Choose an item to edit it. Exports are unencrypted.',buttons);
    $('Details').replaceChildren(...items.map(record));
    if (!items.length) $('Details').append(el('p','No facts or questions yet.'));
  }
  function download() {
    const url=URL.createObjectURL(new Blob([snapshot()],{type:'application/octet-stream'}));
    const link=el('a'); link.href=url; link.download='memory.mchat'; link.click();
    setTimeout(()=>URL.revokeObjectURL(url),10000);
  }
  $('Import').onchange=async()=>{
    const f=$('Import').files[0]; $('Import').value='';
    if (!f) return;
    if (f.size!==info(8)) { $('Error').textContent=`Choose a standard ${info(8)}-byte .mchat file.`; return; }
    try {
      const bytes=new Uint8Array(await f.arrayBuffer());
      confirmAction('Replace chat memory?','Import replaces this chat memory and starts a fresh conversation.','Import',()=>{
        if (!load(bytes)) {manage();$('Error').textContent='Invalid chat file. Current memory kept.'; return;}
        newThread();persist();
      });
    } catch { $('Error').textContent='Could not read this file.'; }
  };
  function newThread() {
    tools?.reset();
    engine.fresh();
    $('Feed').replaceChildren(); app.classList.add('empty');
    input.value=''; refresh();
    if (innerWidth>850) input.focus();
  }
  function invalidateActions() { $('Feed').querySelectorAll('.mc-actions').forEach(node=>node.remove()); }
  function log(who,message,tag='',buttons=[]) {
    const feed=$('Feed'), user=who!=='Pulse';
    app.classList.remove('empty');
    const row=el('div','','mc-msg'+(user?' mc-user':''));
    if (!user) {
      const name=el('div','','mc-name');
      name.innerHTML='<svg><use href="#mc-logo"/></svg>Pulse';
      if (tag) name.append(el('small',tag));
      row.append(name);
    }
    row.append(el('div',message));
    if (buttons.length) {
      const controls=el('div','','mc-actions');
      controls.append(...buttons); row.append(controls);
    }
    feed.append(row);
    while (feed.children.length>48) feed.firstElementChild.remove();
    feed.scrollTop=feed.scrollHeight;
    return row;
  }
  function draft(message) {
    input.value=message; complete(); input.focus();
    input.setSelectionRange(message.length,message.length);
  }
  function send(message) {
    message=message.trim();
    if (inspector.handle(message)) {
      input.value='';complete();return;
    }
    if (!message || !put(message)) return;
    if (!transient) warn('');
    const eligible=!engine.private_input() && !/^(?:don['’]t|do not) remember\b/i.test(message);
    if(tools.intercept(message,eligible)) return;
    const request=eligible && message.match(/^(?:draft|write|compose)(?: a)?(?: new)? sentence(?: about (.*?))?[.!?]?$/i);
    if(request) {
      const line=composePulseSentence(items,request[1]||'',adapter);
      input.value='';complete();invalidateActions();log('You',message);
      log('Pulse',line||'I need overlapping examples. Send “Remember We walk through green fields” and “Remember They walk through quiet streets” separately. Then try “Draft a sentence about fields”.',line?'Draft from memory · check wording':'Learning from examples');
      return;
    }
    const ptr=engine.send();
    if (!ptr) { warn('Please enter a message with words or numbers.');return; }
    const answer=text(ptr), type=info(3), source=info(4);
    if (type===8) {newThread();}
    input.value='';
    persist(message);
    invalidateActions();
    if (type!==8) log('You',type===6?'[Skipped sensitive message]':message);
    const match=(type===5 && answer.startsWith("I don't know yet.") || type===0 && answer.startsWith("I'm not sure")) && relatedAnswer(items,message);
    if(match) {
      const controls=[button('Review example',()=>edit(match))];
      if(type===5) controls.push(button('Use this answer',()=>draft('Answer: '+match.value)),button('Teach another answer',()=>draft('Answer: ')));
      log('Pulse','You taught me “'+match.key+'”. Does this answer fit?\n\n'+match.value,'Possible match',controls);
      return;
    }
    if(eligible && ((type===5 && answer.startsWith("I don't know")) || (type===0 && answer.startsWith("I'm not sure"))) && tools.fallback(message)) return;
    const buttons=[], item=items.find(t=>t.i===source);
    const tag=['','Learned locally','From memory','Linked facts','Calculated','Open question','Skipped','Memory limit','Forgotten','','Inferred pattern'][type];
    if (type===10) buttons.push(button('Show evidence',()=>send('Why?')),button('Correct prediction',()=>draft('Actually, it is ')));
    if (type===1 && /Ride 2 = 9/i.test(message)) buttons.push(button('Predict Ride 10',()=>send('What is Ride 10?')));
    else if (type===1 && /Pip is a bird/i.test(message)) buttons.push(button('What can Pip do?',()=>send('What can Pip do?')));
    else if (type===1 && item?.kind===2) buttons.push(button('Find it',()=>send(`Where is ${item.key}?`)));
    else if (type===1) buttons.push(button('Review memory',manage));
    if ((type===2 || type===3) && item) buttons.push(button('How do you know?',()=>send('Why?')));
    if (type===5) buttons.push(button('Teach an answer',()=>draft('Answer: ')));
    if (type===7) buttons.push(button('Manage memory',manage));
    if (type===9 || (type===1 && item?.kind===4)) buttons.push(button('Draft a sentence',()=>send('Draft a sentence')));
    if (type===9 && openStudy) buttons.push(button('Search the Quran',()=>openStudy()));
    if (type===4) buttons.push(button('Double it',()=>send('Double it')));
    if (item && type!==3) buttons.push(button('Correct',()=>edit(item)));
    log('Pulse',answer,tag,buttons);
    if (innerWidth>850) input.focus();
  }
  function complete() {
    input.style.height='auto'; input.style.height=Math.min(input.scrollHeight+2,130)+'px';
    const n=enc.encode(input.value).length;
    $('Length').textContent=n>250?n+' / '+info(7)+' B':'';
    $('Send').disabled=n>info(7)||!input.value.trim();
    suffix=input.value && put(input.value)?text(engine.suggest()):'';
    const partial=input.value.match(/[\p{L}\p{M}]{2,}$/u)?.[0];
    if(!suffix && partial && n<=info(7) && !engine.private_input()) {
      const candidates=new Set();
      for(const item of items) if(item.kind!==7) {
        for(const w of item.value.match(/[\p{L}\p{M}]+/gu)||[]) {
          if(w.length>partial.length && w.toLowerCase().startsWith(partial.toLowerCase())) candidates.add(w.slice(partial.length));
        }
      }
      let high=-Infinity;
      for(const tail of candidates) {
        const score=adapter.score(input.value.slice(-8),tail);
        if(score>high) { high=score;suffix=tail; }
      }
    }
    $('Suggest').hidden=!suffix;
    $('Save').hidden=!!suffix;
    $('Suggest').textContent='↹  '+suffix;
    $('Suggest').title='Complete from your learned word patterns';
  }
  $('Suggest').onclick=()=>draft(input.value+suffix+' ');
  input.oninput=complete;
  input.onkeydown=e=>{
    if (e.isComposing) return;
    if (e.key==='Tab' && suffix && !e.shiftKey) {e.preventDefault();$('Suggest').click();}
    if (e.key==='Enter' && !e.shiftKey) {e.preventDefault();$('Send').click();}
  };
  $('Form').onsubmit=e=>{e.preventDefault();send(input.value);};
  $('New').onclick=$('Plus').onclick=newThread;
  $('Private').onclick=()=>{
    const switchMode=()=>{
      temp=!temp;
      engine=temp?new WebAssembly.Instance(model).exports:normal;
      adapter=temp?language.personal():normalAdapter;
      newThread();
    };
    if (!app.classList.contains('empty') || temp) confirmAction(temp?'End temporary chat?':'Start a temporary chat?',
      temp?'Discard this conversation and return to your saved memory.':'Clear this transcript and use separate, temporary memory. Your saved facts stay intact.',
      temp?'End temporary chat':'Continue',switchMode);
    else switchMode();
  };
  $('Manage').onclick=$('Pocket').onclick=manage;
  $('Close').onclick=()=>dialog.close();
  app.querySelectorAll('[data-prompt]').forEach(btn=>btn.onclick=()=>draft(btn.dataset.prompt));
  const studioPage=document.getElementById('studioPage');
  function studio(open) {
    app.hidden=open; studioPage.hidden=!open;
    if (open) window.dispatchEvent(new Event('resize'));
    else complete();
  }
  if (studioPage) {
    $('Studio').hidden=false; $('Studio').onclick=()=>studio(true);
    document.getElementById('backToChat').onclick=()=>studio(false);
  }
  /* Dotted, folded sphere drawn once. All visual assets are local. */
  function orb() {
    const canvas=el('canvas'),dots=[];
    canvas.width=420; canvas.height=320;
    const ctx=canvas.getContext('2d',{willReadFrequently:true});
    if(!ctx) { $('Orb').hidden=true; return; }
    for(let j=1;j<57;j++) {
      const t=j*Math.PI/57;
      for(let i=0;i<104;i++) {
        const u=i*Math.PI/52+.2*Math.sin(t*4);
        const r=115+10*Math.sin(t*6+u*3)+6*Math.sin(7*u+t);
        const x=r*Math.sin(t)*Math.cos(u),y=r*Math.cos(t),z=r*Math.sin(t)*Math.sin(u);
        dots.push([x*.87-y*.49,y*.87+x*.49,z]);
      }
    }
    dots.sort((a,b)=>a[2]-b[2]);
    for(const [x,y,z] of dots) {
      const near=(z+135)/270, light=Math.max(0,Math.min(1,.5+(x-y)/270));
      ctx.beginPath();ctx.arc(210+x,158+y,1+1.7*near,0,Math.PI*2);
      ctx.fillStyle=`hsla(${164-light*84},${48+light*29}%,${21+light*34}%,${.13+.87*near**2})`;
      ctx.fill();
    }
    $('Orb').style.backgroundImage='url('+canvas.toDataURL()+')';
  }
  try {
    const data=localStorage.getItem(storage);
    if (data && !load(decode(data))) throw new Error();
  } catch {
    transient=true; warn('Local memory unavailable or unreadable. Export this session to keep it.');
  }
  const inspector=setupInspector({$,el,button,log,decode,isTemp:()=>temp});
  tools=setupPulseTools({$,el,button,modal,dialog,input,log,warn,complete,invalidateActions,openStudy,isTemp:()=>temp,storeOK:()=>!transient});
  orb(); refresh(); relearn();
  if(!transient) {
    try {
      const [signature,n,weights]=(localStorage.getItem(storage+'.personal')||'').split('.');
      if(signature && signature===localStorage.getItem(storage)?.slice(0,16)) adapter.restore(Number(n),decode(weights));
    } catch { /* A missing or corrupt secondary file leaves the replayed model intact. */ }
  }
  if(openStudy) {
    $('Quran').hidden=$('Study').hidden=false;
    $('Calculate').hidden=true;
    $('Quran').onclick=$('Study').onclick=()=>openStudy();
    if(location.hash==='#quran') openStudy();
  }
}
try { launchChat(); }
catch (e) {
  const message=document.getElementById('mcWarn');
  message.textContent='Chat could not start. Please use a browser with JavaScript and WebAssembly enabled. '+e.message;
  message.hidden=false;
}
