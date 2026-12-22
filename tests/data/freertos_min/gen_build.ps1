# Copyright (C) 2026 mcuPlugin project
# SPDX-License-Identifier: GPL-3.0-or-later
# FreeRTOS integration gate: generate a full project via CLI (--freertos), then
# real cross-compile it. Verifies collected assets + vector remapping link.
# Pure ASCII messages (PowerShell 5.1 reads UTF-8 scripts as GBK otherwise).
param([string]$ScriptDir = '')
$ErrorActionPreference = 'Stop'
if (-not $ScriptDir) { $ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path }
$repo = (Resolve-Path (Join-Path $ScriptDir '..\..\..')).Path
$build = Join-Path $repo 'build'
$env:PATH = (Join-Path $build 'src') + ';D:\Qt\6.11.3\msvc2022_64\bin;D:\Qt\Tools\Ninja;' + $env:PATH
$gen = Join-Path $build 'src\mcupack_gen.exe'
$pack = Join-Path $repo 'tests\data\packs\mini-f1.pack'
$gcc = Join-Path $repo 'tools\sdk\gcc-12.3'
$tchain = Join-Path $repo 'cmake\arm-none-eabi.cmake'
$cmsis = Join-Path $repo 'tools\sdk\cmsis\Include'
$out = Join-Path $env:TEMP 'mcupack-freertos-gen'
if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out -Recurse -Force }

Write-Host '[freertos-gen] CLI generate CM3:Heap4 ...' -ForegroundColor Cyan
& $gen $pack --device STM32F103ZET6 --out $out --template reg --gcc $gcc `
    --toolchain $tchain --cmsis $cmsis --hse 8000000 --force `
    --freertos CM3:Heap4:72000000:10240 2>&1 | Out-String -Width 200 | Write-Host
if ($LASTEXITCODE -ne 0) { throw "CLI generate failed: $LASTEXITCODE" }

$cfg = Join-Path $out 'src\freertos\include\FreeRTOSConfig.h'
if (-not (Test-Path -LiteralPath $cfg)) { throw 'Generated project missing FreeRTOSConfig.h' }
$cfgText = [IO.File]::ReadAllText($cfg)
if ($cfgText -notmatch 'vPortSVCHandler\s+SVC_Handler') { throw 'Vector remap missing in FreeRTOSConfig.h' }
Write-Host '[freertos-gen] assets + vector remap present' -ForegroundColor Green

$cmake = 'D:\Qt\Tools\CMake_64\bin\cmake.exe'
Push-Location $out
try {
    Write-Host '[freertos-gen] cmake configure ...' -ForegroundColor Cyan
    & $cmake --preset debug 2>&1 | Out-String -Width 200 | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed: $LASTEXITCODE" }
    Write-Host '[freertos-gen] cmake build ...' -ForegroundColor Cyan
    & $cmake --build --preset debug --parallel 2 2>&1 | Out-String -Width 200 | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "cmake build failed: $LASTEXITCODE" }
} finally { Pop-Location }
Write-Host '[freertos-gen] REAL CROSS-COMPILE OK' -ForegroundColor Green
