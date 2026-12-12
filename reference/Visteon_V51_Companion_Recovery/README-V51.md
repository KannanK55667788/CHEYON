# VISTEON V51 — companion recovery, documents and approval

V51 is a source upgrade over the exact V50 ZIP, not a hardware-validated release. Retains 5504/5505/5509/550A and the existing BLE address EF. Motor power OFF and fresh Park before tests. No QNX firmware, controller reset, sensor, NAT, camera or touchscreen driver change. Do not start duplicate GATT servers or cluster supervisors.

## Changes and limitations
- Road text sent each companion cycle, using non-empty upcoming/current Valhalla street names or actual guidance instruction. Street names may be absent in route provider data; never invented. Text limited by native ASCII font and layout. Both displays now show an explicit waiting label if fresh road text missing. Receiver text TTL 25 s, position 10 s, media 15 s. Actual on-device throughput and stale data behavior need test. Existing navigation has its separate 3-second expiry, unchanged.
- Route assembler tolerates duplicate/out-of-order chunks after initial fragment; repeat route every 30 s after full phone transfer, up to 128 vertices, no lane-level routing. Host CP_TX and both guests CP_RX log per-kind counters (not private song/road text), every 2/5 s. Road/position/media prioritized; independent retry on noncritical rejection. Media mailbox expiry 8 s. Actual music control is HARALD's own player, not external music apps; audio stays on phone. Original two-panel CHEYON layout and controls restored, but library/artwork not transferred (right panel shows real current song). No fabricated catalog. A2DP/LE Audio not implemented.
- BLE states READY / CONNECTED / PENDING / DENIED / OFFLINE come from live host heartbeat. CONNECTED means authorized bench data link, not cryptographic pairing. Internet status is independently probed via HTTPS once per minute by optional Debian timer, not inferred from guest default route. If probe not installed, UI reports route only / unverified. Map still depends on valid tile service and cache; no TLS bypass.
- Optional `--require-approval`: physical CHEYON Allow/Reject prompt only in fresh Park/zero RPM. A 60-second session-specific approval request gates custom GATT reads/writes including read-by-UUID; Android waits for approval. Denial or timeout requires disconnect/reconnect. The approval command uses existing trusted guest UDP and a session correlation nonce, not a cryptographic secret. This is local bench access control only: no authenticated BLE identity, encryption, pairing/bonding or PIN/password over BLE. Do not rely on it for real vehicle/identity information. Enable only after basic V51 connection works and touch is functional. If physical touch fails, disconnect and restart the single server WITHOUT the flag for bench debugging; do not enable gate until physical approval works.
- Documents are a separate password-protected HTTPS path, not GATT. Android Profile > Vehicle documents: file picker, endpoint, exact SHA-256 cert fingerprint from trusted terminal, password and category. TLS certificate is pinned AND hostname validated. Debian endpoint binds loopback only; laptop SSH tunnel exposes only chosen private LAN IP while running. Five fixed slots, max 8 MiB and 8 PDF pages, PNG/JPEG/PDF only, validated/rasterized and stored privately as user `visteon`, originals and preview pages; replacement overwrites same category. CHEYON Settings > Documents: parked-only previews and page controls. No download endpoint. No at-rest encryption or production sandbox/security audit; use dummy documents only. No vehicle document uploaded by this release. Stop portal and SSH tunnel when finished; use unique password, never reuse real account credentials. Original PDFs are parsed by Poppler; keep dependencies patched and do not upload unknown hostile documents. No storage encryption, deletion UI, full BLE security or persistent pairing yet.
- Three original six-second silent MPEG-1 prototype demo videos included (car concept animation, sensing/telemetry, student Visteon project illustration). They are NOT official company footage or real car footage. Replace with authorized clips using tools/prepare-videos.sh; do not use missing or unlicensed content. Park-only gate unchanged.

## Deployment sequence

### 0. Record baseline
On host `pidin ar | grep -E '[b]t_gatt|[b]le_supervisor'`; on GALAXY `pidin ar | grep '[g]alaxy'`; Debian `systemctl cat horizon.service`. Verify V50 still working. Keep V50 and V49 binaries. On Ubuntu extract ZIP into `~/Downloads/visteon_v51` (do not overwrite V50). Source overlay assumes the exact V50 project already installed. Android app version 1.3.0-harald-v51, code 4. Build with your friend's Android Studio environment (JDK17 SDK35), not QNX. Build `./gradlew :app:assembleDebug :app:testDebugUnitTest`; install with same signing key, preserve app data if possible. Do not proceed if APK build fails. New app is compatible with V50/V49 (no approval flag there).

### 1. Compile and stage host + cluster on Ubuntu
```
R=$HOME/Downloads/visteon_v51
source ~/qnx800_hypervisor/qnxsdp-env.sh
cd "$R/host"
qcc -Vgcc_ntoaarch64le -Wall -O2 bt_gatt_server_v51.c -o bt_gatt_server_v51 -lsocket
cd ~/Downloads
[ -d galaxy_navigation_v51 ] || cp -a galaxy_navigation_v50 galaxy_navigation_v51
cp "$R"/galaxy/* galaxy_navigation_v51/
cd galaxy_navigation_v51
qcc -Vgcc_ntoaarch64le -Wall -O2 galaxy_guest.c -o galaxy_guest_nav_v51 -lm -lsocket
cksum "$R/host/bt_gatt_server_v51" galaxy_guest_nav_v51
scp -O "$R/host/bt_gatt_server_v51" "$R/host/ble_supervisor_v51.sh" qnxuser@10.42.0.152:/dev/shmem/
scp -O -J qnxuser@10.42.0.152 galaxy_guest_nav_v51 qnxuser@192.168.101.2:/dev/shmem/
```
Host root: `cp /dev/shmem/bt_gatt_server_v51 /dev/shmem/ble_supervisor_v51.sh /var/data/bluetooth/; chmod 755 /var/data/bluetooth/bt_gatt_server_v51; chmod 700 /var/data/bluetooth/ble_supervisor_v51.sh; /bin/ksh -n /var/data/bluetooth/ble_supervisor_v51.sh; cksum /var/data/bluetooth/bt_gatt_server_v51; sync`.
GALAXY root: `cp /dev/shmem/galaxy_guest_nav_v51 /var/persist/applications/; chmod 755 /var/persist/applications/galaxy_guest_nav_v51; cksum /var/persist/applications/galaxy_guest_nav_v51; sync`.

### 2. Stage CHEYON and videos
Ubuntu:
```
scp -O -r -J qnxuser@10.42.0.152 ~/Downloads/visteon_v51/cheyon visteon@192.168.100.3:/home/visteon/cheyon_v51_overlay
scp -O -r -J qnxuser@10.42.0.152 ~/Downloads/visteon_v51/videos ~/Downloads/visteon_v51/documents ~/Downloads/visteon_v51/tools visteon@192.168.100.3:/home/visteon/
```
Debian:
```
cd ~/horizon-cheyon-v2
[ -d src.before-v51 ] || cp -a src src.before-v51
cp ~/cheyon_v51_overlay/src/* src/
cc $(pkg-config --cflags egl glesv2 libcurl libjpeg) -O2 -g -std=c11 -Wall -Wextra -pthread -o horizon_debian_v51 src/debian_main.c $(pkg-config --libs egl glesv2 libcurl libjpeg) -lm -pthread
file horizon_debian_v51
mkdir -p videos
for f in car_showcase vehicle_technology visteon_showcase; do [ -e "videos/$f.mpg" ] || cp "$HOME/videos/$f.mpg" videos/; done
ls -lh videos/*.mpg
install -m 755 ~/tools/network-check.sh ./network-check.sh
sudo install -m 644 ~/tools/visteon-network-check.service ~/tools/visteon-network-check.timer /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now visteon-network-check.timer
sudo systemctl start visteon-network-check.service
cat network-check.state
```
If compile fails do not change service; send compiler output. If `~/videos` already exists, verify transferred files rather than overwriting any user videos.

### 3. Activate native builds, ONE at a time, with motor disabled
Host: disconnect phone. Stop current BLE supervisor by verified PID first, then stop child only if still present. Check no other `bt_gatt`, `ble_supervisor`, `bt_hci` or `bt_firmware` process. Run `/var/data/bluetooth/bt_gatt_server_v51` foreground (without approval flag initially). Confirm HCI ready. Connect phone V51. Verify telemetry/navigation and CP_TX counters. No firmware reload. Direct server exits on disconnect; use supervisor only after direct server exits. If HCI fails stop and send output.
GALAXY: `cd /var/persist/config; [ -f galaxy-guest-supervisor.sh.before-v51 ] || cp -p galaxy-guest-supervisor.sh galaxy-guest-supervisor.sh.before-v51; sed 's|^APP=$BASE/applications/galaxy_guest_nav_v50$|APP=$BASE/applications/galaxy_guest_nav_v51|' galaxy-guest-supervisor.sh > galaxy-guest-supervisor.sh.v51; grep '^APP=' galaxy-guest-supervisor.sh.v51; /bin/ksh -n galaxy-guest-supervisor.sh.v51; chmod 700 galaxy-guest-supervisor.sh.v51`. Stop old supervisor verified PID, then child only if remains; verify no cluster process/UDP ports. Copy `.v51` into active filename, start one supervisor with nohup, verify. Preserve `.before-v51`.
Debian: `sudo tee /etc/systemd/system/horizon.service.d/95-companion-v51.conf >/dev/null <<'SERVICE'`
```
[Service]
ExecStart=
ExecStart=/home/visteon/horizon-cheyon-v2/horizon_debian_v51 --forever --resolution 960x540 --page home --online --fps 25 --stream 8088 --input 8089 --jpeg-quality 90 --bench-video
```
`SERVICE` (close heredoc), then `sudo systemctl daemon-reload; sudo systemctl restart horizon.service; sudo systemctl status horizon.service --no-pager`. Check one process and UDP 5106/5110. Rollback removes only `95-companion-v51.conf`, daemon reload/restart. V50 overrides remain. GALAXY rollback restore `.before-v51` after stopping one supervisor/child. Host rollback stop V51 and run V50 alone.

### 4. Verify missing V50 features
- Host CP_TX counters with phone navigation and song playing; GALAXY `tail -n 60 /var/persist/logs/galaxy-guest.log`; Debian `sudo journalctl -u horizon.service -n 120 --no-pager | grep -E 'CP_RX|COMPANION|NAV_UI|STREAM_TX'`. If host road/title/pos/route counters remain 0, Android didn't send those kinds; use HARALD diagnostics / logcat and check APK version. If host counters rise but guest counters do not, inspect UDP delivery. If guest counters rise but UI blank, investigate renderer/freshness. Avoid changing three layers blindly.
- Start new phone route, D only with motor power disconnected; rotate wheel manually if safe. Confirm street label and route/marker. Route may require tens of seconds, repeat after 30s. Check temperature, arrival, speed, BLE header, restored music UI, previous/play/pause/next. Return P and test all three demo clips. Check reverse camera and touch. Enable approval only after baseline is good: disconnect phone, stop direct server/supervisor completely, then start `/var/data/bluetooth/ble_supervisor_v51.sh --require-approval` as host root. Connect phone, in fresh P allow on CHEYON; then verify read/write resumes. Reject test must block data, then disconnect/reconnect. No automatic startup modification is included. Stop supervisor before switching flags.

### 5. Document upload setup (optional, dummy files only)
1. Phone and laptop must share a trusted private Wi-Fi LAN (phone can provide hotspot if laptop is reachable). On Ubuntu use `ip -br -4 addr` to find its Wi-Fi IPv4 (NOT the QNX Ethernet 10.42.0.1 unless phone can route to it). Example only: 192.168.1.20.
2. On Debian install dependencies `sudo apt update && sudo apt install python3-pil poppler-utils openssl`. `sh ~/documents/setup-on-debian.sh LAPTOP_WIFI_IPV4` (replace placeholder). Set a unique password, at least 12 characters; read SHA-256 fingerprint on trusted Debian terminal. Certificate 90-day validity; if address changes regenerate a fresh cert/key and update the pin, keep password file. Never bypass TLS validation. Setup intentionally refuses overwriting password.
3. Debian terminal: `cd ~/horizon-cheyon-v2/document-service; python3 document_server.py --root "$HOME/horizon-cheyon-v2/documents" --cert cert.pem --key key.pem` (foreground). On Ubuntu open separate terminal: `ssh -N -L LAPTOP_WIFI_IPV4:8443:127.0.0.1:8443 -J qnxuser@10.42.0.152 visteon@192.168.100.3` (replace with actual Wi-Fi IP). If laptop firewall blocks access, permit only trusted phone address on port 8443, not public interfaces. Stop tunnel when finished. SSH forwarding transports TLS; password and pin still required.
4. HARALD Profile > Vehicle documents: endpoint `https://LAPTOP_WIFI_IPV4:8443`, fingerprint (hex or colon separated, omit `sha256 Fingerprint=`), chosen password, category, file. Upload dummy PDF/JPG/PNG. Expect stored preview pages. Wrong password rejected. Do not use genuine identity/vehicle records for bench test. CHEYON P gear, zero RPM > Settings > Documents > category > Open > Previous/Next. Files stored under `~/horizon-cheyon-v2/documents/<category>/`. To delete test documents stop portal first, inspect exact directory and remove that category only. Password hash stored separately in auth.json; never delete the whole documents directory accidentally. Stop Python service and tunnel with Ctrl+C. No public service or autostart enabled.

## Tests
See tests/RESULTS-V51.txt. Local C ATT/companion tests and GALAXY compilation, standalone Kotlin wire test, Python actual local TLS/password/PDF test, MPEG stream inspection passed. Android full Gradle build, Debian graphics build, QNX cross-compile and actual hardware are not performed in this environment. Approval, document preview, network status, media and navigation must be verified on real phone/display. No claim all user-reported issues fixed until hardware tests. Video demo graphics are original; no official Visteon video supplied.
