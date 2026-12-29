#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Runs the server on this machine with an empty database and lets two made-up phones use it.
# Usage: scripts/friends.sh <services test program>
set -euo pipefail
tests=$(realpath "$1")
cd "$(dirname "$0")/../server"
state=$(mktemp -d)
wrangler() { WRANGLER_SEND_METRICS=false npx --yes wrangler "$@"; }
trap '[ -z "${server:-}" ] || kill -- "-$server" 2>/dev/null || true; wait 2>/dev/null || true; rm -r "${state:?}"' EXIT

wrangler d1 migrations apply hermes --local --persist-to "$state" >"$state/log" 2>&1 || { cat "$state/log"; exit 1; }
export HERMES_ADA HERMES_BO HERMES_SERVER=http://127.0.0.1:8799
HERMES_ADA=$(printf 'a%.0s' {1..43}) HERMES_BO=$(printf 'b%.0s' {1..43})
later=$(($(date +%s) * 1000 + 86400000))
# The server keeps only the hash of a sign-in.
sql="INSERT INTO account(id, email, created) VALUES(1, 'ada@example.com', 0), (2, 'bo@example.com', 0);"
n=0
for token in "$HERMES_ADA" "$HERMES_BO"; do
  n=$((n + 1))
  sql+="INSERT INTO session VALUES('$(node -e "$(cat <<'JS'
import('./src/worker.js').then(async m => {
  const bytes = new Uint8Array(await crypto.subtle.digest('SHA-256', new TextEncoder().encode(process.argv[1])));
  console.log(m.hex ? m.hex(bytes) : Buffer.from(bytes).toString('hex'));
});
JS
)" "$token")', $n, $later);"
done
wrangler d1 execute hermes --local --persist-to "$state" --command "$sql" >"$state/log" 2>&1 || { cat "$state/log"; exit 1; }
WRANGLER_SEND_METRICS=false setsid npx --yes wrangler dev --local --persist-to "$state" --port 8799 >"$state/log" 2>&1 &
server=$!
for _ in $(seq 60); do curl -s -o /dev/null "$HERMES_SERVER/v1/me" && break; sleep 0.5; done
QT_QPA_PLATFORM=offscreen "$tests" "[.server]" || { tail -30 "$state/log"; exit 1; }
