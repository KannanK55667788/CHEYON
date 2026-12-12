"""Local validated vehicle API. No simulated values, no shell evaluation."""
import os, re, time, pathlib, threading, secrets, subprocess, socket, unicodedata
from datetime import datetime
ROOT=pathlib.Path(os.environ.get("CHEYON_RUNTIME",str(pathlib.Path.home()/"horizon-cheyon-v2/voice-runtime")))
ROOT.mkdir(parents=True,exist_ok=True,mode=0o700)
os.chmod(ROOT,0o700)
def atomic(path,text):
    tmp=path.with_name(path.name+".new");tmp.write_text(text);os.chmod(tmp,0o600);os.replace(tmp,path)
class Runtime:
    def __init__(self):
        self.mode="idle";self.rms=0.;self.lock=threading.Lock()
        self.heard="";self.reply="";self.envelope=[];self.play_start=0.;self.expiry=0.
    @staticmethod
    def clean(text):
        return ' '.join(unicodedata.normalize('NFKD',str(text)).encode('ascii','ignore').decode().split())[:600]
    def set(self,mode,rms=0.,lease=0.):
        with self.lock:
            self.mode=mode;self.rms=max(0.,min(1.,rms));self.expiry=time.monotonic()+lease if lease else 0.
    def conversation(self,heard=None,reply=None):
        with self.lock:
            if heard is not None:self.heard=self.clean(heard)
            if reply is not None:self.reply=self.clean(reply)
    def audio(self,envelope):
        with self.lock:self.envelope=list(envelope)
    def event(self,mode):
        with self.lock:
            now=time.monotonic()
            if mode=='playing' and self.mode=='ready' and self.envelope:
                self.mode='speaking';self.play_start=now;self.expiry=now+len(self.envelope)*.05+2
            elif mode=='listening':
                self.mode='listening';self.rms=0.;self.expiry=now+20;self.envelope=[]
            elif mode in ('idle','error'):
                self.mode=mode;self.rms=0.;self.expiry=now+5 if mode=='error' else 0.;self.envelope=[]
    def snapshot(self):
        with self.lock:
            now=time.monotonic()
            if self.expiry and now>=self.expiry:self.mode='idle';self.rms=0.;self.expiry=0.;self.envelope=[]
            m,r=self.mode,self.rms
            if m=='speaking':
                i=int((now-self.play_start)/.05);r=self.envelope[i] if 0<=i<len(self.envelope) else 0.
            return now,m,r,self.heard,self.reply
    def start(self):
        def loop():
            last_text=0.;old_text=None
            while True:
                t,m,r,h,a=self.snapshot()
                try:
                    atomic(ROOT/"voice.state",f"CHEYON1 {t:.4f} {r:.4f} 0 {m}\n")
                    if old_text!=(h,a) or t-last_text>=.4:
                        atomic(ROOT/"conversation.state",f"{t:.4f}\n{h}\n{a}\n");last_text=t;old_text=(h,a)
                except OSError as e:print('Voice UI IPC:',type(e).__name__,flush=True)
                time.sleep(.10)
        threading.Thread(target=loop,daemon=True).start()
runtime=Runtime()
def state():
    try:
        d=dict(x.split("=",1) for x in (ROOT/"vehicle.state").read_text().splitlines() if "=" in x)
        if 0<=time.monotonic()-float(d['stamp'])<1.5:return d
    except (OSError,ValueError,KeyError):pass
    return {}
def send(op,arg=0):
    token=secrets.randbelow(2147483646)+1;stamp=time.monotonic()
    atomic(ROOT/"request",f"{token} {stamp:.3f} {op} {arg}\n")
    while time.monotonic()-stamp<2:
        try:
            i,result=(ROOT/"reply").read_text().split(maxsplit=1)
            if int(i)==token:return result.strip()
        except (OSError,ValueError):pass
        time.sleep(.05)
    return "Infotainment did not acknowledge the command."
# Exact, bounded commands; never execute a shell command or actuator request from speech.
def dispatch_text(text):
    t=re.sub(r"[^a-z0-9%+ ]", " ", text.lower())
    t=' '.join(t.split())
    t=re.sub(r"^(?:please |can you |could you |would you )+", "", t)
    t=re.sub(r" (?:please|for me)$", "", t)
    t=re.sub(r"\b(video|clip|brightness|volume)(?: number| to)? (one|two|three|four)\b",lambda m:m[1]+' '+str(['one','two','three','four'].index(m[2])+1),t)
    # Broad read-only questions; always use the live IPC state.
    question=bool(re.match(r"^(?:what|which|how|tell|show|check|read|give|current|my|vehicle|battery|fuel|speed|rpm|gear|weather|temperature|eta|time|road|status)\b",t))
    if question:
        if re.search(r"\b(?:voltage|volts)\b",t):return {'action':'get_voltage'}
        if re.search(r"\b(?:current draw|amps|amperes|milliamps)\b",t):return {'action':'get_current'}
        for pattern,op in [(r"\b(?:battery|soc|state of charge)\b","get_battery"),(r"\b(?:fuel|petrol|diesel)\b","get_fuel"),(r"\b(?:rpm|r p m|revolutions)\b","get_rpm"),(r"\b(?:speed|how fast|kilometers per hour|km h)\b","get_speed"),(r"\bgear\b","get_gear"),(r"\b(?:weather|temperature)\b","get_weather"),(r"\b(?:eta|arrival time|time remaining)\b","get_eta"),(r"\b(?:road|street)\b","get_road"),(r"\b(?:vehicle status|car status|cluster status|all readings)\b","get_vehicle_status"),(r"\b(?:song|track|music)\b.*\bplaying\b","now_playing"),(r"\btime\b","get_time")]:
            if re.search(pattern,t) and not re.match(r"^(?:show|open) (?:the )?(?:weather|navigation|music|video|settings)",t):return {"action":op}
    m=re.fullmatch(r"(?:open|show|go to|switch to|take me to) (?:the )?(home|navigation|map|music|media|settings|weather|assistant|cheyon|video|videos|camera|documents|display settings|sound settings|connectivity|system settings)(?: screen| page| menu)?",t)
    if m:return {"action":"open_screen","value":m[1]}
    m=re.fullmatch(r"(?:set )?(volume|brightness)(?: to)? (\d+)(?: percent|%)?",t)
    if m:return {"action":"set_"+m[1],"value":m[2]}
    m=re.fullmatch(r"(?:set |switch to |enable |turn on )?(dark|light)(?: mode| theme)?",t)
    if m:return {"action":"set_theme","value":m[1]}
    m=re.fullmatch(r"(?:(?:open|go to|show) (?:the )?videos? and )?(?:play|start) (?:any |a |the |local )?(?:video|videos|movie|clip)(?: (\d+))?",t)
    if m:return {"action":"video_play","value":m[1] or '0'}
    m=re.fullmatch(r"(?:play|start|open) (?:the )?(car concept|vehicle technology|visteon project|exploring visteon s tech)(?: demo| video| clip)?",t)
    if m:return {'action':'video_play','value':str(['car concept','vehicle technology','visteon project','exploring visteon s tech'].index(m[1])+1)}
    m=re.fullmatch(r"(pause|stop|resume|restart|next|previous) (?:the )?(?:video|movie|clip)",t)
    if m:return {'action':'video_'+m[1]}
    if t in ('full screen video','fullscreen video','make video full screen','exit full screen','exit fullscreen'):return {'action':'video_full','value':'0' if t.startswith('exit') else '1'}
    exact={'next song':'media_next','next track':'media_next','previous song':'media_previous','previous track':'media_previous','pause music':'media_pause','stop music':'media_pause','play music':'media_play','resume music':'media_play','cancel navigation':'cancel_navigation','stop navigation':'cancel_navigation','volume up':'volume_up','increase volume':'volume_up','volume down':'volume_down','decrease volume':'volume_down','mute':'mute','unmute':'unmute','play any song':'media_play','play a song':'media_play'}
    if t in exact:return {'action':exact[t]}
    m=re.fullmatch(r"(?:play|search for) (?:the )?(?:song|track|music) (.+)",t)
    if m:return {'action':'media_play','value':m[1]}
    if re.fullmatch(r'call [+0-9 ]{3,24}',t):return {'action':'make_call','value':t[5:]}
    if t.startswith('navigate to '):return {'action':'navigate_to','value':t[12:]}
    return None

def cockpit_related(text):
    return bool(re.search(r'\b(?:battery|fuel|rpm|speed|gear|vehicle|car|cluster|infotainment|video|movie|music|song|track|navigation|navigate|brightness|volume|camera|horn|motor|brake|accelerator|steering|documents|settings|weather|play|park|drive|reverse)\b',text.lower()))

def phone_query(kind,text):
    d=state()
    if d.get('parked')!='1' or d.get('connected')!='1':return "Park with zero RPM and connect the approved phone first."
    text=unicodedata.normalize('NFKD',text).encode('ascii','ignore').decode('ascii').strip()
    if not text or len(text)>90:return "Please use a short destination, song, or phone number."
    try:
        with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as sock:
            sock.bind(('192.168.100.3',0));sock.sendto(bytes((1,kind,len(text)))+text.encode('ascii'),('192.168.100.1',5111))
        return "Request sent to HARALD. Confirm the selection on your phone while parked."
    except OSError:return "The phone command relay is unavailable."
def local_volume(action,value=""):
    if action=="set_volume":
        try:return send("volume",max(0,min(100,int(value))))
        except ValueError:return "Give a volume from zero to one hundred."
    return send(action)

def execute_action(intent):
    if not isinstance(intent,dict):return "I didn't understand that request."
    a=intent.get('action');v=str(intent.get('value','')).strip().lower();d=state()
    if a=='chat':return str(intent.get('reply','How can I help?'))[:500]
    if a=='get_time':return datetime.now().strftime('It is %I:%M %p.')
    getters={'get_speed':('speed',' kilometers per hour'),'get_rpm':('rpm',' RPM'),'get_battery':('battery',' percent battery on the demonstration sensor'),'get_fuel':('fuel',' percent fuel'),'get_gear':('gear',' gear'),'get_weather':('temperature',' degrees Celsius'),'get_eta':('eta',' seconds remaining'),'get_road':('road',''),'now_playing':('title','')}
    getters.update({'get_voltage':('voltage',' volts'),'get_current':('current',' milliamps')})
    if a in getters:
        key,unit=getters[a];value=d.get(key,'--');return 'That live information is unavailable.' if value in ('','--') else f'{value}{unit}.'
    if a=='get_vehicle_status':return ' '.join(f'{k}: {d.get(k,"unavailable")}.' for k in ('speed','rpm','gear','battery','fuel'))
    if a in ('media_play','media_pause','media_next','media_previous','cancel_navigation'):
        if a=='media_play' and v:return phone_query(34,v)
        return send({'media_previous':'previous','media_next':'next','media_play':'play','media_pause':'pause','cancel_navigation':'cancelnav'}[a])
    if a=='open_screen':
        pages={'home':0,'navigation':1,'map':1,'media':2,'music':2,'video':3,'videos':3,'camera':4,'settings':6,'weather':0,'assistant':5,'cheyon':5}
        tabs={'connectivity':0,'display settings':1,'sound settings':2,'system settings':3,'documents':4}
        if v in tabs:return send('settings',tabs[v])
        return send('page',pages[v]) if v in pages else 'That screen is not available.'
    if a in ('video_play','video_pause','video_stop','video_resume','video_restart','video_next','video_previous','video_full'):
        try:arg=int(v or '0')
        except ValueError:return 'Choose a video number from one to four.'
        if a=='video_play' and not 0<=arg<=4:return 'Choose a video number from one to four.'
        return send(a,arg)
    if a=='set_theme':return send('theme',int(v=='light')) if v in ('light','dark') else 'Choose dark or light.'
    if a=='set_volume':return local_volume(a,v)
    if a=='set_brightness':
        try:n=int(v)
        except ValueError:return 'Please give a number from zero to one hundred.'
        return send('brightness' if a=='set_brightness' else 'volume',max(10 if a=='set_brightness' else 0,min(100,n)))
    if a in ('volume_up','volume_down','mute','unmute'):return local_volume(a)
    if a=='navigate_to':return phone_query(33,v)
    if a=='make_call':
        number=re.sub(r'[ ()-]','',v)
        if re.fullmatch(r'\+?[0-9]{3,18}',number):return phone_query(35,number)
        return 'Say the phone number. Contact lookup and hands free audio are not connected.'
    if a=='end_call':return 'Hands free call control is not connected.'
    if a=='tune_radio':return 'An FM radio receiver is not connected.'
    return 'That action is not available in this vehicle.'
