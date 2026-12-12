#!/usr/bin/env python3
"""Embed the exact two audio files already generated for V66, after verifying both."""
import hashlib,json,shutil,sys
from pathlib import Path
source=Path(sys.argv[1]).expanduser() if len(sys.argv)==2 else Path.home()/'Downloads/V66_Audio'
m=json.loads((source/'manifest.json').read_text())
for i,filename in [('1','visteon_exploring_tech.mpg'),('2','life_at_visteon.mpg')]:
    p=source/(i+'.m4a'); a=m[i]
    if a['file']!=filename or not 0<p.stat().st_size<=20*1024*1024 or p.stat().st_size!=a['bytes'] or hashlib.sha256(p.read_bytes()).hexdigest()!=a['sha256']:
        raise SystemExit(f'Audio {i} does not match manifest')
dest=Path(__file__).resolve().parents[1]/'app/src/main/assets/cheyon-audio'
dest.mkdir(parents=True,exist_ok=True)
for i in ('1','2'):
    shutil.copyfile(source/(i+'.m4a'),dest/(i+'.m4a'))
    print('EMBEDDED',i,m[i]['bytes'],'bytes',m[i]['sha256'])
print('Both sidecars ready for APK build. Backend still authorizes playback.')
