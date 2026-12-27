#!/usr/bin/env bash
set -euo pipefail

ulimit -n 65535

./build-release/l4_proxy >/dev/null 2>&1 &
PROXY_PID=$!
trap 'kill $PROXY_PID 2>/dev/null || true' EXIT
sleep 1

for CONNS in 50 500 2000; do
  echo "=========================================="
  echo "v0.1 Blocking Proxy | Concurrency: $CONNS"
  echo "=========================================="

  MAX_RSS=0
  MAX_THREADS=0

  (
    while kill -0 "$PROXY_PID" 2>/dev/null; do
      read -r NLWP RSS < <(ps -o nlwp=,rss= -p "$PROXY_PID" 2>/dev/null || echo "0 0")
      (( RSS > MAX_RSS )) && MAX_RSS=$RSS
      (( NLWP > MAX_THREADS )) && MAX_THREADS=$NLWP
      echo "$MAX_THREADS $MAX_RSS" > /tmp/v01_stats.tmp
      sleep 0.2
    done
  ) &
  MON_PID=$!

  wrk -t2 -c"$CONNS" -d15s --latency http://127.0.0.1:8080 || true

  kill "$MON_PID" 2>/dev/null || true
  wait "$MON_PID" 2>/dev/null || true

  if [[ -f /tmp/v01_stats.tmp ]]; then
    read -r PEAK_THREADS PEAK_RSS < /tmp/v01_stats.tmp
    printf "Peak Threads (NLWP): %s | Peak RSS: %.2f MB\n\n" "$PEAK_THREADS" "$(awk "BEGIN {print $PEAK_RSS/1024}")"
    rm -f /tmp/v01_stats.tmp
  fi

  sleep 2
done
