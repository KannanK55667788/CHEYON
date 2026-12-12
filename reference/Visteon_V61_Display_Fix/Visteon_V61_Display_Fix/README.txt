Visteon V61 display-only patch for GALAXY V56 and CHEYON V59.
Run patch_display.py on a separate copy of each current source directory.
It checks all old expressions before making any changes. If a check fails, stop.
Changes: no HELD label on cached zero within the existing 3 s grace; full integer RPM in CHEYON.
Nonzero stale speed retains the existing HELD indication; after 3 s without valid RPM, display --.
Does not change Hall polling, raw RPM validity, telemetry wire, vehicle controller, gear safety, camera, fanout, BLE or voice services.
Unit test: cc -std=c11 -Wall -Wextra -I/path/to/patched/source test_display.c -o test_display && ./test_display
Local native GALAXY build and cache test passed. QNX and Debian graphics target builds and hardware checks still required.
