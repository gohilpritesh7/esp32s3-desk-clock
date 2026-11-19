#!/usr/bin/env bash
set -e

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/../.." && pwd)"

echo "=========================================================="
echo "  Restoring ESP32-S3 Modern Clock to Version 1.0 Snapshot "
echo "=========================================================="

echo "[1/4] Restoring src/ source files..."
rm -rf "${PROJECT_ROOT}/src"
cp -r "${SCRIPT_DIR}/src" "${PROJECT_ROOT}/src"

echo "[2/4] Restoring configuration files..."
cp "${SCRIPT_DIR}/platformio.ini" "${PROJECT_ROOT}/platformio.ini"
cp "${SCRIPT_DIR}/default_16MB.csv" "${PROJECT_ROOT}/default_16MB.csv"
cp "${SCRIPT_DIR}/run_pio.sh" "${PROJECT_ROOT}/run_pio.sh"

echo "[3/4] Ensuring build script permissions..."
chmod +x "${PROJECT_ROOT}/run_pio.sh"

echo "[4/4] Verification..."
if [ -d "${PROJECT_ROOT}/src" ] && [ -f "${PROJECT_ROOT}/platformio.ini" ]; then
    echo "SUCCESS: Workspace has been reverted to Version 1.0 snapshot!"
    echo "You can recompile & upload at any time using:"
    echo "  ./run_pio.sh run -t upload --upload-port /dev/ttyACM0"
    echo "Or flash the pre-compiled Version 1 binaries directly using:"
    echo "  ./backups/version_1/flash_v1_binaries.sh"
else
    echo "ERROR: Restore failed to verify files."
    exit 1
fi
