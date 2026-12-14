#!/usr/bin/env bash
# Runs the chaos client once per minigame against a (sanitizer) backend build and summarises
# the sanitizer reports. Each game gets a fresh backend process, so the counts are per game.
#
#   scripts/chaos-client/sanitizer-run.sh <build-dir> <log-dir> [game ...]
#   scripts/chaos-client/sanitizer-run.sh --summarize <log-dir>
#
#   <build-dir>  backend build folder holding PeopleParty-Backend, e.g. backend/build-tsan
#   <log-dir>    where per-game logs and summary.txt go, e.g. backend/build-tsan/chaos-logs
#   [game ...]   snake_case minigame keys (default: every game in the minigame registry,
#                backend/src/minigames/minigame_registry.cpp)
#   --summarize  only re-print the summary of an earlier run's logs
#
# CHAOS_ARGS overrides the client arguments (default: --players 4 --loops 2), e.g. a
# host-leave stress run: CHAOS_ARGS="--players 4 --loops 10 --host-leave every --leave-window 12"
#
# Games run in parallel, each against its own backend process on its own port (PP_PORT), so the
# report counts stay per game:
#   CHAOS_JOBS  games at once (default 4)
#   PORT_BASE   the first game's port (default 7899); game i gets PORT_BASE + i. Give two runs at
#               the same time different bases, e.g. a TSan and an ASan sweep: 17900 and 18000
#
# Summary columns: client pass/FAIL, whether the server survived, the number of TSan / ASan /
# UBSan reports, then the most frequent report sites: the first frame in our own code (backend/src)
# of each report, and for races and use-after-free the other side too (previous access / free).
set -u

ROOT=$(cd "$(dirname "$0")/../.." && pwd)

usage() {
  sed -n '2,/^set -u/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//'
  exit 2
}

# File names of our own sources, to tell our frames apart from libc++ / uWS / FlatBuffers frames
OWN=$(mktemp)
trap 'rm -f "$OWN"' EXIT
find "$ROOT/backend/src" -type f \( -name '*.cpp' -o -name '*.h' \) ! -name 'messageClass_generated.h' \
  -exec basename {} \; | sort -u > "$OWN"

# Prints the top report sites of one backend log, as "count  kind: site [<-> other side]"
report_sites() {
  awk '
    FNR == NR { own[$0] = 1; next }

    # "function (file:line)" for a frame or header line in our own code, else ""
    function site(line,   token, file, base, fn) {
      if (!match(line, /[A-Za-z0-9_.\/+-]+\.(cpp|h):[0-9]+/)) return ""
      token = substr(line, RSTART, RLENGTH)
      file = token; sub(/:[0-9]+$/, "", file)
      base = file; sub(/.*\//, "", base)
      if (!(base in own)) return ""
      fn = substr(line, 1, RSTART - 1)
      sub(/^ *#[0-9]+ +(0x[0-9a-f]+ in )?/, "", fn)
      sub(/\(.*$/, "", fn)
      sub(/ +$/, "", fn)
      sub(/.*\//, "", token)
      return (fn == "" || fn ~ /runtime error/) ? token : fn " (" token ")"
    }
    function emit() {
      if (!inrep) return
      print kind ": " (a == "" ? "?" : a) (b == "" ? "" : "  <->  " b)
      inrep = 0
    }

    /WARNING: ThreadSanitizer: |ERROR: AddressSanitizer: |runtime error: / {
      emit()
      inrep = 1; side = 1; a = ""; b = ""
      kind = $0
      if (kind ~ /ThreadSanitizer/) {
        sub(/.*ThreadSanitizer: /, "", kind); sub(/ \(pid.*$/, "", kind)
      } else if (kind ~ /AddressSanitizer/) {
        sub(/.*AddressSanitizer: /, "", kind); sub(/ on .*$/, "", kind)
      } else {
        kind = "ubsan"; a = site($0)
      }
      next
    }
    inrep && /^  Previous |freed by thread/ { side = 2; next }
    inrep && /previously allocated by/ { side = 3; next }
    inrep && /^SUMMARY:/ { emit(); next }
    inrep && /#[0-9]+ / {
      s = site($0)
      if (s == "") next
      if (side == 1 && a == "") a = s
      else if (side == 2 && b == "") b = s
    }
    END { emit() }
  ' "$OWN" "$1" | sort | uniq -c | sort -rn | head -8 | sed 's/^/    /'
}

count() { grep -c -- "$1" "$2" 2>/dev/null || true; }

header() { printf '%-17s %-6s %-7s %5s %5s %6s\n' game client server tsan asan ubsan; }

row() { # game client server log
  printf '%-17s %-6s %-7s %5s %5s %6s\n' "$1" "$2" "$3" \
    "$(count 'WARNING: ThreadSanitizer:' "$4")" \
    "$(count 'ERROR: AddressSanitizer:' "$4")" \
    "$(count 'runtime error:' "$4")"
}

# --- summarize mode ---------------------------------------------------------------------------
if [ "${1:-}" = "--summarize" ]; then
  [ $# -eq 2 ] || usage
  LOGS=$(cd "$2" && pwd) || exit 2
  header
  for log in "$LOGS"/*.log; do
    case "$log" in *.chaos.log) continue ;; esac
    game=$(basename "$log" .log)
    grep -q '] PASS' "$LOGS/$game.chaos.log" 2>/dev/null && client=pass || client=FAIL
    row "$game" "$client" "-" "$log"
    grep -h 'FAIL' "$LOGS/$game.chaos.log" 2>/dev/null | sed 's/^/    /'
    report_sites "$log"
  done
  exit 0
fi

# --- run mode ---------------------------------------------------------------------------------
[ $# -ge 2 ] || usage

# A sleeping Mac freezes the backend and the client and makes every game time out: keep it awake
if command -v caffeinate > /dev/null && [ -z "${PP_CAFFEINATED:-}" ]; then
  PP_CAFFEINATED=1 exec caffeinate -ims "$0" "$@"
fi

BUILD=$(cd "$1" && pwd) || exit 2
mkdir -p "$2"
LOGS=$(cd "$2" && pwd)
shift 2
if [ $# -gt 0 ]; then
  GAMES=("$@")
else
  # Every registered minigame, one {.key = "..."} entry per line (comment lines skipped). A plain
  # word-split array: macOS's bash 3.2 has no mapfile, and keys are snake_case words.
  REGISTRY="$ROOT/backend/src/minigames/minigame_registry.cpp"
  GAMES=($(grep -v '^[[:space:]]*//' "$REGISTRY" | sed -n 's/.*{[[:space:]]*\.key[[:space:]]*=[[:space:]]*"\([a-z0-9_]*\)".*/\1/p'))
  if [ ${#GAMES[@]} -eq 0 ]; then
    echo "no minigames found in $REGISTRY" >&2
    exit 2
  fi
fi
read -r -a CLIENT_ARGS <<< "${CHAOS_ARGS:---players 4 --loops 2}"
JOBS=${CHAOS_JOBS:-4}
PORT_BASE=${PORT_BASE:-7899}

if [ ! -x "$BUILD/PeopleParty-Backend" ]; then
  echo "no PeopleParty-Backend in $BUILD" >&2
  exit 2
fi

port_in_use() { (exec 3<>"/dev/tcp/127.0.0.1/$1") 2>/dev/null; }

# Game i listens on PORT_BASE + i: check them all before starting anything
for i in "${!GAMES[@]}"; do
  if port_in_use $((PORT_BASE + i)); then
    echo "port $((PORT_BASE + i)) is already in use: stop the other backend first, or set PORT_BASE" >&2
    exit 2
  fi
done

# Keep going after a report so one run collects everything (ASan needs -fsanitize-recover=address,
# which PP_SANITIZER=address adds). LeakSanitizer isn't supported on Apple silicon.
export TSAN_OPTIONS="halt_on_error=0 ${TSAN_OPTIONS:-}"
export ASAN_OPTIONS="halt_on_error=0 detect_leaks=0 ${ASAN_OPTIONS:-}"
export UBSAN_OPTIONS="print_stacktrace=1 ${UBSAN_OPTIONS:-}"

# One game against its own backend. Writes the game's summary lines to <game>.row and exits
# non-zero when the client failed.
run_game() { # game port
  local game=$1 port=$2
  local log="$LOGS/$game.log"
  (cd "$ROOT/backend" && PP_PORT=$port exec "$BUILD/PeopleParty-Backend" > "$LOGS/$game.stdout" 2> "$log") &
  local pid=$!

  for _ in $(seq 100); do
    port_in_use "$port" && break
    sleep 0.2
  done

  (cd "$ROOT" && npm run --silent chaos -- --url "ws://localhost:$port" --game "$game" "${CLIENT_ARGS[@]}") \
    > "$LOGS/$game.chaos.log" 2>&1
  local client=$?
  sleep 1

  local server
  if kill -0 "$pid" 2>/dev/null; then
    server=alive
    kill "$pid"
  else
    server=DEAD
  fi
  wait "$pid" 2>/dev/null

  local result
  [ "$client" -eq 0 ] && result=pass || result=FAIL
  {
    row "$game" "$result" "$server" "$log"
    [ "$client" -ne 0 ] && grep -h 'FAIL' "$LOGS/$game.chaos.log" | sed 's/^/    /'
    report_sites "$log"
  } > "$LOGS/$game.row"
  echo "  $game: $result (port $port)" >&2
  [ "$client" -eq 0 ]
}

# Start the games, at most JOBS at once. bash 3.2 (macOS) has no `wait -n`, so poll the pids.
PIDS=()
running() {
  local count=0 p
  for p in ${PIDS[@]+"${PIDS[@]}"}; do
    kill -0 "$p" 2>/dev/null && count=$((count + 1))
  done
  echo "$count"
}

echo "running ${#GAMES[@]} games, $JOBS at once, ports $PORT_BASE-$((PORT_BASE + ${#GAMES[@]} - 1))" >&2
for i in "${!GAMES[@]}"; do
  while [ "$(running)" -ge "$JOBS" ]; do sleep 1; done
  rm -f "$LOGS/${GAMES[$i]}.row"
  run_game "${GAMES[$i]}" $((PORT_BASE + i)) &
  PIDS+=($!)
done

FAILED=0
for p in "${PIDS[@]}"; do
  wait "$p" || FAILED=1
done

# The summary in game order, as a sequential run printed it
SUMMARY="$LOGS/summary.txt"
header | tee "$SUMMARY"
for game in "${GAMES[@]}"; do
  if [ -f "$LOGS/$game.row" ]; then
    tee -a "$SUMMARY" < "$LOGS/$game.row"
  else
    echo "$game: no result (the runner itself failed)" | tee -a "$SUMMARY"
    FAILED=1
  fi
done

echo "logs: $LOGS" | tee -a "$SUMMARY"
exit $FAILED
