#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
make
mkdir -p results
./bin/server --host 127.0.0.1 --port 5005 &
server_pid=$!
trap 'kill "$server_pid" 2>/dev/null || true' EXIT
sleep 0.3
./bin/client --server 127.0.0.1 --port 5005 --count 10 --client-id local1 --output results/local1.csv
