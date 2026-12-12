import socket, subprocess, threading, time, struct, tempfile, signal
s=socket.socket();s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1);s.bind(('127.0.0.1',8090));s.listen(3);s.settimeout(10)
def read(c,n):
    r=b''
    while len(r)<n:
        b=c.recv(min(n-len(r),65536))
        if not b: raise EOFError
        r+=b
    return r
stats=[]
def rx():
    try:
        c,_=s.accept();c.settimeout(5);h=read(c,16);magic,seq,n,_=struct.unpack('!4I',h);assert n==1152000;read(c,n);time.sleep(2.6);c.close();c,_=s.accept();c.settimeout(5)
        while True:
            h=read(c,16);_,seq,n,_=struct.unpack('!4I',h);read(c,n);c.sendall(struct.pack('!I',seq));stats.append(seq)
    except (OSError,EOFError):pass
threading.Thread(target=rx,daemon=True).start()
with tempfile.TemporaryFile() as f:
    p=subprocess.Popen([__import__('sys').argv[1],'--host','127.0.0.1','--fps','15'],stdout=f,stderr=f)
    time.sleep(6.4);p.send_signal(signal.SIGTERM);p.wait(timeout=4);f.seek(0);logs=f.read().decode();print(logs)
    assert 'CLUSTER_LINK_LOST' in logs and 'RENDER_FPS=' in logs and stats
    import re
    fps=float(re.search(r'RENDER_FPS=([0-9.]+)',logs)[1]);assert fps>10, fps
    print('PASS: renderer kept running while first ACK stalled; later frames acknowledged:',len(stats))
s.close()
