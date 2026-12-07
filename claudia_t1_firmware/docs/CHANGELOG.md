# Changelog

## v0.1.2
- Record v0.1.1 user-side custom and DK HEX build evidence.
- Add shared boot diagnostics, FICR part/variant/package reads, reset flag reporting without clearing, configured clock summary and uptime.
- Print candidate matrix inventory without touching GPIO or UICR; add compile-time custom board guard assertions.
- Retain v3.4.3 SDK, existing BSP and build scripts; no USB/BLE/ESB or PCBA programming.
- v0.1.2 builds and runtime diagnostics pending validation.

## v0.1.1
- Retain NCS v3.4.3 and the proven v0.1.0 DK smoke-test structure.
- Add WSL build-only script with SDK tag verification and separate output folders.
- Add provisional nRF54LM20A custom keyboard board (RTT, no product GPIO activation).
- Document the 17 R / 8 S schematic matrix nets and review blockers.
- Read version banners from VERSION.txt in both applications.
- Preserve the Windows DK build path. No flash runner or automatic flashing.

Validation status: pending user-side DK keyboard/dongle and custom keyboard build. No product hardware qualification; custom dongle BSP remains pending.
