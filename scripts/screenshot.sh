
#!/usr/bin/env bash
set -euo pipefail

DEVICE="${1:?Usage: screenshot.sh DEVICE}"

printf "\033[35mBuilding Screenshot for DEVICE=%s\033[0m\n\n" "$DEVICE"

mkdir -p screenshots

# prepare disk
make disk USE_ADMIN=0

# emulate + screenshot
xvfb-run -a bash -c '
  set -e

  DEVICE="$1"

  make run DEBUG=1 DEVICE="$DEVICE" &
  QEMU_PID=$!

  cleanup() {
    kill "$QEMU_PID" 2>/dev/null || true
    wait "$QEMU_PID" 2>/dev/null || true
  }

  trap cleanup EXIT

  sleep 30

  xwd -root -silent -out screenshot.xwd
  convert screenshot.xwd "./screenshots/screenshot_${DEVICE}.png"
' _ "$DEVICE"

echo "Screenshot generated successfully."
