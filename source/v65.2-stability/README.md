# CHEYON V65.2 — stability candidate, staged validation
Based on supplied Stage 4.2 / V56 / V57 / V59 sources. NOT an installed or production-certified release. Do not power the motor during deployment, compilation or dry-run validation. Keep the physical cutoff, direction interlocks, 20 ms loop deadline, ADC freshness, pedal release and duty caps. No motor restart loop or watchdog bypass. Existing software PWM can remain high while the host is descheduled; use an independent external power cutoff and enable pulldown. The source still uses software PWM; closed-loop RPM regulation is not implemented. A real-time hardware PWM/independent watchdog may be needed if long OS stalls persist.

## Changes
* `motor/`: Stage 4.2 controller with separate network and log workers. Latest-only trylock mailboxes, no network/file I/O on the PWM loop, no repeated publication after control samples age out. Diagnostic counter REPORT_DROPS. Startup and ADC work unchanged. The timing threshold is unchanged.
* `galaxy/`: independent TCP send/ACK worker, latest frame, 300 ms age limit before starting send, bounded log queue. Existing wire protocol and 15 FPS target unchanged. Live telemetry still processed in render loop; no fabricated RPM and stale indication retained (including zero-RPM held, unlike V61 display-only suppression). Receiver can still blank if the actual link fails; not a guarantee of uninterrupted HDMI output. No host receiver replacement included.
* `fanout/`: local delivery first, error counters and errno separated by local, mirror and BLE destination. This identifies where drops occur, not a claim of eliminating UDP errors. No port/protocol changes.
* `patch_ble.py`: guarded patch generator for actual V57-compatible active host source. Candidate drains UART during TX waits and application housekeeping, suppresses high-frequency synchronous ATT debug logs, 20 ms idle poll. Does not enable undocumented flow-control register settings or weaken connection approval. Still requires target build and sustained UART/BLE testing. The reference source may not match active executable; do not deploy the reference candidate blindly.
* `patch_media.py`: guarded overlay for current Debian source and V64 actions. Two titles and voice indices, explicit volatile bench override `/dev/shm/cheyon-v65-media-bench` (operator physically isolates motor power; not available by voice, not persisted). Reverse camera and actual Park validation for other operations unchanged. Media is still silent; full audio pipeline not in this patch. Source mismatch means stop and send live source, not force replacement.
* AI: previously delivered V65/V65.1 patch independent; not replaced here.

## Build
Ubuntu: `source ~/qnx800_hypervisor/qnxsdp-env.sh` then `bash build_qnx.sh`. Actual QNX SDK/target unavailable in assistant environment; do not run Linux test binaries on QNX. Stage these candidate binaries in /dev/shmem only until target builds verified. Do not replace installed programs before making backups and disabling powered boot flag with physical motor power cut. Keep QNX host/guest startup and service arguments intact. Verify a sustained dry run with no timing trips before any powered bench test. If target failure, restore backups and keep dry-run mode.

BLE: Locate exact active C source and headers in laptop worktree. `python3 patch_ble.py /path/to/active/bt_gatt_server.c /path/to/new-candidate`. Build candidate with `qcc -Vgcc_ntoaarch64le -O2 -Wall bt_gatt_server_v65_2.c -o bt_gatt_server_v65_2 -lsocket`. Do not replace current server until feature parity, supervisor and UART configuration are confirmed.

Media (Debian): `bash build_media_candidate.sh` after copying this package and confirming `~/life_at_visteon.mpg` exists. Builds in fresh candidate directory; no running services changed. Requires existing gcc/pkg-config and libs. Keep the old video files and live actions until candidate verified. Runtime override is for physically isolated stationary bench only. Do not turn on for a moving vehicle.

## Tests run on Linux
* Original motor state/packet tests pass (both button polarities, arming, direction limits, stale ADC and timing).
* Motor mailbox test passes (contended trylock, UDP forwarding, no replay after 150 ms age limit).
* Motor source syntax checked with QNX mmap declarations stubbed; no hardware access.
* Cluster compiled for Linux; stalled ACK test: renderer ~15 FPS during forced link loss/reconnect; subsequent frames acknowledged. Simulation only, not measured on Pi.
* Fanout compiled for Linux; no hardware/network path measurements.
* BLE patch generated and syntax checked on V57 reference with Linux stubs for QNX mmap flags; no actual UART testing.
* Media patch exact replacements verified against supplied V59 source and Python compiled. Active Debian tree/graphics build unverified.

Navigation audio priority, actual video audio, exact BLE reconnection approval handling and remaining host scheduling/power issues are not solved or hardware verified by this candidate. Do not label them completed. See live source collection instructions in chat.
