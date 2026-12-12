# CHEYON system architecture

## Execution environments

CHEYON demonstrates a heterogeneous embedded cockpit on Raspberry Pi 5. QNX 8.0 provides the host environment; QNX Hypervisor runs the QNX and Debian guests. The host handles board-facing functions, the QNX guest executes GALAXY, and the Debian guest executes CHEYON infotainment. HARALD communicates with the host over BLE and uses supported network services for higher-bandwidth functions.

```mermaid
flowchart LR
    Phone[HARALD Android] <-->|BLE ATT/GATT| BLE[Native QNX BLE service]
    subgraph Pi[Raspberry Pi 5]
      subgraph Host[QNX 8.0 host]
        BLE
        Motor[Sensor and motor services]
        Relay[Vehicle communication]
        Camera[Camera and host presentation]
        Horn[IR alert service]
        Motor --> Relay
      end
      subgraph Guests[QNX Hypervisor managed guests]
        subgraph Q[QNX guest]
          Fanout[Vehicle fanout]
          Galaxy[GALAXY cluster]
          Fanout --> Galaxy
        end
        subgraph D[Debian guest]
          H[HORIZON infotainment]
          Voice[Voice services]
          Voice <--> H
        end
      end
      Relay --> Fanout
      Fanout --> Relay
      Relay --> H
      BLE <--> Relay
      Horn --> Galaxy
      Galaxy -->|Frame stream| Camera
      H -->|Frame stream| Camera
      Camera -->|Rear-view data| H
    end
    Sensors[ADC and Hall sensor] --> Motor
    Motor --> Actuator[Bench motor driver]
    Camera --> Displays[Two physical displays]
```

This is a logical data-flow diagram, not a complete virtual network topology or verified wiring diagram. Physical device ownership, port mappings, guest configuration and startup paths must be confirmed against the final deployment.

## Vehicle data and control

The native controller reads the accelerator and gear inputs and measures wheel/motor pulses. The supplied V65.2 motor implementation separates reporting and logging workers from the PWM loop using latest-only mailboxes. The state machine inhibits motion for Park/Neutral, held gear button, stale ADC, failed timing check or incomplete pedal release/wheel-quiet conditions. This is a bench interlock, not a production safety mechanism.

The V65.2 GALAXY snapshot includes a separate TCP frame/ACK worker and a bounded logging queue. The fanout implementation separates local delivery from other destinations, with error counters. Keeping rendering and network waits separate reduces unnecessary coupling; no target latency bound is established.

## Connectivity

The V65.3 BLE C implementation uses UART HCI transport, custom ATT/GATT services and an approval mechanism. The supplied release note describes automatic RTS/CTS configuration with register readback. It does not prove sustained link reliability. Navigation, telemetry and companion data are exchanged using application-specific messages. Voice and document features may also depend on additional network services. Consult the [BLE source](../source/v65.3-ble/) and [HARALD source](../source/harald-v70/).

## Infotainment

The Debian V65 source builds HORIZON and an audio helper. It includes EGL/GLES rendering, JPEG/frame streaming, map and navigation modules, camera, sound settings and voice bridge headers. HARALD V70 is a separate Android snapshot with media routing and audio recovery changes. The V65 AI reply module is an overlay, not the complete speech pipeline.

## Startup and resilience

The deployed project uses persistent storage, host startup coordination, guest application supervision and Debian systemd. The source collection contains supporting scripts, but not all final installed units, virtual machine definitions or host startup scripts. Therefore this document describes the architecture rather than promising a one-command reproduction.

## Safety boundary

This is a stationary educational bench prototype. Software PWM can remain high if the host is descheduled. Independent physical power isolation and appropriate electrical protection are essential; do not operate or deploy with motor power connected during diagnostics. No functional safety certification, freedom-from-interference guarantee or worst-case timing claim is made.
