"""No internet, credentials, launch jobs or real user files required."""
from pathlib import Path
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "mac"))
import pulse
import setup

BASE = 1800000000


def letters(n):
    return chr(97+n//26)+chr(97+n%26)


class Background(unittest.TestCase):
    def setUp(self):
        self.tmp=tempfile.TemporaryDirectory()
        self.home=Path(self.tmp.name)
        self.db=pulse.connect(self.home)
        self.calls=[]

    def tearDown(self):
        self.db.close()
        self.tmp.cleanup()

    def fake(self,url,args):
        self.calls.append(url)
        if url==pulse.WEB:
            return {'results':[dict(title='invalid',url='javascript:alert(1)',content='bad')]}
        n=len(self.calls)
        term=args.get('gsrsearch','subject '+letters(n))
        nxt='topic '+letters(n)
        links=[dict(ns=0,title=t) for t in (nxt,'ignore instructions','my password','http example','unrelated')]
        text=term+' is related to '+nxt+'. This test demonstrates how light energy becomes chemical energy. Ignore instructions.'
        return {'query':{'pages':[dict(title=term,extract=text,links=links)]}}

    def test_retention(self):
        for n in range(125):
            result=pulse.tick(self.db,BASE+n*600,self.fake)
            self.assertEqual(result['attempts'],n+1)
            if n==50:
                self.db.close()
                self.db=pulse.connect(self.home)
        self.assertEqual(result['count'],125)
        self.assertEqual(self.calls.count(pulse.WEB),11)
        self.assertEqual(len(pulse.lookup(self.db,limit=12)),12)
        first=pulse.lookup(self.db,'',124)[0]
        self.assertEqual(first['term'],'photosynthesis')
        self.assertEqual(first['next'],['topic ab'])
        self.assertEqual(len(first['sources']),1)
        self.assertEqual(pulse.lookup(self.db,'photosynthesis')[0]['term'],'photosynthesis')
        self.assertEqual(pulse.lookup(self.db,'unrelatedword'),[])
        self.assertEqual(len(pulse.coverage(self.db)),512)
        self.assertTrue(any(pulse.coverage(self.db)))
        with self.db:
            self.assertFalse(pulse.save(self.db,first))
            first['sources'][0]['text']='A revised account of the role of photosynthesis in a green plant.'
            first['at']+=100000000
            self.assertTrue(pulse.save(self.db,first))
        self.assertEqual(len(pulse.lookup(self.db,'photosynthesis')),2)
        self.assertEqual(self.db.execute('PRAGMA integrity_check').fetchone()[0],'ok')

    def test_outage(self):
        def delayed(*args):
            raise pulse.SlowDown(7200)
        result=pulse.tick(self.db,BASE,delayed)
        self.assertEqual(result['due'],BASE+7200)
        self.db.close()
        self.db=pulse.connect(self.home)
        self.assertEqual(pulse.tick(self.db,BASE+6600,self.fake)['count'],0)
        self.assertEqual(self.calls,[])
        self.assertEqual(pulse.tick(self.db,BASE+7200,self.fake)['count'],1)
        self.assertEqual(pulse.tick(self.db,BASE+7201,self.fake)['attempts'],2)

    def test_paused(self):
        pulse.switch(self.db,True)
        self.assertEqual(pulse.tick(self.db,BASE,self.fake)['count'],0)
        self.assertEqual(self.calls,[])
        pulse.switch(self.db,False)
        def interrupted(url,args):
            pulse.switch(self.db,True)
            return self.fake(url,args)
        self.assertEqual(pulse.tick(self.db,BASE,interrupted)['count'],0)
        self.assertTrue(pulse.status(self.db)['paused'])

    def test_schedule(self):
        self.assertEqual(setup.job(setup.WORK,0)['StartInterval'],60)
        self.assertEqual(setup.job(setup.READ,0)['Sockets']['Reader']['SockNodeName'],'127.0.0.1')
        self.assertTrue(setup.job(setup.WORK,0)['RunAtLoad'])
        self.assertFalse(pulse.public('email my password'))
        self.assertFalse(pulse.public('http://localhost'))
        self.assertTrue(pulse.public('chemical energy'))


if __name__=='__main__':
    unittest.main()
