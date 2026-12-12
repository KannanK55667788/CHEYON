#!/bin/ksh
# Prepare but do NOT activate the new supervisor. Run as QNX guest root.
set -e
BASE=/var/persist
S=$BASE/config/galaxy-guest-supervisor.sh
[ -x "$BASE/applications/galaxy_guest_nav_v56" ] && [ -x "$BASE/applications/vehicle_fanout_v56" ] && [ -f "$BASE/config/start-vehicle-fanout-v56.sh" ] || { echo 'Stage both executables and relay script first'; exit 1; }
[ "$(grep -c '^APP=\$BASE/applications/galaxy_guest_nav_v53$' "$S")" = 1 ] || { echo 'Expected V53 supervisor; inspect actual APP line before proceeding'; exit 1; }
[ ! -e "$S.before-v56" ] || { echo 'Backup exists; inspect before rerunning'; exit 1; }
cp -p "$S" "$S.before-v56"
sed -e 's|^APP=$BASE/applications/galaxy_guest_nav_v53$|APP=$BASE/applications/galaxy_guest_nav_v56|' -e '/^echo "GALAXY_GUEST_SUPERVISOR_STARTED"/i\
nohup /bin/ksh /var/persist/config/start-vehicle-fanout-v56.sh </dev/null >/dev/null 2>\&1 \&\
' "$S" > "$S.v56"
/bin/ksh -n "$S.v56"
grep '^APP=' "$S.v56"
grep '^nohup /bin/ksh /var/persist/config/start-vehicle-fanout-v56.sh' "$S.v56"
echo 'V56 supervisor staged, original remains active'
