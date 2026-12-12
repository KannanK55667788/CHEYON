# Codelab: Explore BLE HCI and GATT on QNX 8.0

**Target:** Raspberry Pi 5 running QNX 8.0. **Level:** advanced. **Status:** source-grounded tutorial draft; independent reproduction pending.

## 1. Learning goals
Understand the distinction between the controller HCI transport, ATT attribute access and GATT service discovery. Build the CHEYON V65.3 native C server and inspect its advertised service using a smartphone.

## 2. Prerequisites
QNX SDP 8.0, Raspberry Pi 5 BSP, configured QNX target, SSH access and a BLE scanner such as nRF Connect. The board-specific controller firmware and UART initialization must already be working using legally obtained firmware. The server accesses physical MMIO, so it is not portable to arbitrary Raspberry Pi models or QEMU. Use an isolated bench, disconnect motor power and do not run two processes against the same UART.

## 3. Inspect the source
Open bt_gatt_server_v65_3.c and its accompanying headers from the V65.3 BLE source package. In main(), inspect HCI initialization, the connectable advertising parameters and the VISTEON-QNX advertising name. The UUID declarations define custom 128-bit services and characteristics. The UART initialization verifies automatic flow-control register settings; this does not by itself prove error-free transport.

## 4. Cross-compile
Source your installed QNX environment script. From the extracted BLE source directory:

```sh
qcc -Vgcc_ntoaarch64le -O2 -Wall bt_gatt_server_v65_3.c -o bt_gatt_server_v65_3 -lsocket
file bt_gatt_server_v65_3
```

The result should be an AArch64 executable. Keep the original installed server and do not overwrite it for this exercise.

## 5. Inspect a configured target
On an already configured CHEYON QNX host, use read-only commands:

```sh
uname -a
pidin ar
```

Verify that QNX 8.0 is running and that the configured BLE supervisor owns the controller. For a new installation, the board-specific firmware loader and startup configuration are required; those are not fully supplied by the BLE archive. Do not run a second server alongside the existing service.

## 6. Discover the GATT service
On the configured running prototype, open the BLE scanner, scan for VISTEON-QNX, connect and discover services. Keep the application's approval mechanism enabled. Inspect characteristic properties and service UUIDs; do not write arbitrary vehicle-control commands. The source includes navigation, telemetry, media, document and voice-discovery characteristics.

## 7. Verify
Expected runtime messages include V65.3 UART_AUTO_FLOW=ON, successful HCI initialization, the advertising banner and PHONE CONNECTED. Capture actual output from your target. If advertising is missing, verify firmware initialization, exclusive UART access, CTS and supervisor logs. Do not reset a live cockpit while the motor is powered.

## 8. Conclusion
HCI communicates with the controller, ATT exchanges attributes, and GATT organizes services and characteristics. This exercise illustrates the foundation of CHEYON's phone-to-QNX connectivity. A clean-board reproduction requires the final startup and firmware-loading documentation, which remains pending.
