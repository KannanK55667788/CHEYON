# CHEYON V62 voice and sound repair

The V60 Android app is not enough to repair a failed connection to the Pi's Wi-Fi address. Install both V62 packages. This package changes only voice server and voice proxy, never replaces CHEYON/GALAXY display binaries, current RPM fix, media interlock, motor, relay, BLE, camera, horn, or saved token/volume preferences. Existing actions.py is retained by the installer; included copy is the V59 reference for tests. Keep the cockpit on a trusted local hotspot; CHV2 is token authenticated but not TLS encrypted. No port exposure to the public internet. Stop phone hands-free during installation and isolate motor power for bench testing.

## Ubuntu laptop
Unzip this archive under ~/Downloads. Then transfer the package to Debian:
```
cd ~/Downloads
scp -O -r -J qnxuser@10.42.0.152 V62_Pi_Repair visteon@192.168.100.3:/home/visteon/
ssh -J qnxuser@10.42.0.152 visteon@192.168.100.3
```
## Debian guest
```
bash ~/V62_Pi_Repair/install_debian.sh
sudo journalctl -u cheyon-audio-bridge.service -n 30 --no-pager
ss -lntp | grep 8095
python3 ~/V62_Pi_Repair/check_debian.py
```
Expect `CHEYON V59 READY V62` and `CHEYON-SOUND1 ...` (approve BLE first for sound). Model warm-up can take time after boot. If service is not listening inspect its journal before continuing. Check that the existing `~/horizon-cheyon-v2/voice-runtime/sound.settings` changes when moving a CHEYON slider; do not replace the UI with V59. The existing systemd unit should use ~/cheyon-voice/voice_bridge_server.py. Installer preserves settings/token and CPU quota. If service uses a different source path inspect `systemctl cat cheyon-audio-bridge.service` without printing tokens.

## Ubuntu — build QNX proxy
```
cd ~/Downloads/V62_Pi_Repair/host
source ~/qnx800_hypervisor/qnxsdp-env.sh
qcc -Vgcc_ntoaarch64le -O2 -Wall -Wextra voice_proxy_v57.c -o voice_proxy_v62 -lsocket
file voice_proxy_v62
scp -O voice_proxy_v62 install_proxy.sh qnxuser@10.42.0.152:/tmp/
ssh qnxuser@10.42.0.152
su -
```
## QNX host
```
/bin/ksh /tmp/install_proxy.sh /tmp/voice_proxy_v62
ifconfig bcm0
netstat -an | grep 8095
```
Expect `VOICE_PROXY_READY <current-IP>:8095`. If the installer reports an existing listener, inspect `pidin ar | grep -E '8095|[v]oice_proxy'` and identify ONLY the old voice forward. Do not stop an 8088/8089 display tunnel or any guest. If a different proxy is already supervised, stop that voice-only supervisor first. The installer reuses the old persistent proxy path and starts an IPv4 listener only on bcm0. It optionally adds a single voice-only boot hook to the known `start-vehicle-services.sh` if it ends exactly in `exit 0`; backup retained. If the installer reports hook not changed, inspect the existing boot chain rather than overwrite it. Check `grep -n 'start-vehicle-services' /var/data/hypervisor/startup/guest-manager.sh` and existing hook references. If DHCP IP changes the proxy rebinds; BLE-discovery IP works only if installed GATT advertises it, otherwise update manual IP in HARALD. No scanning or credential spraying.

## Android
Open the separate V62 VisteonConnect project in Android Studio, sync/build APK using existing signing key, install as upgrade. Same app package and stored preferences. Phone connects to same hotspot as Pi, speaker paired with call audio and media audio enabled; approve VISTEON-QNX BLE. In Settings save the actual `bcm0` address and existing private token. Do not use the old IP unless it still matches. Test connection, then Talk once. Enable hands-free only after a successful exchange. Local Android ephemeral TCP source ports are normal. Remote port stays 8095. If unable to connect check hotspot client isolation and host listener; do not change display networking/firewall wholesale.

Sound controls apply to HARALD music player, navigation TTS, Android call stream (device restrictions), and CHEYON speech track. Not system-wide audio from other apps. Voice gain changes are polled independently during inference/playback; on/off remains synchronized. Keep an approved BLE session. Confirm changes in sound.settings and logcat CHEYON. Audio routing remains limited to the paired speaker; if HFP route fails try Prefer Bluetooth media audio for replies in app (same device only). Cannot guarantee hardware volume or Bluetooth profile support. Existing navigation speech suppression during voice capture is retained to reduce echo.

## Response speed
Shorter 0.5s end-of-speech silence, cached local STT/Piper, Ollama prewarm and keep-alive, shorter general chat output, quick greetings and existing direct vehicle command dispatch. Settings and health can run while inference runs, 8 bounded sockets and one inference at a time. No changes to CPU quota, motor priorities or display frame rate. First voice reply and general questions may still take seconds; inspect `STT seconds`, `LLM seconds`, `TTS seconds` in journal. No real-time guarantee.

## Tests and limitations
Local Linux tests: mocked speech protocol, authenticated settings, concurrent slow audio + settings/health, duplicate audio rejection, action routing, concurrent C proxy loopback, shell syntax. No Android SDK or QNX compiler/physical Pi in this environment: target builds and device audio, boot and latency remain to be validated. If APK fails to upgrade, use original signing key; do not uninstall unless prepared to lose saved settings.

## Rollback
Debian: stop cheyon-audio-bridge.service, restore ~/cheyon-voice/voice_bridge_server.py.before-v62, start service. QNX: with voice session stopped, terminate only running /var/data/hypervisor/network/voice_proxy_v57 by exact PID, restore .before-v62 binary and launcher if present; restore start-vehicle-services.sh.before-v62-voice only if no later edits need preserving, otherwise remove only V62 voice hook. Do not restart guests. Old app may require same signing key/version downgrade handling. No sound settings or token resets.
