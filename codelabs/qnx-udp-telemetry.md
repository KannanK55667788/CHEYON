# Send Automotive Telemetry Between QNX 8.0 and a Linux Guest

## Overview

Inspired by CHEYON – Intelligent Software-Defined Cockpit, this hands-on tutorial teaches how to cross-compile a small native QNX application and transfer a sample vehicle telemetry message using UDP. It is an independent educational example, not the cockpit's deployed telemetry protocol. The values are simulated; no motor or sensor is controlled.

### What you will learn

- Build an AArch64 QNX executable using QNX SDP 8.0 and `qcc`.
- Use the POSIX socket API on QNX and Linux.
- Validate local communication before testing inter-VM networking.
- Identify basic connectivity problems.

## 1. Prerequisites

- A licensed QNX SDP 8.0 installation on a development host.
- Raspberry Pi 5 running QNX 8.0 (AArch64 little-endian), with SSH or a local terminal.
- For the inter-VM exercise, an already configured Debian ARM64 guest reachable from QNX, with GCC installed. Hypervisor provisioning is outside this lab.
- Access to the repository's `examples/udp-telemetry/telemetry.c` source.
- An isolated lab network and unused UDP port 55123. Do not change the live cockpit's service configuration. Prefer a separate test environment.

QNX background: https://www.qnx.com/developers/docs/8.0/

## 2. Cross-compile for QNX

On the development host, source your installed SDP environment script (replace the example path with your installation path):

```sh
source /path/to/qnxsdp-env.sh
cd examples/udp-telemetry
qcc -Vgcc_ntoaarch64le -Wall -Wextra -O2 telemetry.c -o telemetry_qnx -lsocket
```

Transfer `telemetry_qnx` to a writable executable directory on the QNX target using SSH/SCP or your usual deployment workflow. In the target shell, verify `uname -a`, change to that directory, and run `chmod +x telemetry_qnx` if required.

## 3. Test QNX loopback first

Open two QNX terminals in the deployment directory. In terminal 1:

```sh
./telemetry_qnx recv
```

Expected output: `Listening on UDP 55123`.

In terminal 2:

```sh
./telemetry_qnx send 127.0.0.1
```

The receiver should print `Received: seq=1 rpm=1200 gear=D speed_kmh=17` and exit. This validates a single datagram locally before involving another OS.

## 4. Build the receiver on Debian

Copy `telemetry.c` into a test directory on the Debian guest. In the Debian guest shell:

```sh
gcc -Wall -Wextra -O2 telemetry.c -o telemetry_linux
ip -br addr
```

Identify the guest's IPv4 address on the virtual network shared with QNX. Use the actual address, not an address copied blindly from another system.

Start the receiver:

```sh
./telemetry_linux recv
```

## 5. Transfer a message from QNX to Debian

From the QNX target shell, send the message to the Debian guest's IPv4 address. Replace `GUEST_IPV4` before running:

```sh
./telemetry_qnx send GUEST_IPV4
```

Expected sender output:

```text
Sent: seq=1 rpm=1200 gear=D speed_kmh=17
```

Expected Debian receiver output:

```text
Listening on UDP 55123
Received: seq=1 rpm=1200 gear=D speed_kmh=17
```

The receiver exits after one message. Restart it for each test. A successful `sendto()` only confirms local acceptance by the sender's networking stack; the receiver output is the evidence of delivery.

## 6. Understand the data flow

`QNX application -> UDP socket -> virtual network -> Debian socket -> receiver application`

The sample uses `socket()`, `bind()`, `sendto()` and `recvfrom()`. UDP does not guarantee delivery, ordering or timing. A real vehicle telemetry protocol should add sequence tracking, freshness validation, schema checking, bounded input handling and appropriate security. This lab does not demonstrate real-time guarantees or safety certification.

## 7. Troubleshooting

- Compiler not found: check the SDP environment and installed target toolchain.
- Bind fails: another process may already own the port. Stop only your test process, or change the port in both test builds.
- Loopback works but inter-VM delivery fails: confirm guest addressing, routing and allowed UDP traffic. Do not disable firewalls or modify working production services to force the test.
- Receiver is waiting: verify the destination address and that the receiver was started before the sender. Press Ctrl+C to exit the test receiver.

## 8. Record your result

For a published tutorial, include actual target `uname -a`, the cross-compile command, QNX sender output and guest receiver output. Remove credentials and sensitive details. Distinguish observed results from expected outputs.

## Conclusion

You have learned how a small QNX-native program can exchange vehicle-like telemetry with a Linux guest through standard networking interfaces. This pattern illustrates one part of CHEYON's heterogeneous cockpit architecture without depending on its full hardware and application stack.

**Validation note:** This draft example was checked using Linux loopback in the authoring environment. QNX cross-compilation and actual inter-VM delivery still require verification by the project team before publication.
