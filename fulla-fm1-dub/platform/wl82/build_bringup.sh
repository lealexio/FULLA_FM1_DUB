#!/usr/bin/env bash
set -euo pipefail

# Build FULLA FM1 DUB firmware for M-VAVE FM-1 (AC7911B / WL82):
#   1. Links core/ (NJD, SYN, LICK, PRE, ECHO, REVERB, SEQ, STORAGE, FULLANET, UI, ENGINE)
#      with platform/wl82/ (ST7789 SPI1 + CS4344 I2S + TIMER5 matrix + Classic BT A2DP SBC).
#   2. Extracts raw app.bin (linked at 0x02000120 -> flash 0x04120, keeping m-bootloader safe).

ulimit -n 8192

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
SDK_DIR="${SDK_DIR:-$HOME/jieli/fw-AC79_AIoT_SDK}"
APP_DIR="${SDK_DIR}/apps/demo/fulla_fm1_dub"
OUT_DIR="${REPO_ROOT}/out"

mkdir -p "${APP_DIR}/include" "${APP_DIR}/board/wl82" "${OUT_DIR}"

ln -sfn "${REPO_ROOT}/platform/wl82/app_config.h"    "${APP_DIR}/include/app_config.h"
ln -sfn "${REPO_ROOT}/platform/wl82/app_main.c"      "${APP_DIR}/app_main.c"
ln -sfn "${REPO_ROOT}/platform/wl82/board_fm1.c"     "${APP_DIR}/board/wl82/board_fm1.c"
ln -sfn "${REPO_ROOT}/platform/wl82/fm1_pins.h"      "${APP_DIR}/board/wl82/fm1_pins.h"
ln -sfn "${REPO_ROOT}/platform/wl82/st7789_wl82.h"   "${APP_DIR}/board/wl82/st7789_wl82.h"
ln -sfn "${REPO_ROOT}/platform/wl82/st7789_wl82.c"   "${APP_DIR}/board/wl82/st7789_wl82.c"
ln -sfn "${REPO_ROOT}/platform/wl82/cs4344_wl82.h"   "${APP_DIR}/board/wl82/cs4344_wl82.h"
ln -sfn "${REPO_ROOT}/platform/wl82/cs4344_wl82.c"   "${APP_DIR}/board/wl82/cs4344_wl82.c"
ln -sfn "${REPO_ROOT}/platform/wl82/matrix_wl82.h"   "${APP_DIR}/board/wl82/matrix_wl82.h"
ln -sfn "${REPO_ROOT}/platform/wl82/matrix_wl82.c"   "${APP_DIR}/board/wl82/matrix_wl82.c"
ln -sfn "${REPO_ROOT}/platform/wl82/adc_wl82.h"      "${APP_DIR}/board/wl82/adc_wl82.h"
ln -sfn "${REPO_ROOT}/platform/wl82/adc_wl82.c"      "${APP_DIR}/board/wl82/adc_wl82.c"
ln -sfn "${REPO_ROOT}/platform/wl82/bt_wl82.h"       "${APP_DIR}/board/wl82/bt_wl82.h"
ln -sfn "${REPO_ROOT}/platform/wl82/bt_wl82.c"       "${APP_DIR}/board/wl82/bt_wl82.c"
ln -sfn "${REPO_ROOT}/platform/wl82/fulla_wl82_app.c" "${APP_DIR}/board/wl82/fulla_wl82_app.c"
ln -sfn "${REPO_ROOT}/core"                          "${APP_DIR}/core"

python3 - "${SDK_DIR}" "${APP_DIR}" <<'PY'
import pathlib, sys
sdk = pathlib.Path(sys.argv[1])
app = pathlib.Path(sys.argv[2])

mk = (sdk / "apps/demo/demo_edr/board/wl82/Makefile").read_text()

# Redirect output ELF so we never clobber demo_edr
mk = mk.replace(
    "OUT_ELF   := ../../../../../cpu/wl82/tools/sdk.elf",
    "OUT_ELF   := ../../../../../cpu/wl82/tools/fulla_fm1_dub.elf"
)

# Add include paths for fulla_fm1_dub and core/
mk = mk.replace(
    "-I../../../../../apps/demo/demo_edr/include",
    "-I../../../../../apps/demo/fulla_fm1_dub/include \\\n\t-I../../../../../apps/demo/fulla_fm1_dub/board/wl82 \\\n\t-I../../../../../apps/demo/fulla_fm1_dub/core"
)

# Replace demo_edr sources with FULLA FM1 DUB + core sources
old_srcs = """\t../../../../../apps/demo/demo_edr/app_main.c \\
\t../../../../../apps/demo/demo_edr/board/wl82/board.c \\
\t../../../../../apps/demo/demo_edr/bt_decode.c \\
\t../../../../../apps/demo/demo_edr/bt_emitter.c \\
\t../../../../../apps/demo/demo_edr/bt_music.c \\
\t../../../../../apps/demo/demo_edr/spp_trans_data.c \\"""

new_srcs = """\t../../../../../apps/demo/fulla_fm1_dub/app_main.c \\
\t../../../../../apps/demo/fulla_fm1_dub/board/wl82/board_fm1.c \\
\t../../../../../apps/demo/fulla_fm1_dub/board/wl82/st7789_wl82.c \\
\t../../../../../apps/demo/fulla_fm1_dub/board/wl82/cs4344_wl82.c \\
\t../../../../../apps/demo/fulla_fm1_dub/board/wl82/matrix_wl82.c \\
\t../../../../../apps/demo/fulla_fm1_dub/board/wl82/adc_wl82.c \\
\t../../../../../apps/demo/fulla_fm1_dub/board/wl82/bt_wl82.c \\
\t../../../../../apps/demo/fulla_fm1_dub/board/wl82/fulla_wl82_app.c \\
\t../../../../../apps/demo/fulla_fm1_dub/core/machines/njd_siren.c \\
\t../../../../../apps/demo/fulla_fm1_dub/core/machines/synare.c \\
\t../../../../../apps/demo/fulla_fm1_dub/core/machines/lickshot.c \\
\t../../../../../apps/demo/fulla_fm1_dub/core/machines/bt_preamp.c \\
\t../../../../../apps/demo/fulla_fm1_dub/core/fx/echo.c \\
\t../../../../../apps/demo/fulla_fm1_dub/core/fx/reverb.c \\
\t../../../../../apps/demo/fulla_fm1_dub/core/seq/seq.c \\
\t../../../../../apps/demo/fulla_fm1_dub/core/storage/storage.c \\
\t../../../../../apps/demo/fulla_fm1_dub/core/protocol/fullanet.c \\
\t../../../../../apps/demo/fulla_fm1_dub/core/engine/fulla_engine.c \\
\t../../../../../apps/demo/fulla_fm1_dub/core/ui/ui_sprites.c \\
\t../../../../../apps/demo/fulla_fm1_dub/core/ui/ui_boot_logo.c \\
\t../../../../../apps/demo/fulla_fm1_dub/core/ui/ui_compositor.c \\"""

assert old_srcs in mk, "Failed to locate demo_edr source block in Makefile"
mk = mk.replace(old_srcs, new_srcs)

# Skip host-client post-build step (we extract app.bin directly below)
mk = mk.replace("\t$(info +POST-BUILD)\n\t$(QUITE) $(RUN_POST_SCRIPT) sdk", "\t$(info +LINKED $(OUT_ELF))")

(app / "board/wl82/Makefile").write_text(mk)
PY

make -C "${APP_DIR}/board/wl82" -f Makefile

ELF="${SDK_DIR}/cpu/wl82/tools/fulla_fm1_dub.elf"
cp -f "${ELF}" "${OUT_DIR}/fulla_fm1_dub.elf"
"${SCRIPT_DIR}/extract_app_bin.sh" "${ELF}" "${OUT_DIR}/fulla_fm1_dub_app.bin"

echo ""
echo "=== WL82 + Bluetooth Build Complete ==="
ls -lh "${OUT_DIR}/fulla_fm1_dub.elf" "${OUT_DIR}/fulla_fm1_dub_app.bin"
/opt/jieli/pi32v2/bin/objdump -section-headers -address-mask=0x1ffffff "${ELF}" | head -n 18
