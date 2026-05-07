#!/usr/bin/env bash
# Convenience build script for tally-obs on macOS.
# Configures with Homebrew Qt@6 and the bundled OBS source checkout,
# builds, and installs the .plugin bundle into the user plugins dir.
set -euo pipefail

cd "$(dirname "$0")"

QT_PREFIX="${QT_PREFIX:-$(brew --prefix qt@6 2>/dev/null || brew --prefix qt 2>/dev/null || true)}"
if [[ -z "${QT_PREFIX}" ]]; then
    echo "error: could not locate Qt 6 via Homebrew. Install with: brew install qt@6"
    exit 1
fi

OBS_SRC="${OBS_SRC:-${PWD}/external/obs-studio}"
if [[ ! -d "${OBS_SRC}/libobs" ]]; then
    echo "error: OBS source not found at ${OBS_SRC}"
    echo "       Clone with: git clone --depth=1 https://github.com/obsproject/obs-studio.git external/obs-studio"
    exit 1
fi

# OBS 31 moved frontend/api/; older trees have UI/obs-frontend-api/.
if [[ -d "${OBS_SRC}/frontend/api" ]]; then
    OBS_FRONTEND_INCLUDE="${OBS_SRC}/frontend/api"
elif [[ -d "${OBS_SRC}/UI/obs-frontend-api" ]]; then
    OBS_FRONTEND_INCLUDE="${OBS_SRC}/UI/obs-frontend-api"
else
    echo "error: cannot find obs-frontend-api headers under ${OBS_SRC}"
    exit 1
fi

BUILD_DIR="${BUILD_DIR:-build}"
mkdir -p "${BUILD_DIR}"

cmake -S . -B "${BUILD_DIR}" \
    -DCMAKE_PREFIX_PATH="${QT_PREFIX}" \
    -DOBS_INCLUDE_DIR="${OBS_SRC}/libobs" \
    -DOBS_FRONTEND_INCLUDE_DIR="${OBS_FRONTEND_INCLUDE}" \
    -DCMAKE_BUILD_TYPE=Release \
    "$@"

cmake --build "${BUILD_DIR}" --config Release -j

cmake --install "${BUILD_DIR}" --config Release

echo
echo "tally-obs.plugin installed. Restart OBS to load it."
