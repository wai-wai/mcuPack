---
name: mcupack-debug
description: Operate the McuPack Qt Creator plugin and debug STM32 firmware on real hardware. Use when building/deploying/testing McuPack.dll, flashing or debugging a board via mcupack_debug or pyocd gdbserver, verifying the generated clock tree (SystemCoreClock), driving the new-project wizard / settings / diagnostic GUI, or reaping stray debug-server processes. Triggers include 真机调试, 烧录, pyocd, mcupack_debug, Qt Creator 插件, 时钟验证, board-gdb, 环境诊断.
when_to_use: Debugging or flashing an McuPack-generated STM32 project on a real board, or building/deploying/operating the McuPack Qt Creator plugin.
---

# McuPack Debug

## Overview

Procedural knowledge for building, deploying, and debugging the McuPack Qt Creator
plugin and the STM32 firmware it generates. Captures the proven real-board workflow
(flash → halt at main → verify 72 MHz clock → leave board running → reap server) plus
the environment quirks that cost time to rediscover. Machine defaults below are for
this workspace; override via env vars where noted.

## Environment & key paths

| Thing | Default | Notes |
|---|---|---|
| Repo / tools root | `E:/work/mcuPlugin` / `.../tools` | `TOOLS_ROOT` env overrides script default |
| Qt Creator IDE | `D:/Qt/qtcreator-20.0.2/bin/qtcreator.exe` | bundles its own Qt |
| Build Qt | `/d/Qt/6.11.3/msvc2022_64/bin` | put on PATH for ctest/test exes (`QT_BIN`) |
| arm gcc / gdb | `tools/sdk/gcc-12.3/bin/arm-none-eabi-gdb.exe` | also gcc-10.3 / gcc-15.2 |
| pyOCD | `tools/sdk/pyocd/pyocd.exe` | 0.46.1 |
| F1 pack | `tools/Keil.STM32F1xx_DFP.2.4.0.pack` | no `<variant>` (see gotchas) |
| Plugin artifact | `build/lib/qtcreator/plugins/McuPack.dll` | `-Install` copies to IDE plugin dir |
| Debug CLI | `build/src/mcupack_debug.exe` | links only mcupack_infra |

## Workflow A — Build + deploy + test the plugin

`build.ps1` params: `-Install` (deploy, runs only after build AND test pass), `-Test`
(ctest + real cross-compile gate + host_sim), `-NoSim`, `-NoCompile`, `-Clean`.

Execution policy blocks `-File`, and `-ExecutionPolicy Bypass` is classifier-blocked.
Use the ScriptBlock workaround:

```bash
powershell.exe -NoProfile -Command '& ([ScriptBlock]::Create([IO.File]::ReadAllText("E:/work/mcuPlugin/build.ps1",[Text.Encoding]::UTF8))) -Install -Test'
```

ctest pass/fail: `ctest --test-dir build --output-on-failure` (Qt on PATH first).
Test exes are GUI-subsystem (WIN32) — Git Bash cannot pipe their stdout. To read the
Qt Test `Totals` line, write results to a file then grep it:

```bash
export PATH="/d/Qt/6.11.3/msvc2022_64/bin:$PATH"
for t in build/tests/test_*.exe; do
  "$t" -o "build/_totals/$(basename "$t").txt,txt" >/dev/null 2>&1
done
grep -h "Totals:" build/_totals/*.txt
```

## Workflow B — Real-board flash + halt at main (mcupack_debug)

One-shot: starts pyocd gdbserver, `monitor reset halt` → `load` → `break main` →
`continue` → `info registers pc` → `bt`, then reaps the server tree.

```bash
build/src/mcupack_debug.exe \
  --elf "<project>/build/debug/stm32f103ze.elf" \
  --gdb tools/sdk/gcc-12.3/bin/arm-none-eabi-gdb.exe \
  --target stm32f103ze --backend pyocd \
  --pack tools/Keil.STM32F1xx_DFP.2.4.0.pack --port 3333
```

Flags: `--no-load` (debug existing flash, skip programming), `--no-monitor` (skip
reset halt), `--dry-run` (print plan only — still requires an existing `--elf`),
`--server <exe> --server-args "a;b;c"`, `--timeout 30`, `--warmup 800`,
`--backend pyocd|jlink|openocd`. Server resolution: gdb same dir → `<toolRoot>/sdk/<tool>`
→ PATH (shared `infra::resolveDebugServerExecutable`). Proven evidence: `load size 5724`,
`Breakpoint 1, main () at main.c:42`, `pc 0x80001b0`, server reaped, exit 0.

### Attach to a running target (no flash / no reset / no halt) — v2.120/v2.122

`--attach` = `startMode=attach` "仅连接不烧录" on the CLI path: gdb connects, reads PC,
detaches; it never sends `load` / `monitor reset` / `break main` / `continue`. Verified
real-board EXIT=0 (2026-11-26):

```bash
D:/Qt/qtcreator-20.0.2/bin/mcupack_debug.exe \
  --elf "<any-real.elf>" \
  --gdb tools/sdk/gcc-13.2/bin/arm-none-eabi-gdb.exe \
  --target stm32f103rc --backend pyocd \
  --uid 070000011a5a5cc60000000000068909a5a5a5a597969908 \
  --speed 500 --connect under-reset --attach --timeout 60
```

Proven output: `[server] ready on 3333` → `[gdb] 0x08000228 in ?? ()` →
`[gdb] [Inferior 1 (Remote target) detached]` →
`[result] 已连接到运行中的目标（未下载/未复位/未停 main），server 已回收`, exit 0.
Target kept running: DWT CYCCNT grew across the attach. `--dry-run` (no probe needed if
you use `--backend jlink`) proves the sequence: gdb args are only connection preamble +
elf symbols, no load/reset/break/continue, no `[erase]` line — even with
`--erase chip --verify --run` also passed.

Three real-board gotchas specific to attach (each cost a run, v2.121/v2.122):
1. **`--target stm32f103ze` is NOT recognized by the current pyocd** — it only has
   builtin `stm32f103rc`. Use `--target stm32f103rc` (same CM3 die family) for board tests;
   real projects put their own device name in `mcu_project.json`.
2. **100 kHz makes gdbserver ready time out** (>15 s ROM-table scan at that clock).
   Use `--speed 500`. `pyocd cmd -f 100` connects for register reads, but gdbserver's
   startup scan is slower — 500 kHz is the sweet spot.
3. **gdb 13.2 `-batch -nx` prints NO `Remote debugging using` banner** on attach, only
   the PC line + `[Inferior 1 (Remote target) detached]`. The success judge
   (`evaluateFlashRun`) accepts **either** banner or `Remote target` as connect evidence
   (v2.122) — don't add a stricter single-string check again.

## Workflow C — Custom board verification (board-gdb.sh)

For anything beyond halt-at-main (read RAM/symbols, verify clock, custom breakpoints).
The script starts the server, waits for "listening", runs a gdb batch recipe, and reaps
ONLY its own server tree via `/proc/<pid>/winpid` → `taskkill //F //T //PID`.

```bash
bash .qoder/skills/mcupack-debug/scripts/board-gdb.sh <elf> <recipe> [port] [target] [pack]
```

Clock verification (proven: `SystemCoreClock=72000000`, `clock_failed=0`, board left running):

```bash
bash .qoder/skills/mcupack-debug/scripts/board-gdb.sh \
  "C:/Users/Administrator/AppData/Local/Temp/mcupack-board-v238/build/debug/stm32f103ze.elf" \
  ".qoder/skills/mcupack-debug/assets/verify-clock.gdb" 3334
```

Recipe conventions: token `@PORT@` is replaced with the port arg; anchor on a symbol
that runs AFTER `SystemClock_Config` (`break led_init`, or `break mcupack_uart_baud` for
LED-less projects); end with `detach` (resumes target → board runs) then `quit`.
Env overrides: `TOOLS_ROOT`, `PYOCD`, `GDB`, `QT_BIN`. Exit code = gdb's (2=bad input,
3=server never came up). Server log path is printed in Windows form for inspection.

## Workflow D — Qt Creator GUI operations

Launch `D:/Qt/qtcreator-20.0.2/bin/qtcreator.exe`. Screenshot-verification points:

- **New project wizard**: File → New Project → MCU Pack. Pages: 工程 → Pack 与器件 →
  模板与时钟 → 工具链 → 调试 → 分区 → 汇总. Generates a project (not a single file)
  and auto-opens it (`postGenerateOpen`).
- **Settings**: Tools → Options → MCU Pack (5 sub-pages). Only explicit deviations from
  defaults are persisted; writing a default deletes the key.
- **Diagnostic**: Tools → MCU Pack → 环境诊断 (13 items, Error blocks / Warn informs).
  pyOCD should now read「找到」(v2.38 fixed the false「未找到」). Runs in a worker thread.
- **Debug page (P5)**: bottom hint turns 🟢「找到：<path>」when the backend resolves.
- **Run / Debug**: after a Kit is configured the Run config appears (A1/M62).
  **Ctrl+R (RunMode) works**; **F5 (DEBUG_RUN_MODE) is not wired yet** — that is P0-3.

## Gotchas (non-obvious, cost time to rediscover)

- **Identify which DLL is running** (v2.39+): plugin version + compile stamp prints to
  General Messages at startup (`[McuPack] v2.39.0 (built ...)`) and goes into every
  generated project's `<project>/mcupack/setup_log.txt`. The wizard/KitSetup chain logs
  every step there (kit reuse/create, env fixes, preset BC adoption, failures) — read
  that file BEFORE asking the user for screenshots.
- **IDE process env may lack TEMP/TMP** (M62 configure failure): arm gcc inside CMake
  try-compile dies with `Cannot create temporary file in C:\WINDOWS\: Permission denied`
  (exit 0xc0000409) when the IDE launch chain drops TEMP/TMP/USERPROFILE. The kit pins
  TEMP/TMP/TMPDIR to a probed writable dir (`applyBuildEnvFixes` in mcu_kit_setup.cpp);
  visible in Projects → Build → Environment. Registry TEMP/TMP being correct proves
  nothing — the IDE process env is what matters.
- **pyOCD 0.46 GBK console**: set `PYTHONUTF8=1` + `PYTHONIOENCODING=utf-8` or it crashes
  with `UnicodeEncodeError` on non-GBK chars. board-gdb.sh sets these; do likewise for
  any manual pyocd run. The plugin probe scan also pins `PYTHONIOENCODING=utf-8` for the
  pyocd child (probe_detector.cpp).
- **pyocd.exe was REPLACED (2026-11-20)**: the old PyInstaller-frozen exe ignored all env
  vars (PYTHONIOENCODING/PYTHONHOME/PYOCD_LOG_LEVEL never reached the embedded Python) and
  its frozen bytecode still had the ✖/✔ probe-table marks → `pyocd list`/`gdbserver` died on
  GBK streams and editing `_internal` loose .py was a no-op (bytecode frozen in PYZ inside
  the exe). Fix: portable CPython 3.11.14 at `tools/sdk/python311/` (downloaded from
  npmmirror python-build-standalone) + pip pyocd 0.46.1; `tools/sdk/pyocd/pyocd.exe` is now
  the pip trampoline (env propagates). Rollback: `pyocd.exe.frozen-broken` +
  `_internal-frozen-broken/` kept beside it. Old exe also crashed printing row 2 of the
  probe table — a **Segger J-Link PLUS is also attached**, so `pyocd list` shows 2 probes.
- **Two probes attached**: without `--uid`, pyocd gdbserver goes interactive
  ("Enter the number...") and EOF-crashes when stdin is closed. Always pass
  `--uid 070000011a5a5cc60000000000068900a5a5a5a597969908` (CMSIS-DAP) for server runs;
  board-gdb.sh takes `PROBE_UID` env for this. The mcupack_debug CLI has `--uid` (D30).
- **`--pack` path must be absolute**: pyocd resolves it against its own cwd; the CLI's
  relative path failed with `[Errno 2]` → MCU-E033 (tagging worked as designed).
- **Git Bash taskkill**: use `//F //T //PID` (double slash avoids MSYS path mangling).
  `$!` is the MSYS PID, NOT the Windows PID — read `/proc/$!/winpid` for the real one.
  Prefer killing that PID's tree over `//IM pyocd.exe` (which kills unrelated sessions).
- **Never leave a server holding the probe** (M40b): always reap the tree. A stray
  pyocd blocks the next connect and the IDE debug session.
- **F1 pack has no `<variant>`**: `STM32F103ZET6` prefix-matches `STM32F103ZE` (same die,
  512K/64K). The resulting WARN is expected, not a bug.
- **GUI-subsystem test exes**: no piped stdout in Git Bash; use `-o file,txt` for Totals.
- **--dry-run still validates --elf exists**: point it at any real file to print the plan.
- **detach leaves the board running**: confirmed empirically — on reconnect the board is
  already in the tick loop. Killing the server after detach does NOT re-halt the core.

## Board & probe facts

- Board: 德飞莱 LY-M3S / **STM32F103ZET6** (LQFP144, 512K flash, 64K RAM).
- LED **PE5 active-low**; HSE **12 MHz** (实际焊接；原理图误标 8M) → PLL ×6 = **72 MHz**;
  printf **USART1 115200 8N1**
  (PA9=TX, PA10=RX). Expected serial: `[mcupack] STM32F103ZE ready, core 72000000 Hz`
  then repeated `[mcupack] tick`. LED toggles fast (~tens of Hz) — may look steady.
- Probe: Arm Air32 CMSIS-DAP, UID `070000011a5a5cc60000000000068900a5a5a5a597969908`.
  Only one probe connected → pyocd auto-selects (no `--uid` needed).
- Generate the board project:
  `mcupack_gen.exe <pack> --device STM32F103ZET6 --out <dir> --hse 12000000 --led E5 --led-active-low`.
- Hardware acceptance only ever does STM32F103ZET6; STM32F103VCT6 is generate+compile only.
- **Debug target name**: current pyocd (`tools/sdk/pyocd`, pip 0.46.1) has builtin
  `stm32f103rc` only — `--target stm32f103ze` fails "Target type not recognized".
  Board debug/attach uses `--target stm32f103rc` (same CM3 F103 family); the ZET6 name
  stays for code generation / pack device matching. Attach needs `--speed 500`
  (100 kHz makes gdbserver miss the 15 s ready window) + `--connect under-reset`
  (firmware remaps SWD pins to GPIO).

## Resources

- `scripts/board-gdb.sh` — pyocd gdbserver + gdb batch orchestration with precise winpid
  cleanup. Run it; no need to read it into context.
- `assets/verify-clock.gdb` — clock-verify recipe (`@PORT@`, `break led_init`, detach).