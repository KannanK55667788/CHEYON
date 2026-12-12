# V57 stationary cockpit integration candidate

Base: GALAXY/relay/horn V56, CHEYON V56, BLE V52, HARALD V55. Incremental Pi source update; not a complete OS image. No GALAXY, horn, motor controller or camera changes. Preserve working V56 binaries/configuration. Disconnect motor power during deployment. Battery percentage remains ADC0 demonstration input, not measured electrochemical SOC.

## 1. Stage and build
On Ubuntu laptop, extract to ~/Downloads/visteon_v57. On Debian first create `mkdir -p ~/v57-stage`. Then on Ubuntu:
```
source ~/qnx800_hypervisor/qnxsdp-env.sh
R=$HOME/Downloads/visteon_v57
cd "$R/host"
qcc -Vgcc_ntoaarch64le -O2 -Wall bt_gatt_server_v57.c -o bt_gatt_server_v57 -lsocket
qcc -Vgcc_ntoaarch64le -O2 -Wall voice_proxy_v57.c -o voice_proxy_v57 -lsocket
file bt_gatt_server_v57 voice_proxy_v57
scp -O bt_gatt_server_v57 voice_proxy_v57 start-voice-proxy-v57.sh qnxuser@10.42.0.152:/dev/shmem/
scp -O -r -J qnxuser@10.42.0.152 "$R/cheyon" "$R/voice" "$R/services" "$R/tests" visteon@192.168.100.3:/home/visteon/v57-stage/
```
Stop if any compile/copy fails.

## 2. CHEYON Debian guest
```
cd ~/horizon-cheyon-v2
[ -d src.before-v57 ] || cp -a src src.before-v57
cp ~/v57-stage/cheyon/src/* src/
cc $(pkg-config --cflags egl glesv2 libcurl libjpeg) -O2 -g -std=c11 -Wall -Wextra -pthread -o horizon_debian_v57 src/debian_main.c $(pkg-config --libs egl glesv2 libcurl libjpeg) -lm -pthread
file horizon_debian_v57
systemctl show horizon.service -p User -p WorkingDirectory -p ExecStart
```
Only after compile passes and User=visteon and working directory verified:
```
sudo tee /etc/systemd/system/horizon.service.d/zzzzz-v57.conf >/dev/null <<'UNIT'
[Service]
ExecStart=
ExecStart=/home/visteon/horizon-cheyon-v2/horizon_debian_v57 --forever --resolution 960x540 --page home --online --fps 25 --stream 8088 --input 8089 --jpeg-quality 90 --bench-video
UNIT
sudo systemctl daemon-reload
sudo systemctl restart horizon.service
systemctl show horizon.service -p ExecStart -p ActiveState
cat ~/horizon-cheyon-v2/voice-runtime/vehicle.state
```
Rollback: remove only zzzzz-v57.conf, reload/restart. V56 override remains.

## 3. Voice server on Debian
Stop old foreground bridge via Ctrl+C in original terminal; verify no suspended/duplicate server holds 8095. Preserve venv, model files and token.
```
cd ~/cheyon-voice
[ -f voice_bridge_server.py.before-v57 ] || cp -p voice_bridge_server.py voice_bridge_server.py.before-v57
[ -f actions.py.before-v57 ] || cp -p actions.py actions.py.before-v57
cp ~/v57-stage/voice/*.py .
source .venv/bin/activate
python -m py_compile voice_bridge_server.py actions.py
ss -ltnp | grep 8095
```
Only if port is free (stop old bridge service if already installed):
```
sudo install -m 644 ~/v57-stage/services/cheyon-audio-bridge.service /etc/systemd/system/cheyon-audio-bridge.service
sudo systemctl daemon-reload
sudo systemctl enable --now cheyon-audio-bridge.service
sudo systemctl status cheyon-audio-bridge.service --no-pager
sudo journalctl -u cheyon-audio-bridge.service -f
```
Voice requests require saved token and fresh approved BLE companion state. Health request requires token. Ctrl+C exits journalctl, not service. Rollback by stopping/disabling service and restoring backups.

## 4. QNX host proxy (root, NOT guest)
Stop only the old SSH forwarding tunnel with Ctrl+C in its terminal; verify `netstat -an | grep 8095` has no listener. Leave Debian, PF, guest VMs and sensor application alone.
```
mkdir -p /var/data/hypervisor/network
cp /dev/shmem/voice_proxy_v57 /var/data/hypervisor/network/
cp /dev/shmem/start-voice-proxy-v57.sh /var/data/hypervisor/network/
chmod 755 /var/data/hypervisor/network/voice_proxy_v57
chmod 700 /var/data/hypervisor/network/start-voice-proxy-v57.sh
/bin/ksh /var/data/hypervisor/network/start-voice-proxy-v57.sh
sleep 3
pidin ar | grep '[v]oice_proxy_v57'
tail -n 20 /var/data/hypervisor/network/voice-proxy-v57.log
netstat -an | grep 8095
```
Expected VOICE_PROXY_READY current bcm0 IPv4:8095. Proxy rebinds on IP changes; no password/tunnel required. It waits for IPv4; hotspot must be enabled and DHCP working. If missing IPv4, check wpa_cli status and ifconfig bcm0, then existing DHCP manager `dhcpcd -n bcm0` if associated. Use only trusted private hotspot: phone-to-host TCP and bench BLE are unencrypted. Do not expose port to public internet. Single bounded request at a time; backend validates token. Native file lock released on exit; target QNX validation pending.

## 5. QNX host GATT update
Existing launcher expects bt_gatt_server_v51 filename. Disconnect phone, stage binary and inspect actual running PIDs:
```
cd /var/data/bluetooth
cp /dev/shmem/bt_gatt_server_v57 .
chmod 755 bt_gatt_server_v57
[ -f bt_gatt_server_v51.before-v57 ] || cp -p bt_gatt_server_v51 bt_gatt_server_v51.before-v57
pidin ar | grep -E '[s]tart-ble-v51|[b]le_supervisor|[b]t_gatt|[b]t_hci|[b]t_firmware'
```
Stop actual supervisor FIRST, then verified remaining GATT child. Do not guess PIDs, delete live locks, run guest manager again, or start a second Bluetooth owner. Once no owner remains:
```
cp -p bt_gatt_server_v57 bt_gatt_server_v51.new
mv bt_gatt_server_v51.new bt_gatt_server_v51
sync
nohup /bin/ksh /var/data/hypervisor/startup/start-ble-v51.sh </dev/null >/dev/null 2>&1 &
```
Verify V57 banner, GATT SERVER READY, approval, nav, telemetry, documents. 550D is approved-session read-only, version 1 + 4 IPv4 octets + little-endian port 8095; token never sent via BLE. If Android cache lacks 550D inspect discovery before clearing anything. Rollback restore backup under original name after stopping owner.

## 6. Android V57
Build full project debug with existing Android Studio/JDK/signing key. Windows `./gradlew.bat :app:assembleDebug :app:testDebugUnitTest` (PowerShell supports .\gradlew.bat), Linux `./gradlew`. Install over V55 to retain token. Pair speaker with call audio. Save token once (manual IP optional). Connect BLE and approve on CHEYON. Test connection. Enable hands-free auto connect once while voice page visible; grant microphone/nearby/notification permissions and repeat button. Leave page or lock phone with foreground notification active. While armed, service waits for approved BLE, obtains IP, connects automatically and resumes on reapproval. Stop notification ends service. Android may require re-arming after process death, force-stop, reboot or permission revocation; no silent boot microphone. Hotspot must be enabled. No phone mic fallback. Manual testing requires background service stopped.

## 7. Voice commands and stationary video demo
Try battery percentage, fuel, speed, RPM, gear, voltage/current (only if valid), weather, ETA, current road, open home/navigation/music/videos/camera/settings, dark/light theme, brightness preference, play any video, play video two, pause/resume/restart video, next/previous video. Local video actions acknowledge actual decoder result. Phone music and navigation relay requires approved HARALD; named song/destination and calls use phone confirmation and verified Park. No physical actuator controls. Unsupported cockpit requests ask for clarification. General chat remains local small LLM; it can make factual errors. VAD/confidence thresholds are heuristic.

Normal video playback requires fresh Park and zero RPM. Brief telemetry loss pauses but preserves selection. For physically isolated, immobilized tabletop demo ONLY, disconnect motor supply, select Park with zero RPM, then in Debian as visteon:
```
(umask 077; touch /dev/shm/cheyon-static-demo)
cat ~/horizon-cheyon-v2/voice-runtime/vehicle.state
```
static_demo=1 enables video with missing telemetry; raw parked/valid values remain truthful. Known non-P or nonzero RPM removes marker; reboot clears it. No voice command can enable it. Documents remain strict Park-only; reverse camera priority retained. Remove marker and verify static_demo=0 before restoring motor power:
```
rm -f /dev/shm/cheyon-static-demo
```
Do not enable for real driving or if physical isolation is uncertain.

## 8. Cold boot after live tests
Debian voice service and CHEYON override persistent. Existing host GATT launcher persistent. Proxy launcher is provided but not inserted into an unknown startup file. Inspect actual host startup hook:
```
ls -l /var/data/hypervisor/startup
for f in /var/data/hypervisor/startup/*.sh; do grep -n 'start-ble-v51.sh' "$f" && echo "FILE=$f"; done
```
After verifying hook, backup and add `/bin/ksh /var/data/hypervisor/network/start-voice-proxy-v57.sh` once after network/guest startup. Do not run whole manager live. V56 relay persistent mkdir lock still needs cold-boot stale-lock recovery; inspect before modifying, do not remove active lock. Validate full cold boot before calling project complete.

## Tests / limitations
17 Python intent cases and fresh/unavailable state, unsupported actuator rejection. Native Linux loopback proxy tested with simulated addresses and fake CHV server (health + PCM framing). Host GATT native syntax check with QNX-only mmap constants substituted. Android manifest parsed. Full Android build, QNX ARM64 and Debian EGL compile unavailable locally; target compile, physical routing, playback, camera, telemetry, BLE discovery and cold boot pending. No claim of completed hardware validation.
