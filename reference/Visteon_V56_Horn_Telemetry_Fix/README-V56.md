# V56 — IR horn + independent telemetry (stationary prototype)

Based on the V54 Pi support archive (GALAXY/CHEYON V53 cockpit). No Android, BLE GATT, AI, Wi-Fi, document protocol, motor controller, camera driver, QVM or PF changes. Disconnect motor power for deployment. The code does not detect a real acoustic horn: IR receiver is the bench demonstration trigger. GPIO24/25 refer to the external RP1 header GPIO used by `/bin/gpio-rp1`. Verify no other active service owns those pins, and use 3.3 V-compatible IR output and a suitable transistor/driver for the buzzer. Active-high buzzer assumed as in supplied code. Don't connect 5 V signal or a high-current buzzer directly to GPIO.

## What changed
- Host `ir_horn_v56`: original active-low polling, active-high buzzer, 500 ms hold from last IR detection; sends immediate transition and 100 ms periodic UDP state to 192.168.101.2:18106. No dependency on BLE or display. GALAXY icon amber on active, muted when off, expires 1 s after last heartbeat. It does not claim acoustic detection, and brief 38 kHz bursts can be missed by subprocess polling; measure actual hardware. Stop with Ctrl+C / TERM, not Ctrl+Z / KILL. Shutdown attempts buzzer OFF; power isolation remains necessary if process is forcibly killed or GPIO fails.
- GALAXY: replaces COMFORT/CHARGE with horn symbol, BATTERY (POT) with BATTERY. The data remains ADC0 test percentage, not true chemical SOC.
- Standalone `vehicle_fanout_v56` QNX guest relay: takes over old input UDP 8100/8102 and forwards identical valid packets to local loopback 18100/18102, plus existing host 8110/8112/8114 routes. No dependency on the cluster frame render/TCP ACK. Retains existing host relay/NAT assumptions; does NOT remove shared dependence on QNX guest or actual sensors. If the sensor publisher itself fails both consumers correctly report unavailable. No fabricated zero readings.
- Both displays hold last valid RPM/speed up to 3 s and visibly mark HELD, then show --. Two consecutive valid RPM samples required to recover from unavailable. Fresh raw data is still used for parked checks, voice data, wheel tracking and document gating. Missing data does not reset selected video/document; video pauses, fullscreen exits, document hidden; after fresh Park/zero RPM, manually resume video. Actual motion closes restricted content. Ordinary navigation/settings/music UI remains independent; last confirmed Reverse remains camera-priority until fresh non-R gear. Real loss of gear in reverse is not treated as Park.

## 1. Build and stage (Ubuntu laptop)
Extract archive into ~/Downloads/visteon_v56. Use existing QNX compiler.
```
R=$HOME/Downloads/visteon_v56
source ~/qnx800_hypervisor/qnxsdp-env.sh
cd "$R/host"
qcc -Vgcc_ntoaarch64le -O2 -Wall ir_horn_v56.c -o ir_horn_v56 -lsocket
cd "$R/relay"
qcc -Vgcc_ntoaarch64le -O2 -Wall vehicle_fanout_v56.c -o vehicle_fanout_v56 -lsocket
cd "$R/galaxy"
qcc -Vgcc_ntoaarch64le -O2 -Wall galaxy_guest.c -o galaxy_guest_nav_v56 -lm -lsocket
file "$R/host/ir_horn_v56" "$R/relay/vehicle_fanout_v56" "$R/galaxy/galaxy_guest_nav_v56"
```
Stop if compilation fails. Stage files (use fresh destinations):
```
scp -O "$R/host/ir_horn_v56" qnxuser@10.42.0.152:/dev/shmem/
scp -O -J qnxuser@10.42.0.152 "$R/relay/vehicle_fanout_v56" "$R/relay/start-vehicle-fanout-v56.sh" "$R/relay/prepare-galaxy-supervisor.sh" "$R/galaxy/galaxy_guest_nav_v56" qnxuser@192.168.101.2:/dev/shmem/
scp -O -r -J qnxuser@10.42.0.152 "$R/cheyon" visteon@192.168.100.3:/home/visteon/cheyon_v56_overlay
```

## 2. CHEYON build (Debian guest)
```
cd ~/horizon-cheyon-v2
systemctl show horizon.service -p ExecStart -p User -p WorkingDirectory
[ -d src.before-v56 ] || cp -a src src.before-v56
cp ~/cheyon_v56_overlay/src/* src/
cc $(pkg-config --cflags egl glesv2 libcurl libjpeg) -O2 -g -std=c11 -Wall -Wextra -pthread -o horizon_debian_v56 src/debian_main.c $(pkg-config --libs egl glesv2 libcurl libjpeg) -lm -pthread
file horizon_debian_v56
```
Assumes active V53 source tree from earlier deployment. Only after build success:
```
sudo tee /etc/systemd/system/horizon.service.d/zzzz-v56.conf >/dev/null <<'UNIT'
[Service]
ExecStart=
ExecStart=/home/visteon/horizon-cheyon-v2/horizon_debian_v56 --forever --resolution 960x540 --page home --online --fps 25 --stream 8088 --input 8089 --jpeg-quality 90 --bench-video
UNIT
sudo systemctl daemon-reload
sudo systemctl restart horizon.service
systemctl status horizon.service --no-pager
```
Verify touch, music, maps and reverse. If failure remove only zzzz-v56.conf, reload/restart, restore source backup if needed. Do not change voice bridge or documents service.

## 3. GALAXY guest activation (QNX guest root)
Existing V53 supervisor required; check actual APP line and current process IDs. Stage:
```
cp /dev/shmem/galaxy_guest_nav_v56 /dev/shmem/vehicle_fanout_v56 /var/persist/applications/
chmod 755 /var/persist/applications/galaxy_guest_nav_v56 /var/persist/applications/vehicle_fanout_v56
cp /dev/shmem/start-vehicle-fanout-v56.sh /var/persist/config/
chmod 700 /var/persist/config/start-vehicle-fanout-v56.sh
/bin/ksh /dev/shmem/prepare-galaxy-supervisor.sh
cat /var/persist/config/galaxy-guest-supervisor.sh.v56
pidin ar | grep -E '[g]alaxy|[v]ehicle_fanout|[s]tart-vehicle-fanout'
```
**Stop verified old GALAXY supervisor first** with kill -TERM actual PID; wait 3 s and confirm child gone. If remaining child is confirmed old GALAXY, TERM actual child PID. Do not guess PIDs. Do not stop host display receiver. Original cluster process owns 8100/8102, so it MUST be stopped before starting fanout. No other owners should exist.
```
nohup /bin/ksh /var/persist/config/start-vehicle-fanout-v56.sh </dev/null >/dev/null 2>&1 &
sleep 3
tail -n 20 /var/persist/logs/vehicle-fanout-v56.log
pidin ar | grep -E '[v]ehicle_fanout|[s]tart-vehicle-fanout'
```
Expected VEHICLE_FANOUT_READY. If repeated bind errors, stop relay supervisor and inspect old port owners. Before starting GALAXY, check CHEYON still receives sensor data (`journalctl -u horizon.service -n 20 --no-pager` in Debian). This is the independence test.
```
cd /var/persist/config
cp -p galaxy-guest-supervisor.sh.v56 galaxy-guest-supervisor.sh
chmod 700 galaxy-guest-supervisor.sh
sync
nohup /bin/ksh /var/persist/config/galaxy-guest-supervisor.sh </dev/null >/dev/null 2>&1 &
sleep 3
pidin ar | grep -E '[g]alaxy|[v]ehicle_fanout|[s]tart-vehicle-fanout'
tail -n 30 /var/persist/logs/galaxy-guest.log
```
The existing cluster startup invokes the independent relay supervisor at future boots; its volatile lock prevents duplicate instances. Terminate relay supervisor normally to release lock. If stale lock remains after abnormal termination, verify NO relay or supervisor process exists before removing only `/dev/shmem/.vehicle-fanout-v56.lock/pid` and directory. Never remove lock while relay is running.

Rollback GALAXY: stop current GALAXY supervisor/child, then separate relay supervisor/child (TERM, actual PIDs); verify all gone. Restore `/var/persist/config/galaxy-guest-supervisor.sh.before-v56` to original path, start original supervisor. Old cluster must own input ports again. CHEYON V56 still accepts unchanged old mirror protocol; optionally roll it back separately. No BLE changes.

## 4. Horn (QNX host root, NOT guest)
Check wiring/ownership before running. Read-only diagnostics:
```
/bin/gpio-rp1 get 24
/bin/gpio-rp1 get 25
pidin ar | grep -Ei '[i]r_horn|[g]pio|[v]ehicle|[b]uzzer'
ls -l /dev/shmem/ir_horn_v56
```
Confirm pins are available for this service; stop previous *verified* IR test process first. Do not alter GPIO owners blindly. Never run two horn processes. Then:
```
mkdir -p /var/data/horn
cp /dev/shmem/ir_horn_v56 /var/data/horn/
chmod 755 /var/data/horn/ir_horn_v56
/var/data/horn/ir_horn_v56
```
Expected IR_HORN_READY. Trigger IR: buzzer ON, amber HORN ACTIVE icon. Release: both clear ~500 ms after last observed low. No need to modify or restart GATT. If testing is done, Ctrl+C and verify buzzer OFF. Host horn automatic startup not enabled yet; validate pin ownership/hardware first. Manual background use after successful test: `nohup /var/data/horn/ir_horn_v56 </dev/null >/var/data/horn/horn.log 2>&1 &` (only after prior instance stopped).

## 5. Tests and limitations
Native build and renderer snapshot passed; native unit tests cache/wire and UDP fanout loopback (including missing renderer) passed. QNX cross compiler and Debian EGL/GL target build not available here. No actual hardware test. GPIO subprocess polling interval is nominal, not hard real-time. 3 s display hold is a design choice; raw freshness remains 0.75 s. Underlying invalid RPM publisher, shared host resource overload, touch driver faults or network failure may still require diagnosis. If it still glitches, inspect host producer logs and CHEYON service logs; don't fake a valid zero RPM or bypass interlocks.
