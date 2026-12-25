function setupStudy(language) {
  "use strict";
  const $=id=>document.getElementById('q'+id);
  const app=document.getElementById('study'),chat=document.getElementById('chatApp');
  const node=(tag,text='',cls='')=>{
    const e=document.createElement(tag);e.className=cls;e.textContent=text;return e;
  };
  const ar=(value,tag='span',cls='')=>{
    const e=node(tag,value,cls);e.lang='ar';e.dir='rtl';return e;
  };
  const button=(name,fn,cls='')=>{
    const b=node('button',name,cls);b.type='button';b.onclick=fn;return b;
  };
  const sep=()=>node('div','','qrule');
  const norm=s=>s.toLowerCase().normalize('NFD').replace(/[\u0300-\u036f\u0640\u064b-\u065f\u0670\u06d6-\u06ed]/g,'').replace(/ٱ/g,'ا').replace(/ى/g,'ي').trim();
  const latin=s=>norm(s).replace(/[^a-z]/g,'').replace(/^al/,'');
  const terms=s=>norm(s).match(/[a-z]+|[\u0621-\u064a]+/gu)||[];
  const freq=(map,x)=>map.set(x,(map.get(x)||0)+1);
  const pretty=n=>n.toLocaleString('en-US');
  let db,opening,docs=[],entries=[],ix=0,pos=0,starts=[],quizCount=0;
  const surface=new Map(),roots=new Map(),df=new Map(),rootFrequency=new Map();
  const links=new Map(),locations=[],roles=new Map(),glosses=new Map();
  const ranked=(map,n)=>Array.from(map).sort((a,b)=>b[1]-a[1]).slice(0,n);
  const isolate=s=>'\u2068'+s+'\u2069';
  const tags={N:'Nominal',V:'Verb',P:'Particle',PN:'Proper noun',ADJ:'Adjective',PRON:'Pronoun',
    DET:'Definite article',CONJ:'Conjunction',INL:'Quranic initials',ACT_PCPL:'Active participle',
    PASS_PCPL:'Passive participle',T:'Adverb of time',LOC:'Adverb of place',VN:'Verbal noun',
    IMPF:'Imperfect',PERF:'Perfect',IMPV:'Imperative',INTG:'Interrogative',COND:'Conditional',
    REL:'Relative pronoun',DEM:'Demonstrative',VOC:'Vocative',REM:'Resumption',NEG:'Negation',
    EMPH:'Emphasis',FUT:'Future',RSLT:'Result',PRP:'Purpose',CAUS:'Cause',CIRC:'Circumstance',
    SUB:'Subordinator',CERT:'Certainty',RES:'Restriction',EXL:'Explanation',ATT:'Attention',
    EXP:'Exception',ADDR:'Address',DIST:'Distance',PRO:'Prohibition',SUP:'Supplement',
    PREV:'Preventive particle',RET:'Retraction',AMD:'Amendment',ANS:'Answer',INC:'Inceptive particle',
    INT:'Interpretation',EXH:'Exhortation',SUR:'Surprise',AVR:'Aversion',NV:'Verb noun',EQ:'Equalization',COM:'Accompaniment',
    PASS:'Passive',GEN:'Genitive',ACC:'Accusative',NOM:'Nominative',INDEF:'Indefinite'};
  const relations={adj:'Adjective',poss:'Possessive construction',pred:'Predicate',app:'Apposition',
    spec:'Specification',cpnd:'Compound',subj:'Subject',pass:'Passive subject',obj:'Object',
    subjx:'Subject of special verb or particle',predx:'Predicate of special verb or particle',
    imrs:'Imperative result',gen:'Prepositional relation',link:'Attachment',sub:'Subordinate clause',
    cog:'Cognate accusative',com:'Accompaniment'};
  function category(part,fs) {
    if(fs[0]==='P') return 'Preposition';
    const detail=fs.find(t=>['DET','PRON','PN','ADJ','ACT_PCPL','PASS_PCPL','T','LOC','INL','VN','REL','DEM'].includes(t));
    return tags[detail]||tags[fs[0]]||tags[part]||part;
  }
  function grammar(part,fs) {
    const cat=category(part,fs), result=[cat];
    for(const t of fs) {
      const agreement=t.match(/^([123]?)([MF]?)([SDP]?)$/);
      if(t==='PREF' || t==='SUFF') result.push(t==='PREF'?'prefix':'suffix');
      else if(t.startsWith('VF:')) result.push('Form '+t.slice(3));
      else if(t.startsWith('MOOD:')) result.push(({IND:'Indicative',JUS:'Jussive',SUBJ:'Subjunctive'})[t.slice(5)]);
      else if(t.startsWith('FAM:')) result.push('Family '+isolate(t.slice(4)));
      else if(t!=='P' && agreement) {
        result.push(['','First person','Second person','Third person'][agreement[1]],
          ({M:'masculine',F:'feminine'})[agreement[2]],({S:'singular',D:'dual',P:'plural'})[agreement[3]]);
      } else if(t!=='P' && tags[t] && tags[t]!==cat) result.push(tags[t]);
    }
    return result.filter(Boolean).join(' · ');
  }
  const names='ا:alif أ:alif+hamza إ:alif+hamza ٱ:alif-waṣla ء:hamza ؤ:wāw+hamza ئ:yāʾ+hamza ب:bāʾ ة:tāʾ-marbūṭa ت:tāʾ ث:thāʾ ج:jīm ح:ḥāʾ خ:khāʾ د:dāl ذ:dhāl ر:rāʾ ز:zāy س:sīn ش:shīn ص:ṣād ض:ḍād ط:ṭāʾ ظ:ẓāʾ ع:ʿayn غ:ghayn ف:fāʾ ق:qāf ك:kāf ل:lām م:mīm ن:nūn ه:hāʾ و:wāw ى:alif-maqṣūra ي:yāʾ';
  const letterNames=Object.fromEntries(names.split(' ').map(s=>s.split(':')));
  function role(form,features) {
    const a=features.split('|'), key=norm(form), prefix=a.includes('PREF');
    if (a.includes('INL')) return 'These are opening letters (muqaṭṭaʿāt). Interpretations differ. The letter names do not establish a single hidden meaning.';
    if (a.includes('SUFF')) return form?'An attached suffix. Its function depends on the grammatical tags and the complete word.':'An implied first-person singular pronoun. There is no separate written letter here.';
    if (!prefix) return '';
    if (a[0]==='P') return ({ب:'Preposition, often “in”, “by” or “with”.',ل:'Preposition, often “for” or “to”.',ك:'Preposition of comparison, “like” or “as”.',و:'Preposition introducing an oath.',ت:'Preposition introducing an oath.'})[key]||'Attached preposition.';
    if (a[0]==='CONJ') return key==='و'?'Joins expressions, often “and”.':'Joins expressions, often “then” or “so”.';
    if (a[0]==='DET') return 'Marks definiteness, often rendered “the”.';
    return (tags[a[0]]||a[0])+' prefix. Read its function in context.';
  }
  function prepare(data) {
    db=data;
    entries=db.entries.map(([gloss,index,definitions])=>{
      const seg=index.map(i=>db.segments[i]),form=seg.map(a=>a[0]).join('');
      const features=seg.flatMap(a=>a[2].split('|'));
      const roots=features.filter(f=>f.startsWith('ROOT:')).map(f=>f.slice(5));
      const lemma=features.filter(f=>f.startsWith('LEM:')).map(f=>f.slice(4));
      return {gloss,seg,form,roots,lemmas:lemma,base:norm(form),en:terms(gloss),definitions};
    });
    docs=db.verses.map(([ch,v,text,translation,ids],i)=>{
      if (v===1) starts[ch]=i;
      const words=ids.map(id=>entries[id]);
      if (words.map(w=>w.form).join(' ')!==text) throw Error('Word alignment error '+ch+':'+v);
      const bag=new Set(terms(translation));
      const offset=locations.length;
      for(const [j,w] of words.entries()) {
        locations.push([i,j]);
        freq(surface,w.form);
        if(!glosses.has(w.form)) glosses.set(w.form,new Map());
        freq(glosses.get(w.form),w.gloss);
        for(const [form,part,features] of w.seg) {
          const chars=Array.from(form).filter(c=>db.symbols[c]?.[2]==='Lo');
          if(chars.length!==1) continue;
          const c=chars[0], fs=features.split('|');
          if(!roles.has(c)) roles.set(c,new Map());
          const label=category(part,fs)+(fs.includes('PREF')?' prefix':fs.includes('SUFF')?' suffix':'');
          freq(roles.get(c),label);
        }
        for(const root of w.roots) freq(roots,root);
        w.en.forEach(t=>bag.add(t));
        bag.add(w.base);
        for(const lemma of w.lemmas) bag.add(norm(lemma));
      }
      for(const t of bag) freq(df,t);
      const vocabulary=new Set(words.flatMap(w=>w.roots));
      for(const root of vocabulary) freq(rootFrequency,root);
      return {ch,v,text,translation,words,bag,offset,vocabulary,ref:ch+':'+v};
    });
    for(const d of docs) d.magnitude=Math.sqrt([...d.vocabulary].reduce((n,r)=>n+weight(r),0));
    for(const [dependent,head,rel] of db.arcs) {
      for(const [key,other] of [[dependent,head],[head,dependent]]) {
        if(!links.has(key)) links.set(key,[]);
        links.get(key).push([other,rel,key===dependent]);
      }
    }
    starts[115]=docs.length;
    if (docs.length!==6236 || locations.length!==77429 || surface.size!==db.stats.surface_forms ||
      roots.size!==db.stats.root_types || [...roots.values()].reduce((a,b)=>a+b,0)!==db.stats.root_annotations) throw Error('Corpus integrity check failed.');
    db.chapters.forEach(c=>$('Chapter').add(new Option(c.chapterNumber+' · '+c.phonetic,c.chapterNumber)));
    $('Status').textContent='114 surahs · 6,236 verses · 77,429 word glosses · Offline';
    $('Ready').hidden=false;
  }
  async function load() {
    if (!opening) opening=(async()=>{
      if (!window.DecompressionStream) throw Error('Use a browser with gzip DecompressionStream support.');
      const bytes=Uint8Array.from(atob('__QURAN__'),ch=>ch.charCodeAt(0));
      const raw=new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'));
      prepare(await new Response(raw).json());
    })();
    return opening;
  }
  const current=()=>docs[ix];
  function weight(root) { return (1+Math.log((docs.length+1)/(1+rootFrequency.get(root))))**2; }
  $('Related').ontoggle=()=>{
    if(!$('Related').open) return;
    const d=current(),hits=[];
    for(const [i,other] of docs.entries()) {
      if(i===ix || !other.magnitude) continue;
      const shared=[...other.vocabulary].filter(r=>d.vocabulary.has(r));
      if(!shared.length) continue;
      const score=shared.reduce((n,r)=>n+weight(r),0)/(d.magnitude*other.magnitude);
      hits.push({i,shared,score});
    }
    const panel=$('Similar');
    panel.replaceChildren();
    for(const {i,shared} of hits.sort((a,b)=>b.score-a.score).slice(0,6)) {
      const other=docs[i],word=other.words.findIndex(w=>w.roots.some(r=>shared.includes(r)));
      const b=button('',()=>openVerse(i,word,true));
      b.append(node('b',other.ref+' · '+isolate(shared.join('، '))),node('small',other.translation));
      panel.append(b);
    }
    if(!hits.length) panel.append(node('p','No shared root labels for this verse.'));
  };
  function pickWord(n,scroll=false) {
    const d=current();
    pos=Math.min(d.words.length-1,Math.max(0,n));
    const w=d.words[pos],pane=$('Inspector');
    Array.from($('Words').children).forEach((b,i)=>{
      b.classList.toggle('active',i===pos);b.setAttribute('aria-pressed',String(i===pos));
    });
    const row=node('div','','qrow');
    const prev=button('←',()=>pickWord(pos-1)), next=button('→',()=>pickWord(pos+1));
    prev.disabled=pos===0;next.disabled=pos===d.words.length-1;
    prev.setAttribute('aria-label','Previous word');next.setAttribute('aria-label','Next word');
    row.append(node('div',d.ref+':'+(pos+1)+' · Word '+(pos+1)+' of '+d.words.length,'qcaption'),node('span','','qgrow'),prev,next);
    pane.replaceChildren(row,ar(w.form,'div','qword'),node('div',w.gloss,'qmeaning'));
    const controls=node('div','','qwrap');
    controls.append(button('Same form · '+pretty(surface.get(w.form)),()=>search('form:'+w.form)));
    for (const root of w.roots) controls.append(button('Root '+isolate(root)+' · '+pretty(roots.get(root)),()=>search('root:'+root)));
    pane.append(controls);
    if(w.definitions.length) pane.append(node('p','Dictionary senses · '+w.definitions.join(' / ')));
    const alternatives=glosses.get(w.form);
    if(alternatives.size>1) {
      const block=node('details');
      block.append(node('summary',alternatives.size+' glosses for this spelling'));
      for(const [meaning,n] of ranked(alternatives,alternatives.size))
        block.append(node('p',meaning+' · '+pretty(n)+' / '+pretty(surface.get(w.form))));
      pane.append(block);
    }
    pane.append(node('h2','Grammar'));
    for(const [form,part,features] of w.seg) {
      const box=node('div','','qpart'),fs=features.split('|');
      box.append(ar(form||'∅','b'),node('span',grammar(part,fs),'qtag'));
      const remark=role(form,features);
      if(remark) box.append(node('p',remark));
      const lemma=fs.find(f=>f.startsWith('LEM:'))?.slice(4);
      if(lemma) box.append(button('Lemma '+lemma,()=>search('lemma:'+lemma)));
      const coded=node('details');coded.append(node('summary','Corpus tags'),node('code',part+' · '+features));
      box.append(coded);pane.append(box);
    }
    const connections=links.get(d.offset+pos);
    if(connections) {
      const wrap=node('div','','qwrap');
      pane.append(node('h2','Syntax'),node('p','Direct links from the treebank. The arrow points from a dependent to its head.'),wrap);
      for(const [other,rel,dependent] of connections) {
        const [i,j]=locations[other],target=docs[i],name=relations[rel]||tags[rel.toUpperCase()]||rel;
        const label=name+(dependent?' → ':' ← ')+isolate(target.words[j].form)+' · '+target.ref+':'+(j+1);
        wrap.append(button(label,()=>openVerse(i,j,true),'qlink'));
      }
    }
    pane.append(sep(),node('h2','Letters and signs'),node('p','A letter can carry a grammatical role when used as a particle. Most letters here are part of a word and have no separate translation.'));
    const chars=node('div','','qletters'), info=node('div');info.id='qChar';chars.dir='rtl';
    const groups=[];
    for(const c of w.form) {
      if(c===' ') continue;
      if(!groups.length || db.symbols[c][2]==='Lo') groups.push([c]);
      else groups.at(-1).push(c);
    }
    groups.forEach(group=>{
      const b=button('',()=>{
        for(const c of chars.children) c.classList.toggle('active',c===b);
        info.replaceChildren();
        for(const c of group) {
          const [name,count,category]=db.symbols[c];
          const unit=category==='Lo'?c:'◌'+c;
          const part=node('div');
          part.append(ar(unit),node('span','  '+(letterNames[c]||name)+' · U+'+c.charCodeAt(0).toString(16).toUpperCase().padStart(4,'0')+' · '+pretty(count)+' in the text'));
          info.append(part);
        }
        const usage=roles.get(group[0]);
        if(usage) {
          info.append(node('p','Where this letter forms a whole segment across the text'));
          for(const [label,n] of ranked(usage,usage.size)) info.append(node('div',label+' · '+pretty(n)));
        }
      });
      b.append(ar(group.join('')),node('span',letterNames[group[0]]||db.symbols[group[0]][0]));
      chars.append(b);
    });
    pane.append(chars,info);
    chars.firstChild?.click();
    if(scroll && innerWidth<=810) pane.scrollIntoView({block:'start'});
  }
  function openVerse(i,n=0,scroll=false) {
    if (!Number.isInteger(i) || !docs[i]) return;
    ix=i;
    const d=current(),chapter=db.chapters[d.ch-1];
    $('Chapter').value=d.ch;
    $('Verse').replaceChildren();
    for(let j=starts[d.ch];j<starts[d.ch+1];j++) $('Verse').add(new Option('Verse '+docs[j].v,j));
    $('Verse').value=ix;
    $('Prev').disabled=!ix;$('Next').disabled=ix===docs.length-1;
    $('Reference').textContent=d.ref+' · '+chapter.phonetic+' · '+chapter.translation+(db.marks[d.ref]?' · '+db.marks[d.ref]:'');
    $('Related').open=false;
    $('Similar').replaceChildren();
    $('Arabic').textContent=d.text;
    $('English').textContent=d.translation;
    $('Words').replaceChildren();
    d.words.forEach((w,k)=>{
      const b=button('',()=>pickWord(k,true),'qtoken');
      b.append(ar(w.form),node('small',w.gloss));b.lastChild.dir='ltr';
      b.title=d.ref+':'+(k+1);
      $('Words').append(b);
    });
    pickWord(n);
    if(scroll) $('Ready').scrollIntoView({block:'start'});
  }
  const ignore=new Set('a an and any about at are as can does do give for find from how i in is it me of on please quran qur an koran say says search show surah the to what which where who why word words verse verses tell mean means meaning explain with you mentions mention many times regarding contains contain'.split(' '));
  function search(raw) {
    const input=raw.trim().replace(/[؟?]$/,'').replace(/[٠-٩]/g,c=>String(c.charCodeAt(0)-1632));
    $('Input').value=input;
    const results=$('Results');results.hidden=true;
    if(!input) return;
    function error(s) {
      results.hidden=false;
      results.replaceChildren(node('p',s),button('Dismiss',()=>results.hidden=true));
    }
    const match=input.match(/(?:^|[^\d:.])(\d{1,3}):(\d{1,3})(?::(\d{1,3}))?(?![\d:])/)
        ||input.match(/^(?:(?:show|explain|read|open|quran|verse|surah|ayah|word|سورة|آية)\s+)*(\d{1,3})(?:(?:\.|\s+(?:verse|ayah|آية)\s+)(\d{1,3})(?:(?:\.|\s+word\s+)(\d{1,3}))?)?$/i);
    if(match) {
      const ch=+match[1],v=+(match[2]||1),n=+(match[3]||1),i=starts[ch]+v-1;
      if(ch<1 || ch>114 || !docs[i] || docs[i].ch!==ch || n<1 || n>docs[i].words.length) return error('That reference is outside the corpus. Try 1:1 or 2:255:3.');
      openVerse(i,n-1);return;
    }
    const chapterName=input.replace(/^(?:(?:show|read|surah|sura|open|سورة)\s+)+/i,'');
    const chapter=db.chapters.find(c=>(latin(chapterName) && latin(c.phonetic)===latin(chapterName)) || norm(chapterName)===norm(c.arabic));
    if(chapter) {openVerse(starts[chapter.chapterNumber]);return;}
    const typed=input.match(/^(root|form|lemma)\s*:\s*(.*)$/i);
    const mode=typed?.[1].toLowerCase()||'', value=typed?typed[2]:input;
    const exactRoot=roots.has(value);
    let keys=[...new Set(terms(value).filter(t=>!ignore.has(t)))];
    if(!keys.length && terms(value).length===1) keys=terms(value);
    if(!keys.length||!value)return error('Try a topic, Arabic word or reference such as 2:255.');
    const hits=[], renderings=new Map(), associations=new Map(), chapters=new Set();
    let count=0;
    for(let i=0;i<docs.length;i++) {
      const d=docs[i];
      let score=0;
      if(!mode) {
        for(const k of keys) if(d.bag.has(k)) score+=1+Math.log((docs.length+1)/(1+(df.get(k)||0)));
        if(!score) continue;
      }
      let at=-1, amount=0;
      for(let j=0;j<d.words.length;j++) {
        const w=d.words[j];
        const matches=mode==='root'?(exactRoot?w.roots.includes(value):w.roots.some(r=>norm(r)===norm(value))):mode==='lemma'?w.lemmas.includes(value):
          mode==='form'?w.form===value:keys.some(k=>w.base===k||w.en.includes(k)||w.lemmas.some(l=>norm(l)===k));
        if(!matches) continue;
        if(at<0) at=j;
        ++amount; ++count;
        freq(renderings,w.gloss);
        for(const root of w.roots) freq(associations,root);
      }
      if(mode && at<0) continue;
      score+=Math.min(3,amount)*.5;
      if(!mode && keys.length>1 && norm(d.translation).includes(keys.join(' '))) score+=3;
      hits.push({i,at,score:score/(1+.003*d.words.length)});
      chapters.add(d.ch);
    }
    if(!hits.length) return error('No matching verse found. Try a shorter keyword, another spelling or a verse reference.');
    if(!mode) hits.sort((a,b)=>b.score-a.score || a.i-b.i);
    results.hidden=false;
    const head=node('div','','qrow'), clear=()=>{results.hidden=true;$('Input').value='';};
    head.append(node('b',`${pretty(hits.length)} verses across ${chapters.size} surahs`),node('div','','qgrow'),button('Clear',clear));
    results.replaceChildren(head);
    const popular=ranked;
    const summaries=popular(renderings,3).map(([g,n])=>`“${g}” (${n})`).join(', ');
    const description=mode?`${pretty(count)} matching word locations. `:
      'Ranked by matching terms in the Arabic, glosses or translation. ';
    results.append(node('p',description+(summaries?'Frequent matching glosses include '+summaries+'.':'')));
    if(associations.size && !mode) {
      const wrap=node('div','','qwrap');
      for(const [root,n] of popular(associations,5)) wrap.append(button('Root '+isolate(root)+' · '+n,()=>search('root:'+root)));
      results.append(wrap);
    }
    const list=node('div');list.id='qHits';results.append(list);
    let shown=0;
    function more() {
      list.lastElementChild?.classList.contains('more') && list.lastElementChild.remove();
      const end=Math.min(hits.length,shown+20);
      for(;shown<end;shown++) {
        const {i,at}=hits[shown],d=docs[i];
        const b=button('',()=>openVerse(i,Math.max(0,at),true));
        b.append(node('b',d.ref));
        if(at>=0) b.append(ar(d.words[at].form),document.createTextNode('  '));
        const j=Math.max(0,Math.max(...keys.map(k=>norm(d.translation).indexOf(k)))-30);
        b.append(node('small',(j?'…':'')+d.translation.slice(j,j+145)+(j+145<d.translation.length?'…':'')));
        list.append(b);
      }
      if(shown<hits.length) list.append(button('More verses',more,'more'));
    }
    more();
    openVerse(hits[0].i,Math.max(0,hits[0].at));
  }
  function dialog(title) {
    $('Title').textContent=title;
    $('Panel').replaceChildren();
    if (!$('Dialog').open) $('Dialog').showModal();
    $('Dialog').scrollTop=0;
    return $('Panel');
  }
  function sources() {
    const p=dialog('Sources and limits');
    p.append(node('p','This edition contains all 6,236 numbered verses in the Tanzil Uthmani 1.0.2 text. Basmala metadata outside numbered verses is excluded. The English verse translation is by M. M. Pickthall (1930).'),
      node('p','The Quranic Arabic Corpus by Kais Dukes supplies 77,429 word glosses. The mustafa0x morphology edition supplies 130,030 segments and 1,651 root labels. It revises some tags from the original corpus. Source labels can be incomplete or disputed.'),
      node('p','Dictionary senses from the original corpus are available at 27,566 word positions. The treebank covers 32,617 positions. This view includes 15,283 direct links between distinct words. Phrase links and implicit nodes are omitted.'),
      node('p','Arabic letters and recitation signs are counted as Unicode code points. Meanings belong to words and grammatical units. Opening letters have multiple interpretations. This tool supplies linguistic evidence. Consult qualified scholarship for interpretation.'),
      node('p','The 7,632-byte character predictor scores practice choices. Search uses corpus statistics and reference text. Neither edits the Arabic. Search result counts depend on this tokenization and edition.'));
    for (const [label,url] of [
        ['Tanzil Project','http://tanzil.info'],['Quranic Arabic Corpus','https://corpus.quran.com/'],['Grammar tags','https://corpus.quran.com/documentation/tagset.jsp'],
        ['Word and translation files','https://github.com/kaisdukes/quranic-corpus-api/tree/17a9062416eccc332111ef3e84f74072d709e187/src/main/resources/data'],
        ['Arabic segment edition','https://github.com/mustafa0x/quran-morphology/tree/8f38b39016824284f9ed16ae15069ff9102c4acf'],
        ['Opening letters and interpretations','https://quran.com/al-baqarah/1?translations=20']]) {
      const link=node('a',label);link.href=url;link.rel='noopener';link.target='_blank';
      p.append(link,node('br'));
    }
    p.append(node('pre',db.notices),node('pre',db.license));
  }
  function practice() {
    const p=dialog('Next-word practice'),d=current();
    if(d.words.length<2) {
      p.append(node('p','Choose a verse with two or more words for this exercise.'));return;
    }
    const j=1+(quizCount++%(d.words.length-1));
    const prefix=d.words.slice(0,j).map(w=>w.form).join(' ')+' ';
    const gold=d.words[j], options=[gold];
    for(let k=0;k<docs.length && options.length<4;k++) {
      const alt=docs[(ix+quizCount*19+k*71)%docs.length].words;
      const w=alt[Math.min(j,alt.length-1)];
      if(!options.some(o=>o.form===w.form)) options.push(w);
    }
    options.sort((a,b)=>a.form<b.form?-1:a.form>b.form?1:0);
    const scores=options.map(w=>language.score(prefix,w.form,1));
    const predicted=options[scores.indexOf(Math.max(...scores))];
    const choices=node('div','','qwrap'),response=node('div');
    p.append(node('p',`Verse ${d.ref} · Which word follows this excerpt?`),ar(prefix,'div','quiz'),choices,response);
    for(const w of options) {
      const b=button(w.form,()=>{
        for(const btn of choices.children) {btn.disabled=true;btn.classList.toggle('active',btn.textContent===gold.form);}
        response.append(node('p',w===gold?'Correct.':'Review the highlighted choice.'),ar(gold.form,'div','quiz'),
          node('p',`${d.ref}:${j+1} · ${gold.gloss}`),
          node('p',`Pulse’s character model ranked the correct choice ${predicted===gold?'first':'below another option'}. The answer key always comes from the text.`),
          button('Next exercise',practice,'qgreen'),button('Study word',()=>{$('Dialog').close();pickWord(j,true);}));
      });
      b.lang='ar';choices.append(b);
    }
  }
  $('Back').onclick=()=>{ app.hidden=true;chat.hidden=false;window.scrollTo(0,0); };
  $('Chapter').onchange=()=>openVerse(starts[+$('Chapter').value]);
  $('Verse').onchange=()=>openVerse(+$('Verse').value);
  $('Prev').onclick=()=>openVerse(ix-1);$('Next').onclick=()=>openVerse(ix+1);
  $('Close').onclick=()=>$('Dialog').close();
  $('Search').onsubmit=e=>{e.preventDefault(); if(db) search($('Input').value);};
  $('Source').onclick=()=>{if(db) sources();};
  $('Practice').onclick=()=>{if(db) practice();};
  app.querySelectorAll('[data-q]').forEach(btn=>btn.onclick=()=>{if(db)search(btn.dataset.q);});
  const open=async query=>{
    chat.hidden=true;app.hidden=false;window.scrollTo(0,0);
    try {
      await load();
      if(!current() || !$('Words').children.length) openVerse(0);
      if(query) search(query);
    } catch(error) { $('Status').textContent='Unable to open this offline corpus. '+error.message; }
  };
  open.library=async()=>{await load();return {docs,chapters:db.chapters,notices:db.notices};};
  return open;
}
