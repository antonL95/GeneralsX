#!/bin/bash
# GeneralsX @build BenderAI 24/02/2026 Launch script for macOS (MoltenVK + SDL3)

set -e

# GeneralsX @bugfix BenderAI 09/03/2026 Resolve repository root correctly from scripts/build/macos.
SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
PROJECT_ROOT="$(cd "${SCRIPT_DIR}/../../.." && pwd)"
BUILD_DIR="${PROJECT_ROOT}/build/macos-vulkan"
# GeneralsX @feature BenderAI 01/04/2026 Prefer GeneralsZH for user-facing Zero Hour runtime path with GeneralsMD fallback.
PREFERRED_GAME_DIR="${HOME}/GeneralsX/GeneralsZH"
LEGACY_GAME_DIR="${HOME}/GeneralsX/GeneralsMD"
GAME_DIR="${PREFERRED_GAME_DIR}"
if [[ -d "${PREFERRED_GAME_DIR}" && -n "$(compgen -G "${PREFERRED_GAME_DIR}/*.big" 2>/dev/null)" ]]; then
    GAME_DIR="${PREFERRED_GAME_DIR}"
elif [[ -d "${LEGACY_GAME_DIR}" && -n "$(compgen -G "${LEGACY_GAME_DIR}/*.big" 2>/dev/null)" ]]; then
    GAME_DIR="${LEGACY_GAME_DIR}"
    echo "INFO: Zero Hour assets detected in legacy path; using ${LEGACY_GAME_DIR}"
elif [[ -d "${PREFERRED_GAME_DIR}" ]]; then
    GAME_DIR="${PREFERRED_GAME_DIR}"
elif [[ -d "${LEGACY_GAME_DIR}" ]]; then
    GAME_DIR="${LEGACY_GAME_DIR}"
    echo "INFO: Using legacy runtime path ${LEGACY_GAME_DIR}"
fi
GAME_BINARY="${GAME_DIR}/GeneralsXZH"
LOG_FILE="${PROJECT_ROOT}/logs/run_zh_macos.log"

if [[ ! -f "${GAME_BINARY}" ]]; then
    echo "ERROR: Game binary not found at ${GAME_BINARY}"
    echo "Run deploy first: ./scripts/build/macos/deploy-macos-zh.sh"
    exit 1
fi

if [[ ! -f "${GAME_DIR}/libSDL3.0.dylib" ]]; then
    echo "ERROR: SDL3 library not found in ${GAME_DIR}"
    echo "Run deploy first: ./scripts/build/macos/deploy-macos-zh.sh"
    exit 1
fi

export DYLD_LIBRARY_PATH="${GAME_DIR}:${DYLD_LIBRARY_PATH:-}"

if [[ -f "${GAME_DIR}/fontconfig/fonts.conf" ]]; then
    export FONTCONFIG_FILE="${GAME_DIR}/fontconfig/fonts.conf"
    export FONTCONFIG_PATH="${GAME_DIR}/fontconfig"
else
    echo "WARNING: ${GAME_DIR}/fontconfig/fonts.conf not found; text rendering may fail."
fi

# GeneralsX @bugfix felipebraz 12/07/2026 Default CNC_GENERALS_PATH to ~/GeneralsX/Generals if empty (Issue #205)
if [[ -z "${CNC_GENERALS_PATH:-}" ]]; then
    export CNC_GENERALS_PATH="${HOME}/GeneralsX/Generals"
fi

mkdir -p "${PROJECT_ROOT}/logs"

echo "Launching GeneralsXZH (macOS)"
echo "   Game:  ${GAME_BINARY}"
echo "   SDL3:  ${GAME_DIR}/libSDL3.0.dylib"
echo "   Fontconfig file: ${FONTCONFIG_FILE:-unset}"
echo ""

cd "${GAME_DIR}"
"${GAME_BINARY}" "$@" 2>&1 | grep --line-buffered -v "Unimplemented render state D3DRS_PATCHSEGMENTS" | grep --line-buffered -v "No accelerated colorspace conversion" | tee "${LOG_FILE}"
exit ${PIPESTATUS[0]}
