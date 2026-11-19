#!/usr/bin/env bash
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export PLATFORMIO_CORE_DIR="${SCRIPT_DIR}/.pio_core"
exec "${SCRIPT_DIR}/.venv/bin/pio" "$@"
