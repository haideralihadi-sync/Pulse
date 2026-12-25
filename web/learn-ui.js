// Research has its own permission. A learning run never enables chat search.
function setupLearning({$,el,button,link,log,webCard,internet,storeOK,isTemp,occupied,render}) {
  const dialog=$('Learning'),key='mote.learn.1';
  const storage={
    read() {try {if(storeOK()) return JSON.parse(localStorage.getItem(key));} catch {}},
    write(data) {
      if(isTemp()) return false;
      try {localStorage.setItem(key,JSON.stringify(data));return true;}
      catch {return false;}
    }
  };
  const archive=pulseArchive(internet);
  const create=()=>pulseExplorer({internet,storage,archive,occupied,changed:update});
  let learner=create();
  let active=false,library='',origin=archive.mac?'mac':'browser',macStatus=null,revision=0,offset=0;
  const plural=(n,word)=>n+' '+word+(n===1?'':'s');
  function notice(message='') {
    $('ArchiveNotice').hidden=!message;
    $('ArchiveNotice').textContent=message;
  }
  function totals() {
    $('ArchiveCount').textContent=origin==='mac'?(macStatus?plural(macStatus.count,'lesson'):'On this Mac'):plural(archive.count,'lesson');
    $('ClearLearn').hidden=(!archive.count&&!learner.state().entries.length)||!$('ConfirmLearn').hidden;
  }
  function archiveError() {notice('Browser archive unavailable. Check storage permissions and free disk space.');}
  archive.restore(learner.state().entries).then(()=>{totals();pulseSync({$,archive,isTemp,totals});},archiveError);
  async function mac(action='status') {
    if(!archive.mac||isTemp()) return;
    $('MacToggle').disabled=true;
    try {
      const s=await archive.desktop(action);
      if(isTemp()) return;
      macStatus=s;
      $('MacCount').textContent=s.paused?'Paused':'Scheduled';
      const when=s.last?new Date(s.last.at).toLocaleString():'';
      const retry=s.due>Date.now()/1000+610?' Next check after '+new Date(s.due*1000).toLocaleString()+'.':'';
      $('MacInfo').textContent=(s.paused?'Paused. ':'Checks every minute while awake and logged in. ')+
        (s.last?'Latest lesson · '+s.last.term+' · '+when+'. ':'')+
        (s.note?.startsWith('Saved ')?'':s.note||'')+retry;
      $('MacToggle').hidden=false;
      $('MacToggle').textContent=s.paused?'Resume on Mac':'Pause on Mac';totals();
    } catch {
      $('MacCount').textContent='Unavailable';$('MacToggle').hidden=true;
      $('MacInfo').textContent='Reconnect using Open Pulse.html on this Mac.';
    } finally {$('MacToggle').disabled=false;}
  }
  function hideResults() {
    revision++;offset=0;$('Older').replaceChildren();$('Nav').hidden=true;notice();
  }
  function select(type) {
    origin=type;hideResults();totals();
    $('Disk').setAttribute('aria-pressed',String(type==='mac'));
    $('Local').setAttribute('aria-pressed',String(type==='browser'));
  }
  async function browse(start) {
    if(isTemp()) return;
    const id=++revision;
    notice('Looking in the archive…');
    try {
      const rows=await archive.read(origin,$('Filter').value.trim(),start);
      if(isTemp()||id!==revision) return;
      offset=start;
      $('Older').replaceChildren(...rows.map(lesson));
      $('Nav').hidden=false;$('Prev').disabled=!start;$('Next').disabled=rows.length<12;
      notice(rows.length?'Lessons '+(start+1)+'–'+(start+rows.length)+' · includes earlier versions':'No matching lessons on this page.');
    } catch {if(id===revision) notice('Could not read this archive. Check the connection or storage.');}
  }
  $('Mac').hidden=$('ArchiveTabs').hidden=!archive.mac;
  $('MacToggle').onclick=()=>mac(macStatus?.paused?'resume':'pause');
  $('MacRefresh').onclick=()=>mac();
  $('Browse').onsubmit=e=>{e.preventDefault();browse(0);};
  $('Disk').onclick=()=>select('mac');$('Local').onclick=()=>select('browser');
  $('Prev').onclick=()=>browse(Math.max(0,offset-12));$('Next').onclick=()=>browse(offset+12);
  $('Hide').onclick=hideResults;
  $('Filter').oninput=hideResults;
  function remove(term) {
    hideResults();
    learner.forget(term);
    archive.remove(term).then(totals,archiveError);
  }
  function clear() {
    hideResults();learner.clear();
    archive.remove().then(totals,archiveError);
  }
  function lesson(entry) {
    const box=el('details','','mc-lesson'),title=el('summary',entry.term);
    title.append(el('small',plural(entry.sources.length,'source')));
    box.append(title);
    const origin=entry.parent?'From '+entry.parent+' · ':'';
    box.append(el('p',origin+new Date(entry.at).toLocaleString()+' · Unverified excerpts'));
    for(const s of entry.sources) {
      const proof=el('section','','mc-proof');
      proof.append(link(s.title,s.url),el('div',s.text),el('small',new URL(s.url).hostname));
      box.append(proof);
    }
    if(entry.next.length) box.append(el('p','Related topics · '+entry.next.slice(0,4).join(', ')));
    const controls=el('div','','mc-actions mc-vote');
    const read=button('View in chat',()=>{dialog.close();webCard(entry,true,'',true);});
    controls.append(read);
    if(!entry.origin) for(const [vote,label] of [[1,'Helpful'],[-1,'Less like this']]) {
      const b=button(label,()=>learner.rate(entry.term,vote));
      b.setAttribute('aria-pressed',String(entry.rating===vote)); controls.append(b);
    }
    if(entry.origin!=='mac') controls.append(button('Forget topic',()=>remove(entry.term),'mc-danger'));
    box.append(controls);box.dataset.term=entry.term;
    return box;
  }
  function display(s) {
    $('LearnSetup').hidden=s.running;$('LearnPause').hidden=!s.running;
    $('Phase').textContent=s.status;
    $('Quota').textContent=s.attempts+' searches today';
    $('Topic').textContent=s.running?s.selected?.term||'Choosing a topic':s.done?plural(s.done,'topic')+' studied':'Explore the web';
    const time=s.nextAt?new Date(s.nextAt).toLocaleTimeString([],{hour:'2-digit',minute:'2-digit',second:'2-digit'}):'';
    $('Reason').textContent=s.running?[s.selected?.reason,time?'Next check at '+time:'',s.limit?s.done+' of '+s.limit+' topics':plural(s.done,'topic')+' studied'].filter(Boolean).join(' · '):
      'Pulse follows related topics and learns to recognize them in your questions.';
    $('Problem').textContent=[s.lastError,(!s.persisted||!storeOK())?'Storage unavailable. Changes may not survive a reload.':''].filter(Boolean).join(' ');
    $('Inventory').textContent=plural(s.entries.length,'topic')+' · '+plural(s.sourceCount,'source');
    $('Capacity').textContent='Older lessons stay in the browser archive. Forgetting a topic removes all of its browser versions.';
    totals();
    // Keep expanded topics and keyboard focus intact while the timer runs.
    const signature=JSON.stringify(s.entries);
    if(library===signature) return;
    const shelf=$('Lessons'),open=new Set([...shelf.querySelectorAll('details[open]')].map(d=>d.dataset.term));
    const focus=document.activeElement,term=focus?.closest('.mc-lesson')?.dataset.term;
    shelf.replaceChildren(...s.entries.map(e=>{const d=lesson(e);d.open=open.has(e.term);return d;}));
    if(term) [...shelf.querySelectorAll('button')].find(b=>b.closest('details').dataset.term===term && b.textContent===focus.textContent)?.focus({preventScroll:true});
    library=signature;
  }
  function update() {
    const s=learner.state(),on=s.running&&!isTemp();
    $('Learn').disabled=isTemp();$('Learn').setAttribute('aria-pressed',String(on));
    $('LearnLabel').textContent=on?'Learning':'Learn';
    $('Progress').hidden=!active||isTemp();
    $('Activity').textContent=isTemp()?'':s.status+' · '+(on&&s.selected?s.selected.term:plural(s.done,'topic')+' studied');
    $('StopLearn').hidden=!on;
    if(dialog.open&&!isTemp()) display(s);
    render(on);
  }
  function open(topic='') {
    if(isTemp()) return;
    $('Seed').value=topic;$('LearnError').textContent='';$('ConfirmLearn').hidden=true;
    display(learner.state());select(origin);dialog.showModal();dialog.scrollTop=0;mac();
  }
  $('Learn').onclick=$('Activity').onclick=()=>open();
  $('LearnClose').onclick=()=>dialog.close();
  $('LearnSetup').onsubmit=e=>{
    e.preventDefault();if(isTemp()) return;
    $('LearnError').textContent='';
    try {
      learner.start($('Seed').value,Number($('Run').value));
      active=true;$('Seed').value='';update();dialog.scrollTop=0;
    } catch(err) {$('LearnError').textContent=err.message;}
  };
  $('Run').onchange=()=>{
    $('Pace').textContent=($('Run').value==='0'?'Three topics to start, then one every minute. ':'A few seconds between topics. ')+
      'This session needs a visible tab. The Mac worker runs separately.';
  };
  $('Run').onchange();
  const pause=()=>{if(learner.state().running) learner.pause();};
  $('LearnPause').onclick=$('StopLearn').onclick=pause;
  $('ClearLearn').onclick=()=>{$('ConfirmLearn').hidden=false;$('ClearLearn').hidden=true;};
  $('KeepLearn').onclick=()=>{$('ConfirmLearn').hidden=true;update();};
  $('RemoveLearn').onclick=()=>{active=false;$('ConfirmLearn').hidden=true;clear();};
  const wake=()=>learner.wake();
  document.addEventListener('visibilitychange',wake);
  for(const type of ['online','offline']) window.addEventListener(type,wake);
  window.addEventListener('pagehide',pause);
  // Avoid replacing another tab's recent lessons or undoing a deletion.
  window.addEventListener('storage',e=>{
    if(e.key!==key && e.key!==null) return;
    const running=learner.state().running;
    pause();learner=create();
    if(running) learner.pause('Paused · another tab updated');
    else update();
  });
  function reset(erase) {
    if(dialog.open) dialog.close();
    active=false;pause();
    if(erase&&!isTemp()) clear();
    hideResults();$('Filter').value='';
    $('Seed').value='';$('Lessons').replaceChildren();library='';
    update();
  }
  function answer(term) {
    if(isTemp()||internet.privateQuery(term)) return false;
    const match=learner.predict(term);
    if(!match) return false;
    const note=match.named?'':'Possible match based on '+match.hits.slice(0,5).map(t=>'“'+t+'”').join(', ')+'.';
    webCard(match.entry,true,note,true);return true;
  }
  function command(query) {
    if(!/^(?:what (?:have you learned|did you learn)(?: online)?|(?:start |open )?self[- ]learning|show (?:saved |learned )?topics|(?:pause|stop) learning)[?!.]?$/i.test(query)) return false;
    if(isTemp()) log('Pulse','Self-learning is off in temporary chat.');
    else if(/^(?:pause|stop)/i.test(query)) {
      pause();
      if(archive.mac) {
        open();
        archive.desktop('pause').then(()=>mac(),()=>notice('Could not pause the Mac worker. Check the launcher.'));
      } else log('Pulse','Learning in this tab is paused.');
    }
    else open();
    return true;
  }
  return {reset,open,answer,pause,command,running:()=>learner.state().running,
    hasArchive:()=>!isTemp()&&(archive.mac||archive.count>learner.state().entries.length),
    find:q=>archive.find(q),neighbors:t=>learner.neighbors(t),forget:remove};
}
