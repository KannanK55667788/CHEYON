# Build and explore native Bluetooth LE on QNX 8.0

**Level:** Advanced · **Duration:** 45–60 min (estimate)

**Scope and validation:** Requires an already initialized Raspberry Pi 5 Bluetooth controller. The team reported V65.3 advertising and a phone connection; this tutorial has not been independently reproduced.

[Project source](../source/v65.3-ble/bt_gatt_server_v65_3.c) · [All codelabs](README.md)

## 1. What you will build

CHEYON uses the Raspberry Pi 5 onboard Bluetooth controller directly from QNX. HARALD acts as the BLE client and the host application acts as the GATT server. You will cross-compile the actual V65.3 server, trace its protocol logic, and inspect services on a configured running target. You will not replace the running server or send control commands.

- Distinguish UART, HCI, L2CAP, ATT and GATT.
- Locate the implementation of advertising and service discovery in C.
- Verify the name and characteristic properties from a phone.
- Trace how navigation data reaches the two guests.

```text
HARALD / BLE scanner (central, GATT client)
       ⇅ Bluetooth LE radio
Onboard controller (link layer)
       ⇅ UART / HCI H4
QNX C server (ACL / L2CAP / ATT / GATT)
       ⇅ validated application messages / UDP
GALAXY (QNX guest) + CHEYON (Debian guest)
```

## 2. Prepare the development and target environments

- Ubuntu or another supported QNX SDP development host, QNX SDP 8.0 and ARM64 toolchain.
- Raspberry Pi 5 booted into QNX 8.0 with the appropriate BSP, firmware loader and controller UART ownership already configured.
- Android phone with HARALD or a generic BLE scanner, for example nRF Connect.
- Use an isolated bench; physically disconnect motor power. Do not access the UART from two processes, issue controller resets or bypass connection approval.

The repository does not yet contain the full board boot configuration or licensed controller firmware. Obtain these through the appropriate distribution channels. This lab starts after firmware initialization; do not assume a generic QNX installation is ready.

## 3. Get the source and verify your toolchain

```sh
git clone https://github.com/KannanK55667788/CHEYON.git CHEYON
cd CHEYON
# Substitute the actual location of your installed SDP script
source /path/to/qnxsdp-env.sh
command -v qcc
qcc -V
cd source/v65.3-ble
ls -l
```

On the CHEYON development machine the SDP script was under ~/qnx800_hypervisor. The portable instructions use a placeholder because installation paths differ. Inspect bt_gatt_server_v65_3.c, companion_wire.h, vehicle_ble_live.h and voice_wifi.h. The server is a board-specific native application, not an Android Bluetooth stack.

## 4. Understand the UART transport

Read uart_init(), uart_rx_pump(), uart_send_byte() and read_byte(). The implementation maps the board-specific UART registers with QNX physical MMIO, configures 115200 baud and pumps incoming bytes into a 16,384-byte ring. The V65.3 release adds hardware RTS/CTS configuration and checks the modem-control register. This reduces the risk of receive overflow; register readback alone cannot prove that the peer honors flow control.

```sh
grep -nE 'uart_init|uart_rx_pump|uart_send_byte|RX_RING_SIZE|BAUD_RATE|UART_AUTO_FLOW' bt_gatt_server_v65_3.c
```

Expected source marker: V65.3 UART_AUTO_FLOW=ON MCR=0x22 FCR_CONFIG=0x47. This is a runtime message format from the source, not a new measured result. Do not change register values or run a second hardware owner for this exercise.

## 5. Follow HCI initialization and advertising

HCI is the host-controller interface. In main(), the server initializes the UART, verifies CTS and sends HCI Reset, event masks, ACL buffer initialization, a random-address command and LE advertising configuration. Advertising is connectable and its configured interval is 100 ms. The local name is VISTEON-QNX.

```sh
grep -nE 'HCI Reset|Set HCI event mask|Set LE event mask|Advertising parameters|Advertising data|Enable advertising|BLE ADVERTISING' bt_gatt_server_v65_3.c
```

The send_command() and hci_cmd() functions transmit commands and process controller responses. A successful advertising command is not evidence that a smartphone has connected. The firmware download is an earlier external initialization stage and is not performed by this main() function.

## 6. Understand the ATT and GATT database

GATT organizes services and characteristics. ATT carries attribute requests and responses. The db[] array uses its index as an ATT attribute handle; service declarations use type 0x2800 and characteristic declarations use 0x2803. The code sets ATT_MTU to 23 bytes. att_process() handles requests such as MTU exchange and Read By Group Type, the operation used for primary service discovery.

```sh
grep -nE 'ATT_MTU|attribute_t db|att_process|Read By Group Type|nav_full_uuid|phone_uuid|voice_uuid' bt_gatt_server_v65_3.c
```

- The full navigation characteristic carries a 20-byte value and is writable subject to application checks.
- The phone telemetry characteristic is a 20-byte read value.
- Media command, document status, query and voice endpoint characteristics expose other application functions.
- The default ATT MTU of 23 leaves 20 bytes for the value in a typical write request. Do not infer that every operation has identical overhead.

Locate these entries rather than guessing handles on another release. UUIDs and access properties are part of the application protocol, not a generic automotive standard.

## 7. Cross-compile the actual server

```sh
qcc -Vgcc_ntoaarch64le -O2 -Wall \
  bt_gatt_server_v65_3.c -o /tmp/cheyon_ble_codelab -lsocket
file /tmp/cheyon_ble_codelab
```

Expected: an ELF AArch64 executable. A successful cross-build proves toolchain and source compatibility, not correct MMIO or radio behavior. Keep this binary on the development machine for this lab. Do not overwrite the installed bt_gatt_server_v51 executable or invoke --stop. A new hardware deployment must be performed only after the firmware, supervisor, device ownership and approval configuration are independently documented.

## 8. Inspect a configured QNX host

Connect to the host with your existing authorized SSH or serial console, not to the QNX guest. Run the following commands in the target shell.

```sh
uname -a
pidin ar | grep -E '[b]t_gatt|[b]le_supervisor'
ls -l /var/data/bluetooth
```

The CHEYON deployment uses the legacy executable filename bt_gatt_server_v51 even when it contains V65.3. Inspect the existing supervisor log locally; the actual log path depends on the installation. The following are expected source-generated indicators:

```text
V65.3 UART_AUTO_FLOW=ON MCR=0x22 FCR_CONFIG=0x47
BLE ADVERTISING: ACTIVE
Device name : VISTEON-QNX
Interval    : 100 ms
Mode        : Connectable
PHONE CONNECTED: [connection handle]
```

Keep identities, credentials and device addresses out of shared screenshots. If the target is already connected to a phone, disconnect normally through the app before using another scanner.

## 9. Discover services from Android

- Turn on Bluetooth and grant the scanner its requested Bluetooth permissions.
- Scan for VISTEON-QNX, select the correct bench device and connect.
- Open the discovered Generic Access and custom service entries. Record UUIDs and read/write properties.
- Only inspect approved read-only values. Keep the normal approval flow enabled; do not write arbitrary bytes or attempt to bypass the application gate.
- Disconnect normally and confirm that the original HARALD application can reconnect when needed.

Success means the phone reports a connection and displays the GATT service list. Record the scanner screenshot and corresponding host log. A visible advertisement alone is not a successful service discovery.

## 10. Trace navigation from phone to both guests

Open accept_nav() and publish_to_guests(). The navigation record is exactly 20 bytes in this source: bytes 0–3 contain version/state/maneuver/reserved; bytes 4–7 are sequence; 8–11 turn distance in metres; 12–15 trip distance in metres; 16–19 ETA in seconds. Multi-byte fields are decoded little-endian. The receiver validates ranges and rejects repeated or old sequences before forwarding the accepted record to both guests over UDP 5106.

```sh
grep -nE 'accept_nav|publish_to_guests|NAV_PORT|NAV V50|gate_open' bt_gatt_server_v65_3.c
```

In HARALD, review NavigationProtocol.kt and NavigationTransmitter.kt under app/src/main/java/com/visteon/connect/. In the guest source, review navigation_live.h. With the normal approved application, observe a navigation cue and its matching display while stationary. Do not synthesize or inject motion commands. This is the connection between the tutorial's protocol study and the actual project.

## 11. Troubleshoot and record evidence

- No qcc: source the correct SDP environment and verify the installed AArch64 variant.
- No advertisement: inspect the existing firmware-loader and supervisor logs, exclusive UART ownership and CTS; do not reset a live service.
- Connected but no services: check the scanner's discovery and whether the correct device was selected.
- Navigation missing: check normal approval, sequence freshness and the guest receiver logs; do not bypass the gate.
- Record toolchain output, host release, advertising logs, service discovery and any observed navigation display. Keep expected output separate from actual observations.

Completion criteria: cross-build the server, identify its protocol layers, discover its custom service on a configured target and explain how accepted navigation messages are forwarded. Sustained link reliability, clean-board provisioning and final cold-boot reproduction remain separate tests.
