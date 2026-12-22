# Copyright (C) 2026 mcuPlugin project
# SPDX-License-Identifier: GPL-3.0-or-later
# LVGL integration gate: generate a full project via CLI (--lvgl), then
# real cross-compile it. Verifies collected assets + minimal lv_conf.h
# (64K RAM fit) + rendered port driver link end-to-end.
# Pure ASCII messages (PowerShell 5.1 reads UTF-8 scripts as GBK otherwise).
param([string]$ScriptDir = '', [string]$Version = '8.3.11', [string]$Template = 'reg', [switch]$WithRt)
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
$gcc = Join-Path $repo 'tools\sdk\gcc-12.3'
$tchain = Join-Path $repo 'cmake\arm-none-eabi.cmake'
$cmsis = Join-Path $repo 'tools\sdk\cmsis\Include'
$out = Join-Path $env:TEMP ('mcupack-lvgl-gen-' + $Version + '-' + $Template + $(if ($WithRt) { '-rtos' } else { '' }))
$isV9 = ($Version -eq '9.5.0')
if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out -Recurse -Force }

$rtArg = @()
if ($WithRt) { $rtArg = @('--freertos', 'CM3:Heap4:72000000:2048') }
Write-Host "[lvgl-gen] CLI generate LVGL $Version / $Template (64x64/16bit) rtos=$WithRt ..." -ForegroundColor Cyan
& $gen $pack --device STM32F103ZET6 --out $out --template $Template --gcc $gcc `
    --toolchain $tchain --cmsis $cmsis --hse 8000000 --force `
    @rtArg --lvgl "${Version}:64:64:16:1" 2>&1 | Out-String -Width 200 | Write-Host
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
