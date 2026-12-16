# DHT with bounded ESP32 reads

Based on the unmodified `DHT.cpp`, `DHT.h` and MIT license of
[Adafruit DHT sensor library 1.4.6](https://github.com/adafruit/DHT-sensor-library/tree/1.4.6).
The unused Unified Sensor adapter is not included. Original author notices and
license are preserved. The public class/header have been renamed `BoundedDHT`
so a cached upstream `DHT.h` cannot silently override this implementation.

The device log confirms `Interrupt wdt timeout on CPU1` in
`DHT::expectPulse()` via `DHT::readHumidity()`. The upstream driver uses
CPU-cycle estimates as iteration counts with interrupts disabled, and checks
data-pulse timeouts only after collecting all 80 pulses. See upstream
[issue 211](https://github.com/adafruit/DHT-sensor-library/issues/211) and
[proposed fix 218](https://github.com/adafruit/DHT-sensor-library/pull/218).
That proposal is not represented as a released upstream fix.

Local changes:

- Defer clock-dependent initialization from the global constructor to `begin()`.
- On ESP32, time each pulse with `micros()` (1 ms limit), with an additional
  10 ms budget for the entire interrupt-disabled acquisition.
- Abort at the first timed-out data pulse, restoring interrupts through the
  existing RAII lock destructor. Preserve checksum validation and the 2 s cache.
- Do not disable or extend the watchdog. Temperature and humidity decoding,
  pin assignment, sampling schedule and irrigation thresholds stay unchanged.

`test/test_dht_timeout.cpp` compiles this actual driver with a simulated GPIO
waveform/clock, rather than the higher-level DHT value fake. It covers stuck
HIGH/LOW, missing mid-frame transitions, a stretched frame, checksum failures,
valid DHT11 readings, cached reads, recovery, different GPIO read costs and
`micros()` rollover. Real device validation remains necessary.
