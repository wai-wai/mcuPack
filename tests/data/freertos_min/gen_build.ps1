# Copyright (C) 2026 mcuPlugin project
# SPDX-License-Identifier: GPL-3.0-or-later
# FreeRTOS integration gate: generate a full project via CLI (--freertos), then
# real cross-compile it. Verifies collected assets + vector remapping link.
# Pure ASCII messages (PowerShell 5.1 reads UTF-8 scripts as GBK otherwise).
param([string]$ScriptDir = '', [string]$Core = 'CM3', [string]$Toolchain = 'gcc')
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
if ($Toolchain -notin @('gcc', 'ac6')) { throw "Unsupported toolchain: $Toolchain (expected gcc/ac6)" }
if (-not (Test-Path -LiteralPath $pack)) { throw "Missing device pack: $pack" }
$out = Join-Path $env:TEMP ('mcupack-freertos-gen-' + $Core + '-' + $Toolchain)
if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out -Recurse -Force }

$GenArgs = @($pack, '--device', $device, '--out', $out, '--template', 'reg',
    '--toolchain', $tchain, '--cmsis', $cmsis, '--hse', '8000000', '--force',
    '--freertos', "${Core}:Heap4:${clock}:${heap}")
if ($Toolchain -eq 'ac6') {
    $GenArgs += @('--profile', 'ac6')
} else {
    $GenArgs += @('--gcc', $gcc)
}
Write-Host "[freertos-gen] CLI generate ${Core}:Heap4 ($Toolchain / $device @ $clock Hz) ..." -ForegroundColor Cyan
& $gen @GenArgs 2>&1 | Out-String -Width 200 | Write-Host
if ($LASTEXITCODE -ne 0) { throw "CLI generate failed: $LASTEXITCODE" }

$cfg = Join-Path $out 'src\freertos\include\FreeRTOSConfig.h'
if (-not (Test-Path -LiteralPath $cfg)) { throw 'Generated project missing FreeRTOSConfig.h' }
$cfgText = [IO.File]::ReadAllText($cfg)
if ($cfgText -notmatch 'vPortSVCHandler\s+SVC_Handler') { throw 'Vector remap missing in FreeRTOSConfig.h' }
if ($cfgText -notmatch 'xPortPendSVHandler\s+PendSV_Handler') { throw 'PendSV remap missing in FreeRTOSConfig.h' }
$portSrc = Join-Path $out ('src\freertos\portable\GCC\' + $portDir + '\port.c')
if (-not (Test-Path -LiteralPath $portSrc)) { throw "Generated project missing $portDir port.c" }
$hooks = Join-Path $out 'src\freertos\application_hooks.c'
if (-not (Test-Path -LiteralPath $hooks)) { throw 'Generated project missing static-allocation application_hooks.c' }
Write-Host "[freertos-gen] $Core port + vector remap + weak hooks present" -ForegroundColor Green

$cmake = 'D:\Qt\Tools\CMake_64\bin\cmake.exe'
$CfgArgs = @('--preset', 'debug')
if ($Toolchain -eq 'ac6') {
    $ac6 = if ($env:MCUPACK_AC6_DIR) { $env:MCUPACK_AC6_DIR } else { 'C:\Keil_v5\ARM\ARMCLANG' }
    if (-not (Test-Path -LiteralPath (Join-Path $ac6 'bin\armclang.exe'))) { throw "Missing AC6 armclang: $ac6" }
    $CfgArgs += @(('-DMCU_AC6_DIR=' + $ac6), '-Wno-dev')
}
Push-Location $out
$SavedEap = $ErrorActionPreference
try {
    # Native cmake/armclang may print warnings to stderr; judge by exit code, not stderr.
    $ErrorActionPreference = 'Continue'
    Write-Host "[freertos-gen] cmake configure ($Toolchain) ..." -ForegroundColor Cyan
    & $cmake @CfgArgs 2>&1 | Out-String -Width 200 | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed: $LASTEXITCODE" }
    Write-Host '[freertos-gen] cmake build ...' -ForegroundColor Cyan
    & $cmake --build --preset debug --parallel 2 2>&1 | Out-String -Width 200 | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "cmake build failed: $LASTEXITCODE" }
} finally { $ErrorActionPreference = $SavedEap; Pop-Location }

# Verify the port really entered the ELF (not just compiled then gc-sections'd):
# port's SysTick/PendSV hooks keep vTaskSwitchContext/xTaskIncrementTick live.
$cache = Join-Path $out 'build\debug\CMakeCache.txt'
if (-not (Test-Path -LiteralPath $cache)) { throw 'Missing CMakeCache.txt' }
$cacheText = [IO.File]::ReadAllText($cache)
# -D overrides may be cached as UNINITIALIZED (AC6) instead of STRING (GCC preset).
if ($cacheText -notmatch ("MCU_CPU:[A-Z]+=" + [regex]::Escape($mcuCpu))) { throw "MCU_CPU mismatch for $Core" }
if ($cacheText -notmatch ("MCU_FLOAT_ABI:[A-Z]+=" + [regex]::Escape($floatAbi))) { throw "MCU_FLOAT_ABI mismatch for $Core" }
if ($Core -eq 'CM4F' -and $cacheText -notmatch 'MCU_FPU:[A-Z]+=fpv4-sp-d16') { throw 'CM4F FPU flag missing' }
if ($Toolchain -eq 'ac6') {
    if ($cacheText -notmatch 'MCU_DIALECT:[A-Z]+=ARM Compiler 6 \(armclang\)') { throw 'AC6 dialect mismatch in CMakeCache' }
    if ($cacheText -notmatch 'MCU_LD_SCRIPT:[A-Z]+=.*\.sct') { throw 'AC6 scatter script missing in CMakeCache' }
}
$elf = Get-ChildItem -LiteralPath (Join-Path $out 'build\debug') -Filter '*.elf' | Select-Object -First 1
if (-not $elf) { throw 'No ELF produced' }
if ($Toolchain -eq 'ac6') {
    $ac6 = if ($env:MCUPACK_AC6_DIR) { $env:MCUPACK_AC6_DIR } else { 'C:\Keil_v5\ARM\ARMCLANG' }
    $symbols = & (Join-Path $ac6 'bin\fromelf.exe') --text -s $elf.FullName 2>&1 | Out-String
} else {
    $symbols = & (Join-Path $gcc 'bin\arm-none-eabi-nm.exe') $elf.FullName 2>&1 | Out-String
}
if ($symbols -notmatch 'vTaskSwitchContext') { throw 'ELF missing port tick symbol vTaskSwitchContext' }
if ($symbols -notmatch 'xTaskIncrementTick') { throw 'ELF missing kernel symbol xTaskIncrementTick' }
Write-Host "[freertos-gen] REAL CROSS-COMPILE OK [$Toolchain / $Core ELF symbols + $mcuCpu/$floatAbi verified]" -ForegroundColor Green
