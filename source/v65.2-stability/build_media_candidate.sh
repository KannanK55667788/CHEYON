#!/usr/bin/env bash
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
base="$HOME/horizon-cheyon-v2"
voice="$HOME/cheyon-voice"
[ -f "$base/src/debian_main.c" ] && [ -f "$voice/actions.py" ] || { echo 'Current source missing'; exit 1; }
[ -f "$HOME/life_at_visteon.mpg" ] || { echo 'New video missing in home directory'; exit 1; }
stage=$(mktemp -d "$base/.v65-media-build.XXXXXXXX")
python3 "$here/patch_media.py" "$base/src" "$voice/actions.py" "$stage/overlay"
cp -a "$base/src" "$stage/src"
cp "$base/Makefile" "$stage/Makefile"
[ ! -d "$base/assets" ] || ln -s "$base/assets" "$stage/assets"
cp "$stage/overlay/design_ui.h" "$stage/src/design_ui.h"
make -C "$stage" horizon_debian
printf 'MEDIA_CANDIDATE=%s\n' "$stage/horizon_debian"
printf 'ACTIONS_CANDIDATE=%s\n' "$stage/overlay/actions.py"
echo 'Build only; live service, media and actions.py untouched.'
