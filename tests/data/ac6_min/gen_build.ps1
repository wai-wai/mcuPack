# Copyright (C) 2026 mcuPlugin project
# SPDX-License-Identifier: GPL-3.0-or-later
# AC6 (armclang/armlink) dialect base gate: generate a real project via CLI
# (--profile ac6, without --gcc so out-of-box preset injection is verified),
# configure CMake, and cross-compile/link with armclang + armlink.
# Pure ASCII messages (PowerShell 5.1 reads UTF-8 scripts as GBK otherwise).
param([string]$ScriptDir = '', [string]$Template = 'reg')
$ErrorActionPreference = 'Stop'
if (-not $ScriptDir) { $ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path }
$repo = (Resolve-Path (Join-Path $ScriptDir '..\..\..')).Path
# Inherit the caller's build/Qt root (v20 vs v21); standalone defaults to v20.
if ($env:MCUPACK_BUILD) { $build = $env:MCUPACK_BUILD } else { $build = Join-Path $repo 'build' }
if ($env:MCUPACK_QT_ROOT) { $qtBin = Join-Path $env:MCUPACK_QT_ROOT 'bin' }
else { $qtBin = 'D:\Qt\6.11.3\msvc2022_64\bin' }
$env:PATH = (Join-Path $build 'src') + ';' + $qtBin + ';D:\Qt\Tools\Ninja;' + $env:PATH
$gen = Join-Path $build 'src\mcupack_gen.exe'
$ac6 = if ($env:MCUPACK_AC6_DIR) { $env:MCUPACK_AC6_DIR } else { 'C:\Keil_v5\ARM\ARMCLANG' }
if (-not (Test-Path -LiteralPath (Join-Path $ac6 'bin\armclang.exe'))) {
    Write-Host "[ac6-gen] SKIP: no armclang at $ac6" -ForegroundColor Yellow
    $global:LASTEXITCODE = 0
    return
}
$pack = Join-Path $repo 'tests\data\packs\mini-f1.pack'
if ($Template -ne 'reg') { $pack = Join-Path $repo 'tools\Keil.STM32F1xx_DFP.2.4.0.pack' }
if (-not (Test-Path -LiteralPath $pack)) { throw "Missing pack for $Template template: $pack" }
$cmsis = Join-Path $repo 'tools\sdk\cmsis\Include'
$out = Join-Path $env:TEMP ('mcupack-ac6-gen-' + $Template)
if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out -Recurse -Force }

# Intentionally omit --gcc: --profile ac6 must inject MCU_AC6_DIR into preset.
$genArgs = @($pack, '--device', 'STM32F103ZET6', '--out', $out, '--template', $Template,
    '--profile', 'ac6', '--cmsis', $cmsis, '--hse', '8000000',
    '--led', 'E5', '--led-active-low', '--force')
if ($Template -eq 'll' -or $Template -eq 'hal') { $genArgs += @('--cube', (Join-Path $repo 'tools\sdk\cube')) }
Write-Host "[ac6-gen] CLI generate $Template (--profile ac6, armclang/armlink) ..." -ForegroundColor Cyan
& $gen @genArgs 2>&1 | Out-String -Width 200 | Write-Host
if ($LASTEXITCODE -ne 0) { throw "CLI generate failed: $LASTEXITCODE" }

# AC6 dialect must produce .sct scatter script (not GCC .ld) and inject MCU_AC6_DIR.
$sct = Join-Path $out 'ld\stm32f103ze.sct'
if (-not (Test-Path -LiteralPath $sct)) { throw 'AC6 project missing ld/stm32f103ze.sct' }
$sctText = [IO.File]::ReadAllText($sct)
if ($sctText -notmatch 'LR_IROM1' -or $sctText -notmatch 'ARM_LIB_STACK') {
    throw 'AC6 .sct missing LR_IROM1 / ARM_LIB_STACK blocks'
}
$preset = [IO.File]::ReadAllText((Join-Path $out 'CMakePresets.json'))
if ($preset -notmatch 'MCU_AC6_DIR') { throw 'AC6 preset missing MCU_AC6_DIR injection' }
if (-not ((Get-Content -LiteralPath (Join-Path $out 'CMakeLists.txt') -Raw) -match 'src/startup.c')) {
    throw 'AC6 CMakeLists missing startup.c'
}

$cmake = 'D:\Qt\Tools\CMake_64\bin\cmake.exe'
Push-Location $out
$SavedEap = $ErrorActionPreference
try {
    # PS 5.1 ErrorActionPreference=Stop treats native stderr warnings as
    # terminating errors; judge by exit code instead.
    $ErrorActionPreference = 'Continue'
    Write-Host '[ac6-gen] cmake configure ...' -ForegroundColor Cyan
    & $cmake --preset debug -Wno-dev 2>&1 | Out-String -Width 200 | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed: $LASTEXITCODE" }
    Write-Host '[ac6-gen] cmake build (armclang + armlink) ...' -ForegroundColor Cyan
    & $cmake --build --preset debug --parallel 2 2>&1 | Out-String -Width 200 | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "cmake build failed: $LASTEXITCODE" }
} finally { $ErrorActionPreference = $SavedEap; Pop-Location }

$cache = Get-Content -LiteralPath (Join-Path $out 'build\debug\CMakeCache.txt') -Raw
if ($cache -notmatch 'MCU_DIALECT:[A-Z]+=ARM Compiler 6 \(armclang\)') { throw 'AC6 dialect mismatch in CMakeCache' }
if ($cache -notmatch 'MCU_LD_SCRIPT:[A-Z]+=.*\.sct') { throw 'AC6 .sct link script missing in CMakeCache' }
foreach ($ext in @('elf', 'hex', 'bin')) {
    if (-not (Test-Path -LiteralPath (Join-Path $out ('build\debug\stm32f103ze.' + $ext)))) {
        throw "AC6 build missing stm32f103ze.$ext"
    }
}
$symbols = & (Join-Path $ac6 'bin\fromelf.exe') --text -s (Join-Path $out 'build\debug\stm32f103ze.elf') 2>&1 | Out-String
if ($symbols -notmatch 'main' -or $symbols -notmatch 'SystemInit') {
    throw 'AC6 ELF missing main / SystemInit symbols'
}
Write-Host "[ac6-gen] REAL AC6 CROSS-COMPILE OK [${Template}: armclang/armlink + .sct + fromelf symbols]" -ForegroundColor Green
