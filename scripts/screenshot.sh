
#!/usr/bin/env bash
set -Eeuo pipefail

DEVICE="${1:?Usage: screenshot.sh DEVICE}"

mkdir -p screenshots

make disk USE_ADMIN=0

xvfb-run -a -s "-screen 0 1280x800x24" bash -c '
    set -Eeuo pipefail

    unset WAYLAND_DISPLAY
    export SDL_VIDEODRIVER=x11

    echo "X display: $DISPLAY"

    setsid make run DEBUG=1 DEVICE="$1" QEMU_DISPLAY=gtk > qemu.log 2>&1 &
    MAKE_PID=$!

    cleanup() {
        echo "Stopping emulator..."
        kill -TERM -- "-$MAKE_PID" 2>/dev/null || true
        sleep 2
        kill -KILL -- "-$MAKE_PID" 2>/dev/null || true
        wait "$MAKE_PID" 2>/dev/null || true
    }

    trap cleanup EXIT INT TERM

    echo "Waiting for QEMU window..."

    WINDOW_ID=""

    for i in $(seq 1 90); do
        WINDOW_ID=$(
            xwininfo -root -tree 2>/dev/null |
            awk '\''tolower($0) ~ /qemu/ {print $1; exit}'\'' || true
        )

        if [ -n "$WINDOW_ID" ]; then
            break
        fi

        if ! kill -0 "$MAKE_PID" 2>/dev/null; then
            echo "Make process exited!"
            cat qemu.log
            exit 1
        fi

        sleep 1
    done

    if [ -z "$WINDOW_ID" ]; then
        echo "QEMU window not found!"
        cat qemu.log
        xwininfo -root -tree || true
        exit 1
    fi

    echo "Found QEMU window: $WINDOW_ID"

    sleep 25

    xwininfo -id "$WINDOW_ID" >/dev/null

    echo "Capturing screenshot..."
    xwd -id "$WINDOW_ID" -silent -out screenshot.xwd
    convert screenshot.xwd -strip "./screenshots/screenshot_$1.png"
    identify "./screenshots/screenshot_$1.png"

    echo "Screenshot captured successfully."
' _ "$DEVICE"

echo "Done."
