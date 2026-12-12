# Inspect and understand a QNX Hypervisor cockpit

**Level:** Intermediate · **Duration:** 30–40 min (estimate)

**Scope and validation:** Read-only inspection exercise for an existing configured Hypervisor system. Clean-board provisioning and exact final VM configuration are not included.

[Project source](../docs/architecture.md) · [All codelabs](README.md)

## 1. What you will learn

CHEYON consolidates separate instrument and infotainment workloads on Raspberry Pi 5. QNX 8.0 is the host; QNX Hypervisor manages a QNX guest for GALAXY and a Debian guest for HORIZON/CHEYON. This exercise lets you inspect the actual operating environments without replacing them.

```text
Raspberry Pi 5
└─ QNX 8.0 host: physical interfaces, BLE, vehicle services
   ├─ qvm → QNX guest: GALAXY + vehicle fanout
   └─ qvm → Debian guest: HORIZON + voice services
          ↕ virtual networking with QNX host
```

Separate operating environments do not by themselves prove a hard real-time timing bound or certified freedom from interference.

## 2. Prerequisites and safety

- Configured QNX 8.0 Raspberry Pi 5 host and licensed QNX Hypervisor components.
- One running QNX guest and one running Debian ARM64 guest.
- Authorized host and guest console or SSH access; isolated network.
- Disconnect motor power and keep the current startup configuration unchanged.

No boot images or qvm configuration files are redistributed here. The exact final VM definitions and provisioning procedure are missing from the source collection. This is an inspection and communication exercise, not a from-scratch installation guide.

## 3. Identify the host and guest instances

In the physical QNX host shell, run:

```sh
uname -a
pidin ar | grep '[q]vm'
mount
ifconfig -a
```

Record OS release, architecture, running qvm processes and the relevant virtual network interfaces. A configured CHEYON host uses persistent storage for service and VM files. The process list indicates that qvm instances are running; it does not prove both guest applications are ready. Do not start or stop any qvm process.

## 4. Inspect GALAXY in the QNX guest

Open the QNX guest's own terminal using the existing authorized connection. Run:

```sh
uname -a
pidin ar | grep -E '[g]alaxy|[v]ehicle_fanout'
ifconfig -a
mount
```

Compare the guest's OS and process list with the host. GALAXY and vehicle fanout should appear on an existing CHEYON installation. A general-purpose QNX guest will not include these apps. The source has a dedicated frame/ACK worker and latest-frame policy; this is why a slow receiver should not directly block the renderer. Actual performance requires measurement.

Read the code in source/v65.2-stability/galaxy/ and fanout/. Do not change their startup scripts.

## 5. Inspect CHEYON in the Debian guest

Open the Debian guest's terminal. Run:

```sh
uname -a
cat /etc/os-release
ip -br addr
systemctl status horizon.service --no-pager
systemctl show horizon.service -p User -p WorkingDirectory -p ExecStart
```

Linux and AArch64 identify the guest environment; systemd reports the HORIZON service configuration if installed. Compare this with source/v65-infotainment/Makefile, which uses EGL, GLESv2, libcurl, libjpeg and pthreads. These are Linux application dependencies rather than QNX host drivers. Do not restart the service for this lab. Avoid sharing environment variables or sensitive system details.

## 6. Understand device ownership and data exchange

The QNX host handles board-facing services; the guest software consumes data through explicit interfaces. The exact host/guest network topology and device assignments depend on the installed qvm definitions. Use the architecture document to map host sensors, BLE, frame transport, the QNX guest fanout and Debian service. Do not assume a peripheral is passed through merely because a guest uses its data.

- Host: native sensor/motor, BLE and physical presentation services.
- QNX guest: GALAXY rendering and telemetry forwarding.
- Debian guest: HORIZON UI and associated voice/media services.
- HARALD: external Android client, not a guest VM.

## 7. Verify the virtual network

On each operating environment, record the appropriate interface address from ifconfig -a or ip -br addr. In the QNX host shell, substitute the actual reachable guest IPv4 and test on an authorized lab network:

```sh
ping -c 3 GUEST_IPV4
```

ICMP replies confirm that path at the time of the test; a blocked ping does not prove a guest is down. Continue to the companion UDP codelab for application-level evidence. Do not change routes or firewall settings on the running prototype.

## 8. Study native vs. guest compilation

On the development host, inspect source/v65.2-stability/build_qnx.sh. It cross-compiles the motor controller, GALAXY and fanout using gcc_ntoaarch64le and links QNX networking libraries. Build only if desired, in a separate local clone. On Debian, the infotainment Makefile uses the native GCC toolchain. The binaries must be built for their respective operating systems.

```sh
cd source/v65.2-stability
# After sourcing the installed QNX SDP environment:
bash build_qnx.sh
```

The supplied script builds artifacts only, not deployment. Do not execute the motor binary or replace any running program. The final build still requires checking assets, toolchain and source versions. This step is optional for the read-only lab.

## 9. Trace startup without changing it

The working project uses persistent QNX host startup coordination, guest supervisors and Debian systemd. Inspect the actual service process list and selected logs through your authorized console. In Debian, use journalctl to see recent HORIZON logs.

```sh
journalctl -u horizon.service -n 25 --no-pager
```

In QNX, the deployed host's /var/data/hypervisor directory and the QNX guest's /var/persist/config directory may contain startup information. Read only the files authorized for your use, and do not publish credentials or private configuration. The repository includes older supporting scripts; these are not a substitute for final installed configuration.

## 10. Record results and finish

- Host QNX version, architecture and qvm process listing.
- QNX guest version, GALAXY and fanout process presence.
- Debian release, HORIZON service status and guest interface information.
- Observed virtual network connectivity and optional matching UDP receive output.
- An architecture diagram annotated with actual observed roles, not invented CPU or memory allocation.

Completion criteria: identify three separate execution environments and explain which components run where. If you complete the UDP exercise, include its actual receive result. Clean-board creation, CPU/memory partitioning and measured timing are out of scope until the final configuration is supplied.
