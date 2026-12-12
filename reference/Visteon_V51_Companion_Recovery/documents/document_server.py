#!/usr/bin/env python3
"""Local prototype upload endpoint. TLS + password, no document downloads."""
import argparse, base64, getpass, hashlib, hmac, http.server, json, os, pathlib, secrets, shutil, ssl, subprocess, tempfile, time, warnings
from PIL import Image, ImageOps
MAX_BYTES=8*1024*1024
SLOTS={'rc','insurance','licence','puc','service'}
Image.MAX_IMAGE_PIXELS=16_000_000
warnings.simplefilter('error', Image.DecompressionBombWarning)

def derive(password,salt): return hashlib.pbkdf2_hmac('sha256',password.encode(),salt,600000)
def setup(root):
    root.mkdir(mode=0o700,parents=True,exist_ok=True); os.chmod(root,0o700)
    if (root/'auth.json').exists(): raise SystemExit('auth.json already exists; do not overwrite blindly')
    pw=getpass.getpass('Choose a unique upload password (12+ characters): ')
    if len(pw)<12: raise SystemExit('Password too short')
    salt=secrets.token_bytes(16); (root/'auth.json').write_text(json.dumps({'salt':salt.hex(),'hash':derive(pw,salt).hex()}));os.chmod(root/'auth.json',0o600)

def import_document(data,slot,root):
    if slot not in SLOTS or not 0<len(data)<=MAX_BYTES: raise ValueError('Invalid slot or size')
    root.mkdir(mode=0o700,parents=True,exist_ok=True);os.chmod(root,0o700)
    with tempfile.TemporaryDirectory(prefix='.upload-',dir=root) as td:
        staging=pathlib.Path(td);out=staging/'ready';out.mkdir(mode=0o700)
        if data.startswith(b'%PDF-'):
            orig=out/'original.pdf';orig.write_bytes(data)
            info=subprocess.run(['pdfinfo',str(orig)],capture_output=True,text=True,timeout=10,check=True)
            pages=int(next(x.split(':',1)[1].strip() for x in info.stdout.splitlines() if x.startswith('Pages:')))
            if not 1<=pages<=8: raise ValueError('PDF must contain 1–8 pages')
            subprocess.run(['pdftoppm','-f','1','-l',str(pages),'-scale-to','1400','-png',str(orig),str(staging/'raster')],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,timeout=40,check=True)
            inputs=sorted(staging.glob('raster-*.png'))
            if len(inputs)!=pages: raise ValueError('PDF conversion failed')
        elif data.startswith(b'\x89PNG\r\n\x1a\n') or data.startswith(b'\xff\xd8\xff'):
            orig=out/('original.png' if data.startswith(b'\x89PNG') else 'original.jpg');orig.write_bytes(data);inputs=[orig]
        else: raise ValueError('Only PDF, PNG, JPEG accepted')
        for i,f in enumerate(inputs,1):
            with Image.open(f) as im:
                im=ImageOps.exif_transpose(im);im.thumbnail((1400,1400));im.convert('RGB').save(out/f'page-{i}.png',format='PNG')
        for f in out.iterdir(): os.chmod(f,0o600)
        target=root/slot;backup=staging/'old'
        if target.exists(): target.rename(backup)
        try: out.rename(target)
        except Exception:
            if backup.exists(): backup.rename(target)
            raise
    return len(inputs)

class Server(http.server.HTTPServer):
    def get_request(self):
        sock,addr=super().get_request();sock.settimeout(15);return sock,addr
class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self,*args): pass # no names, passwords or contents in logs
    def reply(self,code,message):
        b=message.encode();self.send_response(code);self.send_header('Content-Type','text/plain; charset=utf-8');self.send_header('Content-Length',str(len(b)));self.send_header('Cache-Control','no-store');self.send_header('Connection','close');self.end_headers();self.wfile.write(b);self.close_connection=True
    def do_POST(self):
        slot=self.path.removeprefix('/upload/') if self.path.startswith('/upload/') else ''
        if slot not in SLOTS:return self.reply(404,'Invalid document category')
        auth=self.headers.get('Authorization','')
        try:
            value=base64.b64decode(auth[6:],validate=True).decode() if auth.startswith('Basic ') and len(auth)<1024 else ''
            user,password=value.split(':',1)
            ok=user=='harald' and hmac.compare_digest(derive(password,self.server.salt),self.server.password_hash)
        except Exception: ok=False
        if not ok:
            time.sleep(1);return self.reply(401,'Invalid password')
        if self.headers.get('Transfer-Encoding'):return self.reply(400,'Content-Length required')
        try: n=int(self.headers.get('Content-Length','0'))
        except ValueError:return self.reply(400,'Invalid length')
        if not 0<n<=MAX_BYTES:return self.reply(413,'Maximum 8 MiB')
        try:
            data=self.rfile.read(n)
            if len(data)!=n:raise ValueError('Incomplete upload')
            pages=import_document(data,slot,self.server.document_root)
        except Exception:return self.reply(422,'Rejected: invalid/unsupported document or conversion failed')
        return self.reply(200,f'Stored {pages} preview page(s)')

def main():
    os.umask(0o077);p=argparse.ArgumentParser();p.add_argument('--root',type=pathlib.Path,required=True);p.add_argument('--setup',action='store_true');p.add_argument('--cert',type=pathlib.Path);p.add_argument('--key',type=pathlib.Path);a=p.parse_args()
    if a.setup:return setup(a.root)
    auth=json.loads((a.root/'auth.json').read_text());server=Server(('127.0.0.1',8443),Handler);server.salt=bytes.fromhex(auth['salt']);server.password_hash=bytes.fromhex(auth['hash']);server.document_root=a.root
    ctx=ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER);ctx.minimum_version=ssl.TLSVersion.TLSv1_2;ctx.load_cert_chain(a.cert,a.key);server.socket=ctx.wrap_socket(server.socket,server_side=True);server.serve_forever()
if __name__=='__main__': main()
