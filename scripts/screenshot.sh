#!/usr/bin/env bash
set -Eeuo pipefail

DEVICE="${1:?Usage: screenshot.sh DEVICE}"

mkdir -p screenshots

# prepare disk
make disk USE_ADMIN=0

xvfb-run -a -s "-screen 0 1280x800x24" bash -c '
    set -Eeuo pipefail

    unset WAYLAND_DISPLAY
    export GDK_BACKEND=x11

    echo "X display: $DISPLAY"

    setsid make run DEBUG=1 DEVICE="$1" > qemu.log 2>&1 &
    QEMU_PID=$!

    cleanup() {
        echo "Stopping QEMU..."
        kill -TERM -- "-$QEMU_PID" 2>/dev/null || true
        sleep 2
        kill -KILL -- "-$QEMU_PID" 2>/dev/null || true
        wait "$QEMU_PID" 2>/dev/null || true
    }

    trap cleanup EXIT

    WINDOW_ID=""

    echo "Waiting for QEMU window..."

    for i in $(seq 1 60); do
        WINDOW_ID=$(xwininfo -root -tree 2>/dev/null |
            awk '\''/"QEMU"/ {print $1; exit}'\'')

        if [ -n "$WINDOW_ID" ]; then
            break
        fi

        if ! kill -0 "$QEMU_PID" 2>/dev/null; then
            cat qemu.log
            exit 1
        fi

        sleep 1
    done

    if [ -z "$WINDOW_ID" ]; then
        echo "QEMU window not found!"
        cat qemu.log
        xwininfo -root -tree
        exit 1
    fi

    echo "Found QEMU window: $WINDOW_ID"

    # let firmware complete initialization
    sleep 25

    echo "Capturing QEMU window..."
    xwd -id "$WINDOW_ID" -silent -out screenshot.xwd
    convert screenshot.xwd -strip "./screenshots/screenshot_$1.png"
    identify "./screenshots/screenshot_$1.png"

    echo "Screenshot captured successfully."
' _ "$DEVICE"

echo "Done."
