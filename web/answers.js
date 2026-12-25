/* Source data is immutable. Personalized feedback can reorder matching
   evidence, never write an ayah or change a reference. */
async function unpackPulse(encoded) {
  const bytes=Uint8Array.from(atob(encoded),c=>c.charCodeAt(0));
  const stream=new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'));
  return new Response(stream).json();
}
function createQuranAssistant(reader) {
  const norm=s=>s.toLowerCase().normalize('NFD').replace(/[\u0300-\u036f\u0640\u064b-\u065f\u0670\u06d6-\u06ed]/g,'').replace(/ٱ/g,'ا').replace(/ى/g,'ي').replace(/[٠-٩]/g,c=>c.charCodeAt(0)-1632).trim();
  const tokenize=s=>norm(s).match(/[a-z]+|[\u0621-\u064a]+/gu)||[];
  const stop=new Set(tokenize('a an the as at it its also each about of on or and from in to with by without for i my me you your we us our he she them their that this these those be am are was were it is can does do did will would must shall should could have has how what why who where which when please there some any all give mentions mention say says said tell more ask show study read search find teach teaches explain explains explanation meaning mean means understand quran qur an koran surah sura ayah ayat verse verses exact reference references according regarding talk talks talking about examples example related evidence much depth detail detailed deep deeply discuss importance important islam islamic help learn know view views perspective al s mentioned times often many story prophet us clear قرآن القران الكريم ما عن في من هو هي كيف هل ماذا يقول قال'));
  const alias={fasts:'fasting',prayers:'prayer',pray:'prayer',patient:'patience',steadfast:'steadfastness',forgiving:'forgiveness',forgave:'forgive',repenting:'repentance',donating:'charity',donation:'charity',difficulties:'difficulty',trials:'trial',losses:'loss',thankfulness:'gratitude',hardships:'hardship',angry:'anger',relationships:'relationship',wives:'wife',spouses:'spouse',prophets:'prophet',trusting:'trust',tested:'test',tests:'test',facing:'face',knowledgeable:'knowledge',salaah:'salah',quraan:'quran',namaz:'salah'};
  for(const t of ['concept','idea','treat','treating','treated','regard','think','actually','other','things','really','way','give','specific','mentioned','refer','provide','regards','relate','around','versus','difference','between','had','during','importance','might']) stop.add(t);
  const clean=t=>Object.hasOwn(alias,t)?alias[t]:t;
  const tokens=s=>[...new Set(tokenize(s).map(clean).filter(t=>!stop.has(t)))];
  const citePattern=/\b(\d{1,3}):(\d{1,3})(?::(\d{1,3})|[-–](\d{1,3}))?(?![\d:])/g;
  const byRef=new Map(),dict=new Map(),freq=new Map(),lookup=new Map(),english=new Map();
  const skip=new Set('thee thy thou ye thine hath shall unto who whom they them their there then yet unto verily truly which were before after thus whereof would what when should each these those verily therefore upon will said say your lord allah them this therein they unto must have most that save such like with without only been from know him again among even much other very more'.split(' '));
  const content=s=>[...new Set(tokenize(s).filter(w=>w.length>3&&!skip.has(w)&&!stop.has(w)))];
  const termsByVerse=[];
  let notes,docs,chapters,notices,opening;
  const increment=(map,t)=>map.set(t,1+(map.get(t)||0));
  async function prepare() {
    let data;
    if(reader) data=await reader.library();
    else {
      const pack=await unpackPulse('__POCKET__');
      let i=0;
      const verses=[];
      pack.counts.forEach((count,k)=>{
        for(let v=1;v<=count;v++,i++) verses.push({ch:k+1,v,ref:(k+1)+':'+v,text:pack.ar[i],translation:pack.en[i]});
      });
      data={docs:verses,chapters:pack.chapters,notices:pack.notices};
    }
    ({docs,chapters,notices}=data);
    if(docs.length!==6236) throw Error('Incomplete edition');
    docs.forEach((d,i)=>{
      byRef.set(d.ref,d);
      const termsEn=content(d.translation);
      termsByVerse.push(termsEn);
      for(const w of termsEn) {
        if(!english.has(w)) english.set(w,[]);
        english.get(w).push(i);
      }
      const terms=new Set([...tokenize(d.translation).map(clean),...tokenize(d.text)]);
      if(d.words) for(const w of d.words) {
        for(const term of w.en) terms.add(clean(term));
        for(const term of [...w.roots,...w.lemmas]) terms.add(norm(term));
      }
      for(const term of terms) {
        if(!lookup.has(term)) lookup.set(term,[]);
        lookup.get(term).push(i);
      }
    });
    notes=(await unpackPulse('__ANSWERS__')).map(([refs,keys,summary])=>{
      if(refs.some(r=>!byRef.has(r))) throw Error('Missing reference');
      const tags=tokens(keys);
      for(const t of tags) increment(freq,t);
      return {refs,tags,summary};
    });
    for(const n of notes) for(const r of n.refs) dict.set(r,n);
  }
  const load=()=>opening||(opening=prepare());
  function verse(r) {return byRef.get(r);}
  function neighbors(r) {
    const d=verse(r);
    return [verse(d.ch+':'+(d.v-1)),d,verse(d.ch+':'+(d.v+1))].filter(Boolean);
  }
  function item(d) {
    return {refs:[d.ref],quote:d.translation};
  }
  function compare(a,b) {
    const left=content(a.translation), right=content(b.translation);
    const both=left.filter(t=>right.includes(t));
    both.sort((x,y)=>(lookup.get(x)?.length||0)-(lookup.get(y)?.length||0));
    const roots=d=>new Set((d.words||[]).flatMap(w=>w.roots));
    const r=roots(b),shared=[...roots(a)].filter(t=>r.has(t));
    const result=[];
    if(shared.length) result.push('Shared Arabic roots include '+shared.slice(0,5).join('، ')+'.');
    if(both.length) result.push('The translations share these terms after normalization — '+both.slice(0,5).join(', ')+'.');
    if(!result.length) result.push('I found no strong shared wording. Read the passages side by side before drawing a connection.');
    return {refs:[a.ref,b.ref],summary:result.join(' '),kind:'Text comparison'};
  }
  function parallel(d) {
    const weights=new Map();
    for(const w of content(d.translation)) {
      const list=english.get(w);
      if(list.length>240) continue;
      const gain=Math.log((docs.length+1)/(1+list.length));
      for(const i of list) if(docs[i].ch!==d.ch) weights.set(i,(weights.get(i)||0)+gain);
    }
    const top=Array.from(weights,([i,total])=>({i,score:total/Math.sqrt(5+termsByVerse[i].length)}))
      .sort((a,b)=>b.score-a.score).slice(0,10);
    const rows=[],seen=new Set(),source=content(d.translation);
    for(const {i} of top) {
      if(seen.has(docs[i].ch)) continue;
      const shared=termsByVerse[i].filter(w=>source.includes(w)).sort((a,b)=>english.get(a).length-english.get(b).length);
      if(shared.length<2 && english.get(shared[0]).length>8) continue;
      const terms=shared.slice(0,4).map(w=>'“'+w+'”').join(', ');
      const other=docs[i];
      const summary='In Pickthall’s translation, '+chapters[d.ch-1].phonetic+' and '+chapters[other.ch-1].phonetic+' share '+terms+' in these passages. Compare the surrounding ayahs before assuming the same meaning.';
      rows.push({refs:[d.ref,other.ref],summary,kind:'Parallel wording'});
      seen.add(other.ch);
      if(rows.length===2) break;
    }
    return rows;
  }
  function glossAnswer(term,root) {
    const forms=new Map(),glosses=new Map(),samples=new Map();
    let n=0;
    for(const i of lookup.get(term)||[]) {
      const d=docs[i];
      d.words.forEach((w,j)=>{
        if(!(root?w.roots.some(r=>norm(r)===term):w.base===term||w.lemmas.some(l=>norm(l)===term))) return;
        n++;increment(forms,w.form);increment(glosses,w.gloss);
        if(!samples.has(w.gloss)) samples.set(w.gloss,{d,j,w});
      });
    }
    if(!n) return null;
    const rows=[...glosses].sort((a,b)=>b[1]-a[1]).map(([sense,count])=>{
      const {d,j,w}=samples.get(sense);
      return {refs:[d.ref],summary:'Word '+(j+1)+' · '+w.form+' — '+sense+' ('+count+' of '+n+' matches)',kind:'Contextual word gloss'};
    });
    return {label:'Quran · word study',message:'I found '+n+' positions across '+forms.size+' marked spellings for '+(root?'the root ':'the word or lemma ')+term+'. These glosses are examples in context. Some differ only in punctuation.',rows};
  }
  const empty=message=>({label:'Quran study · offline',message,rows:[]});
  const invalid=()=>empty('I can’t verify that reference in this edition. Use a chapter and verse such as 2:255, or a range such as 94:5–6.');
  function refsAnswer(matches,query) {
    const list=[];
    for(const [,c,v,w,end] of matches) {
      const from=+v,last=end===undefined?from:+end;
      if(last<from||!verse(+c+':'+last)||!verse(+c+':'+from)) return invalid();
      if(last-from>=12 || list.length+last-from>=12) return empty('Please select up to twelve ayahs at once so I can show each reference in full.');
      for(let i=from;i<=last;i++) {
        const d=verse(+c+':'+i);
        if(!d || (w!==undefined && (!d.words || !d.words[+w-1]))) {
          if(d && w!==undefined && !d.words) return empty('Word-level references require the full Pulse.html edition. Ask for '+d.ref+' here.');
          return invalid();
        }
        if(!list.includes(d)) list.push(d);
      }
    }
    const rows=[],used=new Set();
    if(list.length===2 && /compare|connect|differ|similar|relationship/.test(query)) rows.push(compare(...list));
    for(const d of list) {
      const n=dict.get(d.ref);
      if(n&&!used.has(n)) {rows.push(n);used.add(n);}
      if(!n || list.length===1 || /translat|recite|quote/.test(query)) rows.push(item(d));
    }
    const w=matches[0][3],d=list[0];
    if(w) {
      const word=d.words[+w-1];
      rows.unshift({refs:[d.ref],summary:'Word '+w+' · '+word.form+' — '+word.gloss+(word.roots.length?' · Root '+word.roots.join(', '):'')});
    }
    if(list.length===1 && !dict.has(d.ref)) {
      rows.push(...parallel(list[0]));
    }
    return {label:'Quran · '+chapters[d.ch-1].phonetic,message:used.size?'':'I can show the passage and its context. I don’t have a checked explanation for this reference.',rows};
  }
  function chapterName(s) {
    const simple=t=>norm(t).replace(/[^a-z\u0621-\u064a]/g,'').replace(/^al/,'');
    const name=simple(s.replace(/^(?:(?:show|read|explain|surah|sura|chapter|سورة|quran)\s+)+/i,''));
    if(!name) return null;
    return chapters.find(c=>[c.phonetic,c.arabic].some(t=>simple(t)===name));
  }
  async function ask(query,feedback=[]) {
    await load();
    const q=norm(query).replace(/[?؟!]+$/g,'').trim().replace(/\b(?:chapter|surah|sura)\s+(\d+)[,\s]+(?:verse|ayah)\s+(\d+)/g,'$1:$2');
    const matches=[...q.matchAll(citePattern)];
    if(matches.length) return refsAnswer(matches,q);
    if(/\d+:\d+/.test(q)) return invalid();
    const arabic=tokenize(q).filter(t=>/[\u0621-\u064a]/.test(t)&&!stop.has(t));
    if(reader && arabic.length===1 && /\b(?:root|word|translate|meaning|mean|means|gloss)\b/.test(q)) {
      const result=glossAnswer(arabic[0],q.includes('root'))||glossAnswer(arabic[0],true);
      if(result) return result;
    }
    const numbered=q.match(/^(?:surah|chapter|sura|سورة)\s+(\d+)$/);
    if(numbered&&!chapters[+numbered[1]-1]) return invalid();
    const chapter=chapterName(q)||chapters[+numbered?.[1]-1];
    if(chapter) {
      const subset=docs.filter(d=>d.ch===chapter.chapterNumber);
      const relevant=notes.filter(n=>n.refs.some(r=>verse(r).ch===chapter.chapterNumber))
        .sort((a,b)=>verse(a.refs[0]).v-verse(b.refs[0]).v);
      return {label:'Surah '+chapter.chapterNumber+' · '+chapter.phonetic,
        message:chapter.translation+' · '+subset.length+' numbered ayahs. '+(relevant.length?'Selected study notes follow.':'Here are the opening verses.'),
        rows:relevant.length?relevant:subset.map(item)};
    }
    const notesFor=refs=>refs.map(r=>dict.get(r)||item(verse(r)));
    if(/^(?:how many|number of|count)\s+(?:numbered )?(?:verses|ayahs|ayat|chapters|surahs)(?:\s+(?:are|there|in|the|qur['’]?an|koran|total|does|have))*$/.test(q))
      return {label:'Quran · edition count',message:'This edition contains '+chapters.length+' surahs and '+docs.length.toLocaleString('en-US')+' numbered ayahs.',rows:[item(docs[0]),item(docs.at(-1))]};
    const chapterCount=q.match(/how many (?:verses|ayahs|ayat).*?(?:surah|sura|chapter)\s+(.+)$/);
    if(chapterCount) {
      const c=chapterName(chapterCount[1])||chapters[+chapterCount[1]-1];
      if(!c) return invalid();
      const part=docs.filter(d=>d.ch===c.chapterNumber);
      return {label:'Quran · edition count',message:c.phonetic+' has '+part.length+' numbered ayahs.',rows:[item(part[0]),item(part.at(-1))]};
    }
    if(/(?:first|last) (?:verse|surah|chapter|ayah)/.test(q) && !/revel|reveal|sent down/.test(q)) {
      const d=q.includes('first')?docs[0]:docs.at(-1);
      if(!/(?:of|in) (?:surah|chapter)/.test(q))
        return {label:'Quran · book order',message:'In the numbered edition, '+chapters[d.ch-1].phonetic+' is the '+(d.ch===1?'opening':'closing')+' surah.',rows:[item(d)]};
    }
    if(/^(?:what is (?:the )?|explain (?:the )?)?(?:qur['’]?an|koran)$/.test(q))
      return {label:'Quran · study notes',message:'These passages describe the role of the Quran.',rows:notesFor(['17:9','16:89','4:82'])};
    if(/^(?:what is )?islam$/.test(q)) return {label:'Quran · study notes',message:'',rows:notesFor(['3:19','4:136'])};
    if(/\b(?:five|5) pillars/.test(q)) return {label:'Quran · study notes',message:'These passages address the practices often grouped as the five pillars. They do not present them together as a numbered list.',rows:notesFor(['3:18','2:43','2:183','3:97'])};
    if(/(?:how many|five|5|times|timings).*(?:prayers?|salat|salah)|(?:prayers?|salah|salat).*times/.test(q)&&!/mention|occur|appear/.test(q))
      return {label:'Quran · prayer times',message:'The following passages describe set times and parts of the day. They do not give a single numbered daily schedule.',rows:notesFor(['4:103','17:78','11:114','2:238'])};
    const terms=tokens(q);
    if(/\b(why|purpose)\b/.test(q)&&terms.some(t=>['prayer','salah','life','fast','fasting','existence'].includes(t))&&!terms.includes('purpose')) terms.push('purpose');
    if(terms.length>1&&!terms.includes('love')) {
      for(const name of ['allah','god','الله']) if(terms.includes(name)&&terms.length>1) terms.splice(terms.indexOf(name),1);
    }
    if(terms.includes('others')&&terms.length>1&&!terms.some(t=>['forgive','forgiveness'].includes(t))) terms.splice(terms.indexOf('others'),1);
    const key=terms.slice().sort().join(' ').slice(0,120);
    const praise=r=>feedback.find(x=>x.key===key&&x.ref===r)?.vote||0;
    const scores=new Map();
    for(const t of terms) {
      const ids=lookup.get(t)||[],factor=1+Math.log((1+docs.length)/(1+ids.length));
      for(const i of ids) scores.set(i,(scores.get(i)||0)+factor);
    }
    const ranked=Array.from(scores,([i,s])=>({d:docs[i],score:s/(1+docs[i].translation.length/1200)+praise(docs[i].ref)*2}))
      .sort((a,b)=>b.score-a.score).map(a=>a.d);
    const literal=terms.filter(t=>lookup.has(t));
    const selected=notes.map(n=>{
      const matched=n.tags.filter(t=>terms.includes(t));
      const score=matched.reduce((s,t)=>s+Math.log(1+notes.length/freq.get(t)),0);
      return {n,matched,score:score+(score?praise(n.refs[0])*1.6:0)};
    }).filter(x=>x.matched.length).sort((a,b)=>b.score-a.score);
    const rows=[],seen=new Set(),covered=new Set();
    const add=n=>{rows.push(n);n.refs.forEach(r=>seen.add(r));};
    // Cover each requested concept first. Reranking cannot introduce unmatched verses.
    const focus=new Set(terms.filter(t=>freq.has(t)&&!['allah','god','الله','prophet'].includes(t)));
    const best=Math.max(0,...selected.map(x=>x.matched.filter(t=>focus.has(t)).length));
    const eligible=selected.filter(x=>!focus.size||x.matched.filter(t=>focus.has(t)).length>=best);
    for(const {n,matched} of eligible) if(matched.some(t=>!covered.has(t))) {
      add(n);matched.forEach(t=>covered.add(t));
    }
    for(const {n} of eligible) if(!seen.has(n.refs[0])) add(n);
    const missing=terms.filter(t=>!covered.has(t) && !['allah','god','الله','prophet','believers','muslims','people'].includes(t));
    const counts=/how often|\bcount\b|how many times|(?:how many|number of).*(?:mention|appear|occur|word|name)/.test(q);
    const noNotes=!rows.length;
    const uncertain=missing.length && (missing.length>=covered.size || missing.some(t=>!lookup.has(t)));
    let message='';
    if(counts) {
      const quoted=q.match(/["“]([^"”]+)["”]/)?.[1];
      const raw=quoted?tokenize(quoted):tokenize(q).filter(t=>!stop.has(t)&&!['appear','appears','mentioned','count','number','occur','occurs','ayahs','name','word'].includes(t));
      if(raw.length!==1) return empty('For a word count, ask for a single term, such as “How often is Moses mentioned in the Quran?”');
      let total=0;
      const arabic=/[\u0600-\u06ff]/.test(raw[0]);
      const hits=docs.filter(d=>{
        const n=tokenize(arabic?d.text:d.translation).filter(t=>t===raw[0]).length;
        total+=n;return n>0;
      });
      if(!hits.length) return empty('I can’t confirm a count for those words in the Arabic text or Pickthall translation. Try a single word.');
      return {label:'Quran · text count',message:'I counted “'+raw[0]+'” '+total+' times in '+hits.length+' ayahs of the '+(arabic?'Arabic text':'Pickthall translation')+'. This counts normalized whole words only. Other spellings and attached particles can change the count.',rows:hits.map(item)};
    }
    if(!selected.length&&!ranked.length) return empty('I couldn’t find supporting ayahs for that wording. Try one specific topic, an Arabic word or an ayah number.');
    if(noNotes||uncertain) {
      message='I found related passages, but the wording alone doesn’t establish a direct answer. Check each ayah in context.';
      if(uncertain && missing.some(t=>!lookup.has(t))) {
        message='I can’t establish the full claim from the text. These are partial matches only.';
        if(!focus.size) return empty('I found no specific support for that question. Try narrowing the topic or giving an ayah reference.');
      }
    }
    if(/fatwa|\bhalal\b|\bharam\b|ruling|permissible|forbidden|allowed/.test(q))
      message='These passages are study material. Consult a qualified scholar about how they apply to a specific case.';
    if(uncertain && literal.length>1 && !rows.length) {
      const sets=literal.map(t=>new Set(lookup.get(t)));
      const d=docs.find((_,i)=>sets.every(s=>s.has(i)));
      if(d && !seen.has(d.ref)) {rows.unshift(item(d));seen.add(d.ref);}
    }
    const specific=terms.filter(t=>!['god','allah','الله','prophet'].includes(t) && lookup.has(t));
    const sets=specific.map(t=>new Set(lookup.get(t).map(i=>docs[i])));
    for(const d of ranked) {
      if(seen.has(d.ref)) continue;
      if(sets.length && !sets.some(s=>s.has(d))) continue;
      if(best>1 && sets.length>1 && !sets.every(s=>s.has(d))) continue;
      if(!sets.length && focus.size) continue;
      add(item(d));
    }
    if(!rows.length) return empty('I couldn’t verify a specific passage for this question.');
    if(!eligible.length && rows.length>1 && rows[0].quote) {
      const first=verse(rows[0].refs[0]),second=verse(rows[1].refs[0]);
      const connection=compare(first,second);
      if(!connection.summary.startsWith('I found no')) rows.splice(2,0,connection);
    }
    return {key,label:'Quran · offline study',message,rows};
  }
  return {ask,verse,neighbors,parallel,get notices(){return notices;}};
}
