import sys, pathlib, tempfile, subprocess, ssl, urllib.request, urllib.error, io, json, time, base64, os
from PIL import Image
sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'documents'))
from document_server import import_document,derive
with tempfile.TemporaryDirectory() as tmp:
 p=pathlib.Path(tmp);root=p/'docs';root.mkdir();im=Image.new('RGB',(600,800),'white');buf=io.BytesIO();im.save(buf,'PNG');png=buf.getvalue();assert import_document(png,'rc',root)==1
 assert (root/'rc/page-1.png').exists();old=(root/'rc/page-1.png').read_bytes()
 try:import_document(b'not an image','rc',root);raise AssertionError('accepted invalid')
 except ValueError:pass
 assert (root/'rc/page-1.png').read_bytes()==old
 buf=io.BytesIO();im.save(buf,'PDF',save_all=True,append_images=[im]);assert import_document(buf.getvalue(),'insurance',root)==2
 assert (root/'insurance/page-2.png').exists()
 pw='local-test-only-password';salt=os.urandom(16);(root/'auth.json').write_text(json.dumps({'salt':salt.hex(),'hash':derive(pw,salt).hex()}))
 subprocess.run(['openssl','req','-x509','-newkey','rsa:2048','-nodes','-days','1','-keyout',str(p/'key.pem'),'-out',str(p/'cert.pem'),'-subj','/CN=localhost','-addext','subjectAltName=IP:127.0.0.1'],stdout=subprocess.DEVNULL,stderr=subprocess.DEVNULL,check=True)
 proc=subprocess.Popen([sys.executable,str(pathlib.Path(__file__).resolve().parents[1]/'documents/document_server.py'),'--root',str(root),'--cert',str(p/'cert.pem'),'--key',str(p/'key.pem')]);time.sleep(2)
 try:
  ctx=ssl.create_default_context(cafile=str(p/'cert.pem'))
  def request(password):
   req=urllib.request.Request('https://127.0.0.1:8443/upload/service',data=png,headers={'Authorization':'Basic '+base64.b64encode(('harald:'+password).encode()).decode()})
   return urllib.request.urlopen(req,context=ctx,timeout=8)
  try:request('wrong');raise AssertionError('unauthorized upload accepted')
  except urllib.error.HTTPError as e:assert e.code==401
  assert not (root/'service').exists()
  with request(pw) as response:assert response.status==200
  assert (root/'service/page-1.png').exists()
 finally:proc.terminate();proc.wait(timeout=5)
 print('PASS: PNG and multi-page PDF import, invalid upload preserves original, TLS certificate validation, wrong password rejected, authenticated upload stored')
