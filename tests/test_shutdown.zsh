#!/usr/bin/env zsh
set -euo pipefail

BINARY="${1:-./build/buffer_with_shutdown}"
LOG_FILE=$(mktemp)
trap 'rm -f "$LOG_FILE"' EXIT

# 1. Start the binary in the background
"$BINARY" > "$LOG_FILE" 2>&1 &
PID=$!

# Wait 1.2s so the 100-item buffer fills up, then send SIGINT
sleep 0.2
kill -INT "$PID"

# 3. Wait for graceful exit and verify exit code is 0
wait "$PID"
cat "$LOG_FILE"

# 4. Verify shutdown message and accounting: Produced == Processed + Discarded
grep -q "Shutdown signal received!" "$LOG_FILE"

SUMMARY=$(grep "Summary ->" "$LOG_FILE")
PRODUCED=$(echo "$SUMMARY" | sed -E 's/.*Produced: ([0-9]+).*/\1/')
PROCESSED=$(echo "$SUMMARY" | sed -E 's/.*Processed: ([0-9]+).*/\1/')
DISCARDED=$(echo "$SUMMARY" | sed -E 's/.*Discarded: ([0-9]+).*/\1/')

if (( PRODUCED <= 0 || PRODUCED != PROCESSED + DISCARDED )); then
    echo "[FAIL] Accounting mismatch: Produced=$PRODUCED, Processed=$PROCESSED, Discarded=$DISCARDED"
    exit 1
fi

echo "[PASS] Graceful shutdown verified (Produced=$PRODUCED, Processed=$PROCESSED, Discarded=$DISCARDED)"

