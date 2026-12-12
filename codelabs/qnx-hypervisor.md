# Inspect a Heterogeneous QNX Hypervisor System on Raspberry Pi 5

**Level:** Intermediate · **Status:** inspection tutorial; independent reproduction pending.

## 1. Introduction and goals

Learn to identify the QNX host and its QNX and Debian guests, inspect their operating environments and verify the virtual networking used by CHEYON. This lab starts from an existing configured QNX Hypervisor system. It is not a guide to provisioning a new VM image.

## 2. Prerequisites

A Raspberry Pi 5 with QNX 8.0 and licensed QNX Hypervisor components, one running QNX guest and one running Debian guest, and authorized terminal access to each environment. Use an isolated lab network. Disconnect motor power. No VM configuration, startup service or hardware register changes are required.

## 3. Identify the QNX host

In the physical target's QNX host shell, inspect its operating system and running processes. Record the release and architecture. The process list should include the running qvm instances if both guests are started. A process listing alone does not prove guest readiness or resource isolation.

```sh
uname -a
pidin ar | grep '[q]vm'
```

## 4. Inspect the QNX guest

Open the QNX guest's own shell using the authorized console or existing SSH connection. Compare the kernel version and process list with the host. The GALAXY application should appear if the CHEYON guest services are running. A generic QNX guest will not have GALAXY installed.

```sh
uname -a
pidin ar
ifconfig -a
```

## 5. Inspect the Debian guest

Open the Debian guest's own shell. Confirm Linux and ARM64, note its virtual network addresses, and inspect HORIZON's service status on an existing CHEYON installation. The service is specific to CHEYON and is not required on a generic Debian guest.

```sh
uname -a
cat /etc/os-release
ip -br addr
systemctl status horizon.service --no-pager
```

## 6. Verify virtual networking

From the QNX host, compare interface addresses with the guest addresses you recorded. On an authorized lab network, replace GUEST_IPV4 with the actual Debian guest IPv4 address and check connectivity. ICMP may be blocked; failure alone does not establish that the guest is down. Use the companion UDP telemetry codelab to verify application-level delivery.

```sh
ifconfig -a
ping -c 3 GUEST_IPV4
```

## 7. Record and interpret the results

Create a three-row record for host, QNX guest and Debian guest with OS release, architecture, interface and application role. Compare the observations with the CHEYON architecture diagram. The separate process lists and guest OS identities demonstrate distinct execution environments, not certified interference freedom or latency guarantees. If an expected process is absent, inspect the existing supervisor or logs without restarting the live cockpit.

## 8. Conclusion and next exercise

You have inspected an existing heterogeneous QNX Hypervisor system without modifying it. Continue with the UDP codelab to send a small simulated telemetry message between environments. Clean-board provisioning, exact qvm configurations and resource allocation are outside this lab and remain to be documented. Target results must be recorded by the learner; example expectations are not measured evidence.

[Next: UDP telemetry](qnx-udp-telemetry.md) · [Architecture](../docs/architecture.md)
