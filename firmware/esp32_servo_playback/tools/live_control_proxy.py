"""Local patched UI for a fixed live ESP32. User clicks control real hardware.
Binds loopback only; no automatic ownership or motion requests. Logs POST failures
without browser tokens. Useful for diagnosing UI changes before flashing.
"""
import json
import urllib.request
import urllib.error
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit
ROOT = Path(__file__).resolve().parents[1]
UPSTREAM = 'http://172.27.161.218:8080'
ASSETS = {'/':'setup_page.html','/strum.js':'strum_panel.js','/access.js':'shared_access.js'}
BANNER = '<div style="padding:12px;background:#fff1c9;color:#382d10;font:16px system-ui"><strong>LIVE ESP32 — diagnostic control page</strong><br>These controls move the real instrument. Local UI patch; device firmware unchanged.</div>'
class Handler(BaseHTTPRequestHandler):
    def log_message(self, *_): pass
    def respond(self, status, content, kind='text/plain; charset=utf-8'):
        self.send_response(status)
        self.send_header('Content-Type',kind)
        self.send_header('Cache-Control','no-store')
        self.send_header('Content-Length',str(len(content)))
        self.end_headers()
        try: self.wfile.write(content)
        except (BrokenPipeError,ConnectionResetError): pass
    def handle_request(self):
        parsed=urlsplit(self.path)
        if parsed.scheme or parsed.netloc or not parsed.path.startswith('/') or parsed.path.startswith('//'):
            return self.respond(400,b'Invalid device path')
        path=parsed.path
        if self.command=='GET' and path in ASSETS:
            data=(ROOT/'main'/ASSETS[path]).read_bytes()
            if path=='/': data=data.replace(b'<body>',b'<body>'+BANNER.encode(),1)
            return self.respond(200,data,'text/html; charset=utf-8' if path=='/' else 'application/javascript; charset=utf-8')
        if path.startswith('/firmware/') and self.command!='GET':
            return self.respond(403,b'Firmware updates use setup Wi-Fi, not this diagnostic page.')
        try:
            length=int(self.headers.get('Content-Length','0'))
            if length<0 or length>8192: return self.respond(413,b'Request too large')
            headers={k:v for k,v in self.headers.items() if k.lower().startswith('x-')}
            headers['Accept-Encoding']='identity'
            data=self.rfile.read(length) if self.command=='POST' else None
            request=urllib.request.Request(UPSTREAM+self.path,data=data,headers=headers,method=self.command)
            try:
                with urllib.request.urlopen(request,timeout=4) as response:
                    status=response.status;kind=response.headers.get('Content-Type','text/plain');body=response.read()
            except urllib.error.HTTPError as error:
                status=error.code;kind=error.headers.get('Content-Type','text/plain');body=error.read()
            if self.command=='POST':
                record={'method':'POST','path':path,'status':status}
                if status>=400: record['error']=body.decode('utf-8',errors='replace')[:300]
                print(json.dumps(record),flush=True)
            self.respond(status,body,kind)
        except Exception as error:
            print(json.dumps({'path':path,'error':str(error)}),flush=True)
            self.respond(502,b'ESP32 connection unavailable. Check power and network.')
    do_GET=handle_request
    do_POST=handle_request
if __name__=='__main__':
    print('LIVE ESP32 patched controls: http://127.0.0.1:8767 (not a simulator)',flush=True)
    ThreadingHTTPServer(('127.0.0.1',8767),Handler).serve_forever()
