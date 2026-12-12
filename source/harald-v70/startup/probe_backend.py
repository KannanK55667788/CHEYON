#!/usr/bin/env python3
"""On Debian, check the existing authenticated voice/media endpoint without printing its token."""
import socket,struct,json,sys
from pathlib import Path
key=(Path.home()/'cheyon-voice'/'bridge.token').read_text().strip().encode('ascii')
assert len(key)==32,'Bridge token format invalid'
def exact(s,n):
    b=bytearray()
    while len(b)<n:
        q=s.recv(n-len(b))
        if not q:raise EOFError('Bridge closed')
        b.extend(q)
    return bytes(b)
def request(op):
    p=('CHEYON-MEDIA-V66:'+op).encode().ljust(3200,b'\0')
    with socket.create_connection((sys.argv[1] if len(sys.argv)>1 else '192.168.100.3',8095),3) as s:
        s.settimeout(5);s.sendall(struct.pack('!4s32sI',b'CHV2',key,len(p))+p)
        code,n=struct.unpack('!BI',exact(s,5))
        if n>140000:raise ValueError('Unexpected response size')
        data=exact(s,n)
        if code:raise RuntimeError(data.decode('ascii',errors='replace'))
        return data
print('MEDIA STATUS:',json.loads(request('status')))
m=json.loads(request('manifest'));print('AUDIO MANIFEST:',m)
for idx in sorted(m):
    p=request(f'asset {idx} 0');size,offset=struct.unpack('!II',p[:8]);assert offset==0 and size==m[idx]['bytes'] and len(p)>8
    print(f'ASSET {idx}: {size} bytes, first block {len(p)-8} bytes')
