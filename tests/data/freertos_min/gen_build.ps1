# Copyright (C) 2026 mcuPlugin project
# SPDX-License-Identifier: GPL-3.0-or-later
# FreeRTOS integration gate: generate a full project via CLI (--freertos), then
# real cross-compile it. Verifies collected assets + vector remapping link.
# Pure ASCII messages (PowerShell 5.1 reads UTF-8 scripts as GBK otherwise).
param([string]$ScriptDir = '', [string]$Core = 'CM3')
$ErrorActionPreference = 'Stop'
if (-not $ScriptDir) { $ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path }
$repo = (Resolve-Path (Join-Path $ScriptDir '..\..\..')).Path
# Inherit the caller's build/Qt root (v20 vs v21); standalone defaults to v20.
if ($env:MCUPACK_BUILD) { $build = $env:MCUPACK_BUILD } else { $build = Join-Path $repo 'build' }
if ($env:MCUPACK_QT_ROOT) { $qtBin = Join-Path $env:MCUPACK_QT_ROOT 'bin' }
else { $qtBin = 'D:\Qt\6.11.3\msvc2022_64\bin' }
$env:PATH = (Join-Path $build 'src') + ';' + $qtBin + ';D:\Qt\Tools\Ninja;' + $env:PATH
$env:MCUPACK_TOOLS_ROOT = Join-Path $repo 'tools'
$gen = Join-Path $build 'src\mcupack_gen.exe'
$gcc = Join-Path $repo 'tools\sdk\gcc-12.3'
$tchain = Join-Path $repo 'cmake\arm-none-eabi.cmake'
$cmsis = Join-Path $repo 'tools\sdk\cmsis\Include'

# Three GCC ports share the same vector remap macro names; device packs come
# from the existing 42-group real cross-compile gates (CM0/CM3/CM4F).
switch ($Core) {
    'CM3' {
        $pack = Join-Path $repo 'tests\data\packs\mini-f1.pack'
        $device = 'STM32F103ZET6'
        $clock = '72000000'
        $heap = '10240'
        $portDir = 'ARM_CM3'
        $mcuCpu = 'cortex-m3'
        $floatAbi = 'soft'
    }
    'CM0' {
        $pack = Join-Path $repo 'tools\Synwit.SWM32_DFP.2.0.0.pack'
        $device = 'SWM181xC'
        $clock = '48000000'
        $heap = '4096'
        $portDir = 'ARM_CM0'
        $mcuCpu = 'cortex-m0'
        $floatAbi = 'soft'
    }
    'CM4F' {
        $pack = Join-Path $repo 'tools\Keil.STM32F4xx_DFP.2.17.1.pack'
        $device = 'STM32F407VE'
        $clock = '168000000'
        $heap = '10240'
        $portDir = 'ARM_CM4F'
        $mcuCpu = 'cortex-m4'
        $floatAbi = 'hard'
    }
    default { throw "Unsupported FreeRTOS core: $Core (expected CM0/CM3/CM4F)" }
}
if (-not (Test-Path -LiteralPath $pack)) { throw "Missing device pack: $pack" }
$out = Join-Path $env:TEMP ('mcupack-freertos-gen-' + $Core)
if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out -Recurse -Force }

Write-Host "[freertos-gen] CLI generate ${Core}:Heap4 ($device @ $clock Hz) ..." -ForegroundColor Cyan
& $gen $pack --device $device --out $out --template reg --gcc $gcc `
    --toolchain $tchain --cmsis $cmsis --hse 8000000 --force `
    --freertos "${Core}:Heap4:${clock}:${heap}" 2>&1 | Out-String -Width 200 | Write-Host
if ($LASTEXITCODE -ne 0) { throw "CLI generate failed: $LASTEXITCODE" }

$cfg = Join-Path $out 'src\freertos\include\FreeRTOSConfig.h'
if (-not (Test-Path -LiteralPath $cfg)) { throw 'Generated project missing FreeRTOSConfig.h' }
$cfgText = [IO.File]::ReadAllText($cfg)
if ($cfgText -notmatch 'vPortSVCHandler\s+SVC_Handler') { throw 'Vector remap missing in FreeRTOSConfig.h' }
if ($cfgText -notmatch 'xPortPendSVHandler\s+PendSV_Handler') { throw 'PendSV remap missing in FreeRTOSConfig.h' }
$portSrc = Join-Path $out ('src\freertos\portable\GCC\' + $portDir + '\port.c')
if (-not (Test-Path -LiteralPath $portSrc)) { throw "Generated project missing $portDir port.c" }
Write-Host "[freertos-gen] $Core port + vector remap present" -ForegroundColor Green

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

# Verify the port really entered the ELF (not just compiled then gc-sections'd):
# port's SysTick/PendSV hooks keep vTaskSwitchContext/xTaskIncrementTick live.
$cache = Join-Path $out 'build\debug\CMakeCache.txt'
if (-not (Test-Path -LiteralPath $cache)) { throw 'Missing CMakeCache.txt' }
$cacheText = [IO.File]::ReadAllText($cache)
if ($cacheText -notmatch ("MCU_CPU:STRING=" + [regex]::Escape($mcuCpu))) { throw "MCU_CPU mismatch for $Core" }
if ($cacheText -notmatch ("MCU_FLOAT_ABI:STRING=" + [regex]::Escape($floatAbi))) { throw "MCU_FLOAT_ABI mismatch for $Core" }
if ($Core -eq 'CM4F' -and $cacheText -notmatch 'MCU_FPU:STRING=fpv4-sp-d16') { throw 'CM4F FPU flag missing' }
$elf = Get-ChildItem -LiteralPath (Join-Path $out 'build\debug') -Filter '*.elf' | Select-Object -First 1
if (-not $elf) { throw 'No ELF produced' }
$nm = Join-Path $gcc 'bin\arm-none-eabi-nm.exe'
$symbols = & $nm $elf.FullName 2>&1 | Out-String
if ($symbols -notmatch 'vTaskSwitchContext') { throw 'ELF missing port tick symbol vTaskSwitchContext' }
if ($symbols -notmatch 'xTaskIncrementTick') { throw 'ELF missing kernel symbol xTaskIncrementTick' }
Write-Host "[freertos-gen] REAL CROSS-COMPILE OK [$Core ELF symbols + $mcuCpu/$floatAbi verified]" -ForegroundColor Green
