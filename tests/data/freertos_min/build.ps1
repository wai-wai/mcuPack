# FreeRTOS minimal project cross-compile check (CM3 + heap_4 + GCC 12.3.1).
# Verifies tools/sdk/freertos controlled assets + GCC port are usable; no HW run (R class).
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File tests\data\freertos_min\build.ps1
# Success: emits freertos_min.elf with exit 0; failure: throws with a clear message.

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
$fr = Join-Path $repo 'tools\sdk\freertos'
$build = Join-Path $here 'build'

if (-not (Test-Path -LiteralPath $cc)) { throw "Missing GCC toolchain: $cc" }
if (-not (Test-Path -LiteralPath $fr)) { throw "Missing FreeRTOS assets: $fr" }

New-Item -ItemType Directory -Force -Path $build | Out-Null
Remove-Item -LiteralPath (Join-Path $build 'compile.log') -Force -ErrorAction SilentlyContinue
Remove-Item -LiteralPath (Join-Path $build 'link.log') -Force -ErrorAction SilentlyContinue

$inc = @(
    "-I$here",
    "-I$fr\include",
    "-I$fr\portable\GCC\ARM_CM3"
)
$common = @('-mcpu=cortex-m3', '-mthumb', '-ffunction-sections', '-fdata-sections',
            '-Wall', '-g', '-std=gnu11') + $inc

$sources = @(
    (Join-Path $here 'main.c'),
    (Join-Path $fr 'croutine.c'),
    (Join-Path $fr 'event_groups.c'),
    (Join-Path $fr 'list.c'),
    (Join-Path $fr 'queue.c'),
    (Join-Path $fr 'stream_buffer.c'),
    (Join-Path $fr 'tasks.c'),
    (Join-Path $fr 'timers.c'),
    (Join-Path $fr 'portable\GCC\ARM_CM3\port.c'),
    (Join-Path $fr 'portable\MemMang\heap_4.c')
)

$objs = @()
foreach ($src in $sources) {
    $obj = Join-Path $build ([System.IO.Path]::GetFileNameWithoutExtension($src) + '.o')
    & $cc @common -c $src -o $obj 2>&1 | Tee-Object -FilePath (Join-Path $build 'compile.log') -Append
    if ($LASTEXITCODE -ne 0) { throw "Compile failed: $src (see $build\compile.log)" }
    $objs += $obj
}

$elf = Join-Path $build 'freertos_min.elf'
& $ld '-mcpu=cortex-m3' '-mthumb' '-Wl,--gc-sections' '-Wl,-T' (Join-Path $here 'link.ld') `
      @objs '-o' $elf 2>&1 | Tee-Object -FilePath (Join-Path $build 'link.log') -Append
if ($LASTEXITCODE -ne 0) { throw "Link failed (see $build\link.log)" }
if (-not (Test-Path -LiteralPath $elf)) { throw "No ELF produced: $elf" }

$size = [math]::Round((Get-Item -LiteralPath $elf).Length / 1KB, 1)
Write-Host "[OK] FreeRTOS minimal project cross-compile+link passed: $elf  $size KB" -ForegroundColor Green
