# LVGL minimal project cross-compile check (v8.3.11 + GCC 12.3.1, Cortex-M3).
# Verifies tools/sdk/lvgl controlled assets + lv_conf header + stub display
# driver compile and link. No HW run (R class). All messages ASCII (PS5.1 GBK safe).
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File tests\data\lvgl_min\build.ps1
# Success: emits lvgl_min.elf with exit 0; failure: throws with a clear message.

param([string]$ScriptDir = '')

$ErrorActionPreference = 'Stop'
if ($ScriptDir) {
    $here = $ScriptDir
} else {
    $here = Split-Path -Parent $MyInvocation.MyCommand.Path
}
$repo = (Resolve-Path (Join-Path $here '..\..\..')).Path
$gccDir = Join-Path $repo 'tools\sdk\gcc-12.3\bin'
$cc = Join-Path $gccDir 'arm-none-eabi-gcc.exe'
$ld = Join-Path $gccDir 'arm-none-eabi-g++.exe'
$sizeTool = Join-Path $gccDir 'arm-none-eabi-size.exe'
$lvgl = Join-Path $repo 'tools\sdk\lvgl'
$build = Join-Path $here 'build'

if (-not (Test-Path -LiteralPath $cc)) { throw "Missing GCC toolchain: $cc" }
if (-not (Test-Path -LiteralPath $lvgl)) { throw "Missing LVGL assets: $lvgl" }

New-Item -ItemType Directory -Force -Path $build | Out-Null
$log = Join-Path $build 'compile.log'
Remove-Item -LiteralPath $log -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath (Join-Path $build 'link.log') -Force -ErrorAction SilentlyContinue

# pack lv_conf_cmsis.h unconditionally includes RTE_Components.h (stub in asset root).
$inc = @(
    "-I$here",
    "-I$lvgl",
    "-I$lvgl\src"
)
$common = @('-mcpu=cortex-m3', '-mthumb', '-ffunction-sections', '-fdata-sections',
            '-DLV_CONF_PATH=lv_conf_cmsis.h', '-Wall', '-g', '-std=gnu11') + $inc

# All LVGL core sources (full src tree, 192 .c). Whole-library build: default
# theme pulls in all widget classes, so do not trim to Essential subset.
$sources = @(Get-ChildItem -Path (Join-Path $lvgl 'src') -Recurse -Filter '*.c' | ForEach-Object { $_.FullName } | Sort-Object)
$sources += (Join-Path $here 'main.c')

$objs = @()
foreach ($src in $sources) {
    $base = [System.IO.Path]::GetFileNameWithoutExtension($src)
    $obj = Join-Path $build ($base + '.o')
    & $cc @common -c $src -o $obj 2>&1 | Tee-Object -FilePath $log -Append
    if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "Compile failed: $src (see $log)" }
    $objs += $obj
}

$elf = Join-Path $build 'lvgl_min.elf'
& $ld '-mcpu=cortex-m3' '-mthumb' '-Wl,--gc-sections' '-Wl,-T' (Join-Path $here 'link.ld') `
      @objs '-o' $elf 2>&1 | Tee-Object -FilePath (Join-Path $build 'link.log') -Append
if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "Link failed (see $build\link.log)" }
if (-not (Test-Path -LiteralPath $elf)) { throw "No ELF produced: $elf" }

$size = [math]::Round((Get-Item -LiteralPath $elf).Length / 1KB, 1)
Write-Host "[OK] LVGL minimal project cross-compile+link passed: $elf  $size KB (src files: $($sources.Count))" -ForegroundColor Green
if (Test-Path -LiteralPath $sizeTool) {
    & $sizeTool $elf
}
