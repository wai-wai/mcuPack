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
#         5 复制或校验失败 / 6 payload 缺件 / 7 IDE 主版本或位数不符
# 门禁：Check/Install 只接受 Qt Creator 20.x x64 + Qt 6.11.x；
#       Rollback/Uninstall 不校验版本，便于清理装错版本的 IDE。
[CmdletBinding()]
param(
    [ValidateSet('Check', 'Install', 'Rollback', 'Uninstall')]
    [string]$Action = 'Install',

    [string]$IdePath,
    [string]$PayloadDir,
    [string]$Log,
    [string]$Stamp,

    # v2.197：按目标 IDE 版本出包时由分发脚本注入；默认值与 v20 历史包完全一致
    [string]$IdeMajor = '20',
    [string]$QtMinor  = '6.11',

    [switch]$Force,
    [switch]$Purge,
    [switch]$Json,
    [switch]$Strict
)

$ErrorActionPreference = 'Stop'
$ExpectedQtMinor = $QtMinor     # 插件编译所用 Qt 小版本（v20 包 6.11 / v21 包 6.12）
$ExpectedIdeMajor = $IdeMajor   # 插件 CompatVersion 主版本（v20 包 20 / v21 包 21）
$ExpectedArch = 'x64'           # DLL 是 PE32+（machine=8664），32 位 IDE 加载不了
$PluginName = 'McuPack.dll'
$script:Lines = @()
$script:exitCode = 0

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

function Get-VersionMajor([string]$Version) {
    if ($Version -match '^(\d+)\.') { return $Matches[1] }
    return ''
}

function Test-IsX64Pe([string]$Path) {
    if (-not (Test-Path -LiteralPath $Path)) { return $false }
    $br = $null
    try {
        $fs = [IO.File]::OpenRead($Path)
        try {
            $br = New-Object System.IO.BinaryReader -ArgumentList $fs
            if ($br.ReadUInt16() -ne 0x5A4D) { return $false }   # MZ
            $fs.Position = 0x3C
            $peOffset = $br.ReadUInt32()
            if ($peOffset -le 0 -or $peOffset -ge $fs.Length) { return $false }
            $fs.Position = $peOffset
            if ($br.ReadUInt32() -ne 0x00004550) { return $false } # PE\0\0
            $machine = $br.ReadUInt16()
            return ($machine -eq 0x8664)                          # AMD64
        } finally {
            if ($br) { $br.Dispose() } else { $fs.Dispose() }
        }
    } catch {
        return $false
    }
}

function Test-Ide([string]$Path) {
    if (-not $Path) { return $false }
    return ((Test-Path -LiteralPath (Join-Path $Path 'bin\qtcreator.exe')) -and
            (Test-Path -LiteralPath (Join-Path $Path 'lib\qtcreator\plugins')))
}

function Test-IdeCompatible([string]$Path) {
    if (-not (Test-Ide $Path)) { return $false }
    $exe = Join-Path $Path 'bin\qtcreator.exe'
    if (-not (Test-IsX64Pe $exe)) { return $false }
    return ((Get-VersionMajor (Get-ProductVersion $exe)) -eq $ExpectedIdeMajor)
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
    $skipped = @()
    foreach ($r in $roots) {
        if (-not (Test-Path -LiteralPath $r)) { continue }
        foreach ($d in (Get-ChildItem -LiteralPath $r -Directory -Filter 'qtcreator-*' -ErrorAction SilentlyContinue)) {
            if (-not (Test-Ide $d.FullName)) { continue }
            if (Test-IdeCompatible $d.FullName) {
                $found += $d.FullName
            } else {
                $v = Get-ProductVersion (Join-Path $d.FullName 'bin\qtcreator.exe')
                $skipped += ($d.FullName + ' (版本 ' + $(if ($v) { $v } else { '未知' }) + ')')
            }
        }
    }
    if ($skipped.Count -gt 0) {
        Write-Line ('[提示] 跳过不兼容 IDE：' + ($skipped -join '; ') + '；本插件只支持 ' + $ExpectedIdeMajor + '.x ' + $ExpectedArch) 'DarkGray'
    }
    if ($found.Count -eq 0) { return $null }
    if ($found.Count -gt 1) {
        $best = ($found | Sort-Object -Descending | Select-Object -First 1)
        Write-Line ('[提示] 发现多个兼容 IDE，已选 ' + $best + '（用 -IdePath 指定其它）') 'Yellow'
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

# v2.182：CMSIS Core 头组——payload\cmsis\*.h 逐文件展开为组件，装进插件资源
# 目录（<IDE>\lib\qtcreator\plugins\McuPack\cmsis\）。目标机没有开发机的
# <toolsRoot>\sdk\cmsis 布局，向导 P6 生成会报 MCU-E004「CMSIS Core 必需头缺失」；
# 插件 v2.182 起回落到本目录取头。Required=$false：旧 zip 无此组不致安装失败。
$cmsisSrc = Join-Path $PayloadDir 'cmsis'
if (Test-Path -LiteralPath $cmsisSrc) {
    foreach ($h in (Get-ChildItem -LiteralPath $cmsisSrc -Filter '*.h' -File)) {
        $Items += [pscustomobject]@{
            Key = 'cmsis'; Src = "cmsis\$($h.Name)"
            Dst = "lib\qtcreator\plugins\McuPack\cmsis\$($h.Name)"; Required = $false
        }
    }
}

# v2.184：pyOCD（PyInstaller 单文件 pyocd.exe）——装进插件资源 bin\，与 ninja 同目录；
# 该目录注册进用户 PATH（见 Update-UserPath），所有后端解析点靠 PATH 裸名兜底命中。
# 旧 zip 无此文件时自然跳过（与 cmsis 组同样的可选语义）。
$pyocdSrc = Join-Path $PayloadDir 'pyocd.exe'
if (Test-Path -LiteralPath $pyocdSrc) {
    $Items += [pscustomobject]@{
        Key = 'pyocd'; Src = 'pyocd.exe'
        Dst = 'lib\qtcreator\plugins\McuPack\bin\pyocd.exe'; Required = $false
    }
}

# stamp 一次安装共用：回滚/卸载靠它精确定位这批 .bak
if (-not $Stamp) { $Stamp = Get-Date -Format 'yyyyMMdd-HHmmss' }

# v2.184：插件资源 bin\（ninja.exe / pyocd.exe）注册进用户 PATH。
# SetEnvironmentVariable('...','...','User') 写 HKCU\Environment 并广播
# WM_SETTINGCHANGE，新启动的进程即可见（Qt Creator 重启后探测到 pyocd）。
$BundledBinDir = 'lib\qtcreator\plugins\McuPack\bin'
function Update-UserPath([string]$IdeRoot, [bool]$Add) {
    $binDir = Join-Path $IdeRoot $BundledBinDir
    $cur = [Environment]::GetEnvironmentVariable('Path', 'User')
    $entries = @(($cur -split ';' | Where-Object { $_ }))
    $has = $entries -contains $binDir   # PS -eq 语义大小写不敏感
    if ($Add -and -not $has) {
        $new = if ($entries.Count -gt 0) { ($entries + @($binDir)) -join ';' } else { $binDir }
        [Environment]::SetEnvironmentVariable('Path', $new, 'User')
        Write-Line ('  [PATH] 已加入用户 PATH：' + $binDir) 'Green'
        Write-Line '[提示] PATH 变更对新启动的进程生效；Qt Creator 重启后即可探测到 pyocd/ninja' 'Yellow'
        return $true
    }
    if (-not $Add -and $has) {
        $new = ($entries | Where-Object { $_ -ne $binDir }) -join ';'
        [Environment]::SetEnvironmentVariable('Path', $new, 'User')
        Write-Line ('  [PATH] 已从用户 PATH 移除：' + $binDir) 'Green'
        return $true
    }
    return $false
}

$ide = Find-Ide
if (-not $ide) {
    Write-Line ('[失败] 未找到兼容的 Qt Creator ' + $ExpectedIdeMajor + '.x ' + $ExpectedArch + ' 安装目录（用 -IdePath 指定）') 'Red'
    Flush-Lines
    if ($Json) { @{ ok = $false; error = 'ide_not_found'; expectedIdeMajor = $ExpectedIdeMajor; expectedArch = $ExpectedArch } | ConvertTo-Json -Depth 4 }
    exit 2
}

$ideExe = Join-Path $ide 'bin\qtcreator.exe'
$ideVer = Get-ProductVersion $ideExe
$ideMajor = Get-VersionMajor $ideVer
$ideIsX64 = Test-IsX64Pe $ideExe
$ideCompatible = [bool]($ideMajor -eq $ExpectedIdeMajor -and $ideIsX64)
$qtCore = Join-Path $ide 'bin\Qt6Core.dll'
$qtVer = Get-ProductVersion $qtCore
$qtMinor = ''
if ($qtVer -match '^\d+\.\d+') { $qtMinor = $Matches[0] }
$qtCompatible = [bool]($qtMinor -eq $ExpectedQtMinor)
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
Write-Line ('IDE 版本    : ' + $(if ($ideVer) { $ideVer } else { '(未读到版本信息)' }) + '   (期望 ' + $ExpectedIdeMajor + '.x ' + $ExpectedArch + ')') $(if ($ideCompatible) { 'Gray' } else { 'Red' })
Write-Line ('IDE 架构    : ' + $(if ($ideIsX64) { 'x64' } else { '非 x64 / 无法解析' })) $(if ($ideIsX64) { 'Gray' } else { 'Red' })
Write-Line ('IDE 内置 Qt : ' + $(if ($qtVer) { $qtVer } else { '(未读到 Qt6Core.dll 版本)' }) + '   (期望 ' + $ExpectedQtMinor + '.x)') $(if ($qtCompatible) { 'Gray' } else { 'Red' })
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
    action = $Action; ide = $ide; ideVersion = $ideVer; ideMajor = $ideMajor
    ideArch = $(if ($ideIsX64) { 'x64' } else { 'unknown' }); ideCompatible = $ideCompatible
    qtVersion = $qtVer; qtCompatible = $qtCompatible
    expectedIdeMajor = $ExpectedIdeMajor; expectedArch = $ExpectedArch; expectedQtMinor = $ExpectedQtMinor
    payloadDir = $PayloadDir; stamp = $Stamp
    ideRunning = $ideRunning; upToDate = $allUpToDate
    components = @($rows | ForEach-Object {
        [ordered]@{ key = $_.Key; src = $_.Src; dst = $_.Dst; srcOk = $_.SrcOk; dstOk = $_.DstOk; upToDate = $_.UpToDate; srcSha256 = $_.SrcHash; dstSha256 = $_.DstHash }
    })
    ok = $true; message = ''
}

function Set-Failure([string]$Message, [int]$Code, [string]$Text, [string]$Color = 'Red') {
    Write-Line $Text $Color
    $result.ok = $false
    $result.message = $Message
    $script:exitCode = $Code
}

function Assert-CompatibleEnvironment {
    if (-not $ideCompatible) {
        $detail = '版本 ' + $(if ($ideVer) { $ideVer } else { '未知' }) + '，主版本 ' + $(if ($ideMajor) { $ideMajor } else { '未知' }) +
                  '，架构 ' + $(if ($ideIsX64) { 'x64' } else { '非 x64/未知' })
        Set-Failure 'ide_version_mismatch' 7 ('[失败] IDE 不兼容：' + $detail + '；本插件只支持 ' + $ExpectedIdeMajor + '.x ' + $ExpectedArch)
        $pluginInstalled = @($rows | Where-Object { $_.Key -eq 'plugin' -and $_.DstOk }).Count -gt 0
        if ($pluginInstalled) {
            Write-Line '[提示] 该 IDE 已存在 McuPack.dll —— 向导看不到 MCU 类别多半就是装错版本' 'Yellow'
            Write-Line '[提示] 先执行 dist-install.cmd Uninstall -Purge -IdePath <该IDE>，再装到 20.0.2 x64' 'Yellow'
        } else {
            Write-Line ('[提示] 用 -IdePath 指向 ' + $ExpectedIdeMajor + '.0.2 x64 安装目录后重试') 'Yellow'
        }
        return $false
    }
    if (-not $qtCompatible) {
        Set-Failure 'qt_mismatch' 3 ('[失败] IDE 内置 Qt 为 ' + $(if ($qtVer) { $qtVer } else { '(未读到)' }) + '，插件按 ' + $ExpectedQtMinor + '.x 编译，ABI 不兼容')
        return $false
    }
    return $true
}

switch ($Action) {
    'Check' {
        if (-not (Assert-CompatibleEnvironment)) { break }
        if ($missingPayload.Count -gt 0) {
            Set-Failure 'payload_missing' 6 ('[失败] payload 缺 ' + $missingPayload.Count + ' 件：' + (($missingPayload | ForEach-Object { $_.Src }) -join ', '))
            break
        }
        $result.message = 'probe_only'
    }
    'Install' {
        if (-not (Assert-CompatibleEnvironment)) { break }
        if ($missingPayload.Count -gt 0) {
            Set-Failure 'payload_missing' 6 ('[失败] payload 缺件，无法安装：' + (($missingPayload | ForEach-Object { $_.Src }) -join ', '))
            break
        }
        if ($ideRunning -and -not $Force) {
            Set-Failure 'ide_running' 4 '[失败] Qt Creator 正在运行，请先关闭（或加 -Force）'
            break
        }
        if ($allUpToDate -and -not $Force) {
            Write-Line '[跳过] 所有组件已是这一版（hash 一致）；强制覆盖加 -Force' 'Yellow'
            Update-UserPath $ide $true   # PATH 兜底：文件没动也要保证注册在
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
                Set-Failure 'hash_mismatch' 5 ('  [失败] 校验不一致：' + $r.Key + ' 期望 ' + $r.SrcHash + ' 实际 ' + $newHash)
                break
            }
            $done++
            Write-Line ('  [安装] ' + $r.Key.PadRight(12) + $newHash.Substring(0, 12)) 'Green'
        }
        if ($result.ok) {
            Update-UserPath $ide $true
            Write-Line ''
            Write-Line ('[完成] 安装 ' + $done + ' 件，批次 ' + $Stamp) 'Green'
            Write-Line '[提示] 启动 Qt Creator → 帮助/About 确认 MCU Pack 插件已加载；插件不支持热加载' 'Yellow'
            Write-Line '[提示] 编译器(pack/arm-none-eabi-gcc)与调试探针按需另装；Check 会检测缺失项' 'Yellow'
            $result.message = 'installed=' + $done
        }
    }
    'Rollback' {
        if ($ideRunning -and -not $Force) {
            Set-Failure 'ide_running' 4 '[失败] Qt Creator 正在运行，请先关闭'
            break
        }
        if (-not $Stamp) { Set-Failure 'stamp_missing' 5 '[失败] 未指定批次 stamp'; break }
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
            Set-Failure 'ide_running' 4 '[失败] Qt Creator 正在运行，请先关闭'
            break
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
        Update-UserPath $ide $false   # 组件拆了，PATH 里的资源 bin 也一并摘除
        if ($done -eq 0) { Write-Line '[信息] 没有已安装的组件' 'Yellow' }
    }
}

Flush-Lines
if ($Json) { $result | ConvertTo-Json -Depth 7 }
if ($result.ok) { exit 0 }
if (-not $script:exitCode) { $script:exitCode = 5 }
exit $script:exitCode
