# McuPack 自包含分发包构建脚本（Windows PowerShell 5.1 兼容）
#
# 从本地构建产物抽出「插件运行所需的全部文件」，连同安装器打成版本化 zip。
# 目标机有 Qt Creator 20.0.2(x64) 即可双击安装，不需要本仓库源码。
#
# 用法：
#   powershell -ExecutionPolicy Bypass -File tools\setup\build-dist.ps1
#   powershell -ExecutionPolicy Bypass -File tools\setup\build-dist.ps1 -BuildDir D:\src\mcuPlugin\build
#
# 产物：dist\McuPack-<version>-dist.zip
[CmdletBinding()]
param(
    [string]$BuildDir,
    [string]$SrcDir,
    [string]$OutZip,
    # v2.197：按目标 IDE 出包；v20 默认（历史行为不变），v21 显式传 21/6.12
    [string]$IdeMajor = '20',
    [string]$QtMinor  = '6.11'
)

$ErrorActionPreference = 'Stop'
if (-not $SrcDir) { $SrcDir = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path }
if (-not $BuildDir) { $BuildDir = Join-Path $SrcDir 'build' }

# 版本从 manifest 读（唯一事实源）
$manifest = Join-Path $SrcDir 'src\McuPack.json'
$text = Get-Content -LiteralPath $manifest -Raw -Encoding UTF8
if ($text -notmatch '"Version"\s*:\s*"(\d+\.\d+\.\d+)"') { throw "读不到 McuPack.json 的 Version: $manifest" }
$version = $Matches[1]

# 载荷文件：源路径 → payload 内相对路径。缺一即红灯（分发包必须自包含）。
$payloadMap = @(
    [pscustomobject]@{ Src = (Join-Path $BuildDir 'lib\qtcreator\plugins\McuPack.dll'); Name = 'McuPack.dll' },
    [pscustomobject]@{ Src = (Join-Path $SrcDir    'tools\sdk\qt-serialport\Qt6SerialPort.dll'); Name = 'Qt6SerialPort.dll' },
    [pscustomobject]@{ Src = (Join-Path $BuildDir 'src\mcupack_debug.exe'); Name = 'mcupack_debug.exe' },
    [pscustomobject]@{ Src = (Join-Path $SrcDir    'cmake\arm-none-eabi.cmake'); Name = 'arm-none-eabi.cmake' },
    [pscustomobject]@{ Src = (Join-Path $SrcDir    'tools\ninja-win\ninja.exe'); Name = 'ninja.exe' }
)

# v2.184：pyOCD（PyInstaller 单文件 pyocd.exe）随包分发——安装器装进插件资源
# bin\ 并把该目录注册进用户 PATH，所有后端解析点靠 PATH 裸名兜底命中（E030 消失）。
$pyocdSrc = Join-Path $SrcDir 'tools\sdk\pyocd\pyocd.exe'
if (-not (Test-Path -LiteralPath $pyocdSrc)) {
    throw "pyocd.exe 缺件: $pyocdSrc（先跑 tools\setup\build-pyocd.ps1）"
}
$payloadMap += [pscustomobject]@{ Src = $pyocdSrc; Name = 'pyocd.exe' }

foreach ($p in $payloadMap) {
    if (-not (Test-Path -LiteralPath $p.Src)) { throw "载荷缺件: $($p.Src)（先跑一次完整 build.ps1）" }
}

# CMSIS Core 头（v2.182）：向导 P6 生成必需 core_cm3.h 等 4 头，目标机没有开发机的
# <toolsRoot>\sdk\cmsis 布局——随包分发，安装器落到插件资源 <plugins>/McuPack/cmsis/。
$cmsisSrcDir = Join-Path $SrcDir 'tools\sdk\cmsis\Include'
if (-not (Test-Path -LiteralPath (Join-Path $cmsisSrcDir 'core_cm3.h'))) {
    throw "CMSIS Core 头缺件: $cmsisSrcDir（应有 core_cm3.h 等）"
}

# GUI 安装器（v2.181）：目标机双击即装/卸，与批处理安装器并存
$setupExe = Join-Path $BuildDir 'src\mcupack_setup.exe'
if (-not (Test-Path -LiteralPath $setupExe)) { throw "GUI 安装器缺件: $setupExe（先跑一次完整 build.ps1）" }

# windeployqt：给安装器配最小 Qt 运行时（分发 zip 根自包含，不依赖 IDE bin 的 PATH）
$windeployqt = $null
foreach ($cand in @(Get-ChildItem -Path 'D:\Qt','C:\Qt' -Filter 'windeployqt.exe' -Recurse -ErrorAction SilentlyContinue |
                    Where-Object { $_.FullName -match 'msvc\d{4}_64' } | Sort-Object FullName -Descending)) {
    $windeployqt = $cand.FullName
    break
}
if (-not $windeployqt) { throw "找不到 windeployqt.exe（D:\Qt / C:\Qt 下 msvc x64 目录）" }

$installerFiles = @(
    (Join-Path $PSScriptRoot 'dist-install.ps1'),
    (Join-Path $PSScriptRoot 'dist-install.cmd'),
    (Join-Path $PSScriptRoot 'README-分发安装.md'),
    (Join-Path $SrcDir 'LICENSE'),
    (Join-Path $SrcDir 'THIRD-PARTY.md')
)
foreach ($f in $installerFiles) {
    if (-not (Test-Path -LiteralPath $f)) { throw "安装器/文档缺件: $f" }
}

$distDir = Join-Path $SrcDir 'dist'
if (-not (Test-Path -LiteralPath $distDir)) { New-Item -ItemType Directory -Path $distDir | Out-Null }
if (-not $OutZip) { $OutZip = Join-Path $distDir ("McuPack-$version-dist.zip") }

$stage = Join-Path $env:TEMP ("mcupack-dist-" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $stage | Out-Null
try {
    $payloadDir = Join-Path $stage 'payload'
    New-Item -ItemType Directory -Path $payloadDir | Out-Null
    foreach ($p in $payloadMap) {
        Copy-Item -LiteralPath $p.Src -Destination (Join-Path $payloadDir $p.Name) -Force
    }
    New-Item -ItemType Directory -Path (Join-Path $payloadDir 'cmsis') | Out-Null
    Copy-Item -Path (Join-Path $cmsisSrcDir '*.h') -Destination (Join-Path $payloadDir 'cmsis') -Force
    if (@(Get-ChildItem -LiteralPath (Join-Path $payloadDir 'cmsis') -Filter '*.h').Count -lt 25) {
        throw "CMSIS 头拷贝异常：payload\cmsis 下不足 25 个 .h"
    }
    foreach ($f in $installerFiles) {
        Copy-Item -LiteralPath $f -Destination (Join-Path $stage (Split-Path -Leaf $f)) -Force
    }
    # v2.197：v21 包把批处理安装器的 IDE/Qt 门禁默认值改写为目标版本
    # （GUI 安装器 MpackSetup.exe 的门禁在 build-qtc21 编译期已由清单注入宏固化）。
    if ($IdeMajor -ne '20' -or $QtMinor -ne '6.11') {
        $batch = Join-Path $stage 'dist-install.ps1'
        $bt = Get-Content -LiteralPath $batch -Raw -Encoding UTF8
        $bt = $bt -replace '\[string\]\$IdeMajor = ''20''', "[string]`$IdeMajor = '$IdeMajor'"
        $bt = $bt -replace '\[string\]\$QtMinor  = ''6\.11''', "[string]`$QtMinor  = '$QtMinor'"
        Set-Content -LiteralPath $batch -Value $bt -Encoding UTF8
    }
    Copy-Item -LiteralPath $setupExe -Destination (Join-Path $stage 'McuPackSetup.exe') -Force
    # 最小 Qt 运行时（Core/Gui/Widgets + platform 插件等），离线首启不落空。
    # windeployqt 会往 stderr 打无害警告（dxcompiler/dxil），PS5.1 在 EAP=Stop 下
    # 会把它当 NativeCommandError 终止脚本——这里临时降级错误偏好。
    $prevEap = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    & $windeployqt --release --no-translations --no-opengl-sw --no-system-d3d-compiler `
        --no-quick (Join-Path $stage 'McuPackSetup.exe') > $null 2>&1
    $wqExit = $LASTEXITCODE
    $ErrorActionPreference = $prevEap
    if ($wqExit -ne 0) { throw "windeployqt 失败（退出码 $wqExit）" }
    if (Test-Path -LiteralPath $OutZip) { Remove-Item -LiteralPath $OutZip -Force }
    Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $OutZip
} finally {
    if (Test-Path -LiteralPath $stage) { Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue }
}

if (-not (Test-Path -LiteralPath $OutZip)) { throw "打包失败：未生成 $OutZip" }

# 自校验：zip 必须含 5 载荷 + 安装器 + 文档
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zip = [System.IO.Compression.ZipFile]::OpenRead($OutZip)
try {
    $names = @($zip.Entries | ForEach-Object { $_.FullName })
} finally {
    $zip.Dispose()
}
$need = @('payload\McuPack.dll', 'payload\Qt6SerialPort.dll', 'payload\mcupack_debug.exe',
          'payload\arm-none-eabi.cmake', 'payload\ninja.exe', 'payload\pyocd.exe',
          'payload\cmsis\core_cm3.h',
          'McuPackSetup.exe', 'Qt6Core.dll', 'Qt6Widgets.dll', 'platforms\qwindows.dll',
          'dist-install.ps1', 'dist-install.cmd', 'README-分发安装.md', 'LICENSE', 'THIRD-PARTY.md')
foreach ($n in $need) {
    if ($names -notcontains $n) { throw "zip 缺件: $n（实际 $($names -join ', ')）" }
}
$zi = Get-Item -LiteralPath $OutZip
Write-Host ('[dist] OK  ' + $zi.FullName + '  ' + [math]::Round($zi.Length / 1MB, 2) + ' MB  entries=' + $names.Count) -ForegroundColor Green
foreach ($p in $payloadMap) {
    $h = (Get-FileHash -LiteralPath $p.Src -Algorithm SHA256).Hash
    Write-Host ('  ' + $p.Name.PadRight(22) + $h.Substring(0, 16)) -ForegroundColor Gray
}
