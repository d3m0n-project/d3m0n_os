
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

    # Start Make in its own process group.
    setsid make run DEBUG=1 DEVICE="$1" > qemu.log 2>&1 &
    MAKE_PID=$!

    cleanup() {
        echo "Stopping emulator..."

        # Terminate the entire Make/QEMU process group.
        kill -TERM -- "-$MAKE_PID" 2>/dev/null || true

        # Give processes a moment to exit.
        sleep 2

        kill -KILL -- "-$MAKE_PID" 2>/dev/null || true

        wait "$MAKE_PID" 2>/dev/null || true
    }

    trap cleanup EXIT INT TERM

    echo "Make PID: $MAKE_PID"

    sleep 3

    echo "===== QEMU LOG ====="
    cat qemu.log || true
    echo "===================="

    echo "===== PROCESSES ====="
    ps -ef --forest | grep -E "qemu|make run" | grep -v grep || true
    echo "====================="

    echo "Waiting for QEMU window..."

    WINDOW_ID=""

    for i in $(seq 1 60); do
        echo "Checking for QEMU window ($i/60)..."

        WINDOW_TREE=$(xwininfo -root -tree 2>/dev/null || true)

        WINDOW_ID=$(printf "%s\n" "$WINDOW_TREE" |
            awk '\''tolower($0) ~ /qemu/ {print $1; exit}'\'' || true)

        if [ -n "$WINDOW_ID" ]; then
            break
        fi

        # Check whether the process group still has processes.
        if ! kill -0 -- "-$MAKE_PID" 2>/dev/null; then
            echo "Emulator process group has exited!"
            cat qemu.log || true
            exit 1
        fi

        sleep 1
    done

    if [ -z "$WINDOW_ID" ]; then
        echo "QEMU window not found!"

        echo "===== QEMU LOG ====="
        cat qemu.log || true

        echo "===== X11 WINDOWS ====="
        xwininfo -root -tree || true

        echo "===== PROCESSES ====="
        ps -ef --forest | grep -E "qemu|make run" | grep -v grep || true

        exit 1
    fi

    echo "Found QEMU window: $WINDOW_ID"

    # Give the firmware time to render.
    sleep 25

    if ! xwininfo -id "$WINDOW_ID" >/dev/null 2>&1; then
        echo "QEMU window disappeared!"
        exit 1
    fi

    echo "Capturing screenshot..."

    xwd -id "$WINDOW_ID" -silent -out screenshot.xwd

    convert screenshot.xwd -strip \
        "./screenshots/screenshot_$1.png"

    identify "./screenshots/screenshot_$1.png"

    echo "Screenshot captured successfully."

' _ "$DEVICE"

echo "Done."
