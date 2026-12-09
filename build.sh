#!/usr/bin/env bash
set -euo pipefail

# Portable build script for Wolf4GW Fork using Open Watcom V2 on Linux / WSL2.
# Respects an already-configured $WATCOM environment or defaults to /opt/watcom.

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
export WATCOM="${WATCOM:-/opt/watcom}"

if [ ! -d "$WATCOM" ]; then
    echo "Error: Open Watcom V2 not found at WATCOM=$WATCOM" >&2
    echo "Install Open Watcom V2 and set WATCOM=/path/to/watcom" >&2
    exit 1
fi

export PATH="$WATCOM/binl64:$WATCOM/binl:$PATH"
export INCLUDE="$WATCOM/h"
export EDPATH="$WATCOM/eddat"
export WIPFC="$WATCOM/wipfc"

cd "$SCRIPT_DIR"

echo "=== Building WOLF3D.EXE (Pure C++32 Open Watcom) ==="
wmake -h clean
wmake -h

echo "=== Building WOLF3DA.EXE (with WL_DRAW_A.ASM fast paths) ==="
wmake -h -f Makefile.asm clean
wmake -h -f Makefile.asm

echo "=== Build complete ==="
ls -lh "$SCRIPT_DIR/WOLF3D.EXE" "$SCRIPT_DIR/WOLF3DA.EXE"
