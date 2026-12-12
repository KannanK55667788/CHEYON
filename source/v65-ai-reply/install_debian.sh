#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
BASE="$HOME/cheyon-voice"
test -f "$BASE/general_reply.py"
test -x "$BASE/.venv/bin/python"
"$BASE/.venv/bin/python" test_reply.py
sudo -v
B=$(mktemp -d "$BASE/backup-v65-ai-XXXXXX")
cp -p "$BASE/general_reply.py" "$B/"
install -m 644 general_reply.py "$BASE/general_reply.py.new"
mv "$BASE/general_reply.py.new" "$BASE/general_reply.py"
if ! sudo systemctl restart cheyon-audio-bridge.service; then
  cp -p "$B/general_reply.py" "$BASE/general_reply.py"
  sudo systemctl restart cheyon-audio-bridge.service
  exit 1
fi
sleep 4
if ! systemctl is-active --quiet cheyon-audio-bridge.service; then
  cp -p "$B/general_reply.py" "$BASE/general_reply.py"
  sudo systemctl restart cheyon-audio-bridge.service
  exit 1
fi
printf 'Backup: %s\n' "$B"
sudo journalctl -u cheyon-audio-bridge.service -n 12 --no-pager
