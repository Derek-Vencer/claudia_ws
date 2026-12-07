# WSL build guide (NCS v3.4.3)

Prerequisites: installed NCS v3.4.3 and matching Nordic toolchain via nRF Util SDK Manager. Source repository stays separate from the SDK workspace; do not run west init/update inside the public application repository.

From WSL:
```bash
nrfutil sdk-manager toolchain launch --ncs-version v3.4.3 --shell
cd /mnt/c/Project/claudia_ws/claudia_t1_firmware
bash scripts/build.sh all
bash scripts/build.sh custom-keyboard
```

The `all` target builds keyboard and dongle using the official DK target. The custom target is a separate compile-only test; it uses the reviewed SoC family but has no active product GPIOs. Expected output paths:
- ~/claudia_build/keyboard/zephyr/zephyr.hex
- ~/claudia_build/dongle/zephyr/zephyr.hex
- ~/claudia_build/keyboard_custom/zephyr/zephyr.hex

Environment overrides: CLAUDIA_SDK_ROOT and CLAUDIA_BUILD_ROOT. Do not store the output directory inside a public Git repository.

Report build logs and memory usage for each target. This version was not built by its author; only the v0.1.0 DK keyboard build has been demonstrated in the user's environment. Do not program any of these images onto Claudia PCBA.
