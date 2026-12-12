"""Native loopback regression; no GPIO or live vehicle inputs."""
import socket,struct,subprocess,tempfile,pathlib,time
root=pathlib.Path(__file__).resolve().parents[1]
with tempfile.TemporaryDirectory() as tmp:
    exe=pathlib.Path(tmp)/'fanout'
    subprocess.run(['cc','-std=c11','-Wall','-Wextra','-DFANOUT_INPUT_IP="127.0.0.2"','-DFANOUT_HOST_IP="127.0.0.3"',str(root/'relay/vehicle_fanout_v56.c'),'-o',str(exe)],check=True)
    listeners={}
    for address,port in [('127.0.0.1',18100),('127.0.0.1',18102),('127.0.0.3',8110),('127.0.0.3',8112),('127.0.0.3',8114)]:
        s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);s.bind((address,port));s.settimeout(2);listeners[port]=s
    tx=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);tx.bind(('127.0.0.3',0))
    proc=subprocess.Popen([str(exe)],stdout=subprocess.PIPE,text=True)
    try:
        assert 'VEHICLE_FANOUT_READY' in proc.stdout.readline()
        a=struct.pack('!9I',0x56544131,1,28,10000,0,128,200,0,0)
        d=struct.pack('!7I',0x56444731,2,3,0,0,0,0)
        for port,data,dests in [(8100,a,[18100,8110,8114]),(8102,d,[18102,8112,8114])]:
            tx.sendto(data,('127.0.0.2',port))
            for dest in dests:
                got,peer=listeners[dest].recvfrom(1024);assert got==data
                assert peer[0]==('127.0.0.1' if dest>18000 else '127.0.0.2')
        # No cluster renderer is running; CHEYON path is still fed.
        listeners[18102].close();tx.sendto(d,('127.0.0.2',8102));assert listeners[8112].recv(1024)==d;assert listeners[8114].recv(1024)==d
        tx.sendto(b'bad',('127.0.0.2',8102));listeners[8112].settimeout(.2)
        try: listeners[8112].recv(1024);raise AssertionError('invalid packet forwarded')
        except socket.timeout: pass
        print('FANOUT_PASS (renderer absent, valid and malformed packets)')
    finally:
        proc.terminate();proc.wait(timeout=3);tx.close()
        for s in listeners.values():s.close()
