# Visteon Stage 4.2 — complete bench hardware controller
Derived from Stage 4.1 and the successful temporary direct PWM test. Existing GALAXY Stage 2 wire formats and UI are unchanged. One ADC owner; direct PCF8591 AIN2, AIN1 fuel, AIN0 raw voltage. GPIO5/6 direction, GPIO18 50 Hz nominal software PWM, GPIO17 Hall, GPIO27 gear. INA219/SOC deferred. No automatic powered startup.

## Build on Ubuntu using QNX SDP
qcc -Vgcc_ntoaarch64le -O2 -std=gnu11 -Wall -Wextra -Wno-unused-function visteon_vehicle_complete.c pcf8591_adc.c -o visteon_vehicle_complete -lsocket -lm

## Install and test
Stop all previous vehicle, analog, digital, motor, temporary test and I2C diagnostic processes; keep motor power OFF. Install binary at /var/data/hardware/bin/visteon_vehicle_complete and script at /var/data/hypervisor/startup/run-vehicle.sh, chmod 755 both. Use exactly one controller. Retain existing pull-up on GPIO27, as tested on target. Verify physical released and pressed levels, do not apply 5V to GPIO. For released LOW / pressed HIGH:
/bin/ksh /var/data/hypervisor/startup/run-vehicle.sh --dry-run 0 255 --active-high
For released HIGH / pressed LOW, use --active-low instead. Both modes normalize button before debounce and arming. Select D or R, release button, set AIN2 near zero and keep wheel stationary for at least 3 seconds. Expect BTN_RELEASED=1 BTN_STABLE_RELEASED=1 STATE=ARMED; rotate pot and observe PWM_CMD. Actual duty stays zero in dry run. After dry-run passes, repeat with --drive only on lifted wheels, suitable supply, physical cutoff accessible and external enable pulldown. P/N disable motor. Each gear transition resets two-second quiet interval. Fresh pedal release must hold 300 ms. Stale ADC or held button disarms. Do not use the earlier overdischarged battery. Stop before changing wiring. Ctrl+C normally clears outputs; process death or scheduler stall may leave output high. External cutoff essential; bench prototype, not production safety system. Do not run previous startup scripts alongside controller.

## Tests
cc -std=gnu11 test_complete.c -o test_complete -lm && ./test_complete
Local tests passed both polarities, PRND cycle, held-button stop, startup held button, forward/reverse duty limits, ADC and timing interlocks, Hall and telemetry formats. Controller syntax checked with QNX mapping declarations on Linux; target compilation and powered operation remain unverified. Actual button polarity must be verified by observing physical press/release; the log alone does not prove polarity. Software PWM remains scheduling dependent. Hall absence does not guarantee stationary wheel. Battery and SOC are not available, odometer persistence not implemented.
