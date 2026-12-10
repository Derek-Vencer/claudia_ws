#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -I"$root/drivers/lighting" \
 "$root/drivers/lighting/chroma.c" "$root/drivers/lighting/chroma_selftest.c" -o "$tmp/test"
"$tmp/test"
fx_test() {
  "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -I"$root/drivers/lighting" -I"$tmp" \
   "$root/drivers/lighting/chroma.c" "$root/drivers/lighting/rgb_physical_map.c" "$root/drivers/lighting/rgb_fx.c" "$root/drivers/lighting/rgb_fx_selftest.c" -o "$tmp/fx"
  "$tmp/fx"
}
python3 "$root/scripts/gen_rgb_physical_map.py" --fixture - "$tmp/rgb_physical_map_data.h"
fx_test
if [[ -n "${NRF54LM20A_RGB_PHYSICAL_MAP_JSON:-}" ]]; then
  python3 "$root/scripts/gen_rgb_physical_map.py" "$NRF54LM20A_RGB_PHYSICAL_MAP_JSON" "$tmp/rgb_physical_map_data.h"
  fx_test
else
  echo "[RGB_MAP] Private-map host test skipped; set NRF54LM20A_RGB_PHYSICAL_MAP_JSON"
fi
