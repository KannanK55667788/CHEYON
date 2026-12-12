#!/bin/ksh
# Start only from the existing host startup path, after networking/guests.
BASE=/var/data/hypervisor
APP=$BASE/network/voice_proxy_v57
[ -x "$APP" ] || exit 1
mkdir -p "$BASE/network" || exit 1
# Native advisory lock prevents a duplicate, even after unexpected power loss.
nohup "$APP" </dev/null >> "$BASE/network/voice-proxy-v57.log" 2>&1 &
