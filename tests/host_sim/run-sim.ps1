# 主机桩仿真：把生成工程的 C 代码在 PC 上跑起来（不需要硬件、不需要 Renode、不需要联网）
#
#   .\tests\host_sim\run-sim.ps1 -Project 'E:\work\mcuPlugin\out\board-m3s'
#   .\tests\host_sim\run-sim.ps1 -Project 'E:\work\mcuPlugin\out\board-m3s' -Clock
#
# 默认模式：跑 src\main.c，验证「点灯极性与翻转 + 波特率参数 + 端口时钟」。
# -Clock 模式：跑 src\system_clock.c 的两条超时分支（PLL 不锁 / SWS 切不过），
#               断言都回退 HSI 并置降级标志，且第二处超时**必须把 SW 写回 HSI**（M56 回归）。
#
# 退出码：0 通过；2 断言失败（见 stderr 的 SIM 行）；3 没跑到 4 个 tick；4 编译失败
param(
    [Parameter(Mandatory = $true)][string]$Project,
    [switch]$Clock
)
$ErrorActionPreference = 'Stop'

# ---- 与 build.ps1 一致的 MSVC/SDK 环境（本机注册表 SDK 根目录是坏的，必须手工补 INCLUDE/LIB）----
$CmdExe  = 'C:\Windows\System32\cmd.exe'
$VcVars  = 'C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Auxiliary\Build\vcvars64.bat'
$MsvcVer = '14.44'
$SdkVer  = '10.0.26100.0'
$SdkRoot = 'C:\Program Files (x86)\Windows Kits\10'
$SdkBin  = "$SdkRoot\bin\$SdkVer\x64"

$Here = Split-Path -Parent $MyInvocation.MyCommand.Path
$Work = Join-Path $env:TEMP 'mcupack-host-sim'
New-Item -ItemType Directory -Force -Path $Work | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $Work 'obj') | Out-Null

$envLines = & $CmdExe /c "`"$VcVars`" -vcvars_ver=$MsvcVer >nul && set"
foreach ($line in $envLines) {
    $eq = $line.IndexOf('=')
    if ($eq -lt 1) { continue }
    $name = $line.Substring(0, $eq)
    $value = $line.Substring($eq + 1)
    try { Set-Item -Path "Env:$name" -Value $value -ErrorAction Stop } catch { }
}
$env:Path    = "$SdkBin;C:\Windows\System32;" + $env:Path
$env:INCLUDE = "$SdkRoot\Include\$SdkVer\ucrt;$SdkRoot\Include\$SdkVer\um;$SdkRoot\Include\$SdkVer\shared;$SdkRoot\Include\$SdkVer\winrt;" + $env:INCLUDE
$env:LIB     = "$SdkRoot\Lib\$SdkVer\um\x64;$SdkRoot\Lib\$SdkVer\ucrt\x64;" + $env:LIB

if ($Clock) {
    # ---- 时钟失败分支（M56）：跑生成工程的 system_clock.c ----
    $ClockC = Join-Path $Project 'src\system_clock.c'
    if (-not (Test-Path -LiteralPath $ClockC)) { throw "找不到 $ClockC（先跑 mcupack_gen 生成工程）" }

    $Exe = Join-Path $Work 'sim_clock.exe'
    & cl.exe /nologo /W3 /utf-8 /c "/I$Here" $ClockC "/Fo$Work\obj\clock.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-clock.log') -Encoding utf8
    $rc1 = $LASTEXITCODE
    & cl.exe /nologo /W3 /utf-8 /c "/I$Here" (Join-Path $Here 'sim_clock.c') "/Fo$Work\obj\sim_clock.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-simclock.log') -Encoding utf8
    $rc2 = $LASTEXITCODE
    if ($rc1 -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-clock.log') }
    if ($rc2 -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-simclock.log') }
    if ($rc1 -ne 0 -or $rc2 -ne 0) { exit 4 }
    & cl.exe /nologo "/Fe$Exe" "/Fo$Work\obj\" "$Work\obj\clock.obj" "$Work\obj\sim_clock.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-link.log') -Encoding utf8
    if ($LASTEXITCODE -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-link.log'); exit 4 }

    & $Exe 2> (Join-Path $Work 'run-clock.err')
    $rc = $LASTEXITCODE
    Get-Content -LiteralPath (Join-Path $Work 'run-clock.err')
    exit $rc
}

$MainC = Join-Path $Project 'src\main.c'
if (-not (Test-Path -LiteralPath $MainC)) { throw "找不到 $MainC（先跑 mcupack_gen 生成工程）" }

$Exe = Join-Path $Work 'sim_main.exe'
# 分两次编译：/D 只作用于生成代码，不能污染 sim_main.c
& cl.exe /nologo /W3 /utf-8 /c /Dmain=mcupack_app_main "/I$Here" $MainC "/Fo$Work\obj\main.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-main.log') -Encoding utf8
$rc1 = $LASTEXITCODE
& cl.exe /nologo /W3 /utf-8 /c "/I$Here" (Join-Path $Here 'sim_main.c') "/Fo$Work\obj\sim_main.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-sim.log') -Encoding utf8
$rc2 = $LASTEXITCODE
if ($rc1 -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-main.log') }
if ($rc2 -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-sim.log') }
if ($rc1 -ne 0 -or $rc2 -ne 0) { exit 4 }
& cl.exe /nologo "/Fe$Exe" "/Fo$Work\obj\" "$Work\obj\main.obj" "$Work\obj\sim_main.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-link.log') -Encoding utf8
if ($LASTEXITCODE -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-link.log'); exit 4 }

& $Exe 2> (Join-Path $Work 'run.err')
$rc = $LASTEXITCODE
Get-Content -LiteralPath (Join-Path $Work 'run.err')
exit $rc
