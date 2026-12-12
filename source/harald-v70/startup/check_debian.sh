#!/bin/bash
set -euo pipefail
for u in ollama.service horizon.service cheyon-documents.service cheyon-audio-bridge.service; do
    printf '%s: ' "$u"; systemctl is-enabled "$u"; systemctl is-active "$u"
done
python3 - <<'PY'
import pathlib,time
p=pathlib.Path.home()/'horizon-cheyon-v2/voice-runtime/vehicle.state'
d=dict(x.split('=',1) for x in p.read_text().splitlines() if '=' in x)
print('STATE AGE',round(time.monotonic()-float(d['stamp']),3))
for k in ('gear','rpm','connected','media_id','media_playing','media_position_ms','media_duration_ms','media_bench','doc_upload_allowed'):
    print(k,d.get(k,'MISSING'))
assert 0<=time.monotonic()-float(d['stamp'])<1.5,'Stale state'
assert 'media_id' in d,'V66 state missing'
assert not pathlib.Path('/dev/shm/cheyon-v65-media-bench').exists(),'Bench flag must not be enabled at boot'
PY
