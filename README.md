<div align="center">

# CHEYON
### Intelligent Software-Defined Cockpit

**One Platform. Multiple Operating Systems. One Intelligent Driving Experience.**

QNX Global Hackathon 2026 · Automotive & Mobility

`QNX 8.0` · `QNX Hypervisor` · `Raspberry Pi 5` · `ARM64` · `Debian` · `Android`

[Architecture](docs/architecture.md) · [Source map](docs/repository-map.md) · [Build guide](docs/build-and-validation.md) · [Validation](docs/validation.md) · [Codelabs](#developer-codelabs)

</div>

---

## Overview

CHEYON is an intelligent automotive cockpit prototype that consolidates vehicle-facing computation, digital instrumentation, infotainment and smartphone connectivity on a single Raspberry Pi 5. QNX 8.0 and QNX Hypervisor form the foundation of the platform, with a dedicated QNX guest for the GALAXY instrument cluster and a separate Debian guest for CHEYON infotainment. HARALD, an Android companion application, connects to the cockpit through a custom native Bluetooth Low Energy implementation.

Unlike a dashboard-only simulation, CHEYON integrates physical sensors, accelerator input, gear selection, a bench motor, battery measurements, dual displays and a reverse camera. The project explores how different automotive workloads can coexist on a shared embedded computing platform while retaining distinct execution environments.

> **Project status:** The team reports a working integrated hardware prototype. This repository preserves selected source snapshots and historical references; a clean build of the exact final deployed system has not yet been independently reproduced. See [release status](#release-and-validation-status) before attempting deployment.

## Contents

- [Motivation and problem statement](#motivation-and-problem-statement)
- [Key engineering contributions](#key-engineering-contributions)
- [System architecture](#system-architecture)
- [Project ecosystem](#project-ecosystem)
- [Vehicle control and instrumentation](#vehicle-control-and-instrumentation)
- [Native Bluetooth and connected services](#native-bluetooth-and-connected-services)
- [Intelligent infotainment and accessibility](#intelligent-infotainment-and-accessibility)
- [Startup and reliability engineering](#startup-and-reliability-engineering)
- [Hardware and technology stack](#hardware-and-technology-stack)
- [Repository structure](#repository-structure)
- [Build and deployment](#build-and-deployment)
- [Release and validation status](#release-and-validation-status)
- [Engineering challenges](#engineering-challenges)
- [Developer codelabs](#developer-codelabs)
- [Future roadmap](#future-roadmap)
- [License and acknowledgements](#license-and-acknowledgements)

## Motivation and problem statement

Modern automotive cockpits combine instrument displays, multimedia, vehicle electronics and connected applications. Distributing these functions across dedicated controllers can increase integration complexity, while combining them into one undifferentiated software environment can make resource contention and fault handling more difficult.

Our engineering question was:

**Can time-sensitive vehicle-facing applications and feature-rich infotainment coexist on a single embedded platform, using QNX virtualization and explicit communication interfaces?**

CHEYON explores this question using a physical educational prototype rather than a purely simulated vehicle.

## Key engineering contributions

| Contribution | Engineering approach |
|---|---|
| Heterogeneous consolidation | QNX host, QNX guest and Debian guest on one Raspberry Pi 5 |
| Native wireless integration | UART-based HCI, controller initialization and custom ATT/GATT server in C |
| Physical vehicle interface | ADC input, Hall sensing, gear state machine and PWM motor control |
| Explicit data distribution | UDP telemetry, independent fanout and freshness-aware displays |
| Independent rendering | Separate cluster and infotainment rendering, frame transport and input forwarding |
| Accessible driver alerts | IR-triggered visual horn indication and buzzer proof of concept |
| Embedded system integration | Persistent storage, coordinated startup, service supervision and diagnostic logging |

## System architecture

```mermaid
flowchart TD
    Phone["HARALD · Android companion"]
    subgraph Pi["Raspberry Pi 5"]
      subgraph Host["QNX 8.0 host"]
        BLE["Native BLE HCI / ATT / GATT"]
        Control["Sensor acquisition and motor control"]
        Relay["Vehicle relay and communication"]
        Display["Host display / camera services"]
        Alert["IR horn alert"]
        Control --> Relay
        BLE <--> Relay
      end
      subgraph VM["QNX Hypervisor managed guests"]
        subgraph Q["QNX guest"]
          Fanout["Vehicle telemetry fanout"]
          G["GALAXY instrument cluster"]
          Fanout --> G
        end
        subgraph L["Debian guest"]
          H["CHEYON infotainment / HORIZON"]
          AI["Voice and AI services"]
          H <--> AI
        end
      end
      Relay <--> Fanout
      Relay --> H
      Alert --> G
      G -->|"Frame transport"| Display
      H -->|"Frame transport"| Display
      Display -->|"Reverse camera data"| H
    end
    Phone <-->|BLE| BLE
    Sensors["Hall sensor / ADC / gear input"] --> Control
    Control --> Motor["Bench motor driver"]
    Display --> Screens["Two physical displays"]
```

The diagram represents logical responsibilities and data flow. It is not a complete wiring diagram or exact virtual network configuration.

### Why QNX?

QNX is central to the project rather than an incidental application host. The QNX environment supports native vehicle-facing C services, hardware access, Bluetooth controller integration and a dedicated guest for digital instrumentation. QNX Hypervisor enables the additional Debian environment, allowing us to use Linux application libraries for multimedia and intelligent infotainment.

Separate virtual machines establish distinct execution environments. This prototype does not establish certified freedom from interference, hard real-time guarantees or automotive functional safety compliance.

Read the [architecture document](docs/architecture.md) for subsystem responsibilities and data-flow details.

## Project ecosystem

| Subsystem | Environment | Responsibility |
|---|---|---|
| **GALAXY** | QNX guest | Digital vehicle instrumentation, navigation cues and warnings |
| **CHEYON Infotainment** | Debian guest | Touch interface, maps, media, reverse camera, voice and connected features |
| **HARALD** | Android | Smartphone connection, navigation and supported media/voice services |
| **HORIZON** | Infotainment software | Graphics rendering, streaming and input handling |
| **Native host services** | QNX 8.0 | Vehicle control, sensors, relay, Bluetooth and hardware-facing integration |

### GALAXY — digital instrument cluster

- Vehicle speed, RPM, gear position and vehicle status.
- Battery information and odometer presentation.
- Navigation guidance and horn alerts.
- Freshness-aware telemetry and explicit unavailable indications.
- A separate frame-transmission worker in the V65.2 source to avoid blocking rendering on network acknowledgements.

[Explore GALAXY source](source/v65.2-stability/galaxy/)

### CHEYON — intelligent infotainment

- Touchscreen interaction and a dedicated graphical experience.
- Mapping, navigation, multimedia, camera and document-related features.
- Reverse-camera display driven by the vehicle gear state.
- Voice and sound settings, smartphone integration and selectable features.
- Native Debian application using graphics, networking and image-processing libraries.

[Explore infotainment source](source/v65-infotainment/)

### HARALD — Android companion

- BLE discovery, connection and GATT operations.
- Navigation protocol encoding and vehicle telemetry handling.
- Media, document and voice communication modules.
- V70 audio routing and recovery changes.

[Explore Android source](source/harald-v70/) · [V70 release notes](source/harald-v70/README-V70.md)

## Vehicle control and instrumentation

The controller processes physical inputs and publishes vehicle measurements for the cockpit. Hall-effect pulses support RPM and speed calculation; the ADC captures accelerator position; gear logic selects Park, Reverse, Neutral or Drive.

```mermaid
flowchart LR
    I["Gear button / accelerator ADC / Hall pulses"] --> S["QNX acquisition and state machine"]
    S --> C["Direction interlocks and PWM"]
    C --> M["Bench motor"]
    S --> T["Latest-only telemetry mailbox"]
    T --> R["Vehicle relay"]
    R --> G["GALAXY"]
    R --> H["CHEYON"]
```

The supplied motor state machine checks gear state, button release, ADC freshness, timing validity, pedal release and wheel quietness before arming. The source caps requested forward duty at 50% and reverse duty at 25%; these are configured software limits, not measured speed limits. Closed-loop RPM regulation is not implemented in this controller snapshot.

Battery-monitoring development includes voltage/current acquisition and a separate SOC integration reference. The latter uses trapezoidal current integration:

```text
Remaining capacity (Ah) = previous capacity - average discharge current × elapsed seconds / 3600
```

Actual SOC accuracy depends on battery characterization, sensor calibration and the installed estimation algorithm.

[Motor control](source/v65.2-stability/motor/) · [SOC reference](reference/Visteon_Stage4_3_Battery_SOC/) · [Telemetry fanout](source/v65.2-stability/fanout/)

## Native Bluetooth and connected services

A major contribution is the native QNX C implementation that communicates directly with the Raspberry Pi Bluetooth controller, instead of requiring a separate Bluetooth microcontroller.

```mermaid
flowchart TD
    A["HARALD Android"]
    B["Custom GATT services and characteristics"]
    C["ATT request / response processing"]
    D["Bluetooth HCI commands and events"]
    E["UART controller transport"]
    F["Onboard Bluetooth controller"]
    A <--> B
    B <--> C
    C <--> D
    D <--> E
    E <--> F
```

The implementation includes firmware initialization, connectable advertising, connection handling, attribute access and application-level data exchange. The V65.3 source introduces automatic UART RTS/CTS configuration and register verification while preserving the connection-approval mechanism.

Application messages support the cockpit's companion functions, including navigation and telemetry. Some higher-bandwidth media, document and voice features also depend on network services; BLE alone is not presented as carrying every media stream.

[Native BLE source](source/v65.3-ble/) · [BLE release notes](source/v65.3-ble/README.md)

## Intelligent infotainment and accessibility

### Voice and AI

The Debian environment integrates voice-related services and local language-model processing. The available V65 AI module is an incremental response-processing patch; the complete installed speech-to-text, text-to-speech and audio pipeline is not fully captured in this repository.

[AI response module](source/v65-ai-reply/) · [Voice integration reference](reference/Visteon_V57_Voice_Auto_Integration/)

### Reverse camera

Gear state coordinates camera priority with the infotainment interface. This illustrates physical vehicle events triggering application behavior across operating environments.

### Accessible horn alert

An IR transmitter/receiver and buzzer provide a stationary demonstration of an alternative visual horn notification. The cluster can display an alert when the receiver detects a signal. This is a proof of concept for driver awareness, not actual acoustic horn detection or a validated vehicle-to-vehicle safety system.

[IR alert implementation reference](reference/Visteon_V56_Horn_Telemetry_Fix/host/)

## Startup and reliability engineering

The working prototype uses persistent storage and coordinated initialization of the QNX host services, virtual machines, guest applications and Debian systemd services. Development addressed several failure modes:

- Network or log output delaying the motor-control loop.
- Frame acknowledgements blocking cluster rendering.
- Stale telemetry being mistaken for valid data.
- BLE UART loss and reconnect handling.
- Touchscreen, camera and media-service startup dependencies.

The source snapshots include latest-only mailboxes, independent workers, bounded queues, freshness checks and diagnostic counters. These measures improve the design but do not establish measured worst-case timing or guaranteed fault isolation.

## Hardware and technology stack

### Bench hardware

| Component | Purpose |
|---|---|
| Raspberry Pi 5 | Embedded compute and virtualization platform |
| Two HDMI displays, including touchscreen | Separate cluster and infotainment interfaces |
| Hall-effect sensor | Rotation feedback |
| PCF8591 ADC and accelerator potentiometer | Analog pedal input |
| Gear-selection push button | Gear-state input |
| L293 motor driver and bench DC motor | Direction and speed demonstration |
| INA219 and voltage-sensing circuitry | Battery measurement development |
| USB camera | Reverse-view demonstration |
| IR transmitter, receiver and buzzer | Accessible alert demonstration |
| Android smartphone | HARALD companion and connectivity |

This is a component overview, not a pin-by-pin wiring guide. Verify the final board wiring, supply ratings and independent motor cutoff before energizing hardware.

### Software and interfaces

| Layer | Technologies |
|---|---|
| Operating systems | QNX 8.0, Debian Linux, Android |
| Virtualization | QNX Hypervisor |
| Languages | C, Kotlin, Python, shell |
| Development | QNX SDP 8.0, qcc, GCC, Android Studio, Gradle |
| Graphics and media | QNX graphics environment, EGL, OpenGL ES, JPEG, multimedia libraries |
| Hardware | GPIO, I2C, UART, ADC, PWM |
| Communication | BLE, HCI, ATT, GATT, UDP, TCP, virtual networking |
| Service integration | QNX startup scripts, systemd, supervisors |

## Repository structure

```text
CHEYON/
├── source/
│   ├── v65.2-stability/
│   │   ├── motor/           # QNX vehicle control
│   │   ├── galaxy/          # QNX guest cluster
│   │   ├── fanout/          # Telemetry forwarding
│   │   └── tests/
│   ├── v65.3-ble/           # Native Bluetooth server
│   ├── v65-infotainment/    # Debian infotainment
│   ├── v65-ai-reply/        # AI response overlay
│   └── harald-v70/          # Android Studio project
├── reference/               # Historical/supporting components
├── docs/                    # System-level documentation
├── codelabs/                # Practical tutorials
├── examples/                # Standalone educational programs
├── SOURCE-MANIFEST.tsv      # Source provenance and checksums
├── SOURCE-REVIEW.md         # Known gaps and review requirements
├── EXCLUDED-FILES.txt
├── LICENSE
└── README.md
```

For a functional index with direct links to each component, see the [repository map](docs/repository-map.md). The original source paths are intentionally preserved to avoid breaking relative includes and build scripts. Historical references are not a sequence of patches to deploy blindly.

## Build and deployment

### Prerequisites

- QNX SDP 8.0, Raspberry Pi 5 BSP and applicable QNX Hypervisor components.
- Configured QNX 8.0 target and QNX/Debian virtual machines.
- ARM64 Debian development libraries for EGL, GLESv2, libcurl and libjpeg.
- Android SDK 35, JDK 17 and Gradle for the V70 Android snapshot.
- Authorized firmware, fonts, multimedia assets and other dependencies obtained separately.

### Get the source

```bash
git clone https://github.com/KannanK55667788/CHEYON.git
cd CHEYON
```

### Build the native QNX BLE component

After loading the installed QNX SDP environment:

```bash
cd source/v65.3-ble
qcc -Vgcc_ntoaarch64le -O2 -Wall \
    bt_gatt_server_v65_3.c -o bt_gatt_server_v65_3 -lsocket
```

This is a component build command from the supplied release notes, not a complete deployment procedure. Do not replace a live BLE service or run two controller owners.

### Build other components

See the [build and validation guide](docs/build-and-validation.md) for the V65.2 native build commands, Debian Makefile and Android requirements. Exact installed startup configurations, media/voice dependencies and some assets still need to be consolidated to reproduce the complete system.

**Safety:** Disconnect motor power during development, deployment and diagnostics. Use an independent physical power cutoff. The prototype uses software PWM and is not suitable for road use.

## Release and validation status

| Area | Status |
|---|---|
| Integrated hardware demonstration | Working according to project team |
| Source repository | Selected versioned snapshots and supporting references |
| V65.2 component tests | Linux-side test results documented in source notes |
| V65.3 Bluetooth | Controller initialization and phone connection reported; sustained and final cold-boot validation evidence pending |
| Final reproducible build | Pending exact deployment configuration and dependency review |
| Performance measurements | Target latency, jitter and isolation benchmarks not established |
| Tutorials | Drafts available; target reproduction pending |

See [validation and evidence](docs/validation.md) and [source review](SOURCE-REVIEW.md). Actual target measurements are distinguished from host-side simulations and design targets.

## Engineering challenges

| Challenge | Design response |
|---|---|
| Heterogeneous guest integration | Explicit virtual networking and separate execution environments |
| Blocking network I/O | Independent reporting and rendering transport workers |
| BLE controller and UART instability | Controller initialization, flow-control checks and bounded diagnostics |
| Motion-state correctness | Gear, freshness, pedal and wheel-quiet interlocks |
| Stale sensor data | Freshness-aware display handling and unavailable indications |
| Startup reliability | Persistent configuration and supervised services |
| Resource contention | Separation of vehicle-facing and infotainment responsibilities |

These lessons shaped the architecture. The project does not claim all failure modes are eliminated.

## Developer codelabs

Browse the [CHEYON Developer Codelabs index](codelabs/README.md) for all three learning exercises.

| Tutorial | Learn | Status |
|---|---|---|
| [BLE HCI and GATT on QNX 8.0](codelabs/qnx-ble-gatt.md) | Native Bluetooth controller integration and smartphone service discovery | Draft |
| [Automotive telemetry between QNX and Linux](codelabs/qnx-udp-telemetry.md) | Cross-compilation and UDP communication across operating systems | Draft; independent sample source available |
| [Inspect a heterogeneous QNX Hypervisor system](codelabs/qnx-hypervisor.md) | Read-only host and guest inspection and virtual network verification | Draft; preconfigured guests required |

The [UDP example](examples/udp-telemetry/) is a standalone educational exercise using simulated data, not the deployed vehicle protocol.

## Future roadmap

- CAN/CAN FD and automotive Ethernet integration.
- Secure update and authentication architecture.
- Improved navigation synchronization and offline voice assistance.
- More complete battery characterization and diagnostics.
- Target latency, jitter, CPU/memory and workload-isolation measurements.
- Fault-injection tests, independent motor cutoff design and automotive safety evaluation.

## Demonstration and project team

Developed as a collaborative automotive cockpit prototype for the QNX Global Hackathon 2026. Approved hardware photographs, interface screenshots, demonstration video and contributor credits will be linked when available.

## License and acknowledgements

See [LICENSE](LICENSE) for the repository's MIT license file. It applies only to original material that the copyright holders are authorized to license; it does not grant rights to QNX proprietary software, controller firmware, third-party libraries, media or other restricted assets. Preserve upstream notices and obtain required dependencies separately. Ownership and redistribution review is pending before public release.

Acknowledgements: QNX development ecosystem, Raspberry Pi platform and the open-source communities whose libraries support this prototype.

---

<div align="center">

**CHEYON — Powered by QNX**

Engineering a connected cockpit, one subsystem at a time.

</div>
