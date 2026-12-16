#!/bin/bash
# FOC_Test flash script via J-Link (SWD)
# Usage: ./flash.sh [Debug|Release]  (default: Debug)
# Override J-Link binary via: JLINK=/path/to/JLink.exe ./flash.sh
set -e

CONFIG="${1:-Debug}"
HEX="build/$CONFIG/C2208_G431.hex"
DEVICE=STM32G431CB
JLINK="${JLINK:-}"

if [ ! -f "$HEX" ]; then
    echo "error: $HEX not found, run ./build.sh first" >&2
    exit 1
fi

if [ -z "$JLINK" ]; then
    # prefer official SEGGER install over OEM JLink.exe copies in PATH (e.g. IAR's)
    JLINK=$(ls -1 /c/Program\ Files*/SEGGER/JLink*/JLink.exe 2>/dev/null | head -n 1)
    [ -n "$JLINK" ] || JLINK=JLink.exe
fi

# JLink.exe is a native Windows program, so run it from the hex directory and
# keep the command file paths relative to that directory.
CMD="build/$CONFIG/flash.jlink"
cat > "$CMD" <<EOF
h
loadfile C2208_G431.hex
r
g
qc
EOF

echo "Flashing $HEX via J-Link ($DEVICE, SWD)"
# probe connection can fail sporadically; retry a few times
ok=0
for attempt in 1 2 3; do
    if (cd "build/$CONFIG" && "$JLINK" -device "$DEVICE" -if SWD -speed 4000 -autoconnect 1 -ExitOnError 1 -NoGui 1 -CommanderScript flash.jlink); then
        ok=1
        break
    fi
    echo "probe connect failed (attempt $attempt/3), retrying in 2s..."
    sleep 2
done
[ "$ok" = 1 ] || { echo "flash failed" >&2; exit 1; }
echo "Flash OK: $HEX"
