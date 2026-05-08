#!/usr/bin/env bash
# Convenience build script for tally-obs on macOS.
# Configures with Homebrew Qt@6 and the bundled OBS source checkout,
# builds, and installs the .plugin bundle into the user plugins dir.
set -euo pipefail

cd "$(dirname "$0")"

# Prefer obs-deps Qt (matches OBS's bundled Qt version exactly so no
# header/runtime ABI mismatch). Fall back to Homebrew if the user has
# arranged a matching version themselves.
OBS_DEPS_QT="${OBS_DEPS_QT:-${PWD}/external/obs-deps-qt6}"
if [[ -d "${OBS_DEPS_QT}/lib/cmake/Qt6" ]]; then
    QT_PREFIX="${OBS_DEPS_QT}"
else
    if [[ "${ALLOW_BREW_QT:-0}" != "1" ]]; then
        cat <<EOF
error: obs-deps Qt6 not found at ${OBS_DEPS_QT}.

Download the Qt6 build that matches your OBS install (Qt 6.8.3 for
OBS 32) from https://github.com/obsproject/obs-deps/releases and
extract to external/obs-deps-qt6, e.g.:

  curl -fsSL https://github.com/obsproject/obs-deps/releases/download/2025-08-23/macos-deps-qt6-2025-08-23-arm64.tar.xz | tar -xJ -C external/obs-deps-qt6 --strip-components=0

Set ALLOW_BREW_QT=1 to override and use Homebrew Qt anyway (only safe
if its version exactly matches OBS's bundled Qt).
EOF
        exit 1
    fi
    QT_PREFIX="${QT_PREFIX:-$(brew --prefix qt@6 2>/dev/null || brew --prefix qt 2>/dev/null || true)}"
    if [[ -z "${QT_PREFIX}" ]]; then
        echo "error: could not locate Qt 6 via Homebrew. Install with: brew install qt@6"
        exit 1
    fi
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
