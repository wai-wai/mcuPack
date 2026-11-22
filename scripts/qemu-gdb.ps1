# 用 GDB 连 QEMU 的 gdbstub，先在无板状态下把「断点/符号/寄存器」链路跑通
#
#   .\scripts\qemu-gdb.ps1 -Elf 'C:\...\stm32f100rb'
#   .\scripts\qemu-gdb.ps1 -Elf <elf> -Machine stm32vldiscovery -Cmd 'break main'
#
# 说明：QEMU 里 GPIO/RCC 没有建模（官方文档 Missing 列表），所以这里能验的是
#       「ELF 加载 + 向量表 + 断点 + 变量读取」，不能验点灯和真实主频。
param(
    [Parameter(Mandatory = $true)][string]$Elf,
    [string]$Machine = 'stm32vldiscovery',
    [int]   $Port    = 1234,
    [string]$Break   = 'main',
    [int]   $TimeoutSec = 15,
    [string]$Qemu = 'D:\Program Files\qemu\qemu-system-arm.exe',
    [string]$Gdb  = ''   # 缺省取 <仓库根>\tools\sdk\gcc-12.3\bin\arm-none-eabi-gdb.exe
)
$ErrorActionPreference = 'Stop'

$RepoRoot = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
if (-not $Gdb) { $Gdb = Join-Path $RepoRoot 'tools\sdk\gcc-12.3\bin\arm-none-eabi-gdb.exe' }
foreach ($p in @($Qemu, $Gdb)) { if (-not (Test-Path -LiteralPath $p)) { throw "缺少必需组件: $p" } }
if (-not (Test-Path -LiteralPath $Elf)) { throw "找不到 ELF: $Elf" }

$Work   = Join-Path $env:TEMP 'mcupack-qemu-gdb'
New-Item -ItemType Directory -Force -Path $Work | Out-Null
$Cmds   = Join-Path $Work 'cmds.gdb'
$GOut   = Join-Path $Work 'gdb.out'
$GErr   = Join-Path $Work 'gdb.err'

$script = @(
    "target remote :$Port"
    "info registers pc sp"
    "x/2xw 0x08000000"
    "break $Break"
    "continue"
    "info registers pc"
    "bt 3"
    "detach"
    "quit"
) -join "`r`n"
[IO.File]::WriteAllText($Cmds, $script + "`r`n", (New-Object Text.UTF8Encoding $false))

# QEMU 以 -S 启动（停在复位处），再把 gdbserver 挂在 -gdb 上
$qp = Start-Process -FilePath $Qemu -ArgumentList @('-M', $Machine, '-kernel', $Elf, '-nographic',
        '-S', '-gdb', "tcp::$Port,ipv4") -RedirectStandardOutput (Join-Path $Work 'qemu.out') `
        -RedirectStandardError (Join-Path $Work 'qemu.err') -NoNewWindow -PassThru
Start-Sleep -Seconds 2

$gp = Start-Process -FilePath $Gdb -ArgumentList @('-batch', '-x', $Cmds, $Elf) `
        -RedirectStandardOutput $GOut -RedirectStandardError $GErr -NoNewWindow -PassThru
$deadline = (Get-Date).AddSeconds($TimeoutSec)
while (-not $gp.HasExited -and (Get-Date) -lt $deadline) { Start-Sleep -Milliseconds 500 }
if (-not $gp.HasExited) { Stop-Process -Id $gp.Id -Force }
if (-not $qp.HasExited) { Stop-Process -Id $qp.Id -Force }
Start-Sleep -Milliseconds 300

"--- gdb ---"
[IO.File]::ReadAllText($GOut)
if ((Get-Item -LiteralPath $GErr).Length -gt 0) { "--- gdb stderr ---"; [IO.File]::ReadAllText($GErr) }
"（日志在 $Work）"
