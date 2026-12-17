# GSL3680 external component

Vendored from `kvj/esphome@dca6f3eed895ee03b894a7d172855c919ee7eda1`.

This copy keeps the 10-inch P4 touchscreen driver in the same release stream as the dashboard firmware so crash fixes can be shipped without waiting for the upstream branch.

Local changes:

- Decode all five points returned by the controller before calling the vendor touch tracking routine.
- Feed the watchdog during the long firmware upload to the touch controller.
- Configure the scan core through the touch-count register (`0x80`), select
  firmware pages with four-byte writes, and verify uploaded RAM where supported.
  Controllers that NACK executable RAM reads still have to pass the running-marker
  check; readback mismatches and other bus errors remain failures.
- Wait up to 300ms for the running marker and retry initialization once before
  reporting a startup failure. Logs distinguish RAM readback from startup failure.

License details from the source repository are included in `LICENSE.md`.

## In ESP32 Flight Radar

Copied unchanged from `jtenniswood/espcontrol@09832bbee3f89f6513a852ed34e5979e7bdadd3b` (`components/gsl3680/`),
which in turn vendors it from `kvj/esphome`. This directory keeps its own ESPHome
license (MIT for Python, GPLv3 for C++) — see `LICENSE.md`. Used by the Guition
JC8012P4A1 board files (`boards/guition_jc8012p4a1.yaml`).
