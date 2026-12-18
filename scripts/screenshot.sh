
#!/usr/bin/env bash
set -Eeuo pipefail

DEVICE="${1:?Usage: screenshot.sh DEVICE}"

mkdir -p screenshots

make disk USE_ADMIN=0

xvfb-run -a -s "-screen 0 1280x800x24" bash -c '
    set -Eeuo pipefail

    unset WAYLAND_DISPLAY
    export GDK_BACKEND=x11
    export SDL_VIDEODRIVER=x11
    export LIBGL_ALWAYS_SOFTWARE=1

    echo "X display: $DISPLAY"

    # Start QEMU in its own process group.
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

    WINDOW_FOUND=0

    for i in $(seq 1 90); do
        WINDOW_TREE=$(xwininfo -root -tree 2>/dev/null || true)

        if echo "$WINDOW_TREE" | grep -qi "qemu"; then
            WINDOW_FOUND=1
            break
        fi

        if ! kill -0 "$MAKE_PID" 2>/dev/null; then
            echo "QEMU process exited unexpectedly!"
            cat qemu.log
            exit 1
        fi

        sleep 1
    done

    if [ "$WINDOW_FOUND" -ne 1 ]; then
        echo "QEMU window not found!"
        cat qemu.log
        xwininfo -root -tree || true
        exit 1
    fi

    echo "QEMU window found."

    # Give the firmware and desktop time to render.
    sleep 25

    echo "Capturing Xvfb screen..."

    # Capture the entire virtual screen, not the QEMU window.
    import -window root -silent \
        "./screenshots/screenshot_$1.png"

    echo "Verifying screenshot..."

    identify "./screenshots/screenshot_$1.png"

    echo "Screenshot captured successfully."

' _ "$DEVICE"

echo "Done."
