# V65.3 BLE-only candidate
Derived from the supplied V57 server with the V65.2 patch applied. Enables BCM7271 UART automatic RTS/CTS (MCR 0x22, FCR 0x47 with RX trigger 8 on 32-byte FIFO), verifies MCR bits on startup, limits diagnostic logging only, and reports cumulative receive-ring high water. Keeps 115200 baud, GATT handles, approval requirement, route and telemetry formats, voice discovery and document relay. No Android, motor, cluster or Debian changes. Genuine UART loss still exits to recover H4 framing; no silent error suppression or automatic authorization.

Build from Ubuntu after sourcing QNX SDP environment:
qcc -Vgcc_ntoaarch64le -O2 -Wall bt_gatt_server_v65_3.c -o bt_gatt_server_v65_3 -lsocket

Local host C syntax check passed with Linux substitutes for QNX-specific mmap flags. Not compiled with QNX SDP or tested on hardware here. Verify MCR readback and actual operation; the register setting alone does not prove the peer honors flow control. Use a separate V65.2 backup for rollback, keep existing startup scripts, and do not overwrite an active server. Target: no new UART errors, no unplanned reconnects, uninterrupted active navigation for 30 minutes. Approval is still required on a genuinely new connection.
