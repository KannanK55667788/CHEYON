# CHEYON Developer Codelabs

[Open interactive codelab website](https://kannank55667788.github.io/CHEYON/) (requires GitHub Pages deployment)

Learn QNX 8.0 from the CHEYON software-defined cockpit. Each exercise includes prerequisites, source code references, commands, expected output, completion criteria and limitations.

| Tutorial | Level | Steps | Scope |
|---|---|---:|---|
| [01 — Build and explore native Bluetooth LE on QNX 8.0](qnx-ble-gatt.md) | Advanced | 11 | Requires an already initialized Raspberry Pi 5 Bluetooth controller. The team reported V65.3 advertising and a phone connection; this tutorial has not been independently reproduced. |
| [02 — Send automotive telemetry from QNX to Debian](qnx-udp-telemetry.md) | Intermediate | 11 | Independent educational example; Linux loopback was checked previously. QNX cross-compilation and real guest delivery still require target evidence. |
| [03 — Inspect and understand a QNX Hypervisor cockpit](qnx-hypervisor.md) | Intermediate | 10 | Read-only inspection exercise for an existing configured Hypervisor system. Clean-board provisioning and exact final VM configuration are not included. |

Suggested learning order: Hypervisor inspection → UDP telemetry → native BLE. These exercises are independent educational material, not official QNX training. Use a controlled bench, isolate motor power and preserve the live services. All actual target evidence must be captured before claiming a reproduced result.

[Architecture](../docs/architecture.md) · [Build guide](../docs/build-and-validation.md) · [Validation](../docs/validation.md)
