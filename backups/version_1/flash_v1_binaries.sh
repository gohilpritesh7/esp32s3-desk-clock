#!/usr/bin/env bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"
PORT="${1:-/dev/ttyACM0}"
ESPTOOL="${PROJECT_ROOT}/.pio_core/packages/tool-esptool/esptool"

echo "=========================================================="
echo "  Direct Flashing Pre-compiled Version 1.0 Binaries       "
echo "  Target Port: ${PORT}                                    "
echo "=========================================================="

if [ ! -f "${ESPTOOL}" ]; then
    echo "ERROR: esptool binary not found at ${ESPTOOL}"
    exit 1
fi

"${ESPTOOL}" --chip esp32s3 --port "${PORT}" --baud 460800 \
    --before default_reset --after hard_reset write_flash -z \
    --flash_mode dio --flash_freq 80m --flash_size 16MB \
    0x0000 "${SCRIPT_DIR}/binaries/bootloader.bin" \
    0x8000 "${SCRIPT_DIR}/binaries/partitions.bin" \
    0xe000 "${PROJECT_ROOT}/.pio_core/packages/framework-arduinoespressif32/tools/partitions/boot_app0.bin" \
    0x10000 "${SCRIPT_DIR}/binaries/firmware.bin"

echo "SUCCESS: Version 1.0 flashed directly to ${PORT}!"
