# Visteon V52 — CHEYON voice + cockpit corrections

**Staged source update, not flashed or hardware tested.** Based on the supplied V51.1 source and car_assistant.zip. Retains existing virtual machines, touch, camera, vehicle control, navigation, clock, videos, BLE Allow/Reject and boot chain. Keep the motor supply disconnected during deployment. Do not run duplicate supervisors. Stage all builds before stopping any working component.

## Scope and limits
- Potentiometer on PCF8591 A0 is a *bench battery level*, not measured chemical state of charge. Uses existing valid ADC0 mask and 0–255 to 0–100 mapping. Does not alter analog producer, fuel, accelerator, motor interlocks or ADC hardware drivers. Verify A0 really appears as bit 0x04 and varies with the battery pot; if not, diagnose the running sensor producer rather than starting another ADC reader. Do not put 5 V on Pi I2C/GPIO. Use module supply/pull-ups at 3.3 V and common ground; never connect a battery directly to analog input.
- RPM and speed: retain last valid sample on the two displays for at most 2 seconds total age, mark HELD after 750 ms or immediately on invalid RPM flag, then -- on prolonged loss. Safety-related gear/RPM, parking, reverse, navigation and document gating still use original strict validity. This addresses display flicker, not a proven sensor producer root cause. Diagnostic logs needed if gaps continue. Phone wheel integration is not extended to stale values.
- Street names: phone transliterates provider strings to Latin on Android 10+, sends road fragments twice and first in each cycle. Receiver reassembles missing/out-of-order parts by mask, only exposes complete data. Both screens retain fresh road text independent of temporary position validity. ROAD_RX logs and phone COMPANION logs distinguish provider from transport failure. If Valhalla supplies no name, guidance instruction or explicit unavailable label is used. Physical road-name bug not yet reproduced.
- Documents: no HTTP/HTTPS address, password or fingerprint in HARALD; existing BLE approval required. 5509 kind 9 uploads via QNX UDP 5113 to a separate Debian receiver, 550B reads actual guest offset/status from host UDP 5114. 64 KiB per PDF/PNG/JPEG (PDF 1–8 pages), reliable cumulative-offset retry and CRC32, preview confirmation only after stored. Slow at 11 payload bytes per ATT packet; begin with tiny sample. Preview storage uses existing documents/<slot>/page-N.png and same parked-only viewer. No encryption, no cryptographic phone identity, no at-rest encryption; DEMO FILES ONLY. Do not transfer real licence/registration records. Existing TLS server no longer needed for this feature; stop its verified process if previously started, don't delete stored files.
- Voice assistant: original Faster Whisper base.en, Qwen2.5:1.5b and Piper English voice. Replace simulated actions with local C/Python same-user file IPC; no cloud model or arbitrary command execution. Known commands are deterministic first, other requests go to local Ollama. State file with monotonic freshness; orb state updated 150 ms. UI, real telemetry, time, temperature, ETA, road, track, phone media, cancellation, theme, software brightness; optional configured ALSA local speaker volume. 550C carries parked-only destination/song/dialer requests to HARALD, which displays search results/confirmation; it does not choose an ambiguous route or start a call automatically. Audio playback remains on the phone for music. Contacts, Bluetooth HFP call audio/end-call, FM receiver, HVAC and actuator controls not implemented. Tamil Piper model included in original ZIP, current speech recognition/replies English only. Voice hardware and inference speed not yet verified. Existing supervisor boot remains independent of voice.
- Original Windows venv is deliberately excluded. Reuse Piper models from the supplied car_assistant.zip instead of downloading again. No Ollama/Whisper weights in supplied ZIP; pull/download separately or transfer model cache. No new official video included; all existing video files preserved.

## 1. Stage everything on Ubuntu laptop
Download Visteon_V52_CHEyon_Integration.zip to ~/Downloads. Use your original car_assistant.zip from the other laptop (copy it to ~/Downloads first).

```sh
cd ~/Downloads
mkdir -p visteon_v52
unzip Visteon_V52_CHEyon_Integration.zip -d visteon_v52
R=$HOME/Downloads/visteon_v52
# Extract only Piper voice files, not the 200+ MB Windows virtualenv.
unzip -j -o car_assistant.zip 'car_assistant/models/*.onnx' 'car_assistant/models/*.onnx.json' -d "$R/voice/models"
source ~/qnx800_hypervisor/qnxsdp-env.sh
cd "$R/host"
qcc -Vgcc_ntoaarch64le -O2 -Wall bt_gatt_server_v52.c -o bt_gatt_server_v52 -lsocket
cd ~/Downloads
[ -d galaxy_navigation_v52 ] || cp -a galaxy_navigation_v51_1 galaxy_navigation_v52
cp "$R"/galaxy/* galaxy_navigation_v52/
cd galaxy_navigation_v52
qcc -Vgcc_ntoaarch64le -O2 -Wall galaxy_guest.c -o galaxy_guest_nav_v52 -lm -lsocket
file galaxy_guest_nav_v52 "$R/host/bt_gatt_server_v52"
cksum galaxy_guest_nav_v52 "$R/host/bt_gatt_server_v52"
scp -O "$R/host/bt_gatt_server_v52" qnxuser@10.42.0.152:/dev/shmem/
scp -O -J qnxuser@10.42.0.152 galaxy_guest_nav_v52 qnxuser@192.168.101.2:/dev/shmem/
scp -O -r -J qnxuser@10.42.0.152 "$R/cheyon" visteon@192.168.100.3:/home/visteon/cheyon_v52_overlay
scp -O -r -J qnxuser@10.42.0.152 "$R/documents" visteon@192.168.100.3:/home/visteon/cheyon-v52-documents
scp -O -r -J qnxuser@10.42.0.152 "$R/services" visteon@192.168.100.3:/home/visteon/cheyon-v52-services
scp -O -r -J qnxuser@10.42.0.152 "$R/voice" visteon@192.168.100.3:/home/visteon/cheyon-voice
```
Use new destinations; if one exists from a prior attempt, inspect it before repeating recursive scp (avoid nested directories). If source compile fails, stop and provide exact output. Friend builds android/VisteonConnect using SDK35/JDK17 and original signing key: `./gradlew :app:assembleDebug :app:testDebugUnitTest`. Version 1.4.0-harald-v52 / versionCode 6. Do not uninstall existing app unless needed and backed up. New characteristic discovery may need disconnect/reconnect or Android Bluetooth cache refresh; do not disable approval to bypass a discovery issue.

## 2. CHEYON preparation (Debian guest, as visteon)
```sh
cd ~/horizon-cheyon-v2
[ -d src.before-v52 ] || cp -a src src.before-v52
cp ~/cheyon_v52_overlay/src/* src/
mkdir -p voice-runtime
chmod 700 voice-runtime
cc $(pkg-config --cflags egl glesv2 libcurl libjpeg) -O2 -g -std=c11 -Wall -Wextra -pthread -o horizon_debian_v52 src/debian_main.c $(pkg-config --libs egl glesv2 libcurl libjpeg) -lm -pthread
file horizon_debian_v52
ls -lh videos/*.mpg
free -h; df -h /; uname -m; nproc
```
Do not overwrite old binary or reboot. Note effective service from `systemctl cat horizon.service` and `systemctl show horizon.service -p User -p ExecStart`. The service must run as visteon (same account as document/voice processes) and use WorkingDirectory=/home/visteon/horizon-cheyon-v2. If the service user differs, verify first; don't change permissions broadly.

## 3. GALAXY preparation and activation (QNX guest root)
```sh
cp /dev/shmem/galaxy_guest_nav_v52 /var/persist/applications/
chmod 755 /var/persist/applications/galaxy_guest_nav_v52
cksum /var/persist/applications/galaxy_guest_nav_v52
cd /var/persist/config
[ -f galaxy-guest-supervisor.sh.before-v52 ] || cp -p galaxy-guest-supervisor.sh galaxy-guest-supervisor.sh.before-v52
sed 's|^APP=$BASE/applications/galaxy_guest_nav_v51_1$|APP=$BASE/applications/galaxy_guest_nav_v52|' galaxy-guest-supervisor.sh > galaxy-guest-supervisor.sh.v52
grep '^APP=' galaxy-guest-supervisor.sh.v52
/bin/ksh -n galaxy-guest-supervisor.sh.v52
chmod 700 galaxy-guest-supervisor.sh.v52
pidin ar | grep '[g]alaxy'
```
Only if APP is exactly the V52 path, stop actual old supervisor PID first (`kill -TERM actual_number`), then child only if still running; verify no old GALAXY processes or bound 8100/8102/5106/5110. Then:
```sh
cd /var/persist/config
cp -p galaxy-guest-supervisor.sh.v52 galaxy-guest-supervisor.sh
sync
nohup /bin/ksh /var/persist/config/galaxy-guest-supervisor.sh </dev/null >/dev/null 2>&1 &
```
Check pidin and log, no duplicate supervisor. Roll back by restoring `.before-v52` after stopping supervisor/child.

## 4. CHEYON activation (Debian)
```sh
sudo tee /etc/systemd/system/horizon.service.d/zz-v52.conf >/dev/null <<'UNIT'
[Service]
ExecStart=
ExecStart=/home/visteon/horizon-cheyon-v2/horizon_debian_v52 --forever --resolution 960x540 --page home --online --fps 25 --stream 8088 --input 8089 --jpeg-quality 90 --bench-video
UNIT
sudo systemctl daemon-reload
systemctl show horizon.service -p ExecStart -p User
sudo systemctl restart horizon.service
systemctl status horizon.service --no-pager
systemctl is-enabled horizon.service
cat ~/horizon-cheyon-v2/voice-runtime/vehicle.state
```
If an error, remove only zz-v52.conf then daemon-reload/restart. Existing boot service retained. Confirm reverse camera, home music and maps still work. `voice-runtime/vehicle.state` should contain fresh real telemetry and raw Park/connection flags. For safe motor-off battery validation rotate A0 potentiometer through endpoints and inspect live value. If no update: inspect host sensor producer and raw ADC channel before changing wire mapping. For intermittent speed gaps compare timestamps and `LIVE_ADC`, `CHEYON_LIVE` logs; do not mask >2-second loss.

## 5. Host GATT activation — keep verified boot chain (QNX host root)
The persistent launcher `start-ble-v51.sh` and supervisor `ble_supervisor_v51.sh` already work with approval. To avoid rewriting the boot chain, keep their binary pathname but swap the executable only after all hardware owners stop. Its startup banner will say V52; process name remains bt_gatt_server_v51 by design. Never run V51 and V52 simultaneously.
```sh
cd /var/data/bluetooth
cp /dev/shmem/bt_gatt_server_v52 ./bt_gatt_server_v52
chmod 755 bt_gatt_server_v52
cksum bt_gatt_server_v52
[ -f bt_gatt_server_v51.before-v52 ] || cp -p bt_gatt_server_v51 bt_gatt_server_v51.before-v52
pidin ar | grep -E '[s]tart-ble-v51|[b]le_supervisor|[b]t_gatt|[b]t_hci|[b]t_firmware'
```
Disconnect HARALD first. Stop the actual supervisor PID; wait for launcher and child to exit. Verify **no** hardware owner remains with the same command. If launcher remains or locks remain, inspect instead of blindly deleting. After all stopped:
```sh
cd /var/data/bluetooth
cp -p bt_gatt_server_v52 bt_gatt_server_v51.new
mv bt_gatt_server_v51.new bt_gatt_server_v51
sync
nohup /bin/ksh /var/data/hypervisor/startup/start-ble-v51.sh </dev/null >/dev/null 2>&1 &
```
Do not manually launch guest-manager. Check `tail -n 100 /var/data/hypervisor/logs/ble-autoboot.log`; expected V52 banner, DOCUMENT_RELAY_READY UDP 5114, GATT SERVER READY. Verify approval, V52 HARALD app, actual telemetry and road logs. Existing persistent boot launcher remains unchanged. Roll back by stopping verified supervisor, ensuring launcher/child exit, restoring bt_gatt_server_v51.before-v52 via staged cp/mv, then start the same launcher once.

## 6. Document upload service (Debian)
```sh
sudo apt update
sudo apt install -y python3-pil poppler-utils
sudo install -m 644 ~/cheyon-v52-services/cheyon-documents.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now cheyon-documents.service
systemctl status cheyon-documents.service --no-pager
ss -lunp | grep 5113
```
Stop the old HTTPS service if actually running; do not stop unrelated services. Only upload a small synthetic document. Park, zero RPM, approve HARALD, Profile > Vehicle documents > Choose document > Upload. On receipt of success open Settings > Documents > category. No IP address/password/fingerprint. 64 KiB maximum. If fails, verify status snapshot parked=1 and connected=1, document relay ready, and journalctl -u cheyon-documents.service. If leaving Park/losing session, document transfer must fail or abort; test this with demo files.

## 7. Voice hardware and runtime (Debian)
First verify actual resources and sound devices; do not modify VM RAM/passthrough blindly.
```sh
uname -m; nproc; free -h; df -h / /home
sudo apt install -y alsa-utils libportaudio2 python3-venv python3-pip curl
ls -l /dev/snd
arecord -l
aplay -l
```
If no `/dev/snd`, the Debian guest doesn't own a sound device; resolve QNX hypervisor audio passthrough or use a USB audio adapter routed to Debian. Don't detach camera/touch devices. A bare 8-ohm speaker needs an amplifier; do not wire directly to the HDMI display's headphone output. Test actual ALSA devices at low volume before using voice. If input supports only 48 kHz, choose appropriate ALSA plug device/resampling; report device list. `arecord -D default -f S16_LE -r 16000 -c 1 -d 5 /tmp/cheyon-mic.wav; aplay /tmp/cheyon-mic.wav`.

Official ARM64 Ollama install: https://docs.ollama.com/linux. Use the official script; download locally then review if desired.
```sh
curl -fsSL https://ollama.com/install.sh -o /tmp/ollama-install.sh
sh /tmp/ollama-install.sh
sudo mkdir -p /etc/systemd/system/ollama.service.d
sudo install -m 644 ~/cheyon-v52-services/ollama-cockpit.conf /etc/systemd/system/ollama.service.d/90-cockpit.conf
sudo systemctl daemon-reload
sudo systemctl enable --now ollama
sudo systemctl restart ollama
ollama pull qwen2.5:1.5b
ollama run qwen2.5:1.5b 'Reply with hello only'
ollama ps
free -h
```
1.5B Q4 download ~986 MB; 3 GB guest RAM may be insufficient under combined load, do not assume real-time. If memory pressure, `ollama stop qwen2.5:1.5b; ollama pull qwen2.5:0.5b` and use CHEYON_MODEL=qwen2.5:0.5b. It is weaker for conversation; deterministic car commands still work. Avoid swap thrashing. Keep local API loopback only; the localhost HTTP is internal to Ollama, unrelated to file upload.
```sh
cd ~/cheyon-voice
ls -lh models/*.onnx models/*.onnx.json
python3 -m venv .venv
. .venv/bin/activate
python -m pip install --upgrade pip
python -m pip install -r requirements.txt
python -m sounddevice
python -c 'from faster_whisper import WhisperModel; WhisperModel("base.en",device="cpu",compute_type="int8",cpu_threads=2,download_root="whisper-cache")'
python -c 'from piper.voice import PiperVoice; PiperVoice.load("models/en_US-lessac-medium.onnx"); print("Piper ready")'
```
If wheels fail on ARM64/Python version, report the first error; do not copy Windows venv. Verify actual audio device indexes; if necessary `export CHEYON_INPUT_DEVICE=... CHEYON_OUTPUT_DEVICE=...` using your list. If mixer exists `amixer -D default scontrols`, export CHEYON_ALSA_CONTROL as actual control. No guessing. Test live getters and UI IPC without audio/LLM:
```sh
python -c 'from actions import execute_action; print(execute_action({"action":"get_battery"})); print(execute_action({"action":"open_screen","value":"assistant"}))'
```
Run voice foreground with reduced scheduling priority: `nice -n 10 python main.py`. Say Cheyon, wait for acknowledgment, then command. English only. Test while motor supply off. UI orb should indicate listening/speaking/thinking. For volume optional audio.env values from example. Stop foreground with Ctrl+C. Check `free -h`, `ollama ps`, `top`, CHEYON STREAM_TX_FPS logs and GALAXY CLUSTER_TX_FPS with inference running. If FPS/latency regresses, stop voice/Ollama and choose smaller model/limits; don't alter real-time core assignments until measured. Only after audio/voice passes:
```sh
sudo install -m 644 ~/cheyon-v52-services/cheyon-voice.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl start cheyon-voice
systemctl status cheyon-voice --no-pager
# Enable only after stable foreground and service test:
sudo systemctl enable cheyon-voice
```
Disable voice independently with `sudo systemctl disable --now cheyon-voice` and if needed stop ollama. Existing cockpit autoboot remains unchanged. Final cold boot requires hardware validation.

## 8. Test commands and log collection
- "What is my battery percentage?", "What is my fuel level?", "What is my speed?", "What gear am I in?", "What is the weather?", "What road am I on?", "What is the ETA?", "What time is it?", "Vehicle status".
- "Open navigation", "Open music", "Open settings", "Switch to light mode", "Set brightness to 70 percent".
- "Play music", "Pause music", "Next song", "Previous song", "What song is playing?", "Cancel navigation".
- While parked and connected, "Navigate to Coimbatore railway station", "Play [song name]", "Call [number]". Confirm selection/dialer in HARALD; calls still use phone audio. Volume only with valid ALSA mixer. General knowledge offline is limited and may be inaccurate.
- Log: host `tail -n 100 /var/data/hypervisor/logs/ble-autoboot.log`, cluster `tail -n 100 /var/persist/logs/galaxy-guest.log`, Debian `sudo journalctl -u horizon.service -n 150 --no-pager | grep -E 'ROAD_RX|CP_RX|CHEYON_LIVE|STREAM_TX'`. On phone diagnostics look for COMPANION road text, roadChars. If host road count >0 but guest ROAD_RX absent inspect packet flow; if phone road fallback is instruction the provider may not have a named road.
- Battery ADC0 mask must be 0x04; raw near 0/127/255 means 0/50/100% approximately. No direct battery sensing or calibration claimed. RPM gaps longer than 2 s show unavailable rather than stale speed. Check reverse and park interlocks on raw stale values, do not bypass.

## Local verification (not physical deployment)
Native Linux GALAXY compile and two-frame simulation, V52 ATT discovery/approval/telemetry/expiry/document rejection/voice query tests using QNX-specific constants stubbed only for tests, C companion position/route/road/clock regression tests, standalone Kotlin wire and wheel/telemetry tests, Python syntax and synthetic PNG document receiver CRC/offset/gating/preview tests passed. Full Android Gradle, Debian EGL/GLES build, QNX cross build, real BLE transport, actual voice inference/audio, systemd boot, and road/ADC/flicker behavior require target validation. See tests. Source overlay only; no claim of complete automotive-grade security or physical safety certification.
