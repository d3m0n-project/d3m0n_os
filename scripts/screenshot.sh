
#!/usr/bin/env bash
set -Eeuo pipefail

DEVICE="${1:?Usage: screenshot.sh DEVICE}"

mkdir -p screenshots

make disk USE_ADMIN=0

xvfb-run -a bash -c '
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

    WINDOW_ID=""

    for i in $(seq 1 90); do
        WINDOW_TREE=$(xwininfo -root -tree 2>/dev/null || true)

        WINDOW_ID=""
        while IFS= read -r WINDOW_LINE; do
            [[ "${WINDOW_LINE,,}" == *qemu* ]] || continue

            CANDIDATE_ID=""
            read -r CANDIDATE_ID _ <<< "$WINDOW_LINE"
            WINDOW_INFO=$(xwininfo -id "$CANDIDATE_ID" 2>/dev/null || true)

            WINDOW_CLASS=""
            WINDOW_MAP_STATE=""
            WINDOW_WIDTH=0
            WINDOW_HEIGHT=0
            while IFS= read -r INFO_LINE; do
                case "$INFO_LINE" in
                    *"Class:"*) read -r _ WINDOW_CLASS <<< "$INFO_LINE" ;;
                    *"Map State:"*) read -r _ _ WINDOW_MAP_STATE <<< "$INFO_LINE" ;;
                    *"Width:"*) read -r _ WINDOW_WIDTH <<< "$INFO_LINE" ;;
                    *"Height:"*) read -r _ WINDOW_HEIGHT <<< "$INFO_LINE" ;;
                esac
            done <<< "$WINDOW_INFO"

            if [[ "$WINDOW_CLASS" == "InputOutput" &&
                  "$WINDOW_MAP_STATE" == "IsViewable" &&
                  "$WINDOW_WIDTH" -gt 10 &&
                  "$WINDOW_HEIGHT" -gt 10 ]]; then
                WINDOW_ID="$CANDIDATE_ID"
                break
            fi
        done <<< "$WINDOW_TREE"

        if [[ -n "$WINDOW_ID" ]]; then
            echo "Found QEMU window: $WINDOW_ID"
            break
        fi

        if ! kill -0 "$MAKE_PID" 2>/dev/null; then
            echo "QEMU process exited unexpectedly!"
            cat qemu.log
            exit 1
        fi

        sleep 1
    done

    if [[ -z "$WINDOW_ID" ]]; then
        echo "QEMU window not found!"
        cat qemu.log
        xwininfo -root -tree || true
        exit 1
    fi

    echo "QEMU window found."
    xwininfo -id "$WINDOW_ID"
    sleep 15

    echo "Capturing window..."
    xwd -silent -id "$WINDOW_ID" |
        magick xwd:- "./screenshots/screenshot_$1.png"

    echo "Verifying screenshot..."
    identify "./screenshots/screenshot_$1.png"
    echo "Screenshot captured successfully."
' _ "$DEVICE"

echo "Done."
