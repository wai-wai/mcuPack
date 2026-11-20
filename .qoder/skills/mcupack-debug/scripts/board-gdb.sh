#!/usr/bin/env bash
# board-gdb.sh — Run a pyocd gdbserver + gdb batch session against a real MCU board,
# then reap ONLY the spawned server tree (never leave a process holding the probe).
#
# Usage: board-gdb.sh <elf> <gdb-recipe> [port] [target] [pack]
#   <elf>        firmware .elf (must exist)
#   <gdb-recipe> gdb batch file; literal token @PORT@ is replaced with [port]
#   [port]       gdbserver TCP port (default 3334)
#   [target]     pyocd target name (default stm32f103ze)
#   [pack]       CMSIS pack (default Keil.STM32F1xx_DFP.2.4.0.pack under TOOLS_ROOT)
#
# Env overrides: TOOLS_ROOT, PYOCD, GDB, QT_BIN
# Exit code = gdb's exit code (2=bad input, 3=server never came up).
# The server log path (Windows form) is printed for inspection.
set -u

ELF="${1:?usage: board-gdb.sh <elf> <gdb-recipe> [port] [target] [pack]}"
RECIPE="${2:?usage: board-gdb.sh <elf> <gdb-recipe> [port] [target] [pack]}"
PORT="${3:-3334}"
TARGET="${4:-stm32f103ze}"
TOOLS_ROOT="${TOOLS_ROOT:-E:/work/mcuPlugin/tools}"
PACK="${5:-$TOOLS_ROOT/Keil.STM32F1xx_DFP.2.4.0.pack}"
PYOCD="${PYOCD:-$TOOLS_ROOT/sdk/pyocd/pyocd.exe}"
GDB="${GDB:-$TOOLS_ROOT/sdk/gcc-12.3/bin/arm-none-eabi-gdb.exe}"
QT_BIN="${QT_BIN:-/d/Qt/6.11.3/msvc2022_64/bin}"

export PATH="$QT_BIN:$PATH"
export PYTHONUTF8=1 PYTHONIOENCODING=utf-8   # pyOCD 0.46 GBK console: avoid UnicodeEncodeError

[ -f "$ELF" ]   || { echo "FAIL: elf not found: $ELF"; exit 2; }
[ -f "$RECIPE" ]|| { echo "FAIL: recipe not found: $RECIPE"; exit 2; }
[ -f "$PYOCD" ] || { echo "FAIL: pyocd not found: $PYOCD"; exit 2; }
[ -f "$GDB" ]   || { echo "FAIL: gdb not found: $GDB"; exit 2; }

LOG="$(mktemp)"; TMP_RECIPE="$(mktemp)"
sed "s/@PORT@/$PORT/g" "$RECIPE" > "$TMP_RECIPE"

echo "[board-gdb] target=$TARGET port=$PORT elf=$ELF"
# PROBE_UID env：多探针（如 CMSIS-DAP + J-Link 同插）时 pyocd 会进交互选择，
# 无 stdin 直接 EOF 崩；钉死 uid 绕开。见 SKILL.md gotchas。
UID_ARGS=""
if [ -n "$PROBE_UID" ]; then
  UID_ARGS="--uid $PROBE_UID"
  echo "[board-gdb] probe uid=$PROBE_UID"
fi
"$PYOCD" gdbserver --target "$TARGET" --pack "$PACK" $UID_ARGS -p "$PORT" > "$LOG" 2>&1 &
SRV=$!
WINPID="$(cat /proc/$SRV/winpid 2>/dev/null || true)"

cleanup() {
  local wp="$WINPID"
  [ -n "$wp" ] || wp="$(cat /proc/$SRV/winpid 2>/dev/null || true)"
  if [ -n "$wp" ]; then
    taskkill //F //T //PID "$wp" >/dev/null 2>&1 || true
  else
    echo "[board-gdb] WARN: no winpid; killing all pyocd.exe (ensure no other pyocd session is active)"
    taskkill //F //IM pyocd.exe //T >/dev/null 2>&1 || true
  fi
  wait "$SRV" 2>/dev/null || true
  rm -f "$TMP_RECIPE"
}
trap cleanup EXIT

READY=0
for _ in $(seq 1 50); do
  if grep -qi "listening" "$LOG" 2>/dev/null; then READY=1; break; fi
  if ! kill -0 "$SRV" 2>/dev/null; then
    echo "FAIL: gdbserver exited early"; cat "$LOG"; exit 3
  fi
  sleep 0.4
done
if [ "$READY" != 1 ]; then
  echo "FAIL: gdbserver never listened on $PORT"; cat "$LOG"; exit 3
fi

echo "[board-gdb] server ready (winpid=$WINPID); running gdb recipe"
"$GDB" -batch -nx -x "$TMP_RECIPE" "$ELF" 2>&1
RC=$?
echo "[board-gdb] gdb exit=$RC; server log: $(cygpath -w "$LOG" 2>/dev/null || echo "$LOG")"
exit $RC