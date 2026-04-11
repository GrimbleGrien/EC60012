#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT_DIR"

if [ -f /etc/profile.d/pvm.sh ]; then
  # Optional for this DFS, but useful in the A3 container environment.
  # shellcheck disable=SC1091
  source /etc/profile.d/pvm.sh
fi

mkdir -p state data/ss1

echo "Starting client on configs/client.yaml"
if command -v stdbuf >/dev/null 2>&1; then
  exec stdbuf -o0 -e0 ./bin/client configs/client.yaml 2>&1 | tee state/client.log
else
  exec ./bin/client configs/client.yaml 2>&1 | tee state/client.log
fi
