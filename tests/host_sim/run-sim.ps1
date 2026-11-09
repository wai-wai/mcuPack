# 主机桩仿真：把生成工程的 main.c 在 PC 上跑起来（不需要硬件、不需要 Renode、不需要联网）
#
#   .\tests\host_sim\run-sim.ps1 -Project 'E:\work\mcuPlugin\out\board-m3s'
#
# 退出码：0 通过；2 断言失败（见 stderr 的 SIM 行）；3 没跑到 4 个 tick；4 编译失败
param(
    [Parameter(Mandatory = $true)][string]$Project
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
