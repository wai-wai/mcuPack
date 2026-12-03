# 用 QEMU 跑 McuPack 生成的固件（仿真，不是烧录）
#
# 说明：QEMU 没有 STM32F103 机型，只有 STM32F100（stm32vldiscovery）/ F205 / F405。
#       本脚本默认生成一个与 stm32vldiscovery 内存完全对齐的 F100RB 工程（128 KB / 8 KB）来验证
#       「链接 + 向量表 + 启动 + printf→USART 通路 + 主循环」；GPIO/RCC 不被 QEMU 建模，
#       所以灯不会亮、主频会退回 HSI 8 MHz，真实外设仍需上板。
#
#   .\scripts\qemu-run.ps1                     # 默认：STM32F100RB + stm32vldiscovery
#   .\scripts\qemu-run.ps1 -Seconds 6 -Keep    # 跑 6 秒并保留生成工程
#   .\scripts\qemu-run.ps1 -Device STM32F103ZET6 -Machine netduinoplus2   # 反例，用来验证机型不匹配
param(
    [string]$Pack     = '',   # 缺省取 <仓库根>\tools\Keil.STM32F1xx_DFP.2.4.0.pack
    [string]$Device   = 'STM32F100RB',
    [string]$Machine  = 'stm32vldiscovery',
    [int]   $Seconds   = 3,
    [string]$Led      = 'C8',
    [switch]$LedActiveLow,
    [switch]$Keep,
    [string]$CMake    = 'D:\Qt\Tools\CMake_64\bin\cmake.exe',
    [string]$Qemu     = 'D:\Program Files\qemu\qemu-system-arm.exe',
    [string]$QtBin    = 'D:\Qt\6.11.3\msvc2022_64\bin'
)
$ErrorActionPreference = 'Stop'

$RepoRoot = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
$Gen      = Join-Path $RepoRoot 'build\src\mcupack_gen.exe'
if (-not $Pack) { $Pack = Join-Path $RepoRoot 'tools\Keil.STM32F1xx_DFP.2.4.0.pack' }
$OutDir   = Join-Path $env:TEMP 'mcupack-qemu'
$LogDir   = Join-Path $OutDir 'logs'

foreach ($p in @($Gen, $CMake, $Qemu, $Pack)) {
    if (-not (Test-Path -LiteralPath $p)) { throw "缺少必需组件: $p" }
}

# gen 是 Qt 程序，PATH 里没有 Qt 的 bin 会以 rc=-1073741515 静默崩掉
$env:Path = "$QtBin;" + $env:Path

if (Test-Path -LiteralPath $OutDir) { Remove-Item -LiteralPath $OutDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $LogDir | Out-Null

Write-Host "[1/4] 生成 $Device 工程 -> $OutDir" -ForegroundColor Cyan
& $Gen $Pack --device $Device --out $OutDir --hse 8000000 --led $Led --led-active-low --force *> (Join-Path $LogDir 'gen.log')
if ($LASTEXITCODE -ne 0) { Get-Content -LiteralPath (Join-Path $LogDir 'gen.log'); throw 'mcupack_gen 失败' }

Write-Host "[2/4] 配置 + 编译" -ForegroundColor Cyan
Push-Location $OutDir
& $CMake --preset debug *> (Join-Path $LogDir 'configure.log')
if ($LASTEXITCODE -ne 0) { Pop-Location; Get-Content -LiteralPath (Join-Path $LogDir 'configure.log'); throw 'configure 失败' }
& $CMake --build --preset debug *> (Join-Path $LogDir 'build.log')
$buildRc = $LASTEXITCODE
Pop-Location
if ($buildRc -ne 0) { Get-Content -LiteralPath (Join-Path $LogDir 'build.log'); throw 'build 失败' }

# F7-3：产物实际名是 <工程名>.elf（target 属性 SUFFIX ".elf"），而 -Filter 无
# 通配符时是精确匹配——传 'stm32f100rb' 命中 0 个文件，脚本必抛"找不到固件"。
# 用通配符后优先挑 .elf（另有同名 .bin/.hex，QEMU -kernel 只吃 ELF）。
$Firmware = Get-ChildItem -LiteralPath (Join-Path $OutDir 'build\debug') -Filter "$($Device.ToLower())*" -ErrorAction SilentlyContinue |
            Where-Object { $_.Extension -eq '.elf' } |
            Select-Object -First 1
if (-not $Firmware) { throw "找不到 ELF 编译产物（期望 build\debug\$($Device.ToLower()).elf）" }
Write-Host ("[3/4] 固件: {0}  {1} KB" -f $Firmware.FullName, [math]::Round($Firmware.Length / 1KB, 1)) -ForegroundColor Cyan

Write-Host "[4/4] QEMU -M $Machine 运行 $Seconds 秒" -ForegroundColor Cyan
$outFile = Join-Path $LogDir 'serial.out'
$errFile = Join-Path $LogDir 'serial.err'
$proc = Start-Process -FilePath $Qemu `
        -ArgumentList @('-M', $Machine, '-kernel', $Firmware.FullName, '-nographic') `
        -RedirectStandardOutput $outFile -RedirectStandardError $errFile -NoNewWindow -PassThru
Start-Sleep -Seconds $Seconds
if (-not $proc.HasExited) { Stop-Process -Id $proc.Id -Force }
Start-Sleep -Milliseconds 300

$serial = if (Test-Path -LiteralPath $outFile) { [IO.File]::ReadAllText($outFile) } else { '' }
$errTxt = if (Test-Path -LiteralPath $errFile) { [IO.File]::ReadAllText($errFile) } else { '' }
$ready  = $serial -match 'ready'
$ticks  = ([regex]::Matches($serial, 'tick')).Count

"--- 串口 ---"
($serial -split "`r?`n" | Select-Object -First 4) -join "`n"
"（tick 行数: $ticks）"
if ($errTxt.Trim().Length -gt 0) { "--- QEMU stderr ---"; ($errTxt -split "`r?`n" | Select-Object -First 3) -join "`n" }

if (-not $Keep) { Remove-Item -LiteralPath $OutDir -Recurse -Force -ErrorAction SilentlyContinue }
else { "生成工程保留在: $OutDir" }

if ($ready -and $ticks -ge 2) { exit 0 }
exit 2
