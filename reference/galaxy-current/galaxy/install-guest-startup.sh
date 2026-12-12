#!/bin/ksh
# Run inside QNX guest as root. Preserve original supervisor for rollback.
set -e
BASE=/var/persist
S=$BASE/config/galaxy-guest-supervisor.sh
B=$S.before-live-mirror-v5
[ "$(id -u)" = 0 ] || exit 1
mount | grep -q ' on /var/persist ' || exit 1
[ -f "$S" ] && [ -x "$BASE/applications/galaxy_guest_stage2" ] && [ -x /tmp/galaxy_guest_mirror ] || { echo 'Missing baseline, supervisor or new binary'; exit 1; }
[ ! -e "$B" ] && [ ! -e "$BASE/applications/galaxy_guest_mirror" ] || { echo 'Backup/new binary exists; inspect before rerun'; exit 1; }
# Match the known original supervisor format, refuse unknown layouts.
awk 'BEGIN{a=0;b=0} /^APP=\$BASE\/applications\/galaxy_guest(_stage2)?[[:space:]]*$/ {print "APP=$BASE/applications/galaxy_guest_mirror";a++;next} /"\$APP" --(live --)?host 192\.168\.101\.1 --fps 15/ {sub(/"\$APP" --host/,"\"$APP\" --live --host");b++} {print} END{if(a!=1||b!=1)exit 1}' "$S" > "$S.new" || { rm -f "$S.new"; echo 'Supervisor layout differs; no changes made'; exit 1; }
/bin/ksh -n "$S.new"
cp /tmp/galaxy_guest_mirror "$BASE/applications/galaxy_guest_mirror"
chmod 755 "$BASE/applications/galaxy_guest_mirror"
cp -p "$S" "$B"
chmod 700 "$S.new"
mv "$S.new" "$S"
echo "GALAXY_BOOT_CONFIGURED backup=$B; restart supervisor only after old app stops"
