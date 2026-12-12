"""Local validated vehicle API. No simulated values, no shell evaluation."""
import os, re, time, pathlib, threading, secrets, subprocess, socket, unicodedata
from datetime import datetime
ROOT=pathlib.Path(os.environ.get("CHEYON_RUNTIME",str(pathlib.Path.home()/"horizon-cheyon-v2/voice-runtime")))
ROOT.mkdir(parents=True,exist_ok=True,mode=0o700)
os.chmod(ROOT,0o700)
def atomic(path,text):
    tmp=path.with_name(path.name+".new");tmp.write_text(text);os.chmod(tmp,0o600);os.replace(tmp,path)
class Runtime:
    def __init__(self):self.mode="idle";self.rms=0.;self.lock=threading.Lock()
    def set(self,mode,rms):
        with self.lock:self.mode=mode;self.rms=max(0.,min(1.,rms))
    def start(self):
        def loop():
            while True:
                with self.lock:m,r=self.mode,self.rms
                atomic(ROOT/"voice.state",f"CHEYON1 {time.monotonic():.4f} {r:.4f} 0 {m}\n");time.sleep(.15)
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
def dispatch_text(text):
    t=re.sub(r"[^a-z0-9%+ ]","",text.lower()).strip()
    exact={"next song":"media_next","next track":"media_next","previous song":"media_previous","previous track":"media_previous","pause music":"media_pause","stop music":"media_pause","play music":"media_play","resume music":"media_play","what song is playing":"now_playing","what is my speed":"get_speed","what is the speed":"get_speed","how fast are we going":"get_speed","what is the rpm":"get_rpm","what is my battery percentage":"get_battery","battery level":"get_battery","fuel level":"get_fuel","what is my fuel level":"get_fuel","what gear am i in":"get_gear","what time is it":"get_time","what is the weather":"get_weather","what is the eta":"get_eta","what road am i on":"get_road","cancel navigation":"cancel_navigation","vehicle status":"get_vehicle_status","volume up":"volume_up","volume down":"volume_down","mute":"mute","unmute":"unmute"}
    if t in exact:return {"action":exact[t]}
    m=re.fullmatch(r"(?:open|show|go to) (?:the )?(home|navigation|map|music|media|settings|weather|assistant)(?: screen| page)?",t)
    if m:return {"action":"open_screen","value":m[1]}
    m=re.fullmatch(r"(?:set )?(volume|brightness)(?: to)? (\d+)(?: percent|%)?",t)
    if m:return {"action":"set_"+m[1],"value":m[2]}
    m=re.fullmatch(r"(?:set |switch to )?(dark|light)(?: mode| theme)?",t)
    if m:return {"action":"set_theme","value":m[1]}
    if t.startswith('play ') and t!='play music':return {'action':'media_play','value':t[5:]}
    if re.fullmatch(r'call [+0-9 ]{3,24}',t):return {'action':'make_call','value':t[5:]}
    if t.startswith('navigate to '):return {'action':'navigate_to','value':t[12:]}
    return None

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
    control=os.environ.get("CHEYON_ALSA_CONTROL", "")
    if not control:return "A local ALSA mixer has not been configured. Phone audio is controlled separately."
    commands={"volume_up":"10%+","volume_down":"10%-","mute":"mute","unmute":"unmute"}
    if action=="set_volume":
        try:arg=f"{max(0,min(100,int(value)))}%"
        except ValueError:return "Give a volume from zero to one hundred."
    else:arg=commands[action]
    try:
        subprocess.run(["amixer","-D",os.environ.get("CHEYON_ALSA_DEVICE","default"),"sset",control,arg],check=True,capture_output=True,text=True,timeout=2)
        return "Local speaker volume updated."
    except (OSError,subprocess.SubprocessError):return "Local speaker mixer is unavailable."

def execute_action(intent):
    if not isinstance(intent,dict):return "I didn't understand that request."
    a=intent.get('action');v=str(intent.get('value','')).strip().lower();d=state()
    if a=='chat':return str(intent.get('reply','How can I help?'))[:500]
    if a=='get_time':return datetime.now().strftime('It is %I:%M %p.')
    getters={'get_speed':('speed',' kilometers per hour'),'get_rpm':('rpm',' RPM'),'get_battery':('battery',' percent on the battery test potentiometer'),'get_fuel':('fuel',' percent fuel'),'get_gear':('gear',' gear'),'get_weather':('temperature',' degrees Celsius'),'get_eta':('eta',' seconds remaining'),'get_road':('road',''),'now_playing':('title','')}
    if a in getters:
        key,unit=getters[a];value=d.get(key,'--');return 'That live information is unavailable.' if value in ('','--') else f'{value}{unit}.'
    if a=='get_vehicle_status':return ' '.join(f'{k}: {d.get(k,"unavailable")}.' for k in ('speed','rpm','gear','battery','fuel'))
    if a in ('media_play','media_pause','media_next','media_previous','cancel_navigation'):
        if a=='media_play' and v:return phone_query(34,v)
        return send({'media_previous':'previous','media_next':'next','media_play':'play','media_pause':'pause','cancel_navigation':'cancelnav'}[a])
    if a=='open_screen':
        pages={'home':0,'navigation':1,'map':1,'media':2,'music':2,'settings':6,'weather':0,'assistant':5}
        return send('page',pages[v]) if v in pages else 'That screen is not available.'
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
