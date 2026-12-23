# Copyright (C) 2026 mcuPlugin project
# SPDX-License-Identifier: GPL-3.0-or-later
# IAR EWARM (iccarm/ilinkarm) dialect gate: generate a real project via CLI
# (--profile iar), configure CMake, and cross-compile/link with iccarm + ilinkarm.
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
$iar = if ($env:MCUPACK_IAR_DIR) { $env:MCUPACK_IAR_DIR } else { 'C:\Program Files (x86)\IAR Systems\Embedded Workbench 8.2\arm' }
if (-not (Test-Path -LiteralPath (Join-Path $iar 'bin\iccarm.exe'))) {
    Write-Host "[iar-gen] SKIP: no iccarm at $iar" -ForegroundColor Yellow
    $global:LASTEXITCODE = 0
    return
}
$pack = Join-Path $repo 'tests\data\packs\mini-f1.pack'
if ($Template -ne 'reg') { $pack = Join-Path $repo 'tools\Keil.STM32F1xx_DFP.2.4.0.pack' }
if (-not (Test-Path -LiteralPath $pack)) { throw "Missing pack for $Template template: $pack" }
$cmsis = Join-Path $repo 'tools\sdk\cmsis\Include'
$out = Join-Path $env:TEMP ('mcupack-iar-gen-' + $Template)
if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out -Recurse -Force }

$genArgs = @($pack, '--device', 'STM32F103ZET6', '--out', $out, '--template', $Template,
    '--gcc', $iar, '--profile', 'iar', '--cmsis', $cmsis, '--hse', '8000000',
    '--led', 'E5', '--led-active-low', '--force')
if ($Template -eq 'll' -or $Template -eq 'hal') { $genArgs += @('--cube', (Join-Path $repo 'tools\sdk\cube')) }
Write-Host "[iar-gen] CLI generate $Template (--profile iar, iccarm/ilinkarm) ..." -ForegroundColor Cyan
& $gen @genArgs 2>&1 | Out-String -Width 200 | Write-Host
if ($LASTEXITCODE -ne 0) { throw "CLI generate failed: $LASTEXITCODE" }

# IAR dialect must produce .icf + IAR startup + cmsis_iccarm.h (not GCC .ld/weak/alias).
$icf = Join-Path $out 'ld\stm32f103ze.icf'
if (-not (Test-Path -LiteralPath $icf)) { throw 'IAR project missing ld/stm32f103ze.icf' }
if (-not (Test-Path -LiteralPath (Join-Path $out 'include\cmsis_iccarm.h'))) { throw 'IAR project missing cmsis_iccarm.h' }
if (-not ((Get-Content -LiteralPath $icf -Raw) -match 'CSTACK')) { throw 'IAR .icf missing CSTACK block' }
$startup = Get-Content -LiteralPath (Join-Path $out 'src\startup.c') -Raw
if ($startup -notmatch '#pragma weak' -or $startup -notmatch '#pragma location') {
    throw 'IAR startup.c does not use IAR #pragma weak/location'
}
if (-not ((Get-Content -LiteralPath (Join-Path $out 'CMakeLists.txt') -Raw) -match 'src/startup.c')) {
    throw 'IAR CMakeLists missing startup.c'
}

$cmake = 'D:\Qt\Tools\CMake_64\bin\cmake.exe'
Push-Location $out
$SavedEap = $ErrorActionPreference
try {
    # PS 5.1 ErrorActionPreference=Stop treats native stderr warnings as
    # terminating errors; judge by exit code instead.
    $ErrorActionPreference = 'Continue'
    Write-Host '[iar-gen] cmake configure ...' -ForegroundColor Cyan
    & $cmake --preset debug -Wno-dev 2>&1 | Out-String -Width 200 | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed: $LASTEXITCODE" }
    Write-Host '[iar-gen] cmake build (iccarm + ilinkarm) ...' -ForegroundColor Cyan
    & $cmake --build --preset debug --parallel 2 2>&1 | Out-String -Width 200 | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "cmake build failed: $LASTEXITCODE" }
} finally { $ErrorActionPreference = $SavedEap; Pop-Location }

$cache = Get-Content -LiteralPath (Join-Path $out 'build\debug\CMakeCache.txt') -Raw
if ($cache -notmatch 'MCU_DIALECT:STRING=IAR EWARM \(iccarm\)') { throw 'IAR dialect mismatch in CMakeCache' }
if ($cache -notmatch 'MCU_LD_SCRIPT:(STRING|UNINITIALIZED|FILEPATH)=.*\.icf') { throw 'IAR .icf link script missing in CMakeCache' }
foreach ($ext in @('elf', 'hex', 'bin')) {
    $p = Join-Path $out ('build\debug\stm32f103ze.' + $ext)
    if (-not (Test-Path -LiteralPath $p)) { throw "IAR build missing stm32f103ze.$ext" }
}
Write-Host "[iar-gen] REAL IAR CROSS-COMPILE OK [${Template}: iccarm/ilinkarm + .icf + elf/hex/bin]" -ForegroundColor Green
