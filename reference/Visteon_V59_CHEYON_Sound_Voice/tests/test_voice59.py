"""Loopback protocol tests with stub model imports, no model download."""
import pathlib,sys,os,tempfile,time,types,threading,socket,struct,io,wave
from unittest.mock import Mock
with tempfile.TemporaryDirectory() as d:
    os.environ['CHEYON_RUNTIME']=d;os.environ['CHEYON_BRIDGE_TOKEN']='a'*32;os.environ['CHEYON_REQUIRE_APPROVED']='1'
    sys.path.insert(0,str(pathlib.Path(__file__).resolve().parents[1]/'voice'))
    for module in ['faster_whisper','piper','piper.voice']:sys.modules[module]=types.ModuleType(module)
    sys.modules['faster_whisper'].WhisperModel=Mock();sys.modules['piper.voice'].PiperVoice=Mock()
    import voice_bridge_server as v
    import actions as a
    engine=object.__new__(v.Engine)
    engine.stt=Mock();engine.stt.transcribe.return_value=([types.SimpleNamespace(text='What is my battery percentage?',avg_logprob=-.1,no_speech_prob=.01)],None)
    engine.voice=Mock();engine.voice.synthesize.return_value=[types.SimpleNamespace(sample_rate=22050,audio_int16_bytes=struct.pack('<h',4000)*22050)]
    server=v.Server(('127.0.0.1',0),v.Handler);server.engine=engine
    thread=threading.Thread(target=server.serve_forever,daemon=True);thread.start()
    def send(data=b'',token=b'a'*32,magic=b'CHV2'):
        with socket.create_connection(server.server_address,timeout=3) as s:
            s.sendall(struct.pack('!4s32sI',magic,token,len(data))+data)
            status,n=struct.unpack('!BI',v.exact(s,5));return status,v.exact(s,n)
    def event(name):return (v.EVENT_PREFIX+name.encode()).ljust(3200,b'\0')
    def fresh(connected=1):a.atomic(a.ROOT/'vehicle.state',f'stamp={time.monotonic()}\nconnected={connected}\nbattery=78\n')
    a.atomic(a.ROOT/"sound.settings","CHEYON-SOUND1 65 75 50 80 1\n")
    assert send()==(0,b'CHEYON V59 READY')
    assert send(token=b'b'*32)[0]==1
    fresh(0);assert send(event('listening'))[0]==1
    fresh();assert send(event('settings'))==(0,b'CHEYON-SOUND1 65 75 50 80 1')
    a.atomic(a.ROOT/'sound.settings','CHEYON-SOUND1 20 0 50 30 0\n')
    assert send(event('settings'))==(0,b'CHEYON-SOUND1 20 0 50 30 0')
    assert send(struct.pack('<h',4000)*16000)[0]==1
    a.atomic(a.ROOT/'sound.settings','CHEYON-SOUND1 20 0 50 30 1\n')
    fresh();assert send(event('listening'))==(0,b'');assert v.runtime.snapshot()[1]=='listening'
    assert send(bytes(3200),magic=b'CHV1')==(0,b'')
    fresh();status,wav=send(struct.pack('<h',4000)*16000);assert status==0
    with wave.open(io.BytesIO(wav)) as w:assert w.getnframes()==22050
    t,m,r,h,reply=v.runtime.snapshot();assert m=='ready' and 'battery' in h and '78 percent' in reply
    fresh();assert send(event('playing'))==(0,b'');assert v.runtime.snapshot()[1:3][0]=='speaking' and v.runtime.snapshot()[2]>.1
    fresh();assert send(event('idle'))==(0,b'');assert v.runtime.snapshot()[1]=='idle'
    v.runtime.start();time.sleep(.22);assert '78 percent' in (a.ROOT/'conversation.state').read_text()
    server.shutdown();server.server_close();thread.join()
    print('PASS: V59 settings sync, disabled voice rejection, health, authorization, silence, real intent dispatch with stub STT/TTS, WAV, conversation IPC, playback envelope, idle')
