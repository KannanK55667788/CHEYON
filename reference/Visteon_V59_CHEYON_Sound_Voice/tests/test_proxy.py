import pathlib,socket,subprocess,tempfile,threading,time,struct
root=pathlib.Path(__file__).resolve().parents[1]
def exact(s,n):
    b=b''
    while len(b)<n:
        v=s.recv(n-len(b));assert v;b+=v
    return b
with tempfile.TemporaryDirectory() as td:
    t=pathlib.Path(td);(t/'voice_wifi.h').write_text((root/'tests/reference_host/voice_wifi.h').read_text().replace('"bcm0"','"lo"'))
    (t/'proxy.c').write_text((root/'tests/reference_host/voice_proxy_v57.c').read_text().replace('"192.168.100.3"','"127.0.0.2"'))
    subprocess.run(['cc','-O2','-Wall','-Wextra',str(t/'proxy.c'),'-o',str(t/'proxy')],check=True)
    server=socket.socket();server.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1);server.bind(('127.0.0.2',8095));server.listen(2);server.settimeout(5)
    token=b'a'*32;errors=[];event=b'CHEYON-EVENT-V58:playing'.ljust(3200,b'\0');cases=[(b'',b'CHEYON V58 READY'),(b'\x12\x34'*1600,b'RIFF mock response'),(event,b'')]
    def backend():
        try:
            for pcm,data in cases:
                c,_=server.accept()
                with c:
                    c.settimeout(5);magic,key,n=struct.unpack('!4s32sI',exact(c,40));assert magic==b'CHV2' and key==token and n==len(pcm);assert exact(c,n)==pcm
                    c.sendall(struct.pack('!BI',0,len(data))+data)
        except Exception as e:errors.append(e)
    th=threading.Thread(target=backend);th.start();p=subprocess.Popen([str(t/'proxy')],stdout=subprocess.PIPE,text=True)
    try:
        assert 'VOICE_PROXY_READY' in p.stdout.readline()
        for pcm,data in cases:
            with socket.create_connection(('127.0.0.1',8095),timeout=5) as c:
                c.sendall(struct.pack('!4s32sI',b'CHV2',token,len(pcm))+pcm);status,n=struct.unpack('!BI',exact(c,5));assert status==0 and exact(c,n)==data
        th.join(6);assert not th.is_alive() and not errors,errors
        print('PASS: IPv4-bound proxy, health request, PCM request, V58 event and empty response framing')
    finally:p.terminate();p.wait(timeout=5);server.close()
