#!/usr/bin/env bash
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -I"$root/drivers/lighting" \
 "$root/drivers/lighting/chroma.c" "$root/drivers/lighting/chroma_selftest.c" -o "$tmp/test"
"$tmp/test"

"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pedantic -I"$root/drivers/lighting" \
 "$root/drivers/lighting/chroma.c" "$root/drivers/lighting/rgb_fx.c" "$root/drivers/lighting/rgb_fx_selftest.c" -o "$tmp/fx"
"$tmp/fx"
