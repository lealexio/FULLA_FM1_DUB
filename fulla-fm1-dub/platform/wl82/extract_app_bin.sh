#!/usr/bin/env bash
set -euo pipefail

# Extract a raw JieLi WL82 app.bin from a linked sdk.elf
# Exact section concatenation order from fw-AC79_AIoT_SDK/cpu/wl82/tools/download.sh
if [[ $# -lt 2 ]]; then
    echo "Usage: $0 <sdk.elf> <out_app.bin>" >&2
    exit 1
fi

ELF="$1"
OUT="$2"
OBJCOPY="${OBJCOPY:-/opt/jieli/pi32v2/bin/objcopy}"
TMP="$(mktemp -d)"
trap 'rm -rf "${TMP}"' EXIT

"${OBJCOPY}" -O binary -j .text           "${ELF}" "${TMP}/text.bin"
"${OBJCOPY}" -O binary -j .data           "${ELF}" "${TMP}/data.bin"
"${OBJCOPY}" -O binary -j .dynamic_data   "${ELF}" "${TMP}/dynamic_data.bin"
"${OBJCOPY}" -O binary -j .ram0_data      "${ELF}" "${TMP}/ram0_data.bin"
"${OBJCOPY}" -O binary -j .cache_ram_data "${ELF}" "${TMP}/cache_ram_data.bin"

cat "${TMP}/text.bin" \
    "${TMP}/data.bin" \
    "${TMP}/dynamic_data.bin" \
    "${TMP}/ram0_data.bin" \
    "${TMP}/cache_ram_data.bin" > "${OUT}"

ls -lh "${OUT}"
