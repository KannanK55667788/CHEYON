# Send automotive telemetry from QNX to Debian

**Level:** Intermediate · **Duration:** 30–45 min (estimate)

**Scope and validation:** Independent educational example; Linux loopback was checked previously. QNX cross-compilation and real guest delivery still require target evidence.

[Project source](../examples/udp-telemetry/telemetry.c) · [All codelabs](README.md)

## 1. What you will build

Vehicle data must reach both the cluster and infotainment without blocking the control loop. In CHEYON, native vehicle-facing services and the guest fanout exchange versioned binary messages over UDP. This lab teaches the socket pattern using a much smaller, independent C program. It sends simulated data only and has no hardware access.

```text
QNX sender → UDP socket :55123 → virtual network → Debian receiver
Message: seq=1 rpm=1200 gear=D speed_kmh=17
```

- Cross-compile for QNX ARM64.
- Use socket(), bind(), sendto(), recvfrom() and close().
- Test loopback and real inter-OS delivery.
- Compare the educational message to CHEYON's actual binary telemetry.

## 2. Prepare a safe lab

- QNX SDP 8.0 development host, configured ARM64 QNX 8.0 target and authorized SSH or console.
- A configured Debian guest with GCC and a reachable lab interface. The Hypervisor inspection lab explains how to locate it.
- Choose unused UDP port 55123. Never bind the deployed vehicle service ports or change firewall rules merely to force this exercise.
- Physically isolate the bench motor and do not restart any cockpit service.

The sender can also be built on Linux for learning. QNX and Debian require separate executable builds even when both are ARM64.

## 3. Get the C source

```sh
git clone https://github.com/KannanK55667788/CHEYON.git CHEYON
cd CHEYON/examples/udp-telemetry
ls -l telemetry.c
sed -n '1,160p' telemetry.c
```

The complete source is in examples/udp-telemetry/telemetry.c. The program has two modes: recv and send IPv4. The receiver binds INADDR_ANY on the sample port and exits after one datagram. The sender uses inet_pton() to reject invalid IPv4 addresses.

## 4. Study the socket implementation

```c
socket(AF_INET, SOCK_DGRAM, 0);
/* Receiver: bind() then recvfrom(). */
/* Sender: sendto() using a destination IPv4 and port. */
```

- AF_INET selects IPv4; SOCK_DGRAM selects datagram semantics.
- htons(PORT) converts the port to network byte order.
- recvfrom() receives bytes; the program reserves space for a terminating NUL before printing.
- sendto() returning the full length only means the local stack accepted the datagram, not that the remote application received it.
- close() releases the socket.

The sample uses a fixed ASCII payload and an unused lab port. It is deliberately not compatible with the live automotive wire format.

## 5. Build and test on your Linux development host

```sh
gcc -Wall -Wextra -O2 telemetry.c -o /tmp/cheyon_telemetry_linux
```

Open terminal A and start the receiver.

```sh
/tmp/cheyon_telemetry_linux recv
```

In terminal B, send to the loopback address.

```sh
/tmp/cheyon_telemetry_linux send 127.0.0.1
```

Expected receiver output:

```text
Listening on UDP 55123
Received: seq=1 rpm=1200 gear=D speed_kmh=17
```

The receiver exits after one packet. Restart it before repeating. This test isolates source and socket logic from guest network issues.

## 6. Cross-compile for QNX

```sh
source /path/to/qnxsdp-env.sh
qcc -Vgcc_ntoaarch64le -Wall -Wextra -O2 \
  telemetry.c -o /tmp/cheyon_telemetry_qnx -lsocket
file /tmp/cheyon_telemetry_qnx
```

Substitute the installed SDP environment path. Expected output identifies AArch64 ELF. Do not run the Linux ELF file on QNX. The QNX networking library is linked using -lsocket.

## 7. Deploy only the sample and test QNX loopback

Set QNX_TARGET to the actual authorized SSH destination, for example your target username and IP. The following command assumes /dev/shmem is writable and executable on the configured target; otherwise use your usual approved scratch directory. Do not copy to the installed application directory.

```sh
QNX_TARGET="user@QNX_HOST_IPV4"
scp -O /tmp/cheyon_telemetry_qnx "$QNX_TARGET:/dev/shmem/cheyon_telemetry_qnx"
```

On the QNX target, open two terminals. Terminal A:

```sh
uname -a
chmod +x /dev/shmem/cheyon_telemetry_qnx
/dev/shmem/cheyon_telemetry_qnx recv
```

Terminal B on the same target:

```sh
/dev/shmem/cheyon_telemetry_qnx send 127.0.0.1
```

Expected output matches the Linux loopback test. If bind fails, stop only your own test receiver or rebuild both copies with a different unused port. Record the actual target output.

## 8. Build the receiver in Debian

Copy telemetry.c to a scratch directory in the guest using your existing authorized console or SSH workflow. The example assumes a lab account with a writable home directory. If the guest is not directly reachable from the laptop, use the already configured host jump route.

```sh
DEBIAN_TARGET="user@DEBIAN_GUEST_IPV4"
scp telemetry.c "$DEBIAN_TARGET:cheyon_telemetry.c"
```

Inside the Debian guest:

```sh
uname -a
ip -br addr
gcc -Wall -Wextra -O2 ~/cheyon_telemetry.c -o /tmp/cheyon_telemetry_linux
/tmp/cheyon_telemetry_linux recv
```

Note the guest IPv4 address on the network shared with QNX. Keep this terminal open; the receiver waits for one message.

## 9. Send from QNX to Debian

On the QNX host, substitute the actual Debian guest IPv4 address. Use an isolated network with permission to send the test packet.

```sh
/dev/shmem/cheyon_telemetry_qnx send GUEST_IPV4
```

Expected QNX sender and Debian receiver, respectively:

```text
Sent: seq=1 rpm=1200 gear=D speed_kmh=17
```

```text
Listening on UDP 55123
Received: seq=1 rpm=1200 gear=D speed_kmh=17
```

The receiver's printed payload is the evidence that the datagram crossed the virtual network. Repeat three times, restarting the receiver before each send. This demonstrates delivery in those trials, not a guaranteed delivery rate or real-time timing bound.

## 10. Compare with CHEYON's actual vehicle data

Open source/v65.2-stability/motor/vehicle_wire.h and fanout/vehicle_fanout_v56.c. The real analog record has nine 32-bit network-order words (36 bytes): magic VTA1, sequence, validity mask, signed current encoded as mA+10000, voltage in mV, ADC0, fuel, accelerator, and reserved. vt_encode() applies htonl(); vt_decode() reverses the byte order and rejects invalid masks/ranges/reserved values.

The fanout source validates the expected source address, packet size and decoder result before forwarding unchanged bytes. The analog/digital input ports are 8100/8102 and local consumers receive on 18100/18102; other copies go through host routes. These are source-defined paths, not ports to reuse for a lab. A separate fanout process keeps data forwarding independent of cluster frame ACK waits.

```sh
git grep -n 'vt_encode\|vt_decode\|VT_WORDS' -- source/v65.2-stability/motor
# Run from repository root
```

Unlike our ASCII example, real consumers must consider sequence, freshness, validation, and fault behavior. UDP itself is not a security or functional-safety mechanism.

## 11. Troubleshoot, clean up and verify

- Compile failure: inspect the target variant and -lsocket on QNX.
- No received packet: verify destination, interface, receiver start order and allowed lab traffic. Do not disable firewalls.
- Wrong executable format: rebuild separately for each OS.
- Stop a waiting test receiver with Ctrl+C. Delete only the scratch codelab executable and source if desired.
- Capture actual QNX version, compiler output, QNX loopback result and Debian receive result.

Completion criteria: native QNX cross-build, QNX loopback and a matching payload received on Debian. The repository has not yet recorded those target results. Linux loopback evidence is not a substitute for target validation.
