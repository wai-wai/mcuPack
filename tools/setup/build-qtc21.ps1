# McuPack 针对 Qt Creator 21 的构建入口（v2.197）
#
# 单一职责：以 v21 SDK 构建插件，并在构建前后正确切换/恢复插件清单。
# build.ps1 本身保持不动（v20 交付链零风险）；v21 走本脚本。
#
# 为什么需要切清单：Q_PLUGIN_METADATA(FILE "McuPack.json") 由 moc 从 src/ 读取，
# Qt Creator 加载器要求 spec.compatVersion <= dep.version <= spec.version；
# v21 Core=21.0.0/compat 21.0.0，只接受 dep=21.0.0（v20 基准 20.0.0 会被拒载）。
#
# 用法：
#   powershell -ExecutionPolicy Bypass -File tools\setup\build-qtc21.ps1
# 可用环境变量覆盖（同 build.ps1）：
#   MCUPACK_QTC_ROOT  默认 D:\Qt\qtcreator-21.0.0
#   MCUPACK_QT_ROOT   默认 D:\Qt\6.12.0\msvc2022_64
#   MCUPACK_BUILD     默认 <repo>\build-v21
[CmdletBinding()]
param(
    [switch]$Test,
    [switch]$Install,
    [switch]$Clean,
    [switch]$NoSim
)

$ErrorActionPreference = 'Stop'
$SrcDir = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$BuildDir = [Environment]::GetEnvironmentVariable('MCUPACK_BUILD')
if (-not $BuildDir) { $BuildDir = Join-Path $SrcDir 'build-v21' }
$QtcRoot = [Environment]::GetEnvironmentVariable('MCUPACK_QTC_ROOT')
if (-not $QtcRoot) { $QtcRoot = 'D:\Qt\qtcreator-21.0.0' }
$QtRoot = [Environment]::GetEnvironmentVariable('MCUPACK_QT_ROOT')
if (-not $QtRoot) { $QtRoot = 'D:\Qt\6.12.0\msvc2022_64' }

foreach ($p in @($QtcRoot, $QtRoot)) {
    if (-not (Test-Path -LiteralPath $p)) { throw "缺少 Qt Creator 21 / Qt 6.12 目录: $p" }
}

$manifest = Join-Path $SrcDir 'src\McuPack.json'
$backup = Join-Path $env:TEMP ('mcupack_manifest_qtc21_' + [guid]::NewGuid().ToString('N') + '.json')
Copy-Item -LiteralPath $manifest -Destination $backup -Force

$buildArgs = @('-ExecutionPolicy', 'Bypass', '-File', (Join-Path $SrcDir 'build.ps1'))
if ($Test)    { $buildArgs += '-Test' }
if ($Install) { $buildArgs += '-Install' }
if ($Clean)   { $buildArgs += '-Clean' }
if ($NoSim)   { $buildArgs += '-NoSim' }

$oldQtc = [Environment]::GetEnvironmentVariable('MCUPACK_QTC_ROOT')
$oldQt  = [Environment]::GetEnvironmentVariable('MCUPACK_QT_ROOT')
$oldBld = [Environment]::GetEnvironmentVariable('MCUPACK_BUILD')
try {
    [Environment]::SetEnvironmentVariable('MCUPACK_QTC_ROOT', $QtcRoot)
    [Environment]::SetEnvironmentVariable('MCUPACK_QT_ROOT', $QtRoot)
    [Environment]::SetEnvironmentVariable('MCUPACK_BUILD', $BuildDir)

    # 切清单到 v21（Q_PLUGIN_METADATA 从 src/ 读，必须落在目标 IDE 区间）
    & powershell -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'manifest-for-ide.ps1') -QtcMajor 21 | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "清单切换到 21 失败（退出码 $LASTEXITCODE）" }

    & powershell @buildArgs 2>&1 | Tee-Object -Variable buildLog
    $exitCode = $LASTEXITCODE

    # 校验：moc 元数据把 json 编成字符/十六进制字面量数组（如 '2','1','.','0'），
    # 需从 qt_pluginMetaDataV2_McuPackPlugin[] 数组里重组出 ASCII 再匹配版本串。
    $moc = Join-Path $BuildDir 'src\McuPack_autogen\EWIEGA46WW\moc_mcupackplugin.cpp'
    if (Test-Path -LiteralPath $moc) {
        $mocText = Get-Content -LiteralPath $moc -Raw -Encoding UTF8
        $mb = [regex]::Match($mocText, 'qt_pluginMetaDataV2_McuPackPlugin\[\] = \{(.*?)\n\};', 'Singleline')
        if ($mb.Success) {
            $sb = New-Object System.Text.StringBuilder
            foreach ($m in [regex]::Matches($mb.Groups[1].Value, "'(.)'|0x([0-9a-fA-F]{2})")) {
                if ($m.Groups[1].Success) {
                    [void]$sb.Append($m.Groups[1].Value)
                } else {
                    [void]$sb.Append([char][Convert]::ToInt32($m.Groups[2].Value, 16))
                }
            }
            $meta = $sb.ToString()
            $vers = [regex]::Matches($meta, '\d+\.\d+\.\d+') | ForEach-Object { $_.Value } | Select-Object -Unique
            if ($vers -contains '21.0.0') {
                Write-Host "[qtc21] manifest dependency verified in moc metadata: $($vers -join ', ')" -ForegroundColor Green
            } else {
                Write-Warning "[qtc21] moc metadata versions = $($vers -join ', ') - expected 21.0.0; manifest switch may not have taken effect"
            }
        } else {
            Write-Warning '[qtc21] cannot locate plugin metadata array in moc output'
        }
    }
    exit $exitCode
} finally {
    Copy-Item -LiteralPath $backup -Destination $manifest -Force
    Remove-Item -LiteralPath $backup -Force -ErrorAction SilentlyContinue
    [Environment]::SetEnvironmentVariable('MCUPACK_QTC_ROOT', $oldQtc)
    [Environment]::SetEnvironmentVariable('MCUPACK_QT_ROOT', $oldQt)
    [Environment]::SetEnvironmentVariable('MCUPACK_BUILD', $oldBld)
    Write-Host '[qtc21] v20 baseline manifest restored' -ForegroundColor Gray
}
