# Copyright (C) 2026 mcuPlugin project
# SPDX-License-Identifier: GPL-3.0-or-later
# Partitioned multi-target dialect gate: Boot+App+Param, OTA dual-App and
# dual-BOOT layouts across GCC (.ld), AC6 (.sct) and IAR (.icf).
# Verifies per-target linker scripts, CMake targets, dual/multi elf/hex/bin,
# and IAR --require_prototypes compliance of src/partition_flash_f1.c.
# Pure ASCII messages (PowerShell 5.1 reads UTF-8 scripts as GBK otherwise).
param([string]$ScriptDir = '', [string]$Toolchain = 'gcc', [string]$Layout = 'bootapp',
      [string]$Device = 'STM32F103ZET6', [string]$Pack = '', [string]$ElfStems = '',
      [string]$Led = 'E5')
$ErrorActionPreference = 'Stop'
if (-not $ScriptDir) { $ScriptDir = Split-Path -Parent $MyInvocation.MyCommand.Path }
$repo = (Resolve-Path (Join-Path $ScriptDir '..\..\..')).Path
if ($env:MCUPACK_BUILD) { $build = $env:MCUPACK_BUILD } else { $build = Join-Path $repo 'build' }
if ($env:MCUPACK_QT_ROOT) { $qtBin = Join-Path $env:MCUPACK_QT_ROOT 'bin' }
else { $qtBin = 'D:\Qt\6.11.3\msvc2022_64\bin' }

$ac6 = if ($env:MCUPACK_AC6_DIR) { $env:MCUPACK_AC6_DIR } else { 'C:\Keil_v5\ARM\ARMCLANG' }
$iar = if ($env:MCUPACK_IAR_DIR) { $env:MCUPACK_IAR_DIR } else { 'C:\Program Files (x86)\IAR Systems\Embedded Workbench 8.2\arm' }
$gcc = Join-Path $repo 'tools\sdk\gcc-12.3'
if ($Toolchain -eq 'ac6') {
    if (-not (Test-Path -LiteralPath (Join-Path $ac6 'bin\armclang.exe'))) {
        Write-Host "[mt-dialect] SKIP: no armclang at $ac6" -ForegroundColor Yellow
        $global:LASTEXITCODE = 0
        return
    }
    $ldExt = '.sct'
    $linkOpt = '--scatter'
    $dialectRegex = 'ARM Compiler 6 \(armclang\)'
} elseif ($Toolchain -eq 'iar') {
    if (-not (Test-Path -LiteralPath (Join-Path $iar 'bin\iccarm.exe'))) {
        Write-Host "[mt-dialect] SKIP: no iccarm at $iar" -ForegroundColor Yellow
        $global:LASTEXITCODE = 0
        return
    }
    $ldExt = '.icf'
    $linkOpt = '--config'
    $dialectRegex = 'IAR EWARM \(iccarm\)'
} elseif ($Toolchain -eq 'gcc') {
    if (-not (Test-Path -LiteralPath (Join-Path $gcc 'bin\arm-none-eabi-gcc.exe'))) {
        Write-Host "[mt-dialect] SKIP: no arm-none-eabi-gcc at $gcc" -ForegroundColor Yellow
        $global:LASTEXITCODE = 0
        return
    }
    $ldExt = '.ld'
    $linkOpt = '-T'
    # GCC dialect does not write MCU_DIALECT into CMakeCache (zero-regression path).
    $dialectRegex = ''
} else {
    throw "Unsupported toolchain: $Toolchain"
}

if ($Layout -eq 'bootapp') {
    $parts = @('BOOT:boot:0x08000000:0x4000', 'APP:app:0x08004000:0x78000', 'PARAM:param:0x0807C000:0x4000')
    $stems = @('boot', 'app_a')
    $elfs = @('boot', 'stm32f103ze')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'ota') {
    $parts = @('BOOT:boot:0x08000000:0x4000', 'OTA_A:app:0x08004000:0x3C000',
               'OTA_B:app:0x08040000:0x3C000', 'PARAM:param:0x0807C000:0x4000')
    $stems = @('boot', 'app_a', 'app_b')
    $elfs = @('boot', 'stm32f103ze', 'app_b')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'dualboot') {
    $parts = @('BOOT:boot:0x08000000:0x4000', 'APP_A:app:0x08004000:0x38000',
               'BOOT2:boot:0x0803C000:0x4000', 'APP_B:app:0x08040000:0x38000',
               'PARAM:param:0x0807C000:0x4000')
    $stems = @('boot_a', 'boot_b', 'app_a', 'app_b')
    $elfs = @('boot_a', 'boot_b', 'stm32f103ze', 'app_b')
    $bootElf = 'boot_a.elf'
} elseif ($Layout -eq 'bootapp0') {
    # A28: zero-based flash (HC32F460 DFP maps IROM1 at 0x00000000, bus alias).
    $parts = @('BOOT:boot:0x00000000:0x8000', 'APP:app:0x00008000:0x68000',
               'PARAM:param:0x00070000:0x8000')
    $stems = @('boot', 'app_a')
    $elfs = @('boot', 'app_a')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'bootapp_f4param') {
    # A49: F4 variable sectors (4x16K + 64K + 128K); PARAM in 128KB-sector region
    # (256KB = 2x128KB at 0x08020000, sector start) — safe dual-slot geometry.
    $parts = @('BOOT:boot:0x08000000:0x10000', 'APP:app:0x08010000:0x10000',
               'PARAM:param:0x08020000:0x40000')
    $stems = @('boot', 'app_a')
    $elfs = @('boot', 'stm32f407ve')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'bootapp_f7param') {
    # A49: F7 variable sectors (4x32K + 128K + 256K); PARAM 512KB = 2x256KB at
    # 0x08040000 (sector start of the 256KB region) — safe dual-slot geometry.
    $parts = @('BOOT:boot:0x08000000:0x10000', 'APP:app:0x08010000:0x30000',
               'PARAM:param:0x08040000:0x80000')
    $stems = @('boot', 'app_a')
    $elfs = @('boot', 'stm32f746zg')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'bootapp_h7param') {
    # A48: H7 128KB sector-aligned PARAM (256KB at 0x080C0000) — real dual-slot safety.
    $parts = @('BOOT:boot:0x08000000:0x20000', 'APP:app:0x08020000:0xA0000',
               'PARAM:param:0x080C0000:0x40000')
    $stems = @('boot', 'app_a')
    $elfs = @('boot', 'stm32h743zgtx')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'bootapp128') {
    # A31: 128 KB flash (STM32G071RB).
    $parts = @('BOOT:boot:0x08000000:0x2000', 'APP:app:0x08002000:0x1A000',
               'PARAM:param:0x0801C000:0x4000')
    $stems = @('boot', 'app_a')
    $elfs = @('boot', 'app_a')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'bootapp32') {
    # A31: 32 KB flash (STM32C031C6, smallest partition-capable device probed).
    $parts = @('BOOT:boot:0x08000000:0x1000', 'APP:app:0x08001000:0x6000',
               'PARAM:param:0x08007000:0x1000')
    $stems = @('boot', 'app_a')
    $elfs = @('boot', 'app_a')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'bootapp0_128') {
    # A34: zero-based 128 KB flash (SWM181xC IROM1 starts at 0x00000000).
    $parts = @('BOOT:boot:0x00000000:0x2000', 'APP:app:0x00002000:0x1A000',
               'PARAM:param:0x0001C000:0x4000')
    $stems = @('boot', 'app_a')
    $elfs = @('boot', 'app_a')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'bootapp0_32') {
    # A34: zero-based 32 KB flash (SWM201x6 IROM1 starts at 0x00000000).
    $parts = @('BOOT:boot:0x00000000:0x1000', 'APP:app:0x00001000:0x6000',
               'PARAM:param:0x00007000:0x1000')
    $stems = @('boot', 'app_a')
    $elfs = @('boot', 'app_a')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'ota128') {
    # A33: 128 KB flash dual-App OTA (STM32G071RB / STM32L072CZTx).
    $parts = @('BOOT:boot:0x08000000:0x2000', 'OTA_A:app:0x08002000:0xD000',
               'OTA_B:app:0x0800F000:0xD000', 'PARAM:param:0x0801C000:0x4000')
    $stems = @('boot', 'app_a', 'app_b')
    $elfs = @('boot', 'app_a', 'app_b')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'ota32') {
    # A33: 32 KB flash dual-App OTA (STM32C031C6 / STM32F030R8Tx).
    $parts = @('BOOT:boot:0x08000000:0x1000', 'OTA_A:app:0x08001000:0x3000',
               'OTA_B:app:0x08004000:0x3000', 'PARAM:param:0x08007000:0x1000')
    $stems = @('boot', 'app_a', 'app_b')
    $elfs = @('boot', 'app_a', 'app_b')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'dualboot32') {
    # A33: 32 KB flash dual-BOOT + dual-App (5 targets, 28 KB used).
    $parts = @('BOOT:boot:0x08000000:0x1000', 'APP_A:app:0x08001000:0x2000',
               'BOOT2:boot:0x08003000:0x1000', 'APP_B:app:0x08004000:0x2000',
               'PARAM:param:0x08006000:0x1000')
    $stems = @('boot_a', 'boot_b', 'app_a', 'app_b')
    $elfs = @('boot_a', 'boot_b', 'app_a', 'app_b')
    $bootElf = 'boot_a.elf'
} elseif ($Layout -eq 'ota64') {
    # A35: 64 KB flash dual-App OTA (GD32F130C8 at 0x08000000).
    $parts = @('BOOT:boot:0x08000000:0x1000', 'OTA_A:app:0x08001000:0x6000',
               'OTA_B:app:0x08007000:0x6000', 'PARAM:param:0x0800D000:0x3000')
    $stems = @('boot', 'app_a', 'app_b')
    $elfs = @('boot', 'app_a', 'app_b')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'ota0') {
    # A35: 512 KB zero-based dual-App OTA (SWM341xE).
    $parts = @('BOOT:boot:0x00000000:0x4000', 'OTA_A:app:0x00004000:0x3C000',
               'OTA_B:app:0x00040000:0x3C000', 'PARAM:param:0x0007C000:0x4000')
    $stems = @('boot', 'app_a', 'app_b')
    $elfs = @('boot', 'app_a', 'app_b')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'dualboot0') {
    # A35: 512 KB zero-based dual-BOOT + dual-App (5 targets, SWM341xE).
    $parts = @('BOOT:boot:0x00000000:0x4000', 'APP_A:app:0x00004000:0x38000',
               'BOOT2:boot:0x0003C000:0x4000', 'APP_B:app:0x00040000:0x38000',
               'PARAM:param:0x0007C000:0x4000')
    $stems = @('boot_a', 'boot_b', 'app_a', 'app_b')
    $elfs = @('boot_a', 'boot_b', 'app_a', 'app_b')
    $bootElf = 'boot_a.elf'
} elseif ($Layout -eq 'ota0_128') {
    # A35: 128 KB zero-based dual-App OTA (SWM181xC / SWM260xB).
    $parts = @('BOOT:boot:0x00000000:0x2000', 'OTA_A:app:0x00002000:0xD000',
               'OTA_B:app:0x0000F000:0xD000', 'PARAM:param:0x0001C000:0x4000')
    $stems = @('boot', 'app_a', 'app_b')
    $elfs = @('boot', 'app_a', 'app_b')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'ota0_64') {
    # A35: 64 KB zero-based dual-App OTA (SWM211x8).
    $parts = @('BOOT:boot:0x00000000:0x1000', 'OTA_A:app:0x00001000:0x6000',
               'OTA_B:app:0x00007000:0x6000', 'PARAM:param:0x0000D000:0x3000')
    $stems = @('boot', 'app_a', 'app_b')
    $elfs = @('boot', 'app_a', 'app_b')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'ota0_32') {
    # A35: 32 KB zero-based dual-App OTA (SWM201x6).
    $parts = @('BOOT:boot:0x00000000:0x1000', 'OTA_A:app:0x00001000:0x3000',
               'OTA_B:app:0x00004000:0x3000', 'PARAM:param:0x00007000:0x1000')
    $stems = @('boot', 'app_a', 'app_b')
    $elfs = @('boot', 'app_a', 'app_b')
    $bootElf = 'boot.elf'
} elseif ($Layout -eq 'dualboot0_32') {
    # A35: 32 KB zero-based dual-BOOT + dual-App (5 targets, SWM201x6).
    $parts = @('BOOT:boot:0x00000000:0x1000', 'APP_A:app:0x00001000:0x2000',
               'BOOT2:boot:0x00003000:0x1000', 'APP_B:app:0x00004000:0x2000',
               'PARAM:param:0x00006000:0x1000')
    $stems = @('boot_a', 'boot_b', 'app_a', 'app_b')
    $elfs = @('boot_a', 'boot_b', 'app_a', 'app_b')
    $bootElf = 'boot_a.elf'
} elseif ($Layout -eq 'dualboot128') {
    # A36b: 128 KB dual-BOOT + dual-App (5 targets, 112 KB used; 256 KB 器件下沿兼容).
    $parts = @('BOOT:boot:0x08000000:0x2000', 'APP_A:app:0x08002000:0xC000',
               'BOOT2:boot:0x0800E000:0x2000', 'APP_B:app:0x08010000:0xC000',
               'PARAM:param:0x0801C000:0x4000')
    $stems = @('boot_a', 'boot_b', 'app_a', 'app_b')
    $elfs = @('boot_a', 'boot_b', 'app_a', 'app_b')
    $bootElf = 'boot_a.elf'
} elseif ($Layout -eq 'dualboot64') {
    # A36b: 64 KB dual-BOOT + dual-App (5 targets, 56 KB used).
    $parts = @('BOOT:boot:0x08000000:0x1000', 'APP_A:app:0x08001000:0x6000',
               'BOOT2:boot:0x08007000:0x1000', 'APP_B:app:0x08008000:0x6000',
               'PARAM:param:0x0800E000:0x2000')
    $stems = @('boot_a', 'boot_b', 'app_a', 'app_b')
    $elfs = @('boot_a', 'boot_b', 'app_a', 'app_b')
    $bootElf = 'boot_a.elf'
} elseif ($Layout -eq 'dualboot0_64') {
    # A36b: 64 KB zero-based dual-BOOT + dual-App (CW32F030C8 IROM1 从 0x00000000 起).
    $parts = @('BOOT:boot:0x00000000:0x1000', 'APP_A:app:0x00001000:0x6000',
               'BOOT2:boot:0x00007000:0x1000', 'APP_B:app:0x00008000:0x6000',
               'PARAM:param:0x0000E000:0x2000')
    $stems = @('boot_a', 'boot_b', 'app_a', 'app_b')
    $elfs = @('boot_a', 'boot_b', 'app_a', 'app_b')
    $bootElf = 'boot_a.elf'
} else {
    throw "Unsupported layout: $Layout"
}
# Family override (A27): elf output stems follow the device name (app_a OUTPUT_NAME
# = device lowercase); non-F1 families have no partition_flash_f1.c to check.
if ($ElfStems) { $elfs = $ElfStems.Split(',') }
$isF1 = $Device -match '^STM32F1'

$env:PATH = (Join-Path $build 'src') + ';' + $qtBin + ';D:\Qt\Tools\Ninja;' + $env:PATH
$gen = Join-Path $build 'src\mcupack_gen.exe'
$pack = if ($Pack) { $Pack } else { Join-Path $repo 'tests\data\packs\mini-f1.pack' }
if (-not (Test-Path -LiteralPath $pack)) { throw "Missing pack: $pack" }
$cmsis = Join-Path $repo 'tools\sdk\cmsis\Include'
$out = Join-Path $env:TEMP ('mcupack-mt-' + $Toolchain + '-' + $Layout + '-' + $Device.ToLower())
if (Test-Path -LiteralPath $out) { Remove-Item -LiteralPath $out -Recurse -Force }

# AC6 intentionally omits --gcc: --profile ac6 must inject MCU_AC6_DIR in preset.
$genArgs = @($pack, '--device', $Device, '--out', $out, '--template', 'reg',
    '--profile', $Toolchain, '--cmsis', $cmsis, '--hse', '8000000',
    '--led', $Led, '--led-active-low', '--active-image', 'BOOT', '--force')
foreach ($p in $parts) { $genArgs += @('--partition', $p) }
if ($Toolchain -eq 'gcc') { $genArgs += @('--gcc', $gcc, '--toolchain', (Join-Path $repo 'cmake\arm-none-eabi.cmake')) }
Write-Host "[mt-dialect] CLI generate [$Toolchain / $Layout] ..." -ForegroundColor Cyan
& $gen @genArgs 2>&1 | Out-String -Width 200 | Write-Host
if ($LASTEXITCODE -ne 0) { throw "CLI generate failed: $LASTEXITCODE" }

# Per-target linker scripts and CMake targets.
$cmakeLists = Get-Content -LiteralPath (Join-Path $out 'CMakeLists.txt') -Raw
foreach ($stem in $stems) {
    $script = Join-Path $out ('ld\' + $stem + $ldExt)
    if (-not (Test-Path -LiteralPath $script)) { throw "Missing $stem$ldExt" }
    if ($cmakeLists -notmatch 'add_executable\(' + [regex]::Escape($stem) + '\b') {
        throw "CMakeLists missing target $stem"
    }
    if ($cmakeLists -notmatch [regex]::Escape($linkOpt) + '\s+"\$\{CMAKE_CURRENT_SOURCE_DIR\}/ld/' + [regex]::Escape($stem) + [regex]::Escape($ldExt)) {
        throw "CMakeLists missing per-target $linkOpt for $stem$ldExt"
    }
}
# IAR --require_prototypes: the F1 flash hook implementation must see prototypes.
if ($isF1) {
    $flashSrc = Get-Content -LiteralPath (Join-Path $out 'src\partition_flash_f1.c') -Raw
    if ($flashSrc -notmatch '#include "partitions\.h"') {
        throw 'partition_flash_f1.c missing partitions.h prototype include'
    }
}

$cmake = 'D:\Qt\Tools\CMake_64\bin\cmake.exe'
Push-Location $out
$SavedEap = $ErrorActionPreference
try {
    $ErrorActionPreference = 'Continue'
    & $cmake --preset debug -Wno-dev 2>&1 | Out-String -Width 200 | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "cmake configure failed: $LASTEXITCODE" }
    & $cmake --build --preset debug --parallel 2 2>&1 | Out-String -Width 200 | Write-Host
    if ($LASTEXITCODE -ne 0) { throw "cmake build failed: $LASTEXITCODE" }
} finally { $ErrorActionPreference = $SavedEap; Pop-Location }

$cache = Get-Content -LiteralPath (Join-Path $out 'build\debug\CMakeCache.txt') -Raw
if ($dialectRegex -and $cache -notmatch $dialectRegex) { throw "Dialect mismatch in CMakeCache [$Toolchain]" }
foreach ($base in $elfs) {
    foreach ($ext in @('elf', 'hex', 'bin')) {
        $p = Join-Path $out ('build\debug\' + $base + '.' + $ext)
        if (-not (Test-Path -LiteralPath $p)) { throw "Missing artifact $base.$ext" }
    }
}
if ($Toolchain -eq 'ac6') {
    $symbols = & (Join-Path $ac6 'bin\fromelf.exe') --text -s (Join-Path $out ('build\debug\' + $bootElf)) 2>&1 | Out-String
    # A48: when PARAM geometry is unsafe, rt_write() is guard-disabled so
    # --gc-sections legitimately drops the erase hook; read path must survive.
    $phText = Get-Content -LiteralPath (Join-Path $out 'src\partitions.h') -Raw
    $storeText = Get-Content -LiteralPath (Join-Path $out 'src\partition_store.c') -Raw
    $geomOk = $phText -match '#define\s+MCUPACK_RT_PARAM_GEOM_OK\s+1'
    if ($symbols -notmatch 'mcupack_rt_load') {
        throw 'AC6 boot ELF missing mcupack_rt_load'
    }
    if ($geomOk) {
        if ($symbols -notmatch 'mcupack_partition_flash_erase') {
            throw 'AC6 boot ELF missing mcupack_partition_flash_erase'
        }
    } elseif ($storeText -notmatch '#if\s+defined\(MCUPACK_RT_PARAM_GEOM_OK\)\s+&&\s+!MCUPACK_RT_PARAM_GEOM_OK') {
        throw 'Geometry-unsafe layout missing A48 write guard'
    }
}
Write-Host "[mt-dialect] REAL CROSS-COMPILE OK [${Toolchain}/${Layout}: $($stems -join '+') + $ldExt + multi elf/hex/bin]" -ForegroundColor Green
