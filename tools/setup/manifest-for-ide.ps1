# McuPack 插件清单按目标 Qt Creator 主版本生成（v2.197，v21 支持）
#
# 背景：Q_PLUGIN_METADATA(FILE "McuPack.json") 由 moc 从 mcupackplugin.h 所在
# 目录（src/）读取并编译进 DLL。Qt Creator 的加载器要求
#   spec.compatVersion <= dependency.version <= spec.version
# v20 Core=20.0.2/compat 20.0.0 与 v21 Core=21.0.0/compat 21.0.0 无交集，
# 单一依赖版本无法同时满足两版 IDE，必须按目标 IDE 主版本出不同清单。
#
# 本脚本把源清单（v20 基准）复制一份、按目标主版本改写 CompatVersion 与
# Core/ProjectExplorer 依赖版本后写回 src/McuPack.json。构建流程用 try/finally
# 包裹调用，构建结束（含失败）自动恢复原文件，源码树不留脏。
#
# 用法：
#   powershell -ExecutionPolicy Bypass -File tools\setup\manifest-for-ide.ps1 -QtcMajor 21
#   powershell -ExecutionPolicy Bypass -File tools\setup\manifest-for-ide.ps1 -Restore -BackupFile <path>
[CmdletBinding()]
param(
    [ValidateSet(20, 21)]
    [int]$QtcMajor = 20,
    [switch]$Restore,
    [string]$BackupFile
)

$ErrorActionPreference = 'Stop'
$SrcDir = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
$manifest = Join-Path $SrcDir 'src\McuPack.json'

if ($Restore) {
    if (-not $BackupFile -or -not (Test-Path -LiteralPath $BackupFile)) {
        throw "恢复失败：备份文件不存在: $BackupFile"
    }
    Copy-Item -LiteralPath $BackupFile -Destination $manifest -Force
    Remove-Item -LiteralPath $BackupFile -Force
    Write-Host "[manifest] restored v20 baseline manifest: $manifest"
    exit 0
}

if (-not (Test-Path -LiteralPath $manifest)) { throw "清单不存在: $manifest" }
$text = Get-Content -LiteralPath $manifest -Raw -Encoding UTF8

if ($QtcMajor -eq 20) {
    Write-Host "[manifest] target IDE 20.x, keeping v20 baseline manifest unchanged"
    exit 0
}

$ver = "$QtcMajor.0.0"
# CompatVersion：本插件被别的插件依赖时的下界，随目标 IDE 主版本走
$text = $text -replace '"CompatVersion"\s*:\s*"\d+\.\d+\.\d+"', "`"CompatVersion`" : `"$ver`""
# 依赖 Core/ProjectExplorer：必须落在目标 IDE 的 [compat, version] 区间内
$text = $text -replace '(\{\s*"Id"\s*:\s*"(Core|ProjectExplorer)"\s*,\s*"Version"\s*:\s*")\d+\.\d+\.\d+(")', "`${1}$ver`${3}"

Set-Content -LiteralPath $manifest -Value $text -Encoding UTF8 -NoNewline
Write-Host "[manifest] 清单已切到 IDE $QtcMajor（CompatVersion + Core/ProjectExplorer 依赖 = $ver）"
