function init() {
  "use strict";
  const $ = id => document.getElementById(id);
  const decode = s => Uint8Array.from(atob(s), c => c.charCodeAt(0));
  const key = 'pulse.model.v2';
  const module = new WebAssembly.Module(decode('__WASM__'));
  const core = new WebAssembly.Instance(module).exports;
  const mem = new Uint8Array(core.memory.buffer);
  const result = new Int32Array(mem.buffer, core.output(), 16);
  const offset = core.input(), fileSize = core.save();
  const encoder = new TextEncoder(), decoder = new TextDecoder();
  const str = ptr => ptr ? decoder.decode(mem.subarray(ptr,mem.indexOf(0,ptr))) : '';
  const names = ['text','sequence','numeric','sketch'];
  const svg = icon => `<svg aria-hidden="true"><use href="#${icon}Icon"/></svg>`;
  let classes = 0, mode = 0, records = [], groups = [], symbols = 0, transitions = 0, dims = 0;
  let memoryOnly = false;
  function checked(code) {
    if (code < 0) throw new Error(str(core.error(code)));
  }
  function message(text='', error=false) {
    $('notice').hidden = !text;
    $('notice').textContent = text;
    $('notice').className = error ? 'error' : '';
    if (text && $('notice').getBoundingClientRect().bottom < 0)
      $('notice').scrollIntoView({block:'center'});
  }
  const bind = (el,event,fn) => el.addEventListener(event,async e=>{
    try { await fn(e); } catch (err) { message(err.message,true); }
  });
  const click = (id,fn) => bind($(id),'click',fn);
  const snapshot = () => mem.slice(offset,offset+core.save());
  function load(bytes) {
    if (bytes.length !== fileSize) throw new Error(`Expected a standard ${fileSize}-byte Pulse model.`);
    mem.set(bytes,offset);
    checked(core.load(bytes.length));
  }
  function sessionOnly() {
    memoryOnly = true;
    $('storage').textContent = 'Session only';
    $('note').textContent = 'Local save unavailable. Export before closing this page.';
    $('status').title = $('note').textContent;
  }
  function persist() {
    if (!memoryOnly) {
      try {
        localStorage.setItem(key,btoa(String.fromCharCode(...snapshot())));
        $('storage').textContent = 'Saved locally';
      } catch { sessionOnly(); }
    }
    refresh();
  }
  function put(text, limit, start=0) {
    const bytes = encoder.encode(text);
    if (text.includes('\0') || bytes.length > limit) throw new Error(`Use up to ${limit} UTF-8 bytes, without null characters.`);
    mem.set(bytes,offset+start);
    mem[offset+start+bytes.length] = 0;
    return bytes.length;
  }
  function question(title,desc,yes) {
    $('dialogTitle').textContent = title;
    $('dialogText').textContent = desc;
    $('confirm').textContent = yes;
    $('dialog').returnValue = 'cancel';
    return new Promise(resolve=>{
      $('dialog').addEventListener('close',()=>resolve($('dialog').returnValue==='yes'), {once:true});
      $('dialog').showModal();
    });
  }
  function scan() {
    core.stats();
    const [chars, edges, width, max, maxReplies, maxCenters, maxEdges] = result;
    symbols = chars; transitions = edges; dims = width;
    records = [];
    groups = [];
    for (let i=0;i<max;i++) {
      const ptr = core.example(i,0);
      if (ptr) records.push([str(ptr),str(core.example(i,1)),i]);
    }
    for (let i=0;i<maxCenters;i++) {
      const ptr = core.center(i);
      if (ptr) groups.push([Array.from(mem.slice(ptr,ptr+dims)).join(', '),str(result[0])||`Group ${i+1}`,i,!!result[0]]);
    }
    classes = 0;
    for (let i=0;i<10;i++) if (core.neuron(i)) ++classes;
    $('classes').textContent=classes;
    $('kib').textContent = (core.size()/1024).toFixed(2);
    $('examples').textContent = records.length;
    $('edges').textContent = transitions;
    $('centers').textContent = groups.length;
    return [
      `${records.length}/${max} examples · ${new Set(records.map(r=>r[1])).size}/${maxReplies} replies`,
      `${symbols} distinct bytes · ${transitions}/${maxEdges} transitions`,
      `${dims} channels · ${groups.length}/${maxCenters} centers`,
      `${classes}/10 classes · 8 × 8 pixels`
    ][mode];
  }
  function paint() {
    const c = $('land'), w = c.clientWidth, h = c.clientHeight;
    if (!w || !h) return;
    const scale = Math.min(devicePixelRatio||1,2);
    c.width = w*scale; c.height = h*scale;
    const g = c.getContext('2d');
    g.scale(scale,scale);
    const small = w < 650;
    const phase = Math.min(1,(records.length+transitions/5+groups.length+classes)/30);
    const left = small ? .4 : .31, width = w*(1-left), height = h*(small ? .60 : 1);
    const columns = Math.round(width/4.5), rows = 52;
    for (let j=0;j<rows;j++) {
      const z = j/rows;
      for (let i=0;i<columns;i++) {
        const u = i/columns;
        const hill = (x,y,s,t)=>Math.exp(-((u-x)**2/s+(z-y)**2/t));
        const a = hill(.7-phase*.07,.39,.030,.088);
        const b = hill(.34+phase*.03,.63,.021,.066);
        const d = hill(1,.81,.025,.06);
        const value = .72*a+.46*b+.32*d+.05*Math.sin(12*u+9*z+phase)*Math.cos(5*z)+.04*Math.cos(16*u-5*z);
        const x = w*left + width*(u+(u-.55)*(z-.42)*.18+.04*Math.sin(z*5+u*2));
        const y = height*(.43+z*.62-value*.80+u*.05);
        const alpha = Math.max(0, Math.min(1,(u-.01)*3.1))*(.29+.68*z+value*.65);
        g.globalAlpha = Math.min(1,alpha);
        g.fillStyle = `rgb(${Math.round(78+value*210+z*55)},${Math.round(183+value*93+z*38)},${Math.round(127+value*20)})`;
        g.beginPath(); g.arc(x,y,.65+z*.55+value*.78,0,Math.PI*2);g.fill();
      }
    }
  }
  function el(tag,text,cls='') {
    const node = document.createElement(tag);
    node.className = cls;
    node.textContent = text;
    return node;
  }
  function refresh() {
    const stats = scan();
    paint();
    $('reset').disabled = !occupied();
    $('capacity').textContent = stats;
    const box = $('list');
    box.replaceChildren();
    if (mode===3) return weightMap(box);
    if (mode===1) {
      box.append(el('p',symbols ? 'The forecast uses up to four recent bytes. With no matching context, it falls back to shorter patterns or the most frequent byte.' : 'Start with a repeating pattern like ABACABAC. Each observed byte teaches the model what followed the previous bytes.'));
      return;
    }
    const items = mode===0 ? records : groups;
    if (!items.length) box.append(el('p',mode===0 ? 'No examples yet. Teach one reply above or try the demo.' : 'No readings yet. Each new group tracks a moving average of similar readings.'));
    for (const [input,answer,index] of items) {
      const line = el('div','','cell');
      const data = el('div','','data');
      data.append(el('span',input),el('span',answer));
      line.append(data);
      if (mode===0) {
        const edit = el('button','Use');
        edit.title = 'Copy this example into the training fields';
        bind(edit,'click',()=>{
          fill('lesson',input); fill('reply',answer); fill('query',input);
          $('lesson').focus();
          message('Teach the same phrase again to replace its reply.');
        });
        const remove = el('button','Forget');
        bind(remove,'click',async()=>{
          if (!await question('Forget this example?',input,'Forget')) return;
          checked(core.forget(index)); persist(); clearPrediction(); message('Example removed.');
        });
        line.append(edit,remove);
      }
      box.append(line);
    }
  }
  function occupied() { return [records.length,symbols,groups.length,classes][mode]; }
  const field = (id,title,hint,max,area=false) =>
    `<label for="${id}"><span class="line">${title}<span id="${id}-count" class="count"></span></span>
    ${area?`<textarea id="${id}" placeholder="${hint}" data-max="${max}"></textarea>`:
    `<input autocomplete="off" id="${id}" placeholder="${hint}" data-max="${max}">`}</label>`;
  const testField = (title,placeholder,max,action) =>
    `<div class="line"><label for="query" style="margin:0">${title}</label><span class="count" id="query-count"></span></div>
     <div class="row" style="margin-bottom:16px"><input data-max="${max}" id="query" placeholder="${placeholder}" autocomplete="off"><button class="dark" type="submit">${action} ${svg('arrow')}</button></div>`;
  const head = (n,title,desc)=>`<div class="head"><span class="num">0${n}</span><h2>${title}</h2></div><p>${desc}</p>`;
  function count(node) {
    const n = encoder.encode(node.value).length, max = Number(node.dataset.max);
    const counter = $(node.id+'-count');
    counter.textContent = n ? `${n}/${max} B` : '';
    counter.className = 'count'+(n>max?' over':'');
  }
  function fill(id,text) { $(id).value = text; count($(id)); }
  function clearPrediction() { $('answer').replaceChildren(); }

  function weightMap(box) {
    const row = el('div','','neurons');
    const weights = new Int8Array(mem.buffer);
    for (let k=0;k<10;k++) {
      const ptr = core.neuron(k);
      const tile = el('div',''), c = document.createElement('canvas');
      c.height=c.width=8;
      const ctx = c.getContext('2d');
      c.setAttribute('aria-label',ptr?`Learned weights for ${k}`:`No examples of ${k}`);
      for (let i=0;i<64;i++) {
        const v = ptr ? weights[ptr+i] : 0;
        ctx.fillStyle = ptr ? (v>=0 ? `hsl(145,49%,${94-Math.min(72,v*2)}%)` : `hsl(24,79%,${94-Math.min(55,-v*2)}%)`) : '#e9eeea';
        ctx.fillRect(i%8,Math.floor(i/8),1,1);
      }
      tile.append(c,el('span',k)); row.append(tile);
    }
    box.append(row,el('p','Green cells favor a digit. Orange cells count against it. Gray tiles have no training yet.'));
  }
  function sketchPage() {
    $('studio').innerHTML = `<div class="grid">
      <section class="card">${head(1,'Draw a digit','Use a finger or mouse. Draw one large digit from 0 to 9.')}
        <canvas id="pad" width="256" height="256" aria-label="Digit drawing pad"></canvas>
        <div class="padbar"><button class="subtle" id="clear">Clear</button><button class="dark" id="guess">Recognize ${svg('arrow')}</button></div>
      </section>
      <section class="card">${head(2,'Train the recognizer','Try the demo for a trained model, or teach it your own digits.')}
        <div id="answer" class="answer" aria-live="polite" data-empty="Your prediction will appear here."></div>
        <div id="digits" aria-label="Correct digit"></div>
        <button class="go" id="teachDigit" disabled>${svg('plus')}Teach this digit</button>
      </section></div>
      <section class="card memory"><div class="line"><h2>Learned weights</h2><span class="micro" id="capacity"></span></div><div id="list"></div></section>`;
    const pad = $('pad'), ctx = pad.getContext('2d',{willReadFrequently:true});
    let selected = -1, pointer = null;
    for (let k=0;k<10;k++) {
      const btn = el('button',k,'subtle');
      btn.setAttribute('aria-pressed','false');
      bind(btn,'click',()=>{
        selected = k;
        for (const b of $('digits').children) b.setAttribute('aria-pressed',String(b===btn));
        $('teachDigit').disabled=false;
      });
      $('digits').append(btn);
    }
    ctx.lineWidth=22; ctx.lineCap=ctx.lineJoin='round'; ctx.strokeStyle='#153c2e';
    const pos = e=>{
      const r=pad.getBoundingClientRect();
      return [(e.clientX-r.left)*256/r.width,(e.clientY-r.top)*256/r.height];
    };
    bind(pad,'pointerdown',e=>{
      if (pointer!==null) return;
      pointer=e.pointerId; pad.setPointerCapture(pointer);
      clearPrediction();
      const [x,y]=pos(e);
      ctx.beginPath(); ctx.moveTo(x,y); ctx.lineTo(x+.01,y); ctx.stroke();
    });
    bind(pad,'pointermove',e=>{
      if (e.pointerId!==pointer) return;
      ctx.lineTo(...pos(e)); ctx.stroke();
    });
    bind(pad,'lostpointercapture',e=>{if (e.pointerId===pointer) pointer=null;});
    click('clear',()=>{ ctx.clearRect(0,0,256,256); clearPrediction(); message(); });
    function pixels() {
      const data=ctx.getImageData(0,0,256,256).data;
      let left=256,top=256,right=-1,bottom=-1;
      for (let i=0;i<256*256;i++) if (data[i*4+3]>32) {
        const x=i%256,y=i>>8;
        left=Math.min(left,x);right=Math.max(right,x);top=Math.min(top,y);bottom=Math.max(bottom,y);
      }
      if (right<0) throw new Error('Draw a digit on the pad first.');
      const w=right-left+1,h=bottom-top+1,scale=Math.min(7.7/h,6.7/w);
      const ink=new Float32Array(64);
      for (let y=top;y<=bottom;y++) for (let x=left;x<=right;x++) {
        const a=data[4*(y*256+x)+3]/255;
        const col=Math.floor(4+(x-left-w/2)*scale);
        const row=Math.floor(4+(y-top-h/2)*scale);
        ink[row*8+col]+=a*scale*scale;
      }
      mem.set(Uint8Array.from(ink,x=>Math.min(16,Math.round(x*23))),offset);
    }
    click('guess',()=>{
      pixels(); checked(core.draw(-1));
      const k=result[0];
      show('Predicted digit', k<0?'No clear match':String(k),classes===0?'Teach a digit or try the demo.':classes<10?`Only ${classes} of 10 classes have examples. Select the correct digit below.`:'Choose the correct digit below to improve future predictions.');
    });
    click('teachDigit',()=>{
      pixels(); checked(core.draw(selected)); persist();
      show('Training complete',`Learned ${selected}`,'Clear the pad and try another drawing.');
      trainingNote('Updated the recognizer on this device.');
    });
    refresh();
  }

  function render() {
    if (mode===3) return sketchPage();
    let first, second, action, empty;
    if (mode===0) {
      first = head(1,'Teach a reply','Give your model a phrase and the answer to remember.')+
        field('lesson','Example phrase','Where are my keys?',71)+field('reply','Reply','In the blue bowl by the door.',111);
      second = head(2,'Ask the model','Try different wording to see how closely it matches.')+
        testField('Question','Where are my keys now?',71,'Ask');
      action='Teach model'; empty='Your predicted reply will appear here.';
    } else if (mode===1) {
      first = head(1,'Teach a sequence','Append new observations. Repeating patterns work best.')+
        field('lesson','Sequence','ABACABACABAC',4096,true);
      second = head(2,'Predict what follows','Leave the context blank to continue the last sequence.')+
        testField('Context (optional)','Use latest observations',256,'Predict');
      action='Learn sequence'; empty='The next 12 predicted bytes will appear here.';
    } else {
      first = head(1,'Learn a reading','Use 1–16 whole numbers from 0 to 255. Keep the width fixed.')+
        field('lesson','Channels','24, 40, 172',100)+field('reply','Class name (optional)','Leave blank to discover groups',23);
      second = head(2,'Check a reading','Compare new values with trained classes or discovered groups.')+
        `<label><span class="line">Compare with</span><select id="method"><option value="0">Automatic groups</option><option value="1">Named classes</option></select></label>`+
        testField('Channels','26, 42, 169',100,'Check');
      action='Learn reading'; empty='Your closest match will appear here.';
    }
    $('studio').innerHTML = `<div class="grid">
      <form class="card" id="train">${first}<div class="action"><button class="go" type="submit">${svg('plus')}${action}</button></div></form>
      <form class="card" id="test">${second}<div class="answer" data-empty="${empty}" aria-live="polite" id="answer"></div></form>
      </div><section class="card memory"><div class="line"><h2>${['Learned examples','Pattern memory','Learned centers'][mode]}</h2><span class="micro" id="capacity"></span></div><div id="list"></div></section>`;
    document.querySelectorAll('[data-max]').forEach(node=>bind(node,'input',()=>{
      count(node); message(); if (node.id==='query') clearPrediction();
    }));
    bind($('train'),'submit',e=>{e.preventDefault(); train();});
    bind($('test'),'submit',e=>{e.preventDefault(); message(); clearPrediction(); predict();});
    refresh();
    if (mode===2) {
      $('method').value = groups.some(row=>row[3]) && !groups.some(row=>!row[3]) ? '1':'0';
      bind($('method'),'change',clearPrediction);
    }
  }

  function teach(input,reply) {
    put(input,71); put(reply,111,72); checked(core.teach());
  }
  function vector(text,learning,label='') {
    const parts = text.trim().split(/[\s,]+/);
    if (!text.trim() || parts.length>16 || parts.some(x=>!/^\d{1,3}$/.test(x)||Number(x)>255))
      throw new Error('Enter 1–16 whole numbers from 0 to 255, separated by commas or spaces.');
    mem.set(parts.map(Number),offset);
    put(label,23,16);
    const labeled = learning ? !!label : $('method').value==='1';
    checked(core.vector(parts.length,learning,labeled));
    const [index,distance,novel,ptr] = result;
    return {index,distance,novel,label:str(ptr),labeled};
  }
  function trainingNote(text) {
    message(memoryOnly ? text+' Export your model before closing this page.' : text);
  }
  function train() {
    const input = $('lesson').value, reply = $('reply')?.value.trim()||'';
    let note;
    if (mode===0) {
      teach(input.trim(),reply);
      note = 'Reply learned. Try the same question or change a few words.';
      fill('query',input.trim());
    } else if (mode===1) {
      const n = put(input,4096);
      checked(core.feed(n));
      note = `Learned ${n} bytes. The forecast uses your latest observations.`;
      fill('query','');
    } else {
      const r = vector(input,true,reply);
      $('method').value = reply?'1':'0';
      note = reply ? `Learned a reading for “${reply}”.` : `${r.novel?'Created':'Updated'} group ${r.index+1}.`;
      fill('query',input);
    }
    clearPrediction();
    persist();
    fill('lesson','');
    if ($('reply')) fill('reply','');
    if (mode===1) predict();
    trainingNote(note);
  }
  function show(heading,body,hint) {
    const node = $('answer');
    node.replaceChildren(el('span',heading,'micro'), typeof body==='string'?el('strong',body):body,el('p',hint));
  }
  function predict() {
    const query = $('query').value;
    if (mode===0) {
      put(query.trim(),71);
      checked(core.ask());
      const [index,score,runner,ptr] = result;
      const reply = str(ptr);
      if (index < 0) show('No match','I haven’t learned that yet.','Teach a matching phrase and reply.');
      else {
        const source = str(core.example(index,0));
        show(reply ? 'Predicted reply' : 'Unsure',reply || 'No clear match.',
          `Closest phrase “${source}” · Similarity ${score}/100${runner?' · Next best '+runner+'/100':''}`);
      }
    } else if (mode===1) {
      const ptr = core.next(put(query,256));
      if (!ptr) { show('No pattern','No observations yet.','Teach a sequence first.'); return; }
      const [order,hits,total] = result;
      const row = el('div','','forecast');
      for (const b of mem.slice(ptr,ptr+12)) {
        const value = b===32?'␣':b>=33&&b<127?String.fromCharCode(b):'\\x'+b.toString(16).padStart(2,'0');
        row.append(el('b',value));
      }
      show('12-byte forecast',row,`First byte seen ${hits} of ${total} times with ${order} bytes of context.`);
    } else {
      const r = vector(query,false);
      if (r.index<0) {
        show('No match',r.labeled?'No named classes yet.':'No automatic groups yet.',r.labeled?'Teach a reading with a class name.':'Teach a reading with the class name blank.');
      } else {
        const title = r.novel?'Unusual reading':r.labeled?r.label||'Too close to call':`Group ${r.index+1}`;
        show('Nearest center',title,`Distance ${r.distance} · Match radius 32 · Center ${r.index+1}`);
      }
    }
  }
  document.querySelectorAll('[data-mode]').forEach(btn=>bind(btn,'click',()=>{
    const m = Number(btn.dataset.mode);
    if (mode===m) return;
    mode=m;
    document.querySelectorAll('[data-mode]').forEach(t=>t.setAttribute('aria-pressed',String(t===btn)));
    message(); render();
  }));
  click('demo',async()=>{
    if (occupied() && !await question('Replace this mode’s training?',`The demo replaces your ${names[mode]} data only. Export a copy first if you want to keep it.`,'Load demo')) return;
    core.reset(mode);
    if (mode===3) {
      mem.set(decode('__DIGITS__'),offset);
      core.demo_weights();
      render(); persist();
      trainingNote('Loaded a recognizer trained on 1,437 handwritten digits. Draw your own and press Recognize.');
      return;
    }
    render();
    if (mode===0) {
      teach('Where are my keys?','In the blue bowl by the door.');
      teach('Where is my notebook?','On the top shelf.');
      teach('What time is lunch?','Lunch starts at noon.');
      fill('query','Where are my keys now?');
    } else if (mode===1) {
      checked(core.feed(put('ABACABACABACABAC',4096)));
      fill('query','BA');
    } else {
      vector('20,36,170',true); vector('24,40,172',true); vector('201,180,31',true);
      fill('query','26,42,169');
    }
    persist(); predict();
    trainingNote(['Learned three example replies. Try “Where is my notebook?” or teach your own.',
      'Learned ABAC repeated four times. Compare the forecasts after BA and CA.',
      'Grouped three unlabeled readings into two clusters. Try 115, 120, 100 to test an unusual reading.'][mode]);
  });
  click('reset',async()=>{
    if (!await question(`Reset ${names[mode]} learning?`,'This removes all training in this mode. Other modes will stay as they are.','Reset mode')) return;
    core.reset(mode); render(); persist(); message('Training cleared for this mode.');
  });
  click('export',()=>{
    const url = URL.createObjectURL(new Blob([snapshot()],{type:'application/octet-stream'}));
    const link = document.createElement('a');
    link.href = url; link.download = 'studio.pulse'; link.click();
    setTimeout(()=>URL.revokeObjectURL(url),15000);
    message('Export includes all modes and readable examples. Keep the file private.');
  });
  click('import',()=>$('file').click());
  bind($('file'),'change',async()=>{
    const file = $('file').files[0];
    $('file').value = '';
    if (!file) return;
    if (file.size !== fileSize) throw new Error(`Expected a standard ${fileSize}-byte Pulse model.`);
    const bytes = new Uint8Array(await file.arrayBuffer());
    if ((records.length||symbols||groups.length||classes) && !await question('Replace all training?', 'Importing a model replaces all four modes. Export your current model first to keep it.','Import')) return;
    load(bytes); render(); persist(); trainingNote('Imported all four modes.');
  });
  try {
    const saved = localStorage.getItem(key);
    if (saved) {
      load(decode(saved));
      $('storage').textContent='Saved locally';
    }
  } catch {
    sessionOnly();
    message('Could not restore local storage. Working in memory until you close the page. Export to keep your data.',true);
  }
  window.addEventListener('resize',paint);
  render();
}
try { init(); } catch (error) {
  const note = document.getElementById('notice');
  note.hidden = false;
  note.className = 'error';
  note.textContent = 'Could not start Pulse. Use a browser with WebAssembly enabled. ' + error.message;
}
