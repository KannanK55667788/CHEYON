#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
command -v qcc >/dev/null || { echo 'Source your QNX SDP environment first'; exit 1; }
mkdir -p build
qcc -Vgcc_ntoaarch64le -O2 -std=gnu11 -Wall -Wextra -Wno-unused-function motor/visteon_vehicle_complete.c motor/pcf8591_adc.c -o build/visteon_vehicle_complete_v65_2 -lsocket -lm
qcc -Vgcc_ntoaarch64le -O2 -std=gnu11 -Wall galaxy/galaxy_guest.c -o build/galaxy_guest_nav_v65_2 -lsocket -lm
qcc -Vgcc_ntoaarch64le -O2 -std=gnu11 -Wall fanout/vehicle_fanout_v56.c -o build/vehicle_fanout_v65_2 -lsocket
file build/*
echo 'Build only: no devices, deployment or motor startup modified.'
