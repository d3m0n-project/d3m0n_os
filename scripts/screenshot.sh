
#!/usr/bin/env bash
set -Eeuo pipefail

DEVICE="${1:?Usage: screenshot.sh DEVICE}"

mkdir -p screenshots

make disk USE_ADMIN=0

xvfb-run -a -s "-screen 0 1280x800x24" bash -c '
    set -Eeuo pipefail

    unset WAYLAND_DISPLAY
    export GDK_BACKEND=x11

    echo "X display: $DISPLAY"

    make run DEBUG=1 DEVICE="$1" > qemu.log 2>&1 &
    MAKE_PID=$!

    QEMU_PID=""

    cleanup() {
        echo "Stopping emulator..."

        if [ -n "$QEMU_PID" ]; then
            kill "$QEMU_PID" 2>/dev/null || true
        fi

        kill "$MAKE_PID" 2>/dev/null || true
        wait "$MAKE_PID" 2>/dev/null || true
    }

    trap cleanup EXIT

    WINDOW_ID=""

    echo "Waiting for QEMU window..."

    for i in $(seq 1 60); do

        # Find the actual QEMU process spawned by Make.
        QEMU_PID=$(pgrep -P "$MAKE_PID" -f "^qemu-system-arm " | head -n 1 || true)

        # Make can spawn intermediate child processes.
        if [ -z "$QEMU_PID" ]; then
            QEMU_PID=$(pgrep -f "^qemu-system-arm " | head -n 1 || true)
        fi

        WINDOW_ID=$(xwininfo -root -tree 2>/dev/null |
            awk '\''/"QEMU"/ {print $1; exit}'\'')

        if [ -n "$WINDOW_ID" ] && [ -n "$QEMU_PID" ]; then
            break
        fi

        if ! kill -0 "$MAKE_PID" 2>/dev/null; then
            echo "Make exited unexpectedly:"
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

    echo "QEMU PID: $QEMU_PID"
    echo "QEMU window: $WINDOW_ID"

    sleep 25

    # Verify window still exists.
    xwininfo -id "$WINDOW_ID" >/dev/null

    echo "Capturing screenshot..."

    xwd -id "$WINDOW_ID" -silent -out screenshot.xwd

    convert screenshot.xwd -strip \
        "./screenshots/screenshot_$1.png"

    identify "./screenshots/screenshot_$1.png"

    echo "Screenshot captured successfully."
' _ "$DEVICE"

echo "Done."
