#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
root=app/src/main/java/com/visteon/connect
out=$(mktemp -d)
trap 'rm -rf "$out"' EXIT
kotlinc "$root/data/telemetry/VehicleTelemetryModel.kt" "$root/data/navigation/WheelProgress.kt" "$root/core/protocol/NavigationProtocol.kt" tools/BenchLogicChecks.kt -include-runtime -d "$out/checks.jar"
java -jar "$out/checks.jar"
