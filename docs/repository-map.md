# Repository map

This repository preserves the original source directory layout to keep relative includes, build scripts and Android project paths intact. Browse by function below rather than relying on version numbers.

| Function | Source location | Role |
|---|---|---|
| Motor control and accelerator | [motor](../source/v65.2-stability/motor/) | QNX host controller, ADC, gear and motion interlocks |
| GALAXY | [galaxy](../source/v65.2-stability/galaxy/) | QNX guest rendering and live vehicle data |
| Vehicle fanout | [fanout](../source/v65.2-stability/fanout/) | QNX guest packet validation and forwarding |
| BLE | [V65.3 BLE](../source/v65.3-ble/) | Native HCI/ATT/GATT server on QNX host |
| Infotainment | [V65 infotainment](../source/v65-infotainment/) | Debian graphics, streaming, input, navigation and media |
| HARALD | [V70 Android](../source/harald-v70/) | Android Studio project |
| AI response patch | [V65 AI](../source/v65-ai-reply/) | Incremental Debian voice reply logic |
| Battery SOC reference | [Stage 4.3](../reference/Visteon_Stage4_3_Battery_SOC/) | Coulomb-counting and battery logic reference |
| Horn alert | [V56 host](../reference/Visteon_V56_Horn_Telemetry_Fix/host/) | IR receiver and buzzer demonstration |
| Voice proxy | [V57 host](../reference/Visteon_V57_Voice_Auto_Integration/host/) | Host voice communication bridge reference |
| Documents and AI | [V52](../reference/Visteon_V52_CHEyon_Integration/) | Earlier document and voice services |
| Tutorial | [UDP example](../examples/udp-telemetry/) | Independent sample, not deployed telemetry protocol |

## Layout policy

- `source/`: selected component snapshots and incremental changes; not a single final release.
- `reference/`: older supporting implementations and historical instructions; not a deployment sequence.
- `docs/`: system-level explanation, build guidance and release limitations.
- `codelabs/`: hands-on tutorials.
- `examples/`: standalone educational programs.
- [Source manifest](../SOURCE-MANIFEST.tsv): original source provenance and checksums.
- [Source review](../SOURCE-REVIEW.md) and [excluded files](../EXCLUDED-FILES.txt): known omissions.

Do not apply every historical patch in order. A clean functional reorganization should be done on a separate branch only after comparing the exact installed source and validating relative paths, assets and builds. No duplicate source tree is created merely for presentation.
