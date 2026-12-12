#!/bin/ksh
# QNX GALAXY guest. Independent of the renderer's lifetime.
BASE=/var/persist
APP=$BASE/applications/vehicle_fanout_v56
LOCK=/dev/shmem/.vehicle-fanout-v56.lock
PID=
[ -x "$APP" ] || exit 1
mkdir -p "$BASE/logs" || exit 1
exec >> "$BASE/logs/vehicle-fanout-v56.log" 2>&1
mkdir "$LOCK" 2>/dev/null || exit 0
printf '%s\n' "$$" > "$LOCK/pid"
cleanup(){
    trap '' TERM INT
    if [ -n "$PID" ]; then kill -TERM "$PID" 2>/dev/null; wait "$PID" 2>/dev/null; fi
    rm -f "$LOCK/pid"; rmdir "$LOCK" 2>/dev/null
    echo VEHICLE_FANOUT_SUPERVISOR_STOPPED
    exit 0
}
trap cleanup TERM INT
while :; do
    "$APP" </dev/null &
    PID=$!
    echo "VEHICLE_FANOUT_PID=$PID"
    wait "$PID"
    echo "VEHICLE_FANOUT_EXIT=$?"
    PID=
    sleep 3
done
