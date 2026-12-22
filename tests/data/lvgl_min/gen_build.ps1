# Copyright (C) 2026 mcuPlugin project
# SPDX-License-Identifier: GPL-3.0-or-later
# LVGL integration gate: generate a full project via CLI (--lvgl), then
# real cross-compile it. Verifies collected assets + minimal lv_conf.h
# (64K RAM fit) + rendered port driver link end-to-end.
# Pure ASCII messages (PowerShell 5.1 reads UTF-8 scripts as GBK otherwise).
param([string]$ScriptDir = '')
$ErrorActionPreference = 'Stop'
if (-not $ScriptDir) { $ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path }
$repo = (Resolve-Path (Join-Path $ScriptDir '..\..\..')).Path
$build = Join-Path $repo 'build'
# 独立运行（不经 build.ps1）时补默认 tools 根，避免资产根解析成 ./sdk/lvgl。
if (-not $env:MCUPACK_TOOLS_ROOT) { $env:MCUPACK_TOOLS_ROOT = Join-Path $repo 'tools' }
$env:PATH = (Join-Path $build 'src') + ';D:\Qt\6.11.3\msvc2022_64\bin;D:\Qt\Tools\Ninja;' + $env:PATH
$gen = Join-Path $build 'src\mcupack_gen.exe'
$pack = Join-Path $repo 'tests\data\packs\mini-f1.pack'
$gcc = Join-Path $repo 'tools\sdk\gcc-12.3'
$tchain = Join-Path $repo 'cmake\arm-none-eabi.cmake'
$cmsis = Join-Path $repo 'tools\sdk\cmsis\Include'
$out = Join-Path $env:TEMP 'mcupack-lvgl-gen'
if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out -Recurse -Force }

Write-Host '[lvgl-gen] CLI generate LVGL 8.3.11 (64x64/16bit) ...' -ForegroundColor Cyan
& $gen $pack --device STM32F103ZET6 --out $out --template reg --gcc $gcc `
    --toolchain $tchain --cmsis $cmsis --hse 8000000 --force `
    --lvgl 8.3.11:64:64:16:1 2>&1 | Out-String -Width 200 | Write-Host
if ($LASTEXITCODE -ne 0) { throw "CLI generate failed: $LASTEXITCODE" }

$cfg = Join-Path $out 'src\lvgl\lv_conf.h'
$port = Join-Path $out 'src\lvgl\lvgl_port.c'
$agg = Join-Path $out 'src\lvgl\lvgl.h'
if (-not (Test-Path -LiteralPath $cfg)) { throw 'Generated project missing lv_conf.h' }
if (-not (Test-Path -LiteralPath $port)) { throw 'Generated project missing lvgl_port.c' }
if (-not (Test-Path -LiteralPath $agg)) { throw 'Generated project missing lvgl.h' }
$srcCount = (Get-ChildItem (Join-Path $out 'src\lvgl\src') -Recurse -Filter '*.c').Count
if ($srcCount -lt 180) { throw "LVGL source assets incomplete: $srcCount" }
Write-Host "[lvgl-gen] assets present: $srcCount sources + lv_conf.h + port" -ForegroundColor Green

$cmake = 'D:\Qt\Tools\CMake_64\bin\cmake.exe'
Push-Location $out
try {
    Write-Host '[lvgl-gen] cmake configure ...' -ForegroundColor Cyan
    & $cmake --preset debug 2>&1 | Out-String -Width 200 | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed: $LASTEXITCODE" }
    Write-Host '[lvgl-gen] cmake build ...' -ForegroundColor Cyan
    & $cmake --build --preset debug --parallel 2 2>&1 | Out-String -Width 200 | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "cmake build failed: $LASTEXITCODE" }
} finally { Pop-Location }
Write-Host '[lvgl-gen] REAL CROSS-COMPILE OK (64K RAM fit)' -ForegroundColor Green
