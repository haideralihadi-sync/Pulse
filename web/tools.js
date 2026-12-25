function setupPulseTools({$,el,button,modal,dialog,input,log,warn,complete,invalidateActions,openStudy,isTemp,storeOK}) {
  const qa=typeof createQuranAssistant==='function'?createQuranAssistant(openStudy):null;
  const internet=pulseResearch();
  const dataKey='mote.tools.1';
  let cache=[],ratings=[],auto=false,focus=false,thread=null,busy=null;
  if(storeOK()) try {
    const data=JSON.parse(localStorage.getItem(dataKey)||'{}');
    if(Array.isArray(data.cache)) cache=data.cache.filter(internet.valid).slice(0,12);
    if(Array.isArray(data.ratings)) ratings=data.ratings.filter(t=>t && typeof t.key==='string'&&typeof t.ref==='string'&&Math.abs(t.vote)===1).slice(0,32);
  } catch { /* Keep ordinary chat usable if optional data is corrupt. */ }
  function save() {
    if(isTemp()||!storeOK()) return;
    try {
      while(cache.length && new TextEncoder().encode(JSON.stringify(cache)).length>24576) cache.pop();
      if(cache.length||ratings.length) localStorage.setItem(dataKey,JSON.stringify({cache,ratings}));
      else localStorage.removeItem(dataKey);
    } catch {warn('Could not update saved research. Check browser storage.');}
  }
  function render(learning=learner.running()) {
    $('Web').textContent=auto?'Web on':learning?'Chat web off':'Web off';
    $('Web').setAttribute('aria-pressed',String(auto));
    $('Web').disabled=isTemp();
    $('Web').title=isTemp()?'Web search is disabled in temporary chat':'Configure optional web search';
    $('Ask').hidden=!qa;
    $('Ask').setAttribute('aria-pressed',String(focus));
    input.placeholder=focus?'Ask about the Quran…':auto?'Ask Pulse · web search enabled…':'Message Pulse…';
    $('Status').textContent=learning?'Learning online':auto?'Web enabled':'Offline';
  }
  function cancel() {
    if(busy) {busy.controller.abort();busy.node.remove();busy=null;}
  }
  function reset(erase=false) {
    cancel();thread=null;auto=focus=false;learner.reset(erase);
    if(erase&&!isTemp()) {cache=[];ratings=[];save();}
  }
  function start(text) {
    cancel();
    const node=log('Pulse',text,'Working',[button('Stop',()=>cancel())]);
    return busy={node,controller:new AbortController()};
  }
  function finish(task) {
    if(busy!==task) return false;
    task.node.remove();busy=null;return true;
  }
  function begin(message) {
    cancel();invalidateActions();input.value='';complete();log('You',message);
    if(innerWidth>850) input.focus();
  }
  function link(title,url) {
    const a=el('a',title);a.href=url;a.target='_blank';a.rel='noreferrer noopener';return a;
  }
  function reveal(row) {
    const feed=$('Feed');
    feed.scrollTop=feed.scrollHeight;
    if(row.offsetHeight>feed.clientHeight-24) feed.scrollTop+=row.getBoundingClientRect().top-feed.getBoundingClientRect().top-10;
  }
  function inspect(r,context=false) {
    const d=qa.verse(r);
    if(!d) return;
    const buttons=[button(context?'Single ayah':'Read in context',()=>inspect(r,!context))];
    if(openStudy) buttons.push(button('Word by word',()=>{dialog.close();openStudy(r);}));
    modal('Quran '+r,'Arabic text from Tanzil · English translation by M. M. Pickthall',buttons);
    const panel=$('Details');
    for(const v of context?qa.neighbors(r):[d]) {
      const section=el('section','',v===d?'mc-verse selected':'mc-verse');
      const ar=el('div',v.text);ar.lang='ar';ar.dir='rtl';
      section.append(el('b',v.ref),ar,el('p',v.translation));
      panel.append(section);
    }
    const sources=el('details','','mc-attribution');
    sources.append(el('summary','Edition and notices'),link('Tanzil','http://tanzil.info'),document.createTextNode(' · '),
      link('Quranic Arabic Corpus','https://corpus.quran.com/'),el('pre',qa.notices));
    panel.append(sources);dialog.scrollTop=0;
  }
  function citations(result,offset=0) {
    const page=result.rows.slice(offset,offset+3);
    const row=log('Pulse',offset?'':result.message,result.label);
    for(const entry of page) {
      const box=el('section','','mc-proof');
      if(entry.quote) box.append(el('small','Pickthall translation'),el('div',entry.quote));
      else box.append(el('small',entry.kind||'Study paraphrase'),el('div',entry.summary));
      const controls=el('div','','mc-cites');
      for(const r of entry.refs) controls.append(button(r,()=>inspect(r),'mc-ref'));
      if(result.key&&!isTemp()) {
        const r=entry.refs[0],votes=el('span','','mc-vote');
        function rate(vote) {
          if(isTemp()) return;
          const previous=ratings.find(x=>x.key===result.key&&x.ref===r);
          ratings=ratings.filter(x=>x!==previous);
          if(vote!==previous?.vote) ratings.unshift({key:result.key,ref:r,vote});
          ratings=ratings.slice(0,32);save();update();
        }
        const up=button('Helpful',()=>rate(1)),down=button('Less relevant',()=>rate(-1));
        function update() {
          const value=ratings.find(x=>x.key===result.key&&x.ref===r)?.vote;
          up.setAttribute('aria-pressed',String(value===1));
          down.setAttribute('aria-pressed',String(value===-1));
        }
        votes.append(up,down);update();controls.append(votes);
      }
      box.append(controls);row.append(box);
    }
    const controls=el('div','','mc-actions');
    const next=offset+page.length;
    thread={result,next,page};
    if(next<result.rows.length) controls.append(button('More ayahs',()=>{invalidateActions();citations(result,next);}));
    if(page.length) controls.append(button('Read in context',()=>inspect(page[0].refs[0],true)));
    if(page.length && !page.some(x=>x.kind==='Parallel wording')) {
      const related=qa.parallel(qa.verse(page[0].refs[0]));
      if(related.length) controls.append(button('Compare wording',()=>{
        invalidateActions();citations({label:'Across surahs',message:'',rows:related});
      }));
    }
    if(openStudy) controls.append(button('Open study',()=>openStudy(page[0]?.refs[0]||'')));
    if(controls.children.length) row.append(controls);
    reveal(row);
  }
  async function quran(query) {
    if(!qa) {log('Pulse','Open Pulse-Pocket.html or Pulse.html for Quran answers and exact ayah references.');return;}
    thread=null;
    const task=start('Checking the offline text…');
    try {
      const result=await qa.ask(query,isTemp()?[]:ratings);
      if(finish(task)) citations(result);
    } catch(e) {
      if(finish(task)) log('Pulse','I couldn’t verify this edition. Use a modern browser with gzip DecompressionStream support.','Quran study');
    }
  }
  function webCard(entry,cached=false,message='',learned=false) {
    const when=new Date(entry.at).toLocaleString();
    const row=log('Pulse',message,(entry.origin==='mac'?'Mac archive':learned?'From self-learning':cached?'Saved web research':'Web search')+' · '+entry.term);
    const box=el('div','','mc-research');
    box.append(el('small',when+' · Search excerpts, unverified'));
    const common=internet.common(entry);
    if(common.length&&!learned) box.append(el('p','Terms appearing across sources include '+common.map(w=>'“'+w+'”').join(', ')+'.'));
    const extra=el('details','','mc-attribution');
    if(learned&&entry.sources.length>1) extra.append(el('summary','More sources ('+(entry.sources.length-1)+')'));
    entry.sources.forEach(({title,url,text},i)=>{
      const section=el('section','','mc-proof');
      section.append(link((i+1)+'. '+title,url),el('div',text),el('small',new URL(url).hostname));
      (learned&&i?extra:box).append(section);
    });
    if(learned&&entry.sources.length>1) box.append(extra);
    if(learned && !entry.origin) {
      const related=learner.neighbors(entry.term);
      if(related.length) {
        const nav=el('div','','mc-actions');nav.append(el('small','Related lessons'));
        for(const next of related) nav.append(button(next.term,()=>{
          invalidateActions();learner.answer(next.term);
        }));
        box.append(nav);
      }
    }
    const controls=el('div','','mc-actions');
    controls.append(button('Search again',()=>request(entry.term,true)));
    if(entry.origin==='mac') controls.append(button('Mac archive',()=>learner.open()));
    else if(learned) controls.append(button('Saved topics',()=>learner.open()),button('Forget topic',()=>{
      learner.forget(entry.term);row.replaceChildren(el('small','Removed from saved topics.'));
    }));
    else controls.append(button('Explore topic',()=>learner.open(entry.term)),button('Forget search',()=>{
      cache=cache.filter(x=>x.term!==entry.term);save();row.replaceChildren(el('small','Removed from saved web research.'));
    }));
    row.append(box,controls);reveal(row);
  }
  function saved(term) {return cache.find(x=>x.term===term);}
  async function research(term) {
    if(isTemp()||!auto) return;
    const task=start('Searching Mwmbl and Wikipedia for “'+term+'”…');
    const timer=setTimeout(()=>task.controller.abort(),9500);
    try {
      const result=await internet.search(term,task.controller.signal);
      if(!finish(task)) return;
      if(result.sources.length) {
        cache=[result,...cache.filter(x=>x.term!==term)].slice(0,12);save();
        webCard(result,false,result.failed?'One search provider was unavailable.':'');
      } else if(saved(term)) webCard(saved(term),true,'No new matching results. Showing an earlier search.');
      else log('Pulse',result.failed===2?'I couldn’t reach either source. Check the connection and try again.':'I found no reliable search match. Try more specific terms.','Web search');
    } catch {
      if(!finish(task)) return;
      if(saved(term)) webCard(saved(term),true,'The live search failed. Showing an earlier search.');
      else log('Pulse','Search timed out or was unavailable. Offline tools remain available.','Web search');
    } finally {clearTimeout(timer);}
  }
  function setupWeb(pending='') {
    const enable=()=>{auto=true;render();dialog.close();if(pending) research(pending);};
    modal('Enable web search?', 'For this chat, Pulse can send search terms from unanswered public questions to Mwmbl and Wikipedia. They receive your IP address. Avoid private information. History and chat memory are excluded. Up to 12 results are stored here for offline use.',
      [button('Stay offline',()=>dialog.close()),button(pending?'Enable and search':'Enable for chat',enable,'mc-primary')]);
    if(pending) $('Details').append(el('p','Search terms · '+pending));
  }
  async function archived(term,allowWeb) {
    const task=start('Checking saved lessons…');
    let match,failed=false;
    try {match=await learner.find(term);} catch {failed=true;}
    if(!finish(task)||isTemp()) return;
    if(match) webCard(match.entry,true,match.named?'':'Possible match from earlier research.',true);
    else if(allowWeb&&auto) research(term);
    else log('Pulse',failed?'I couldn’t open the archive. Check browser storage or reopen the Mac launcher.':
      'I couldn’t find a clear match in my saved lessons.','Local search',[button('Browse lessons',()=>learner.open())]);
  }
  function request(query,explicit=false) {
    const term=internet.key(query);
    if(isTemp()) {if(explicit) log('Pulse','Web search is off in temporary chat.');return explicit;}
    if(!term||internet.privateQuery(query)||internet.privateQuery(term)) {
      if(explicit) log('Pulse','Try a short public topic without personal details. I haven’t sent a search.');
      return explicit;
    }
    if(!auto && !explicit) {
      const match=saved(term)||internet.recall(cache,term);
      if(match) {webCard(match,true,match.term===term?'':'Closest saved topic. This information may have changed.');return true;}
    }
    if(!explicit && (!auto||!/\b(?:latest|today|current|recent|now|news)\b/i.test(query))) {
      if(learner.answer(term)) return true;
      if(learner.hasArchive()) {archived(term,true);return true;}
    }
    if(!auto && !explicit) return false;
    if(auto) research(term);else setupWeb(term);
    return true;
  }
  function manage() {
    const buttons=[button('Back',()=>dialog.close()),button('Clear research and ratings',()=>{
      cache=[];ratings=[];save();dialog.close();thread=null;cancel();$('Feed').replaceChildren();$('Feed').parentNode.parentNode.classList.add('empty');
    },'mc-danger')];
    buttons.push(button('Self-learning',()=>{dialog.close();learner.open();}));
    modal('Saved research',cache.length+' web searches · '+ratings.length+' relevance ratings. Clearing removes these and the visible transcript. Chat facts and self-learning topics are kept.',buttons);
    for(const entry of cache) $('Details').append(button(entry.term,()=>{dialog.close();webCard(entry,true);}));
  }
  $('Web').onclick=()=>{
    if(auto) {cancel();auto=false;learner.pause();render();}
    else if(!isTemp()) setupWeb();
  };
  $('Ask').onclick=()=>{focus=!focus;render();input.focus();};
  $('Question').hidden=!qa;
  $('Question').onclick=()=>{input.value='What does the Quran say about patience and prayer?';complete();input.focus();};
  $('ExampleWeb').onclick=()=>{input.value='Search the web for ';complete();input.focus();};
  function intercept(message,eligible) {
    cancel();
    if(!eligible) {thread=null;return false;}
    const query=message.trim();
    if(learner.command(query)) {thread=null;input.value='';complete();return true;}
    const explicit=query.match(/^(?:\/web|web(?: search)?|search (?:the )?(?:web|internet|online)|look up online|research online|search for)[\s:]+(?:for )?(.+)$/i);
    if(explicit) {thread=null;begin(message);request(explicit[1],true);return true;}
    if(thread && /^(?:more|more ayahs|another|continue|tell me more|show more)[.!?]?$/i.test(query)) {
      begin(message);
      if(thread.next<thread.result.rows.length) citations(thread.result,thread.next);
      else log('Pulse','Those are all the matches I could verify. Try another topic or verse.');
      return true;
    }
    if(thread?.result.rows.length && /^(?:context|why|show context|read in context|show evidence)[.!?]?$/i.test(query)) {
      inspect(thread.page[0].refs[0],true);return true;
    }
    if(thread && /^(?:and |what about |how about |tell me about |explain |compare |what does )/i.test(query)) {
      begin(message);quran(query);return true;
    }
    thread=null;
    if(/^(?:teach |remember |forget |answer:|actually[ ,]|correction:|don['’]t remember|do not remember)/i.test(query)) return false;
    const direct=/^(?:(?:open|read|show)\s+)?(?:[0-9٠-٩]{1,3}:[0-9٠-٩]{1,3}(?::[0-9٠-٩]{1,3})?[?؟]?$|(?:root|form|lemma)\s*:|(?:qur['’]?an|koran)(?: study)?$)/i;
    if(openStudy&&direct.test(query)) {
      input.value='';complete();openStudy(query.replace(/^(?:open |read |show )?(?:qur['’]?an|koran)(?: study)?$/i,''));return true;
    }
    const question=/\b(?:qur['’]?an|koran|surahs?|ayats?|ayahs?|tafsir|islam|muslims?|sabr|zakat|tawakkul|salah|tawhid|ramadan|allah|ayatul|bismillah)\b|القرآن|القران|سورة|آية|^\s*(?:verse |read |show |compare |explain )?[0-9٠-٩]{1,3}:[0-9٠-٩]{1,3}|^(?:what|why|how|where|which|tell|interpret|compare).*[0-9٠-٩]{1,3}:[0-9٠-٩]{1,3}|^\/q\s/i;
    if(focus||question.test(query)) {
      begin(message);quran(query.replace(/^\/q\s+/i,''));return true;
    }
    const conversion=pulseConvert(query);
    if(conversion) {begin(message);log('Pulse',conversion,'Converted offline');return true;}
    return false;
  }
  function fallback(message) {
    if(!/(?:[?؟]$|^(?:what|why|who|which|how|where|when|explain|define|describe|tell me about|find|search|look up|latest|research)\s)/i.test(message)) {
      if(learner.answer(message)) return true;
      if(!internet.privateQuery(message)&&learner.hasArchive() && message.trim().split(/\s+/).length<=6) {
        archived(message,false);return true;
      }
      return false;
    }
    return request(message);
  }
  const learner=setupLearning({$,el,button,link,log,webCard,internet,storeOK,isTemp,occupied:()=>!!busy,render});
  render();
  return {intercept,reset,fallback,manage};
}
