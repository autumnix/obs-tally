#!/usr/bin/env bash
# Rewrite absolute Qt6 framework load commands in a Mach-O binary to
# @rpath/... so the plugin picks up OBS's bundled Qt at runtime.
set -euo pipefail

bin="$1"
if [[ ! -f "$bin" ]]; then
    echo "rewrite_qt_paths: not a file: $bin" >&2
    exit 1
fi

# Walk LC_LOAD_DYLIB entries and rewrite any path matching
# /.../Qt<X>.framework/Versions/A/Qt<X> to @rpath/Qt<X>.framework/...
otool -L "$bin" | awk 'NR>1 {print $1}' | while read -r dylib; do
    if [[ -z "$dylib" ]]; then continue; fi
    if [[ "$dylib" =~ ^/.*/(Qt[A-Za-z0-9]+)\.framework/Versions/[A-Z]/(Qt[A-Za-z0-9]+)$ ]]; then
        name="${BASH_REMATCH[1]}"
        new="@rpath/${name}.framework/Versions/A/${name}"
        if [[ "$dylib" != "$new" ]]; then
            echo "  rewrite ${name}: ${dylib} -> ${new}"
            install_name_tool -change "$dylib" "$new" "$bin"
        fi
    fi
done
