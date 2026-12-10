# v0.2.5.23 — Physical RGB Mapping & Global Wave (bench)

Parent b4d81ed3a56029e315f96b9f45617fc66834fd54 (v0.2.5.22 compiled on user's NCS v3.4.3 bench). This branch integrates the previously reviewed US map schema v1.0; raw hardware drawings, actual PCB-derived position/key data and private signing material stay local. No production or optical qualification.

Set NRF54LM20A_RGB_PHYSICAL_MAP_JSON to the absolute path of the existing local Claudia_T1_RGB_Physical_Map_v1.0.json. The generator validates the exact active masks (66+64+32), BGR, addresses, unique IDs/refdes/coordinates, excluded U16 group3 SW2/SW4, 110 unique physical key triggers, and 30 proposed controls. All 162 geometry positions are enabled; only the 110 KEY entries have default triggers. Proposed control/encoder trigger bindings need bench validation; use explicit E9 manual override for those only after review. No geometry fallback or guessed coordinates in target builds. The generated header stays in the build directory; missing or invalid input fails configure. The first FX frame logs the first 16 hexadecimal digits of the source JSON SHA-256. Compare with the local app map.

Global X=0..4095, Y=0..1318, Top view, equal scale. One phase across all banks; hue=(x*1536/4095+1536-phase)%1536, so phase growth moves a color right. Smoothstep breathing (fixed point, one final PWM rounding; still 8-bit hardware and 25% cap). Reactive uses debounced physical press. Ripple uses Euclidean distance, newest bound key, centroid for LEDs sharing a trigger; radius 3 coordinate units/ms, width 350, final fade after 1200ms, duration 1600ms. Unbound side/logo/control targets participate. No change to diagnostic API E0-E5, FX01 E6-E8 or DFU format/key/boot/storage. E9 wire format stays accepted: geometry bytes 0..31 are ignored in v23; R/S may temporarily override a trigger; FF/FF disables trigger until reboot. Never map virtual encoder rotation R16/S0..3. RAM overrides only. Physical coordinate and trigger validity are separate.

Retain GCC4, 25% cap, 100kHz default, explicit 400kHz bench-only, 60s timeout, Off/link/fault/DFU protection, low-priority worker, and staged then sequential latch. Do not claim synchronous latch or achieved 30 FPS. Test App v0.1.18 may load the same local JSON for map inspection; compare hash with log. RGB diagnostics still require physical observation.

Build:
  export NRF54LM20A_RGB_PHYSICAL_MAP_JSON="/absolute/private/Claudia_T1_RGB_Physical_Map_v1.0.json"
  bash scripts/test_rgb.sh
  bash scripts/test_rgb_build_role.sh
  bash scripts/test_dfu_build_role.sh
  python3 scripts/test_dfu_package.py
  # retain prior private encoder/keymap/signing configuration
  export NRF54LM20A_BUILD_ROOT="$HOME/nrf54lm20a_build_v02523"
  unset NRF54LM20A_DFU_TEST_VERSION
  bash scripts/build.sh custom-usb-dfu-debug

Run full previous regressions before target build. Host fixture is synthetic and never used by target CMake. Actual map host test is optional via the same environment variable. Validate individual geometry against hardware, red/green/blue, especially U16 prior intermittent red, left-to-right global wave including sides/controls, A/Space/F9/Num Enter reactive and ripple, current/temperature, and typing/USB latency under RGB load. Confirm trial only after successful health checks. Use signed KDF only on existing MCUboot device. 
