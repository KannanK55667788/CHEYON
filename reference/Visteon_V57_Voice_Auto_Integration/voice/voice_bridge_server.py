#!/usr/bin/env python3
"""Local prototype: authenticated half-duplex 16 kHz PCM to 22.05 kHz WAV."""
import hmac, io, os, re, socket, socketserver, struct, time, wave
from pathlib import Path
import numpy as np
import requests
from faster_whisper import WhisperModel
from piper.voice import PiperVoice
from actions import dispatch_text, execute_action, runtime, state, cockpit_related

BASE = Path(__file__).resolve().parent
TOKEN = os.environ['CHEYON_BRIDGE_TOKEN'].encode('ascii')
if len(TOKEN) != 32: raise SystemExit('CHEYON_BRIDGE_TOKEN must be 32 ASCII characters')
MAX_PCM = 16000 * 2 * 8

def exact(sock, n):
    data = bytearray()
    while len(data) < n:
        b = sock.recv(n-len(data))
        if not b: raise EOFError('connection closed')
        data.extend(b)
    return bytes(data)

def response(sock, status, data):
    sock.sendall(struct.pack('!BI',status,len(data))+data)

class Engine:
    def __init__(self):
        self.stt = WhisperModel('tiny.en',device='cpu',compute_type='int8',cpu_threads=1,num_workers=1,download_root=str(BASE/'whisper-cache'),local_files_only=True)
        self.voice = PiperVoice.load(str(BASE/'models/en_US-lessac-medium.onnx'))
    def process(self, pcm, wake_only=False):
        audio=np.frombuffer(pcm,dtype='<i2').astype(np.float32)/32768
        start=time.monotonic()
        # Silence/noise rejection; no wake phrase. Keep valid short commands.
        if float(np.sqrt(np.mean(audio*audio))) < 0.004:return b''
        seg,_=self.stt.transcribe(audio,language='en',beam_size=1,condition_on_previous_text=False,vad_filter=True,vad_parameters={'min_silence_duration_ms':450,'speech_pad_ms':200})
        text=' '.join(x.text.strip() for x in seg if x.avg_logprob>=-1.1 and not (x.no_speech_prob>.65 and x.avg_logprob<-.6)).strip()
        print('STT seconds:',round(time.monotonic()-start,2),flush=True)
        print('RECOGNIZED:',repr(text),flush=True)
        if not text:
            if wake_only:return b''
            reply='I could not hear you. Please try again.'
        elif (intent := dispatch_text(text)) is not None:
            reply=execute_action(intent)
            print('Direct vehicle intent:',intent['action'],flush=True)
        elif cockpit_related(text):
            reply='I cannot verify that vehicle request. Try asking for a specific reading, opening a page, or naming a video.'
        else:
            start=time.monotonic()
            r=requests.post('http://127.0.0.1:11434/api/chat',json={'model':'qwen2.5:0.5b','stream':False,'keep_alive':'5m','messages':[{'role':'system','content':'You are CHEYON, an automotive assistant. Reply in plain spoken English in at most two short sentences. General conversation only on this path. Never invent vehicle values or claim to perform a command.'},{'role':'user','content':text}], 'options':{'num_ctx':1024,'num_thread':1,'num_predict':40,'temperature':0.2}},timeout=65)
            r.raise_for_status()
            reply=r.json()['message']['content'].strip()[:350] or 'Please try again.'
            print('LLM seconds:',round(time.monotonic()-start,2),flush=True)
        start=time.monotonic()
        print('CHEYON REPLY:',reply,flush=True)
        chunks=list(self.voice.synthesize(reply))
        if not chunks: raise RuntimeError('empty voice response')
        out=io.BytesIO()
        with wave.open(out,'wb') as w:
            w.setnchannels(1);w.setsampwidth(2);w.setframerate(chunks[0].sample_rate)
            for c in chunks:w.writeframes(c.audio_int16_bytes)
        print('TTS seconds:',round(time.monotonic()-start,2),flush=True)
        return out.getvalue()

class Handler(socketserver.BaseRequestHandler):
    def handle(self):
        s=self.request;s.settimeout(10)
        try:
            magic,token,n=struct.unpack('!4s32sI',exact(s,40))
            if magic not in (b'CHV1',b'CHV2') or not hmac.compare_digest(token,TOKEN):
                response(s,1,b'Invalid bridge token or protocol');return
            if n==0:response(s,0,b'CHEYON V57 READY' if magic==b'CHV2' else b'CHEYON READY');return
            if n>MAX_PCM or n<3200 or n%2:response(s,1,b'Invalid audio length');return
            if os.environ.get('CHEYON_REQUIRE_APPROVED')=='1' and state().get('connected')!='1':response(s,1,b'Approve HARALD on CHEYON first');return
            pcm=exact(s,n)
            runtime.set('thinking',0)
            try:
                wav=self.server.engine.process(pcm, wake_only=(magic==b'CHV2'))
                runtime.set('speaking',0)
                response(s,0,wav)
            finally:
                runtime.set('idle',0)
        except (OSError,EOFError,ValueError,RuntimeError,requests.RequestException) as e:
            print('Bridge request failed:',type(e).__name__,flush=True)
            try:response(s,1,b'Audio processing failed; check Debian terminal')
            except OSError:pass
        except Exception as e:
            print('Bridge processing error:',type(e).__name__,flush=True)
            try:response(s,1,b'Audio processing failed; check Debian terminal')
            except OSError:pass

class Server(socketserver.TCPServer):
    allow_reuse_address=True

if __name__=='__main__':
    with Server(('192.168.100.3',8095),Handler) as server:
        server.engine=Engine()
        runtime.start()
        print('CHEYON BRIDGE READY on 192.168.100.3:8095',flush=True)
        server.serve_forever()
