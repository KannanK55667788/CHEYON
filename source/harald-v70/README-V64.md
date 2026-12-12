# HARALD V64 — AI navigation update

Based on uploaded V63. Install matching Debian actions patch and build this Android project with the existing signing key (version code 17). No changes to QNX host, cluster firmware, BLE framing, voice framing, motor or camera.

- `Open the map` opens the infotainment navigation page and sends `V64MAP` to foreground HARALD while parked and approved.
- `Navigate to Gandhipuram` / `Take me to Gandhipuram` searches destination; confirm the search result while parked. For current GPS routing choose Phone GPS mode, with a fresh location fix.
- `From SREC to Gandhipuram` / `Navigate from ... to ...` uses `V64FROM source|destination` on existing kind-33 relay, maximum 90 ASCII bytes in total. Named source is supported in the existing Wheel bench simulation mode, not as real GPS position. Choose start and destination results on phone while parked. If GPS mode is active, manually select Wheel bench and repeat, or use a destination-only command. No automatic choice of ambiguous geocoding results. No multi-turn slot memory. Phone app needs to be open; the source and destination search requires internet. Infotainment receives simplified route via existing BLE path; actual sync depends on running QNX relay and display code.
- Max two normal guidance prompts per maneuver at 300 m and 50 m, actual distance. If first available inside 50 m, only one. Arrival once. No repeated stage after jitter, changed instruction text, or BLE reconnect while the same route object remains active. Reroute/new route resets state. Prompts may be dropped if stale, if muted, or while audio output is busy; this is a prototype, not validated for road use.
- Existing Piper/Android TTS logic retained. Hands-free uses Piper on Debian; without hands-free, Android offline TTS is used. Existing Bluetooth audio routing still must be tested.

Standalone navigation planner tests passed in Kotlin/JVM. Full Android build, BLE wire relay, GPS, routing endpoint and physical playback not tested in this environment. Use Android Studio to build; verify while parked/on bench first.
