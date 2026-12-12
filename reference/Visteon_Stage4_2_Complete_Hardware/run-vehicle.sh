#!/bin/ksh
# Explicit mode required. Never starts powered mode automatically.
if [ "$#" -ne 4 ]; then
    echo "Usage: $0 --dry-run|--drive RELEASED_RAW FULL_RAW --active-high|--active-low"
    exit 2
fi
case "$1" in --dry-run|--drive) ;; *) exit 2;; esac
case "$4" in --active-high|--active-low) ;; *) exit 2;; esac
BIN=/var/data/hardware/bin/visteon_vehicle_complete
[ -x "$BIN" ] || exit 1
PROCS=$(pidin ar) || exit 1
if printf '%s\n' "$PROCS" | grep -E '[v]isteon_analog|[v]isteon_digital|[v]isteon_motor_service|[v]isteon_vehicle_complete|[t]emporary_pwm|[p]i5_i2c'; then
    echo 'Stop the listed hardware services first; only one ADC/GPIO owner.'
    exit 1
fi
gpio-rp1 set 18 op pd dl || exit 1
gpio-rp1 set 5 op pd dl || exit 1
gpio-rp1 set 6 op pd dl || exit 1
gpio-rp1 set 17 ip pu || exit 1
 # Preserve the pull-up configuration used in the successful electrical test.
gpio-rp1 set 27 ip pu || exit 1
exec "$BIN" "$@"
