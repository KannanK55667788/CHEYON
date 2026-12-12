# CHEYON — Intelligent Software-Defined Cockpit

**One platform. Multiple operating systems. One intelligent driving experience.**

CHEYON is an automotive bench prototype built on Raspberry Pi 5, QNX 8.0 and QNX Hypervisor. The QNX host manages vehicle-facing services; a QNX guest runs GALAXY digital instrumentation, and a Debian guest runs CHEYON infotainment. HARALD is the Android companion.

## Architecture

```mermaid
flowchart TD
    P[HARALD Android] <-->|BLE HCI / ATT / GATT| H[QNX 8.0 host]
    S[Vehicle sensors and bench motor] <--> H
    H <-->|Virtual networking / telemetry| G[GALAXY - QNX guest]
    H <-->|Virtual networking / telemetry| D[CHEYON - Debian guest]
    V[QNX Hypervisor on Raspberry Pi 5] --- H
    V --- G
    V --- D
    G --> A[Instrument display]
    D --> B[Infotainment display]
```

## Features

- Sensor-driven vehicle instrumentation and gear-dependent bench motor control.
- Separate QNX and Debian graphical environments.
- Custom BLE HCI and GATT integration on QNX.
- Smartphone navigation, media, documents and voice integration.
- Reverse camera and IR horn-alert proof of concept.
- Persistent startup and service supervision.

## Developer resources

- [Build and validation status](docs/build-and-validation.md)
- [BLE HCI/GATT codelab](codelabs/qnx-ble-gatt.md)

## Release status

Source consolidation is in progress. Supplied archives include full component snapshots and incremental updates. The repository is not yet a complete independently reproducible release. Hardware implementation is reported complete by the team; independent build validation of this source collection is pending.

Bench prototype only; not certified for road use. Disconnect motor power before development or diagnostics. QNX SDK, BSP, Hypervisor, firmware and third-party assets must be obtained under their applicable licenses. Publication of project code and assets requires ownership and redistribution review.

Prepared for QNX Global Hackathon 2026.
