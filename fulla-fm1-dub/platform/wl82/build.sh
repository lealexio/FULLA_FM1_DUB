#!/usr/bin/env bash
set -euo pipefail

# Build FULLA FM1 DUB core + WL82 adapter archive for AC7911B (pi32v2 / r3).
# Raises open-file limit as required by JieLi's linker toolchain.
ulimit -n 8192

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
SDK_DIR="${SDK_DIR:-$HOME/jieli/fw-AC79_AIoT_SDK}"
TOOL_DIR="${TOOL_DIR:-/opt/jieli/pi32v2/bin}"
BUILD_DIR="${BUILD_DIR:-/tmp/fulla_wl82_build}"

CC="${TOOL_DIR}/clang"
AR="${TOOL_DIR}/ar"

if [[ ! -x "${CC}" ]]; then
    echo "ERROR: JieLi clang not found at ${CC}" >&2
    exit 1
fi
if [[ ! -d "${SDK_DIR}/include_lib/newlib/include" ]]; then
    echo "ERROR: fw-AC79_AIoT_SDK not found at ${SDK_DIR}" >&2
    exit 1
fi

rm -rf "${BUILD_DIR}"
mkdir -p "${BUILD_DIR}"

CFLAGS=(
    -target pi32v2
    -mcpu=r3
    -mfprev1
    -std=c11
    -Oz
    -fno-common
    -Wall -Wextra
    -I"${REPO_ROOT}/core"
    -I"${SDK_DIR}/include_lib/newlib/include"
)

SRCS=(
    core/machines/njd_siren.c
    core/machines/synare.c
    core/machines/lickshot.c
    core/machines/bt_preamp.c
    core/fx/echo.c
    core/fx/reverb.c
    core/seq/seq.c
    core/storage/storage.c
    core/protocol/fullanet.c
    core/engine/fulla_engine.c
    core/ui/ui_sprites.c
    core/ui/ui_boot_logo.c
    core/ui/ui_compositor.c
    platform/wl82/fulla_wl82_app.c
)

OBJS=()
for rel in "${SRCS[@]}"; do
    base="$(basename "${rel}" .c)"
    obj="${BUILD_DIR}/${base}.o"
    echo "[CC] ${rel}"
    "${CC}" "${CFLAGS[@]}" -c "${REPO_ROOT}/${rel}" -o "${obj}"
    OBJS+=("${obj}")
done

LIB="${BUILD_DIR}/libfulla_wl82.a"
"${AR}" rcs "${LIB}" "${OBJS[@]}"

echo ""
echo "=== Built ${LIB} ==="
ls -lh "${LIB}" "${OBJS[@]}"
