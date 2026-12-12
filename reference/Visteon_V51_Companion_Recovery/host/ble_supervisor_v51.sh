#!/bin/ksh
# Foreground bench supervisor. Initialize hardware with existing procedure first.
cd /var/data/bluetooth || exit 1
[ "$(id -u)" = 0 ] || exit 1
LOCK=/var/data/bluetooth/.visteon_ble_v48.lock
mkdir "$LOCK" || { echo 'Supervisor lock exists; inspect ownership first.'; exit 1; }
child=
cleanup() {
    trap '' TERM INT HUP
    if [ -n "$child" ]; then kill -TERM "$child" 2>/dev/null; wait "$child" 2>/dev/null; fi
    printf 'OFFLINE\n' > /tmp/visteon_ble.state.new && mv -f /tmp/visteon_ble.state.new /tmp/visteon_ble.state
    rmdir "$LOCK"
}
trap 'cleanup; exit 0' TERM INT HUP
# Check exact executable basenames, not grep command text.
if ! PROCS=$(pidin ar); then rmdir "$LOCK"; exit 1; fi
if printf '%s\n' "$PROCS" | grep -Eq '^[[:space:]]*[0-9]+[[:space:]]+([^[:space:]]*/)?(bt_hci_info|bt_hci_reset|bt_firmware_loader|bt_uart_probe|bt_ble_advertise|bt_ble_connect|bt_gatt_server|bt_gatt_server_v47|bt_gatt_server_v48|bt_gatt_server_v49|bt_gatt_server_v50|bt_gatt_server_v51|devc-ser8250)([[:space:]]|$)'; then
    echo 'Bluetooth hardware owner detected; stop this test.'; rmdir "$LOCK"; exit 1
fi
if printf '%s\n' "$PROCS" | grep -Eq '^[[:space:]]*[0-9]+[[:space:]]+([^[:space:]]*/)?(ksh|sh)[[:space:]]+([^[:space:]]*/)?visteon_v47_services.sh([[:space:]]|$)'; then
    echo 'Old V47 supervisor detected; stop this test.'; rmdir "$LOCK"; exit 1
fi
unset SOCK
[ -x ./bt_gatt_server_v51 ] || { rmdir "$LOCK"; exit 1; }
failures=0
while :; do
    echo "$(date) START V51"
    ./bt_gatt_server_v51 "$@" &
    child=$!
    wait "$child"
    rc=$?
    child=
    printf 'OFFLINE\n' > /tmp/visteon_ble.state.new && mv -f /tmp/visteon_ble.state.new /tmp/visteon_ble.state
    echo "$(date) EXIT rc=$rc"
    if [ "$rc" -eq 0 ]; then failures=0; else failures=$((failures+1)); fi
    if [ "$failures" -ge 5 ]; then echo 'Five consecutive failures; manual inspection required.'; break; fi
    sleep 5
done
cleanup
exit 1
