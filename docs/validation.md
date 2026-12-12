# Validation and evidence

Distinguish prototype operation reported by the team from tests documented in the source packages and independent reproduction of this repository.

| Area | Available evidence | Remaining validation |
|---|---|---|
| QNX and Debian guest operation | Team reports integrated hardware operation | Record boot and guest process output; retain exact VM configurations |
| Motor and gear logic | V65.2 source notes report Linux unit tests for state and packet logic | Match installed binary to source; verify independent cutoff and target timing |
| Motor telemetry mailbox | V65.2 notes report host-side tests for contention and stale samples | Measure target behavior under concurrent load |
| GALAXY frame transport | V65.2 notes report Linux stalled-ACK test near 15 FPS | Target frame rates and display recovery not independently measured |
| BLE V65.3 | Team previously reported controller initialization and phone connection; source notes document Linux syntax check | Confirm final deployed checksum, cold-boot and sustained reconnect/route behavior |
| IR horn | V56 source documents an IR-triggered bench demonstration | Record toggle, visual and buzzer behavior; not acoustic horn detection |
| Infotainment and Android | Team reports integrated operation; source includes V65 and V70 snapshots | Confirm exact final build and licensed assets/audio sidecars |
| AI voice | V65 patch notes describe mock tests | Capture actual voice interaction; collect full voice dependency manifest |
| UDP codelab | Linux loopback test reported | QNX cross-build and actual inter-VM receiver output |

## Evidence to capture before submission

- QNX target version and guest process list, with sensitive details removed.
- Photos of both displays and the bench prototype.
- Actual sensor, gear, navigation, camera, BLE and voice demonstrations.
- Read-only startup logs from a cold boot.
- Exact build commands, toolchain version and SHA-256 hashes of approved artifacts.
- Tutorial compilation and receiver output.

Do not report estimated performance as measured performance. No automotive safety certification is claimed. Do not disturb the working prototype merely to create screenshots. See [source review](../SOURCE-REVIEW.md) for omissions and licensing checks.
