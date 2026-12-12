#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
P=app/src/main/java/com/visteon/connect
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
kotlinc "$P/VoiceWire.kt" "$P/CockpitSound.kt" "$P/VoiceBridgeSettings.kt" tools/v60-regression/Context.kt tools/v60-regression/Regression.kt -include-runtime -d "$TMP/check.jar"
java -jar "$TMP/check.jar"
