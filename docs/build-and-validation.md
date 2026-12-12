# Build and validation

## Target
Raspberry Pi 5, AArch64LE, QNX SDP 8.0 and QNX Hypervisor. QNX guest for GALAXY; Debian ARM64 guest for CHEYON. HARALD requires Android SDK 35 and JDK 17.

## Source inventory
| Subsystem | Supplied baseline | Status |
|---|---|---|
| Motor, GALAXY, fanout | V65.2 Stability | Source candidate; compare to deployed versions |
| BLE | V65.3 BLE | Latest supplied BLE source |
| Infotainment | V65 Active Infotainment Source | Snapshot; later media changes may be missing |
| Android | HARALD V70 Audio Startup | Source snapshot; audio sidecars not supplied |
| AI reply | V65 AI Reply | Incremental patch, not full voice stack |
| Supporting host/guest services | V51–V61 and Stage 4 archives | Earlier references, not automatically merged |

## Build examples from supplied source instructions
After sourcing the QNX SDP environment, the V65.2 package uses:

```sh
qcc -Vgcc_ntoaarch64le -O2 -std=gnu11 -Wall -Wextra -Wno-unused-function motor/visteon_vehicle_complete.c motor/pcf8591_adc.c -o build/visteon_vehicle_complete_v65_2 -lsocket -lm
qcc -Vgcc_ntoaarch64le -O2 -std=gnu11 -Wall galaxy/galaxy_guest.c -o build/galaxy_guest_nav_v65_2 -lsocket -lm
qcc -Vgcc_ntoaarch64le -O2 -std=gnu11 -Wall fanout/vehicle_fanout_v56.c -o build/vehicle_fanout_v65_2 -lsocket
```

Run from the extracted V65.2 package after creating its build directory. For V65.3 BLE, use the build command in the codelab. Debian infotainment Makefile uses pkg-config for egl, glesv2, libcurl and libjpeg. Android V70 uses Gradle and SDK 35; obtain dependencies and authorized assets separately.

## Before publication
Collect exact installed VM configurations, host startup scripts, final media/voice source and build manifests. Review third-party licenses, assets and credentials. Verify clean builds and compare output with deployed components. Do not deploy candidate code onto a working prototype merely to prepare documentation.
