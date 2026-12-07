# v0.2.5.2: correct single-interface USB descriptor and enable HS negotiation

## v0.2.5.1 physical Full-Speed enumeration evidence (2026-12-07)

Commit 8f0e475578b8286b193774a5f780e951927507ea. The original compile-only image (186K; SHA-256 3e253b4138a1f2ca74b05f07684a57ce5d33b438d40a3e90fe5570a63de4b9d6) used zero enable, VID, PID and power and could not enumerate. User rebuilt with CLAUDIA_USB_TEST_ENABLE=1, VID=0x195D, PID=0x9000 and bus-power declaration=100 mA. Enabled HEX 204K, SHA-256 ef93f8019935f016ccb994064bedd5ccd1d42572b1a1939c2e58e2fad3bded39. User then reported Windows USB descriptor capture:

- English product name Claudia T1 USB Enum Lab, manufacturer Claudia Lab, VID 195D, PID 9000, bcdUSB 0200, bcdDevice 0404, current configuration 01, Full-Speed, device address 0x27, PowerDeviceD0, one open pipe.
- Device class EF/02/01, one configuration and one HID interface (03/00/00), no IAD, no serial. Configuration total length 0x22, bus-powered, bMaxPower 0x32 (100 mA). HID bcdHID 0111, report descriptor length 0x39 (57 bytes). Interrupt IN endpoint 0x81, maximum packet size 0x1D (29 bytes), bInterval 01 (1 ms at FS).
- Windows capture flags multi-interface class EF without IAD and invalid subclass. This is a descriptor consistency problem, not a failure of enumeration. The configured device and open endpoint establish the first physical FS enumeration milestone, not sustained report delivery, measured latency, actual current consumption or overall board qualification. No RTT runtime trace was provided.

## Correction and HS scope

Exact SDK ncs-v3.4.3 source include/zephyr/usb/usbd.h defines USBD_DEVICE_DEFINE default EF/02/01 at both speeds. The SDK samples/subsys/usb/common/sample_usbd_init.c sets 00/00/00 when there is no IAD. Use usbd_device_set_code_triple for FS and for HS when enabled, before usbd_init, with return checks. Keep the standalone HID interface 03/00/00; no fabricated IAD, no change to report descriptor, 29-byte report or endpoint request interval. Set bcdDevice=0x0252 via usbd_device_set_bcd_device (project lab release code, not SDK version); bcdUSB stays 0x0200.

The existing custom-usb-enum target remains FS-only, with descriptor fix. New custom-usb-hs target permits HS chirp and uses CONFIG_USBD_MAX_SPEED_HIGH, with both HS and FS configurations. HS capability checked before initialization. Both use the same dedicated USB controller/regulator, hardware VBUS event handling, RTT and all-release-only behavior of v0.2.5.1. No keyboard GPIO, RF, LCD, RGB or DFU activation. USB descriptor interval remains 1000 us: expected FS bInterval=1, HS bInterval=4 (2^(4-1) microframes x 125 us). This isolates speed negotiation from 8 kHz scheduling. Actual HS operation behind the hub still requires bench confirmation. A USB 2.0 descriptor alone does not establish HS. No claims of measured polling or throughput. The 5 ms service loop and initial/idle-only reports are unchanged; this is not a 1000-report/s or 8000-report/s generator.

User-selected VID/PID retained through explicit build parameters; enable and power remain explicit. 100 mA is the previous lab declaration, not a measured or enforced current limit. Verify the bus-powered hub/downstream allocation. Preserve the known working v0.2.5.1 HEX with separate build root.

## Build and test

From Nordic v3.4.3 WSL shell, in claudia_t1_firmware:

```bash
export CLAUDIA_USB_TEST_ENABLE=1
export CLAUDIA_USB_VID=0x195D
export CLAUDIA_USB_PID=0x9000
export CLAUDIA_USB_POWER_MA=100
export CLAUDIA_BUILD_ROOT="$HOME/claudia_build_v0252"

bash scripts/build.sh custom-usb-enum && bash scripts/build.sh custom-usb-hs
```

Output directories keyboard_custom_usb_enum and keyboard_custom_usb_hs under the new root. First verify the corrected FS image with the same bench conditions as the working image; then verify HS candidate, not the DK image. Preserve recovery access and original image. Check actual .config, build flags, HEX checksum, host descriptor (00/00/00 and no IAD warning), current configuration and bus speed. If host reports HS, expect bInterval=4 and 29-byte interrupt IN endpoint. If only FS, capture RTT and inspect hub negotiated speed and physical downstream signaling. Only after HS is confirmed proceed to a separate 125-us rate lab with continuous all-release reports and measured bus behavior. No actual SDK build or bench test was performed for v0.2.5.2 by the assistant; both await user verification. Original nine regression targets and provisional custom-keyboard guard unchanged.

References (pinned SDK source):
- https://github.com/nrfconnect/sdk-zephyr/blob/ncs-v3.4.3/include/zephyr/usb/usbd.h
- https://github.com/nrfconnect/sdk-zephyr/blob/ncs-v3.4.3/subsys/usb/device_next/usbd_device.c
- https://github.com/nrfconnect/sdk-zephyr/blob/ncs-v3.4.3/samples/subsys/usb/common/sample_usbd_init.c
- https://github.com/nrfconnect/sdk-zephyr/blob/ncs-v3.4.3/include/zephyr/usb/usb_ch9.h
- https://github.com/nrfconnect/sdk-zephyr/blob/ncs-v3.4.3/drivers/usb/udc/Kconfig
