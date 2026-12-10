# McuPack 分发安装器（Windows PowerShell 5.1 兼容）
#
# 随自包含分发包一起交付：payload\ 目录里带齐插件运行所需的全部文件，
# 目标机不需要仓库源码。双击 install.cmd 等价于 Install。
#
# 用法：
#   install.cmd Check                       # 只探测，不改任何文件
#   install.cmd Install                     # 全量安装（默认动作）
#   install.cmd Install -IdePath D:\Qt\qtcreator-20.0.2   # 指定 IDE
#   install.cmd Rollback                    # 回滚到本次安装前的备份
#   install.cmd Uninstall [-Purge]          # 卸载（默认留 .bak 可恢复）
#
# 其他参数：-PayloadDir <目录> -Log <文件> -Json -Force -Strict
# 退出码：0 成功 / 2 未找到 IDE / 3 Qt 版本不符 / 4 IDE 正在运行 /
#         5 复制或校验失败 / 6 payload 缺件
[CmdletBinding()]
param(
    [ValidateSet('Check', 'Install', 'Rollback', 'Uninstall')]
    [string]$Action = 'Install',

    [string]$IdePath,
    [string]$PayloadDir,
    [string]$Log,
    [string]$Stamp,

    [switch]$Force,
    [switch]$Purge,
    [switch]$Json,
    [switch]$Strict
)

$ErrorActionPreference = 'Stop'
$ExpectedQtMinor = '6.11'       # 插件用 Qt 6.11 头编译；IDE 内置 Qt 6.11.x 才能加载
$ExpectedIdeMajor = '20.'       # 插件 CompatVersion 20.0.0
$PluginName = 'McuPack.dll'
$script:Lines = @()

function Write-Line([string]$Text, [string]$Color = 'Gray') {
    $script:Lines += [pscustomobject]@{ Text = $Text; Color = $Color }
}

function Flush-Lines {
    foreach ($l in $script:Lines) { Write-Host $l.Text -ForegroundColor $l.Color }
    if ($Log) {
        $plain = ($script:Lines | ForEach-Object { $_.Text }) -join "`r`n"
        [IO.File]::WriteAllText($Log, $plain + "`r`n", (New-Object Text.UTF8Encoding $false))
    }
}

function Get-ProductVersion([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return '' }
    $vi = (Get-Item -LiteralPath $Path).VersionInfo
    if ($vi.ProductVersion) { return $vi.ProductVersion }
    return $vi.FileVersion
}

function Test-Ide([string]$Path) {
    if (-not $Path) { return $false }
    return ((Test-Path -LiteralPath (Join-Path $Path 'bin\qtcreator.exe')) -and
            (Test-Path -LiteralPath (Join-Path $Path 'lib\qtcreator\plugins')))
}

function Find-Ide {
    if ($IdePath) {
        if (Test-Ide $IdePath) { return (Resolve-Path -LiteralPath $IdePath).Path }
        return $null
    }
    $roots = @('D:\Qt', 'C:\Qt', (Join-Path $env:ProgramFiles 'Qt'))
    if (${env:ProgramFiles(x86)}) { $roots += (Join-Path ${env:ProgramFiles(x86)} 'Qt') }
    if ($env:LOCALAPPDATA) { $roots += (Join-Path $env:LOCALAPPDATA 'Programs\Qt') }
    $found = @()
    foreach ($r in $roots) {
        if (-not (Test-Path -LiteralPath $r)) { continue }
        foreach ($d in (Get-ChildItem -LiteralPath $r -Directory -Filter 'qtcreator-*' -ErrorAction SilentlyContinue)) {
            if (Test-Ide $d.FullName) { $found += $d.FullName }
        }
    }
    if ($found.Count -eq 0) { return $null }
    if ($found.Count -gt 1) {
        $best = ($found | Sort-Object -Descending | Select-Object -First 1)
        Write-Line ('[提示] 发现多个 IDE，已选 ' + $best + '（用 -IdePath 指定其它）') 'Yellow'
        return $best
    }
    return $found[0]
}

function Get-Sha([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return '' }
    return (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash
}

# payload 中每个文件的相对名 → 目标机上的落点（相对 IDE 根）
#   payload\McuPack.dll            -> lib\qtcreator\plugins\McuPack.dll
#   payload\Qt6SerialPort.dll      -> bin\Qt6SerialPort.dll    （IDE 20.0.2 默认不带，必须补）
#   payload\mcupack_debug.exe      -> bin\mcupack_debug.exe    （F5/Run 的 runnable CLI）
#   payload\arm-none-eabi.cmake    -> lib\qtcreator\plugins\McuPack\cmake\arm-none-eabi.cmake
#   payload\ninja.exe              -> lib\qtcreator\plugins\McuPack\bin\ninja.exe
$Items = @(
    [pscustomobject]@{ Key = 'plugin';     Src = 'McuPack.dll';        Dst = 'lib\qtcreator\plugins\McuPack.dll';                          Required = $true },
    [pscustomobject]@{ Key = 'serialport'; Src = 'Qt6SerialPort.dll';  Dst = 'bin\Qt6SerialPort.dll';                                     Required = $true },
    [pscustomobject]@{ Key = 'debugcli';   Src = 'mcupack_debug.exe';  Dst = 'bin\mcupack_debug.exe';                                     Required = $true },
    [pscustomobject]@{ Key = 'toolchain';  Src = 'arm-none-eabi.cmake'; Dst = 'lib\qtcreator\plugins\McuPack\cmake\arm-none-eabi.cmake';   Required = $true },
    [pscustomobject]@{ Key = 'ninja';      Src = 'ninja.exe';          Dst = 'lib\qtcreator\plugins\McuPack\bin\ninja.exe';               Required = $true }
)

if (-not $PayloadDir) { $PayloadDir = Join-Path $PSScriptRoot 'payload' }
if (-not (Test-Path -LiteralPath $PayloadDir)) {
    Write-Line ('[失败] 找不到 payload 目录：' + $PayloadDir) 'Red'
    Flush-Lines
    if ($Json) { @{ ok = $false; error = 'payload_dir_missing' } | ConvertTo-Json -Depth 4 }
    exit 6
}
$PayloadDir = (Resolve-Path -LiteralPath $PayloadDir).Path

# stamp 一次安装共用：回滚/卸载靠它精确定位这批 .bak
if (-not $Stamp) { $Stamp = Get-Date -Format 'yyyyMMdd-HHmmss' }

$ide = Find-Ide
if (-not $ide) {
    Write-Line '[失败] 未找到 Qt Creator 20.x 安装目录（用 -IdePath 指定）' 'Red'
    Flush-Lines
    if ($Json) { @{ ok = $false; error = 'ide_not_found' } | ConvertTo-Json -Depth 4 }
    exit 2
}

$ideExe = Join-Path $ide 'bin\qtcreator.exe'
$ideVer = Get-ProductVersion $ideExe
$qtCore = Join-Path $ide 'bin\Qt6Core.dll'
$qtVer = Get-ProductVersion $qtCore
$qtMinor = ''
if ($qtVer -match '^\d+\.\d+') { $qtMinor = $Matches[0] }
$ideRunning = [bool](Get-Process -Name 'qtcreator' -ErrorAction SilentlyContinue)
$pluginDir = Join-Path $ide 'lib\qtcreator\plugins'

# 逐项状态
$rows = @()
foreach ($it in $Items) {
    $src = Join-Path $PayloadDir $it.Src
    $dst = Join-Path $ide $it.Dst
    $srcOk = Test-Path -LiteralPath $src
    $dstOk = Test-Path -LiteralPath $dst
    $srcHash = if ($srcOk) { Get-Sha $src } else { '' }
    $dstHash = if ($dstOk) { Get-Sha $dst } else { '' }
    $rows += [pscustomobject]@{
        Key = $it.Key; Src = $src; Dst = $dst; Required = $it.Required
        SrcOk = $srcOk; DstOk = $dstOk; SrcHash = $srcHash; DstHash = $dstHash
        UpToDate = [bool]($srcOk -and $dstOk -and ($srcHash -eq $dstHash))
    }
}
$missingPayload = @($rows | Where-Object { $_.Required -and -not $_.SrcOk })
$allUpToDate = @($rows | Where-Object { -not $_.UpToDate }).Count -eq 0

Write-Line ''
Write-Line '== McuPack 分发安装器 ==' 'Cyan'
Write-Line ('IDE         : ' + $ide) 'Gray'
Write-Line ('IDE 版本    : ' + $(if ($ideVer) { $ideVer } else { '(未读到版本信息)' })) 'Gray'
Write-Line ('IDE 内置 Qt : ' + $qtVer + '   (期望 ' + $ExpectedQtMinor + '.x)') $(if ($qtMinor -and $qtMinor -ne $ExpectedQtMinor) { 'Yellow' } else { 'Gray' })
Write-Line ('payload     : ' + $PayloadDir) 'Gray'
Write-Line ('安装批次    : ' + $Stamp) 'DarkGray'
Write-Line ('IDE 运行中  : ' + $(if ($ideRunning) { '是（安装/卸载前需先关闭）' } else { '否' })) $(if ($ideRunning) { 'Yellow' } else { 'Gray' })
Write-Line ''
Write-Line '组件：' 'Cyan'
foreach ($r in $rows) {
    $state = if (-not $r.SrcOk) { '载荷缺失' } elseif ($r.UpToDate) { '已是最新' } elseif ($r.DstOk) { '需更新' } else { '未安装' }
    $color = if (-not $r.SrcOk) { 'Red' } elseif ($r.UpToDate) { 'Green' } else { 'Yellow' }
    Write-Line ('  [' + $state + '] ' + $r.Key.PadRight(12) + $(if ($r.SrcOk) { $r.SrcHash.Substring(0, 12) } else { '-' }) + '  ->  ' + $r.Dst) $color
}
Write-Line ''

$result = [ordered]@{
    action = $Action; ide = $ide; ideVersion = $ideVer; qtVersion = $qtVer
    expectedQtMinor = $ExpectedQtMinor; payloadDir = $PayloadDir; stamp = $Stamp
    ideRunning = $ideRunning; upToDate = $allUpToDate
    components = @($rows | ForEach-Object {
        [ordered]@{ key = $_.Key; src = $_.Src; dst = $_.Dst; srcOk = $_.SrcOk; dstOk = $_.DstOk; upToDate = $_.UpToDate; srcSha256 = $_.SrcHash; dstSha256 = $_.DstHash }
    })
    ok = $true; message = ''
}

switch ($Action) {
    'Check' {
        if ($missingPayload.Count -gt 0) {
            Write-Line ('[警告] payload 缺 ' + $missingPayload.Count + ' 件：' + (($missingPayload | ForEach-Object { $_.Src }) -join ', ')) 'Yellow'
        }
        $result.message = 'probe_only'
    }
    'Install' {
        if ($missingPayload.Count -gt 0) {
            Write-Line ('[失败] payload 缺件，无法安装：' + (($missingPayload | ForEach-Object { $_.Src }) -join ', ')) 'Red'
            $result.ok = $false; $result.message = 'payload_missing'; break
        }
        if ($ideRunning -and -not $Force) {
            Write-Line '[失败] Qt Creator 正在运行，请先关闭（或加 -Force）' 'Red'
            $result.ok = $false; $result.message = 'ide_running'; break
        }
        if ($qtMinor -and $qtMinor -ne $ExpectedQtMinor) {
            Write-Line ('[失败] IDE 内置 Qt 为 ' + $qtVer + '，插件按 ' + $ExpectedQtMinor + '.x 编译，ABI 不兼容') 'Red'
            $result.ok = $false; $result.message = 'qt_mismatch'; break
        }
        if ($allUpToDate -and -not $Force) {
            Write-Line '[跳过] 所有组件已是这一版（hash 一致）；强制覆盖加 -Force' 'Yellow'
            $result.message = 'already_up_to_date'; break
        }
        $done = 0
        foreach ($r in $rows) {
            if ($r.UpToDate -and -not $Force) { continue }
            $dstDir = Split-Path -Parent $r.Dst
            if (-not (Test-Path -LiteralPath $dstDir)) { New-Item -ItemType Directory -Force -Path $dstDir | Out-Null }
            if ($r.DstOk) {
                $bak = $r.Dst + '.bak-' + $Stamp
                Copy-Item -LiteralPath $r.Dst -Destination $bak -Force
                Write-Line ('  [备份] ' + $bak) 'DarkGray'
            }
            Copy-Item -LiteralPath $r.Src -Destination $r.Dst -Force
            $newHash = Get-Sha $r.Dst
            if ($newHash -ne $r.SrcHash) {
                Write-Line ('  [失败] 校验不一致：' + $r.Key + ' 期望 ' + $r.SrcHash + ' 实际 ' + $newHash) 'Red'
                $result.ok = $false; $result.message = 'hash_mismatch'; break
            }
            $done++
            Write-Line ('  [安装] ' + $r.Key.PadRight(12) + $newHash.Substring(0, 12)) 'Green'
        }
        if ($result.ok) {
            Write-Line ''
            Write-Line ('[完成] 安装 ' + $done + ' 件，批次 ' + $Stamp) 'Green'
            Write-Line '[提示] 启动 Qt Creator → 帮助/About 确认 MCU Pack 插件已加载；插件不支持热加载' 'Yellow'
            Write-Line '[提示] 编译器(pack/arm-none-eabi-gcc)与调试探针按需另装；Check 会检测缺失项' 'Yellow'
            $result.message = 'installed=' + $done
        }
    }
    'Rollback' {
        if ($ideRunning -and -not $Force) {
            Write-Line '[失败] Qt Creator 正在运行，请先关闭' 'Red'
            $result.ok = $false; $result.message = 'ide_running'; break
        }
        if (-not $Stamp) { Write-Line '[失败] 未指定批次 stamp' 'Red'; $result.ok = $false; break }
        $done = 0
        foreach ($r in $rows) {
            $bak = $r.Dst + '.bak-' + $Stamp
            if (Test-Path -LiteralPath $bak) {
                Move-Item -LiteralPath $bak -Destination $r.Dst -Force
                $done++
                Write-Line ('  [回滚] ' + $r.Key + ' <- ' + [IO.Path]::GetFileName($bak)) 'Green'
            }
        }
        $result.message = 'rollback=' + $done
        if ($done -eq 0) { Write-Line '[警告] 该批次没有可回滚的备份' 'Yellow' }
    }
    'Uninstall' {
        if ($ideRunning -and -not $Force) {
            Write-Line '[失败] Qt Creator 正在运行，请先关闭' 'Red'
            $result.ok = $false; $result.message = 'ide_running'; break
        }
        $done = 0
        foreach ($r in $rows) {
            if (-not (Test-Path -LiteralPath $r.Dst)) { continue }
            if ($Purge) {
                Remove-Item -LiteralPath $r.Dst -Force
                Write-Line ('  [删除] ' + $r.Key) 'Green'
            } else {
                $mv = $r.Dst + '.bak-uninstalled-' + $Stamp
                Move-Item -LiteralPath $r.Dst -Destination $mv -Force
                Write-Line ('  [卸载] ' + $r.Key + ' -> ' + [IO.Path]::GetFileName($mv)) 'Green'
            }
            $done++
        }
        $result.message = 'uninstalled=' + $done
        if ($done -eq 0) { Write-Line '[信息] 没有已安装的组件' 'Yellow' }
    }
}

Flush-Lines
if ($Json) { $result | ConvertTo-Json -Depth 7 }
if ($result.ok) { exit 0 } else { exit 5 }
