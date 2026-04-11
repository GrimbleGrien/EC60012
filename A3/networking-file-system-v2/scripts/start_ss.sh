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

echo "Starting SS on configs/ss.yaml"
exec ./bin/ss configs/ss.yaml 2>&1 | tee state/ss.log
