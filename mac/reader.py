"""On-demand loopback reader for the Pulse Mac launcher. No external requests here."""
import ctypes
import hmac
from http.server import BaseHTTPRequestHandler, HTTPServer
import json
import os
from pathlib import Path
import socket
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import pulse


class Reader(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass  # Never log questions or launcher credentials.

    def setup(self):
        self.request.settimeout(5)
        super().setup()

    def send(self, code, data=b'', mime='application/json'):
        self.send_response(code)
        self.send_header('Content-Type', mime)
        self.send_header('Content-Length', str(len(data)))
        self.send_header('Cache-Control','no-store')
        self.send_header('Content-Security-Policy',"frame-ancestors 'none'")
        self.send_header('X-Content-Type-Options','nosniff')
        self.send_header('Cross-Origin-Resource-Policy','same-origin')
        self.send_header('Referrer-Policy','no-referrer')
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        pages={'/':'Pulse.html','/mini':'Pulse-Chat.html','/pocket':'Pulse-Pocket.html'}
        if self.headers.get('Host')!=self.server.host or self.path not in pages:
            return self.send(404)
        self.send(200,(self.server.home/pages[self.path]).read_bytes(),'text/html; charset=utf-8')

    def do_POST(self):
        if (self.headers.get('Host')!=self.server.host or self.path!='/library' or
            self.headers.get('Origin')!='http://'+self.server.host or
            self.headers.get('Content-Type')!='application/json' or
            not hmac.compare_digest(self.headers.get('X-Pulse','').encode(),self.server.key)):
            return self.send(403)
        try:
            size=int(self.headers.get('Content-Length',0))
            if not 0<size<=4096:
                return self.send(400)
            info=json.loads(self.rfile.read(size))
            action=info['action']
            if action=='read':
                terms=info.get('terms','')
                offset=info.get('offset',0)
                if not isinstance(terms,str) or len(terms)>400 or not isinstance(offset,int) or not 0<=offset<=2**53:
                    return self.send(400)
                result=pulse.lookup(self.server.db,terms,offset)
            elif action=='status':
                result=pulse.status(self.server.db)
            elif action in ('pause','resume'):
                result=pulse.switch(self.server.db,action=='pause')
            else:
                return self.send(400)
            self.send(200,json.dumps(result).encode())
        except (TypeError,KeyError,ValueError):
            self.send(400)


def activated():
    lib=ctypes.CDLL('/usr/lib/libSystem.B.dylib')
    fds=ctypes.POINTER(ctypes.c_int)()
    count=ctypes.c_size_t()
    code=lib.launch_activate_socket(b'Reader',ctypes.byref(fds),ctypes.byref(count))
    if code or count.value!=1:
        raise OSError(code,'Expected a launchd loopback socket')
    s=socket.socket(fileno=fds[0])
    lib.free(fds)
    s.setblocking(True)
    return s


def serve(listener, home, idle=15):
    host,port=listener.getsockname()
    if host!='127.0.0.1':
        raise ValueError('Only loopback is supported')
    with HTTPServer((host,port),Reader,bind_and_activate=False) as http:
        http.socket.close()
        http.socket=listener
        http.host=host+':'+str(port)
        http.key=(home/'access').read_bytes()
        http.home=home
        http.db=pulse.connect(home)
        http.timeout=idle
        http.done=False
        def stop():
            http.done=True
        http.handle_timeout=stop
        while not http.done:
            http.handle_request()
        http.db.close()


if __name__=='__main__':
    os.umask(0o077)
    serve(activated(),pulse.HOME)
