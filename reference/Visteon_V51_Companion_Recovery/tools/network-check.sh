#!/bin/sh
# Run as user visteon on Debian. An HTTPS success is distinct from default-route presence.
set -eu
base=/home/visteon/horizon-cheyon-v2
umask 077
if curl --silent --show-error --fail --head --max-time 8 https://www.debian.org/ >/dev/null 2>&1; then state=OK; else state=FAIL; fi
printf '%s\n' "$state" > "$base/network-check.state.new"
mv "$base/network-check.state.new" "$base/network-check.state"
