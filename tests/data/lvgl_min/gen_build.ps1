# Copyright (C) 2026 mcuPlugin project
# SPDX-License-Identifier: GPL-3.0-or-later
# LVGL integration gate: generate a full project via CLI (--lvgl), then
# real cross-compile it. Verifies collected assets + minimal lv_conf.h
# (64K RAM fit) + rendered port driver link end-to-end.
# Pure ASCII messages (PowerShell 5.1 reads UTF-8 scripts as GBK otherwise).
param([string]$ScriptDir = '', [string]$Version = '8.3.11', [string]$Template = 'reg', [switch]$WithRt, [string]$Toolchain = 'gcc')
$ErrorActionPreference = 'Stop'
if (-not $ScriptDir) { $ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path }
$repo = (Resolve-Path (Join-Path $ScriptDir '..\..\..')).Path
# Inherit the caller's build/Qt root (v20 vs v21); standalone defaults to v20.
if ($env:MCUPACK_BUILD) { $build = $env:MCUPACK_BUILD } else { $build = Join-Path $repo 'build' }
if ($env:MCUPACK_QT_ROOT) { $qtBin = Join-Path $env:MCUPACK_QT_ROOT 'bin' }
else { $qtBin = 'D:\Qt\6.11.3\msvc2022_64\bin' }
# Standalone run (without build.ps1): default tools root, avoid ./sdk/lvgl.
if (-not $env:MCUPACK_TOOLS_ROOT) { $env:MCUPACK_TOOLS_ROOT = Join-Path $repo 'tools' }
$env:PATH = (Join-Path $build 'src') + ';' + $qtBin + ';D:\Qt\Tools\Ninja;' + $env:PATH
$gen = Join-Path $build 'src\mcupack_gen.exe'
# SPL needs official StdPeriph_Driver; mini fixture lacks it (see generator rejection test).
if ($Template -eq 'reg') {
    $pack = Join-Path $repo 'tests\data\packs\mini-f1.pack'
} else {
    $pack = Join-Path $repo 'tools\Keil.STM32F1xx_DFP.2.4.0.pack'
}
if (-not (Test-Path -LiteralPath $pack)) { throw "Missing pack for $Template template: $pack" }
$cmsis = Join-Path $repo 'tools\sdk\cmsis\Include'
$suffix = ''
if ($Toolchain -eq 'iar') {
    $gcc = if ($env:MCUPACK_IAR_DIR) { $env:MCUPACK_IAR_DIR } else { 'C:\Program Files (x86)\IAR Systems\Embedded Workbench 8.2\arm' }
    if (-not (Test-Path -LiteralPath (Join-Path $gcc 'bin\iccarm.exe'))) {
        Write-Host "[lvgl-gen] SKIP: no iccarm at $gcc" -ForegroundColor Yellow
        $global:LASTEXITCODE = 0
        return
    }
    $suffix = '-iar'
} elseif ($Toolchain -eq 'ac6') {
    $gcc = if ($env:MCUPACK_AC6_DIR) { $env:MCUPACK_AC6_DIR } else { 'C:\Keil_v5\ARM\ARMCLANG' }
    if (-not (Test-Path -LiteralPath (Join-Path $gcc 'bin\armclang.exe'))) {
        Write-Host "[lvgl-gen] SKIP: no armclang at $gcc" -ForegroundColor Yellow
        $global:LASTEXITCODE = 0
        return
    }
    $suffix = '-ac6'
} elseif ($Toolchain -eq 'gcc') {
    $gcc = Join-Path $repo 'tools\sdk\gcc-12.3'
} else {
    throw "Unsupported toolchain: $Toolchain (expected gcc|ac6|iar)"
}
$tchain = Join-Path $repo 'cmake\arm-none-eabi.cmake'
$out = Join-Path $env:TEMP ('mcupack-lvgl-gen-' + $Version + '-' + $Template + $suffix + $(if ($WithRt) { '-rtos' } else { '' }))
$isV9 = ($Version -eq '9.5.0')
if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out -Recurse -Force }

$rtArg = @()
if ($WithRt) { $rtArg = @('--freertos', 'CM3:Heap4:72000000:2048') }
$genArgs = @($pack, '--device', 'STM32F103ZET6', '--out', $out, '--template', $Template,
    '--cmsis', $cmsis, '--hse', '8000000', '--force')
if ($Toolchain -eq 'gcc') { $genArgs += @('--toolchain', $tchain, '--gcc', $gcc) }
elseif ($Toolchain -eq 'ac6') { $genArgs += @('--toolchain', $tchain, '--profile', 'ac6') }
else { $genArgs += @('--profile', 'iar', '--gcc', $gcc) }
$genArgs += $rtArg
$genArgs += @('--lvgl', "${Version}:64:64:16:1")
Write-Host "[lvgl-gen] CLI generate LVGL $Version / $Template / $Toolchain (64x64/16bit) rtos=$WithRt ..." -ForegroundColor Cyan
& $gen @genArgs 2>&1 | Out-String -Width 200 | Write-Host
if ($LASTEXITCODE -ne 0) { throw "CLI generate failed: $LASTEXITCODE" }

# All four templates share the port wiring: main.c must call lvgl_port_init,
# otherwise --gc-sections strips LVGL (project builds but integration is dead).
$mainC = Join-Path $out 'src\user\main.c'
if (-not (Test-Path -LiteralPath $mainC)) { throw 'Generated project missing src/user/main.c' }
$mainText = Get-Content -LiteralPath $mainC -Raw
if ($mainText -notmatch 'lvgl_port_init\(\);') { throw "$Template main.c does not call lvgl_port_init" }
if ($mainText -notmatch 'extern void lvgl_port_init\(void\);') { throw "$Template main.c lacks lvgl_port_init declaration" }

$cfg = Join-Path $out 'src\lvgl\lv_conf.h'
$port = Join-Path $out 'src\lvgl\lvgl_port.c'
$agg = Join-Path $out 'src\lvgl\lvgl.h'
if (-not (Test-Path -LiteralPath $cfg)) { throw 'Generated project missing lv_conf.h' }
if (-not (Test-Path -LiteralPath $port)) { throw 'Generated project missing lvgl_port.c' }
if (-not (Test-Path -LiteralPath $agg)) { throw 'Generated project missing lvgl.h' }
$minSources = 180
if ($isV9) {
    $minSources = 400
    foreach ($h in @('lvgl_private.h', 'lv_version.h')) {
        if (-not (Test-Path -LiteralPath (Join-Path $out ('src\lvgl\' + $h)))) {
            throw "Generated project missing V9 top-level header: $h"
        }
    }
    if (-not ((Get-Content -LiteralPath $port -Raw) -match 'lv_display_create')) {
        throw 'V9 port driver does not use display_create API'
    }
    if (-not ((Get-Content -LiteralPath $cfg -Raw) -match 'LV_USE_BUTTON 0')) {
        throw 'V9 conf does not use renamed widget macros'
    }
} elseif (-not ((Get-Content -LiteralPath $port -Raw) -match 'lv_disp_drv_register')) {
    throw 'V8 port driver does not use legacy display API'
}
$portText = Get-Content -LiteralPath $port -Raw
if ($portText -notmatch 'void lvgl_port_init\(void\);') { throw 'lvgl_port.c lacks lvgl_port_init prototype (IAR --require_prototypes)' }
$cmakeLists = Get-Content -LiteralPath (Join-Path $out 'CMakeLists.txt') -Raw
if ($cmakeLists -notmatch 'LV_CONF_INCLUDE_SIMPLE') { throw 'CMakeLists lacks LV_CONF_INCLUDE_SIMPLE (IAR has no __has_include)' }
$srcCount = (Get-ChildItem (Join-Path $out 'src\lvgl\src') -Recurse -Filter '*.c').Count
if ($srcCount -lt $minSources) { throw "LVGL source assets incomplete: $srcCount" }
Write-Host "[lvgl-gen] $Version assets present: $srcCount sources + lv_conf.h + port" -ForegroundColor Green

# Combo mode: both components must coexist in the generated project.
if ($WithRt) {
    $frtDir = Join-Path $out 'src\freertos'
    if (-not (Test-Path -LiteralPath $frtDir)) { throw 'Combo project missing src/freertos' }
    $frtCfg = Join-Path $frtDir 'include\FreeRTOSConfig.h'
    if (-not (Test-Path -LiteralPath $frtCfg)) { throw 'Combo project missing FreeRTOSConfig.h' }
    if (-not ((Get-Content -LiteralPath $frtCfg -Raw) -match 'configUSE_PREEMPTION')) {
        throw 'Combo FreeRTOSConfig.h is not rendered'
    }
    $frtSrc = (Get-ChildItem $frtDir -Recurse -Filter '*.c').Count
    if ($frtSrc -lt 8) { throw "Combo FreeRTOS sources incomplete: $frtSrc" }
    Write-Host "[lvgl-gen] combo assets present: LVGL $srcCount + FreeRTOS $frtSrc sources" -ForegroundColor Green
}

$cmake = 'D:\Qt\Tools\CMake_64\bin\cmake.exe'
$CfgArgs = @('--preset', 'debug', '-Wno-dev')
Push-Location $out
$SavedEap = $ErrorActionPreference
try {
    # PS 5.1 ErrorActionPreference=Stop treats native stderr warnings as
    # terminating errors; judge by exit code instead.
    $ErrorActionPreference = 'Continue'
    Write-Host "[lvgl-gen] cmake configure ($Toolchain) ..." -ForegroundColor Cyan
    & $cmake @CfgArgs 2>&1 | Out-String -Width 200 | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed: $LASTEXITCODE" }
    Write-Host '[lvgl-gen] cmake build ...' -ForegroundColor Cyan
    & $cmake --build --preset debug --parallel 2 2>&1 | Out-String -Width 200 | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "cmake build failed: $LASTEXITCODE" }
} finally { $ErrorActionPreference = $SavedEap; Pop-Location }
$cache = Get-Content -LiteralPath (Join-Path $out 'build\debug\CMakeCache.txt') -Raw
if ($Toolchain -eq 'ac6') {
    if ($cache -notmatch 'MCU_DIALECT:[A-Z]+=ARM Compiler 6 \(armclang\)') { throw 'AC6 dialect mismatch in CMakeCache' }
    if ($cache -notmatch 'MCU_LD_SCRIPT:[A-Z]+=.*\.sct') { throw 'AC6 scatter script missing in CMakeCache' }
    foreach ($ext in @('elf', 'hex', 'bin')) {
        if (-not (Test-Path -LiteralPath (Join-Path $out ('build\debug\stm32f103ze.' + $ext)))) {
            throw "AC6 build missing $ext artifact"
        }
    }
} elseif ($Toolchain -eq 'iar') {
    if ($cache -notmatch 'MCU_DIALECT:STRING=IAR EWARM \(iccarm\)') { throw 'IAR dialect mismatch in CMakeCache' }
    if ($cache -notmatch 'MCU_LD_SCRIPT:(STRING|UNINITIALIZED|FILEPATH)=.*\.icf') { throw 'IAR .icf link script missing in CMakeCache' }
    if (-not (Test-Path -LiteralPath (Join-Path $out 'build\debug\stm32f103ze.elf'))) { throw 'IAR build missing ELF' }
}
Write-Host "[lvgl-gen] REAL CROSS-COMPILE OK [$Toolchain, 64K RAM fit]" -ForegroundColor Green
