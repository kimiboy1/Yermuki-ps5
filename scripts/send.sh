#!/bin/bash
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ELF="$ROOT/out/yermuki_ps5.elf"
HOST="${PS5_HOST:-192.168.0.100}"
PORT="${PS5_PORT:-9021}"
if [[ ! -f "$ELF" ]]; then
  echo "Build first: make"
  exit 1
fi
echo "-> $HOST:$PORT  ($ELF)"
socat -t 5 TCP:"$HOST:$PORT" SYSTEM:"cat '$ELF'"
echo "done"
