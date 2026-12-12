# V59 — CHEYON live voice UI and functional sound settings

Install both V59 packages directly over V57 or V58. Retains the V58 audio-error diagnostics, transcript, response, and approximate speech-synchronized orb. No QNX host/GALAXY/relay/horn/GATT changes; keep the existing V57 voice proxy or SSH forwarding and approved BLE connection. No new token. Existing video Park/physical bench restrictions remain unchanged.

## Sound controls
Settings > Sound has four tap-to-set sliders: HARALD media gain (app ExoPlayer), navigation prompt gain (optional offline English Android TTS), phone call volume (Android voice-call stream; device-dependent minimum and restrictions), CHEYON response gain (Bluetooth AudioTrack). The call control can also affect the underlying communication stream used for CHEYON. Local silent videos still have no audio pipeline. Other phone apps and speaker hardware volume are not independently controlled. Navigation prompts use the phone's normal navigation audio route and are suppressed during active CHEYON voice sessions to reduce audio feedback; install a local English TTS voice on Android to use them. Voice AI inference and response synthesis stay on the Pi.

CHEYON ON/OFF is synchronized between the CHEYON page and Settings > Sound. OFF rejects audio requests on the server and HARALD stops recording/playback once it receives the setting; a request already executing cannot be undone. ON permits the user-authorized session to continue, not a new silent microphone activation. Phone permissions, approved BLE, token and hotspot still required. Polling is serialized with voice requests; settings may take a few seconds, or until the current inference request finishes. The display shows requested saved values, not measured acoustic volume. The HARALD process must be running for remote audio settings. `voice-runtime/sound.settings` is persisted by the UI, which creates it at first launch. Missing or malformed settings fail closed on the voice server. Wire format: `CHEYON-SOUND1 media navigation call speech enabled`. This file is intentionally kept across reboots; no telemetry or safety restrictions changed.

## Install
Ubuntu:
```
cd ~/Downloads
unzip Visteon_V59_CHEYON_Sound_Voice.zip -d visteon_v59
ssh -J qnxuser@10.42.0.152 visteon@192.168.100.3 'mkdir -p ~/v59-stage'
scp -O -r -J qnxuser@10.42.0.152 ~/Downloads/visteon_v59/cheyon ~/Downloads/visteon_v59/voice visteon@192.168.100.3:/home/visteon/v59-stage/
```
Debian (motor power disconnected; stop phone listening):
```
cd ~/horizon-cheyon-v2
[ -d src.before-v59 ] || cp -a src src.before-v59
cp ~/v59-stage/cheyon/src/* src/
cc $(pkg-config --cflags egl glesv2 libcurl libjpeg) -O2 -g -std=c11 -Wall -Wextra -pthread -o horizon_debian_v59 src/debian_main.c $(pkg-config --libs egl glesv2 libcurl libjpeg) -lm -pthread
file horizon_debian_v59
```
After a successful build and verifying service user/cwd, add `/etc/systemd/system/horizon.service.d/zzzzzzz-v59.conf` with:
```
[Service]
ExecStart=
ExecStart=/home/visteon/horizon-cheyon-v2/horizon_debian_v59 --forever --resolution 960x540 --page home --online --fps 25 --stream 8088 --input 8089 --jpeg-quality 90 --bench-video
```
`sudo systemctl daemon-reload; sudo systemctl restart horizon.service`; check active and verify `cat ~/horizon-cheyon-v2/voice-runtime/sound.settings`.
```
cd ~/cheyon-voice
[ -f actions.py.before-v59 ] || cp -p actions.py actions.py.before-v59
[ -f voice_bridge_server.py.before-v59 ] || cp -p voice_bridge_server.py voice_bridge_server.py.before-v59
sudo systemctl stop cheyon-audio-bridge.service
cp ~/v59-stage/voice/*.py .
.venv/bin/python -m py_compile actions.py voice_bridge_server.py
sudo systemctl start cheyon-audio-bridge.service
sudo journalctl -u cheyon-audio-bridge.service -f
```
Build HARALD V59 with existing signing key. Approve BLE, ensure port 8095 forwarded, use existing token and manual IP fallback if GATT discovery is not active. Health reply `CHEYON V59 READY`. Open CHEYON page, ensure switch ON, test Talk once (stop background first). Test both sound settings and voice enable/disable. A new Android permission session may be necessary after reboot. Do not expose local plaintext token protocol outside trusted hotspot.

## Verify and rollback
Tests run locally: Python command routing, loopback protocol with stub speech models, settings authentication/disabled rejection, transcript and speech envelope, proxy loopback, native C settings persistence, standalone Kotlin settings decoder. Not a full Android/target graphics build or hardware test. Call volume, offline navigation TTS and real Bluetooth routing depend on device. On failure stop listening, stop voice service, restore both `.before-v59` Python backups, restart voice service. Remove only `zzzzzzz-v59.conf`, daemon-reload and restart horizon.service (previous V57/V58 override remains). Restore source from src.before-v59 if needed. Keep old binaries and APK. Use same signing key; Android may disallow downgrading an APK without uninstalling, which would erase saved app data.
