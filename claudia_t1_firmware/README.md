# Claudia T1 - nRF54LM20A tri-mode keyboard

Version: v0.1.0 (Phase 1 SDK bring-up starter; not product firmware).

Candidate SDK baseline: nRF Connect SDK v3.4.3 LTS. Check the physical SoC silicon revision and Nordic compatibility matrix before programming hardware. Engineering A is not listed for NCS 3.4.x; the published matrix currently lists 3.4.0/3.4.1 for Engineering B and revision 1. v3.4.3 is a candidate, not a confirmed hardware-qualified revision.

## Scope

- Keyboard and dongle are separate minimal Zephyr build-smoke-test applications.
- Both currently target the official nRF54LM20A DK, not the Claudia PCB. The actual dongle SoC and custom board pin assignments remain unconfirmed.
- No key matrix, USB HID, BLE HID, ESB, RGB, LCD, custom GPIO, bootloader, or DFU functionality has been implemented yet.
- No compilation, flashing, or target testing has been performed in the package authoring environment.
- Hardware drawings and vendor-confidential datasheets are not included.

## Windows 11 setup

Install Git, GitHub CLI, nRF Util, and optionally VS Code with nRF Connect for VS Code and SEGGER J-Link. Follow the detailed steps in [docs/WINDOWS_SETUP.md](docs/WINDOWS_SETUP.md).

The project is a west manifest repository. The SDK and its dependencies are fetched directly from Nordic and other upstream repositories; they are not duplicated in the application Git repository. Use a short ASCII workspace path, for example `C:\Project\claudia_ws`.

From the toolchain environment, inside the workspace (with the project already cloned or extracted):

```bat
west init -l claudia_t1_firmware
west update
cd claudia_t1_firmware
scripts\build_dk.cmd all
```

Expected outputs if builds succeed:

- `build/keyboard/zephyr/zephyr.hex`
- `build/dongle/zephyr/zephyr.hex`

Do not flash these DK images to the Claudia keyboard or dongle PCB. A reviewed custom board definition is required first.

## Layout

- `west.yml`: SDK dependency manifest (NCS v3.4.3).
- `apps/keyboard`: minimal keyboard build smoke test.
- `apps/dongle`: minimal dongle build smoke test.
- `boards`: reserved for reviewed custom board files.
- `scripts`: build-only Windows command script.
- `docs`: setup instructions and bring-up plan.

## Official references

- https://github.com/nrfconnect/sdk-nrf/tree/v3.4.3
- https://nrfconnectdocs.nordicsemi.com/ncs/latest/nrf/releases_and_maturity/releases/release-notes-3.4.3.html
- https://nrfconnectdocs.nordicsemi.com/ncs/latest/nrf/app_dev/create_application.html
- https://docs.nordicsemi.com/r/bundle/comp_matrix_nrf54lm20a/page/comp/nrf54lm20a/nrf54lm20a_nrf_connect_sdk.html
