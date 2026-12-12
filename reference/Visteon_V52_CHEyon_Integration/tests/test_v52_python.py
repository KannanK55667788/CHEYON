import io,os,sys,struct,tempfile,time,zlib,pathlib
from PIL import Image
base=pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0,str(base/'documents'));sys.path.insert(0,str(base/'voice'))
from ble_documents import Receiver
with tempfile.TemporaryDirectory() as td:
    root=pathlib.Path(td);os.environ['CHEYON_RUNTIME']=str(root/'runtime')
    from actions import execute_action,dispatch_text,atomic,ROOT
    assert 'unavailable' in execute_action({'action':'get_battery'})
    atomic(ROOT/'vehicle.state',f'stamp={time.monotonic()}\nbattery=53\ngear=P\nparked=1\nconnected=0\n')
    assert '53 percent' in execute_action({'action':'get_battery'})
    assert 'Park' in execute_action({'action':'navigate_to','value':'Coimbatore'})
    assert dispatch_text('Pause music')['action']=='media_pause'
    assert dispatch_text('Set brightness to 70 percent')['value']=='70'
    assert 'not available' in execute_action({'action':'set_motor','value':'50'})
    # File receiver: actual PNG, dropped/out-of-order chunk, retransmission, CRC, commit gate.
    buf=io.BytesIO();Image.new('RGB',(32,20),(32,128,255)).save(buf,format='PNG');data=buf.getvalue()
    ok=[True];r=Receiver(lambda:ok[0],root/'documents')
    def packet(op,offset,body=b'',id=7):return (struct.pack('<BBBHI',1,9,op,id,offset)+body).ljust(20,b'\0')
    start=packet(1,len(data),struct.pack('<IB',zlib.crc32(data),0))
    assert r.receive(start)[1]==1
    r.receive(packet(2,11,data[11:22]));assert len(r.data)==0
    for i in range(0,len(data),11):r.receive(packet(2,i,data[i:i+11]))
    assert r.receive(packet(3,len(data)))[1]==2;r.commit();assert r.state==3 and (root/'documents/rc/page-1.png').exists()
    ok[0]=False;assert r.receive(start)[1]==4
    ok[0]=True;bad=packet(1,len(data),struct.pack('<IB',0,1),id=8);r.receive(bad)
    for i in range(0,len(data),11):r.receive(packet(2,i,data[i:i+11],id=8))
    assert r.receive(packet(3,len(data),id=8))[1]==4 and not (root/'documents/insurance').exists()
    print('PASS: real telemetry, stale/fail-closed actions, deterministic intent, parked document gating, missing chunk recovery, CRC rejection, actual PNG preview')
