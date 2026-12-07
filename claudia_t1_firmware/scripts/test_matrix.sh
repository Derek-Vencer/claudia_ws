#!/usr/bin/env bash
set -euo pipefail
root="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")/.." && pwd -P)"
tmp="$(mktemp -d)"
trap 'rm -rf -- "$tmp"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -O2 \
    -I"$root/drivers/matrix" -I"$root/subsystems/usb_hid" -I"$root/subsystems/ble_hid" \
    "$root/drivers/matrix/matrix_scan.c" \
    "$root/drivers/matrix/matrix_selftest.c" \
    "$root/drivers/matrix/matrix_filter.c" \
    "$root/drivers/matrix/matrix_filter_selftest.c" \
    "$root/subsystems/usb_hid/hid_report.c" \
    "$root/subsystems/usb_hid/hid_selftest.c" \
    "$root/subsystems/ble_hid/ble_report.c" \
    "$root/tests/matrix/matrix_host_main.c" \
    -o "$tmp/matrix_test"
"$tmp/matrix_test"
