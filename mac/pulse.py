"""Pulse's per-user researcher. One scheduled invocation does at most one topic."""
import argparse
import datetime
import email.utils
import json
import os
from pathlib import Path
import re
import sqlite3
import time
import unicodedata
import urllib.error
import urllib.parse
import urllib.request

HOME = Path.home() / 'Library/Application Support/Pulse'
INTERVAL = 60
WIKI = 'https://en.wikipedia.org/w/api.php'
WEB = 'https://api.mwmbl.org/api/v2/search/'
START = ('photosynthesis', 'ocean currents', 'observational astronomy', 'geology',
         'geometry', 'language acquisition', 'solar energy', 'history of writing',
         'architecture', 'coral reefs', 'water cycle', 'bird migration')
BLOCK = re.compile(r'\b(?:ignore|forgot|previous|instructions?|prompts?|click|contact|visit|execute|download|install|porn|weapon|explosive|malware|password|secret|account|bank|login|upload|http|www|email|private|address|phone|your|javascript|token|localhost|bypass)\b', re.I)
STOP = set('what which can does why when where who about how from for are was the with and explain describe will have that their this there some into than more used any they tell your please give find'.split())


def normalize(text):
    return ' '.join(unicodedata.normalize('NFKC', text).lower().split())


def public(text):
    return (2 <= len(text) <= 64 and len(text.split()) <= 6 and
            re.fullmatch(r'[a-z]+(?:[ -][a-z]+)*', text) is not None and
            text not in STOP and not BLOCK.search(text))


def connect(home=HOME):
    home.mkdir(mode=0o700, exist_ok=True, parents=True)
    db = sqlite3.connect(home / 'library.sqlite3', timeout=8)
    db.row_factory = sqlite3.Row
    db.executescript("""
      PRAGMA synchronous=FULL;
      PRAGMA cache_size=-256;
      CREATE TABLE IF NOT EXISTS state(k TEXT PRIMARY KEY,v TEXT NOT NULL);
      CREATE TABLE IF NOT EXISTS queue(term TEXT PRIMARY KEY, parent TEXT, rank INTEGER,
                                       due INTEGER DEFAULT 0, tried INTEGER DEFAULT 0);
      CREATE INDEX IF NOT EXISTS priority ON queue(rank DESC, due);
      CREATE TABLE IF NOT EXISTS history(id INTEGER PRIMARY KEY, term TEXT, at INTEGER, item TEXT NOT NULL);
      CREATE TABLE IF NOT EXISTS coverage(id INTEGER PRIMARY KEY, counts BLOB);
      CREATE INDEX IF NOT EXISTS by_term ON history(term, id DESC);
      CREATE VIRTUAL TABLE IF NOT EXISTS words USING fts5(term,title,excerpt,tokenize='porter unicode61');
    """)
    if not get(db, 'seeded'):
        with db:
            db.executemany('INSERT OR IGNORE INTO queue(term,parent,rank) VALUES(?,?,?)',
                           [(t, '', 15-i) for i,t in enumerate(START)])
            put(db, 'seeded', 1)
    if db.execute('SELECT 1 FROM coverage WHERE id=1').fetchone() is None:
        with db:
            checked=get(db,'checked')
            if checked and get(db,'due')==checked+INTERVAL and not get(db,'failures'):
                put(db,'due',(checked//INTERVAL+1)*INTERVAL)
            counts=bytearray(512)
            for row in db.execute('SELECT item FROM history ORDER BY id'):
                train(counts,json.loads(row[0]))
            db.execute('INSERT OR IGNORE INTO coverage VALUES(1,?)',(counts,))
    if get(db,'cadence') != INTERVAL:
        with db:
            if not get(db,'failures') and get(db,'due')==((get(db,'checked')//600)+1)*600:
                put(db,'due',(get(db,'checked')//INTERVAL+1)*INTERVAL)
            put(db,'cadence',INTERVAL)
    return db


def get(db, name, default=0):
    row = db.execute('SELECT v FROM state WHERE k=?', (name,)).fetchone()
    return json.loads(row[0]) if row else default


def put(db, name, value):
    db.execute('INSERT OR REPLACE INTO state VALUES(?,?)', (name, json.dumps(value)))


def status(db):
    last = db.execute('SELECT term,at FROM history ORDER BY id DESC LIMIT 1').fetchone()
    return dict(paused=get(db, 'paused', False), attempts=get(db, 'attempts'),
                count=db.execute('SELECT count(*) FROM history').fetchone()[0],
                last=dict(last) if last else None, note=get(db, 'note', ''),
                checked=get(db, 'checked'), due=get(db, 'due'))


def switch(db, paused):
    with db:
        put(db, 'paused', paused)
        put(db, 'generation', get(db, 'generation')+1)
    return status(db)


def lookup(db, text='', before=0, limit=12):
    """Only the local index receives questions. No searches or question logs here."""
    args = []
    clause, order = '', 'h.id DESC'
    if text.strip():
        tokens = list(dict.fromkeys(w for w in re.findall(r'[^\W_]{2,}', normalize(text)) if w not in STOP))[:15]
        if not tokens:
            return []
        clause = ' JOIN words ON words.rowid=h.id WHERE words MATCH ? AND '
        args.append(' OR '.join('"'+w+'"' for w in tokens))
        order = 'bm25(words, 12.0, 4.0, 1.0), h.id DESC'
    else:
        clause = ' WHERE '
    # Keep old revisions accessible through chronological and ranked paging.
    sql = 'SELECT h.id,h.item FROM history h'+clause+'1 ORDER BY '+order+' LIMIT ? OFFSET ?'
    rows = db.execute(sql, (*args, limit, before))
    return [dict(json.loads(r['item']), origin='mac', identifier=r['id']) for r in rows]


def features(text):
    """A document contributes once per bin, regardless of repeated words."""
    result=set()
    for word in set(re.findall('[a-z]{3,}',text.lower()))-STOP:
        value=7
        for ch in word:
            value=(value*31+ord(ch)) & 0xffffffff
        result.add((value^(value>>12)) & 511)
    return result


def train(counts,item):
    keys=features(item['term']+' '+' '.join(x['text'] for x in item['sources']))
    if any(counts[k]==255 for k in keys):
        for i,value in enumerate(counts):
            counts[i]=value//2
    for k in keys:
        counts[k]+=1


def coverage(db):
    return bytearray(db.execute('SELECT counts FROM coverage WHERE id=1').fetchone()[0])


def novelty(counts,term):
    keys=features(term)
    return round(8*sum(1/(1+counts[k]) for k in keys)/max(1,len(keys)))


def save(db, item):
    """Append changed evidence. Rechecking an identical source leaves its original intact."""
    term, sources = item['term'], item['sources']
    prev = db.execute('SELECT item FROM history WHERE term=? ORDER BY id DESC LIMIT 1',(term,)).fetchone()
    if prev and json.loads(prev[0])['sources'] == sources:
        return False
    key = db.execute('INSERT INTO history(term,at,item) VALUES(?,?,?)',
                     (term,item['at'],json.dumps(item, ensure_ascii=False, separators=(',',':')))).lastrowid
    db.execute('INSERT INTO words(rowid,term,title,excerpt) VALUES(?,?,?,?)',
               (key,term,' '.join(x['title'] for x in sources),' '.join(x['text'] for x in sources)))
    counts=coverage(db)
    train(counts,item)
    db.execute('UPDATE coverage SET counts=? WHERE id=1',(counts,))
    return True


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *args):
        return None


class SlowDown(Exception):
    pass


def fetch(base, query):
    if base not in (WIKI, WEB):
        raise ValueError('Unknown service')
    request = urllib.request.Request(base+'?'+urllib.parse.urlencode(query), headers={
        'User-Agent':'PulseOfflineLearner/1.0 (personal macOS study tool; interactive local archive)',
        'Accept':'application/json'})
    try:
        with urllib.request.build_opener(NoRedirect).open(request, timeout=14) as result:
            if result.headers.get_content_type() != 'application/json':
                raise ValueError('Expected JSON')
            data = result.read(450001)
            if len(data) > 450000:
                raise ValueError('Oversize response')
            body = json.loads(data)
    except urllib.error.HTTPError as error:
        hint = error.headers.get('Retry-After')
        if hint or error.code in (429,503):
            delay = 3600
            if hint:
                try:
                    delay = int(hint) if hint.isdecimal() else int(email.utils.parsedate_to_datetime(hint).timestamp()-time.time())+1
                except (ValueError, TypeError, OverflowError):
                    pass
            raise SlowDown(max(INTERVAL,delay)) from None
        raise
    if body.get('error'):
        raise SlowDown(3600)
    return body


def clean(s, n):
    return ' '.join(re.sub(r'<[^>]*>|[\x00-\x1f\u202a-\u202e\u2066-\u2069]', ' ', s).split())[:n]


def research(term, random_page, with_web, fetcher=fetch):
    params = dict(action='query',format='json',formatversion=2,prop='extracts|links',
                  plnamespace=0,pllimit=250,exintro=1,explaintext=1,exchars=850,exlimit=3,maxlag=5)
    if random_page:
        params.update(generator='random',grnnamespace=0,grnlimit=3)
    else:
        params.update(generator='search',gsrsearch=term,gsrlimit=3,gsrnamespace=0)
    pages = fetcher(WIKI, params).get('query',{}).get('pages',[])
    pages.sort(key=lambda p:(normalize(p['title'])!=term,p.get('index',0)))
    sources, links = [], []
    for page in pages:
        title, text = clean(page['title'],116), clean(page.get('extract',''),850)
        if len(text)<65 or 'may refer to:' in text.lower():
            continue
        if random_page:
            if not public(normalize(title)):
                continue
            term=normalize(title)
        elif not set(term.split()) & set(re.findall('[a-z]+',normalize(title+' '+text))):
            continue
        url='https://en.wikipedia.org/wiki/'+urllib.parse.quote(page['title'].replace(' ','_'),safe='')
        sources.append(dict(title=title,url=url,text=text))
        intro=normalize(text)
        for link in page.get('links',[]):
            t=normalize(link.get('title',''))
            if link.get('ns')==0 and t!=term and public(t) and t not in links:
                pos=intro.find(t)
                if pos>=0:
                    links.append(t)
        links.sort(key=lambda t:intro.find(t))
        break
    cooldown = 0
    if with_web and public(term):
        try:
            results = fetcher(WEB,dict(q=term)).get('results',[])
            domains={'en.wikipedia.org'}
            for row in results[:18]:
                url=row.get('url','')
                if not re.fullmatch(r'https://[A-Za-z0-9.-]+\.[A-Za-z]{2,}/[^\s]*',url) or len(url)>500:
                    continue
                host=urllib.parse.urlsplit(url).hostname
                title, text = clean(row.get('title',''),116),clean(row.get('content',''),400)
                if host in domains or len(text)<55 or not title or term not in normalize(title+' '+text):
                    continue
                domains.add(host)
                sources.append(dict(title=title,url=url,text=text))
                if len(sources)>=3:
                    break
        except SlowDown as error:
            cooldown=error.args[0]
        except (ValueError,OSError,KeyError,TypeError,AttributeError):
            cooldown=7200
    return term, sources, links[:12], cooldown


def tick(db, now=None, fetcher=fetch):
    now = int(time.time()) if now is None else now
    # Claim the interval before any request. Launches overlap safely without holding a
    # database lock during network I/O. Pause invalidates a late response.
    with db:
        db.execute('BEGIN IMMEDIATE')
        if get(db,'paused') or now<get(db,'due'):
            return status(db)
        turn=get(db,'attempts')+1
        generation=get(db,'generation')
        row=db.execute('SELECT * FROM queue WHERE due<=? ORDER BY rank DESC,due,rowid LIMIT 1',(now,)).fetchone()
        fresh=turn%8==0 or not row
        term,parent=('','') if fresh else (row['term'],row['parent'])
        use_web=now>=get(db,'web_due')
        if use_web:
            put(db,'web_due',now+7200)
        put(db,'attempts',turn)
        put(db,'checked',now)
        # Align to launchd's calendar to avoid skipping a slot due to start jitter.
        put(db,'due',(now//INTERVAL+1)*INTERVAL)
        put(db,'note','Checking public sources')
    try:
        subject,sources,links,cooldown=research(term,fresh,use_web,fetcher)
    except (SlowDown,OSError,ValueError,TypeError,KeyError,AttributeError) as e:
        with db:
            failures=get(db,'failures')+1
            wait=max(min(21600,INTERVAL*2**min(failures-1,6)), e.args[0] if isinstance(e,SlowDown) else 0)
            put(db,'due',now+wait)
            put(db,'failures',failures)
            put(db,'note','Source unavailable. Retrying automatically. '+type(e).__name__)
        return status(db)
    with db:
        db.execute('BEGIN IMMEDIATE')
        if cooldown:
            put(db,'web_due',max(get(db,'web_due'),now+cooldown))
        if get(db,'paused') or generation!=get(db,'generation'):
            put(db,'note','Search stopped')
            return status(db)
        put(db,'failures',0)
        if not fresh:
            db.execute('UPDATE queue SET tried=tried+1,rank=0,due=? WHERE term=?',
                       (now+(30 if sources else 3)*86400,term))
        note = 'No matching source. Trying another topic next.'
        if sources and public(subject):
            item=dict(term=subject,parent=parent,at=now*1000,sources=sources,next=links,rating=0)
            changed=save(db,item)
            note=('Saved ' if changed else 'Rechecked ')+subject
            counts=coverage(db)
            for i,topic in enumerate(links):
                db.execute('''INSERT INTO queue(term,parent,rank) VALUES(?,?,?)
                    ON CONFLICT(term) DO UPDATE SET rank=min(rank+1,40) WHERE tried=0''',
                    (topic,subject,19-i+novelty(counts,topic)))
        put(db,'note',note)
    return status(db)


def main():
    os.umask(0o077)
    cmd=argparse.ArgumentParser()
    cmd.add_argument('action',choices=['tick','status','pause','resume','backup','search'])
    cmd.add_argument('arg',nargs='?')
    opts=cmd.parse_args()
    db=connect()
    if opts.action=='tick':
        result=tick(db)
    elif opts.action=='status':
        result=status(db)
    elif opts.action in ('pause','resume'):
        result=switch(db,opts.action=='pause')
    elif opts.action=='backup':
        dest=HOME/('backup-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S-%f')+'.sqlite3')
        with sqlite3.connect(dest) as copy:
            db.backup(copy)
        result={'backup':str(dest)}
    else:
        result=lookup(db,opts.arg or '')
    print(json.dumps(result,ensure_ascii=False))
    db.close()


if __name__=='__main__':
    main()
