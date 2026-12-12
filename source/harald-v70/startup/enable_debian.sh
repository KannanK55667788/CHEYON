#!/bin/bash
# Run on the Debian guest as visteon. Do not enable moving-vehicle bench override.
set -euo pipefail
B="$HOME/horizon-cheyon-v2"; V="$HOME/cheyon-voice"
services=(ollama.service horizon.service cheyon-documents.service cheyon-audio-bridge.service)
for unit in "${services[@]}"; do
  [[ $(systemctl show "$unit" -p LoadState --value) == loaded ]] || { echo "Missing service: $unit"; exit 1; }
done
systemctl show horizon.service -p ExecStart --value | grep -F "$B/horizon_debian_v59" >/dev/null
systemctl show cheyon-documents.service -p ExecStart --value | grep -F "$HOME/cheyon-v53-documents/ble_documents.py" >/dev/null
systemctl show cheyon-audio-bridge.service -p ExecStart --value | grep -F "$V/voice_bridge_server.py" >/dev/null
[[ -x "$B/horizon_debian_v59" && -s "$V/media_v66.py" ]] || { echo 'V66 files missing'; exit 1; }
grep -q 'media_request' "$V/voice_bridge_server.py"
python3 - "$B/audio-v66" <<'PY'
import hashlib,json,sys
from pathlib import Path
r=Path(sys.argv[1]);m=json.loads((r/'manifest.json').read_text())
for k in ('1','2'):
    b=(r/(k+'.m4a')).read_bytes();assert len(b)==m[k]['bytes'] and hashlib.sha256(b).hexdigest()==m[k]['sha256'],k
    print('AUDIO',k,'PASS',len(b))
PY
rm -f /dev/shm/cheyon-v65-media-bench
backup=$(mktemp -d "$HOME/startup-v70-audit.XXXXXXXX")
for unit in "${services[@]}"; do
  systemctl cat "$unit" > "$backup/$unit.txt"
  systemctl is-enabled "$unit" > "$backup/$unit.enabled" || true
done
# Existing unit files and their dependencies are preserved. No new duplicate services.
sudo systemctl enable "${services[@]}"
for unit in "${services[@]}"; do
  sudo systemctl start "$unit"
  printf '%s: %s / %s\n' "$unit" "$(systemctl is-enabled "$unit")" "$(systemctl is-active "$unit")"
done
sync
printf 'STARTUP ENABLED; audit=%s\n' "$backup"
