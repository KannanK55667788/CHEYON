#!/usr/bin/env python3
"""Small, unencrypted bench documents. Authorized BLE link and fresh park state required."""
import os, socket, struct, time, pathlib, zlib
from preview_import import import_document
ROOT=pathlib.Path.home()/"horizon-cheyon-v2/documents"
STATE=ROOT.parent/"voice-runtime/vehicle.state"
SLOTS=("rc","insurance","licence","puc","service")
HOST=("192.168.100.1",5114)
def parked():
    try:
        d=dict(x.split("=",1) for x in STATE.read_text().splitlines() if "=" in x)
        return 0<=time.monotonic()-float(d['stamp'])<1.5 and d['parked']=='1' and d['connected']=='1'
    except (OSError,ValueError,KeyError):return False
class Receiver:
    def __init__(self,ok=parked,root=ROOT):
        self.ok=ok;self.root=root;self.id=0;self.state=0;self.data=bytearray();self.size=0;self.crc=0;self.slot=0;self.at=0
    def reply(self):return struct.pack('<BBHI',1,self.state,self.id,len(self.data))
    def receive(self,p):
        if len(p)!=20 or p[:2]!=b'\x01\x09':return None
        op=p[2];i,n=struct.unpack_from('<HI',p,3)
        if not i:return None
        if not self.ok():
            self.id=i;self.state=4;self.data.clear();return self.reply()
        now=time.monotonic()
        if op==1:
            crc=struct.unpack_from('<I',p,9)[0];slot=p[13]
            if not 0<n<=65536 or slot>=len(SLOTS):return None
            if i!=self.id or now-self.at>45:
                self.id=i;self.state=1;self.data=bytearray();self.size=n;self.crc=crc;self.slot=slot
            elif (n,crc,slot)!=(self.size,self.crc,self.slot):return None
        elif i!=self.id or now-self.at>45:return None
        elif op==2 and self.state==1:
            if n==len(self.data) and n<self.size:self.data.extend(p[9:9+min(11,self.size-n)])
        elif op==3 and self.state==1:
            if n!=self.size or len(self.data)!=self.size or zlib.crc32(self.data)!=self.crc:self.state=4
            else:self.state=2
        self.at=now;return self.reply()
    def commit(self):
        if self.state!=2:return
        try:import_document(bytes(self.data),SLOTS[self.slot],self.root,self.ok);self.state=3
        except Exception as e:print('DOCUMENT_REJECTED',type(e).__name__,flush=True);self.state=4
        self.at=time.monotonic()
def main():
    os.umask(0o077);sock=socket.socket(socket.AF_INET,socket.SOCK_DGRAM);sock.bind(('192.168.100.3',5113));sock.settimeout(1);r=Receiver();print('BLE_DOCUMENT_READY UDP 5113',flush=True)
    while True:
        try:p,src=sock.recvfrom(21)
        except socket.timeout:
            if r.state==1 and (not parked() or time.monotonic()-r.at>45):r.state=4;r.data.clear()
            continue
        if src!=HOST:continue
        response=r.receive(p)
        if response is None:continue
        sock.sendto(response,HOST)
        if r.state==2:r.commit();sock.sendto(r.reply(),HOST)
if __name__=='__main__':main()
