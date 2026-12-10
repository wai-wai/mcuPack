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
    [string]$OutZip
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
foreach ($p in $payloadMap) {
    if (-not (Test-Path -LiteralPath $p.Src)) { throw "载荷缺件: $($p.Src)（先跑一次完整 build.ps1）" }
}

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
    foreach ($f in $installerFiles) {
        Copy-Item -LiteralPath $f -Destination (Join-Path $stage (Split-Path -Leaf $f)) -Force
    }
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
          'payload\arm-none-eabi.cmake', 'payload\ninja.exe',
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
