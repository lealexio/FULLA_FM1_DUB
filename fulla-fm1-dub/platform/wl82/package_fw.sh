#!/usr/bin/env bash
set -euo pipefail

# Package FULLA FM1 DUB app.bin into a verified JieLi WL82 firmware image (jl_isd.fw / jl_isd.bin)
# Note: When flashing to FM-1 with m-flasher, ALWAYS keep 0x00000-0x03FFF (m-bootloader) intact!

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
SDK_TOOLS="${SDK_DIR:-$HOME/jieli/fw-AC79_AIoT_SDK}/cpu/wl82/tools"
OUT_DIR="${REPO_ROOT}/out"
WORK="/tmp/fulla_pkg"

rm -rf "${WORK}"
mkdir -p "${WORK}" "${OUT_DIR}"

cp "${SDK_TOOLS}/isd_config.ini" "${WORK}/isd_config.ini"
cp "${SDK_TOOLS}/uboot.boot"    "${WORK}/uboot.boot"
cp "${SDK_TOOLS}/cfg_tool.bin"  "${WORK}/cfg_tool.bin"
cp "${SDK_TOOLS}/ota.bin"       "${WORK}/ota.bin"
cp "${OUT_DIR}/fulla_fm1_dub_app.bin" "${WORK}/app.bin"

# Strip non-INI echo lines and remove blank/uncommented warnings that break Linux isd_download parser
sed -i '/^echo /d' "${WORK}/isd_config.ini"

cd "${WORK}"
/opt/jieli/postbuild/isd_download isd_config.ini \
    -gen2 -tonorflash -dev wl82 -boot 0x1c02000 -div1 -wait 300 \
    -uboot uboot.boot -app app.bin cfg_tool.bin \
    -output-fw jl_isd.fw -extend-bin

ls -lh "${WORK}"
found=0
for f in jl_isd.fw jl_isd.bin; do
    if [[ -f "${WORK}/${f}" ]]; then
        cp -f "${WORK}/${f}" "${OUT_DIR}/fulla_fm1_dub_${f}"
        found=1
    fi
done
if [[ "${found}" -eq 0 ]]; then
    echo "ERROR: isd_download did not produce jl_isd.fw or jl_isd.bin" >&2
    exit 1
fi
