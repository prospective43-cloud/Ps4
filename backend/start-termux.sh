#!/data/data/com.termux/files/usr/bin/bash
set -euo pipefail

ROOT="$(cd "$(dirname "$0")" && pwd)"
cd "$ROOT"

: "${PORT:=8787}"
: "${HOST:=0.0.0.0}"
: "${NOVA_DISCOVERY_PORT:=8788}"
: "${NOVA_DATA_DIR:=$HOME/.nova-data}"
: "${NOVA_DISCOVERY_ENABLED:=1}"

# Optional private configuration for AI/API provider keys.
if [ -f "$HOME/.nova.env" ]; then
  set -a
  # shellcheck disable=SC1090
  . "$HOME/.nova.env"
  set +a
fi

mkdir -p "$NOVA_DATA_DIR"
if [ ! -s "$NOVA_DATA_DIR/device-token.txt" ]; then
  openssl rand -hex 24 > "$NOVA_DATA_DIR/device-token.txt"
  chmod 600 "$NOVA_DATA_DIR/device-token.txt"
fi
chmod 600 "$NOVA_DATA_DIR/device-token.txt"
export NOVA_TOKEN="$(cat "$NOVA_DATA_DIR/device-token.txt")"
export PORT HOST NOVA_DISCOVERY_PORT NOVA_DATA_DIR NOVA_DISCOVERY_ENABLED

if command -v termux-wake-lock >/dev/null 2>&1; then
  termux-wake-lock || true
fi

echo "NOVA NEXUS listening at http://127.0.0.1:$PORT"
echo "LAN discovery: UDP $NOVA_DISCOVERY_PORT"
echo "Phone admin token: $NOVA_TOKEN"
echo "Keep this token private. On the phone open /ai and paste it into NOVA PHONE ADMIN TOKEN."
echo "The PS4 can discover this phone automatically when you press R1 in NOVA."
echo "Press Ctrl+C to stop. Run termux-wake-unlock afterwards if desired."
exec node server.mjs
