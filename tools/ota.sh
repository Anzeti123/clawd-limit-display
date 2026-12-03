#!/usr/bin/env bash
# OTA posodobitev figure prek WiFi.  ./tools/ota.sh [host] [bin]
set -euo pipefail
root="$(cd "$(dirname "$0")/.." && pwd)"
target="${1:-clawd-display.local}"
bin="${2:-$root/build/claude_limit_display.bin}"
tok="$(sed -n 's/^CONFIG_CLAWD_OTA_TOKEN="\(.*\)"/\1/p' "$root/sdkconfig")"
[ -n "$tok" ] || { echo "CONFIG_CLAWD_OTA_TOKEN ni nastavljen v sdkconfig" >&2; exit 1; }
echo "Nalagam $bin na $target ..."
curl --fail-with-body --max-time 120 -H "X-OTA-Token: $tok" --data-binary "@$bin" "http://$target/ota"
