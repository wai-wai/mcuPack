# McuPack 安装 / 环境探测工具（Windows PowerShell 5.1 兼容）
#
# 用法（双击 mcupack-setup.cmd 等价于 Check）：
#   mcupack-setup.cmd Check                    # 只探测，不改任何文件
#   mcupack-setup.cmd Install                  # 备份旧 dll 后安装 build 里的新 dll
#   mcupack-setup.cmd Install -Dll <path>      # 指定要装的 dll（换机器更新时用）
#   mcupack-setup.cmd Rollback                 # 回滚到上一次备份
#   mcupack-setup.cmd Uninstall [-Purge]       # 卸载（默认保留备份可恢复）
#
# 其他参数：-IdePath <目录>  -ToolsRoot <目录>  -Json  -Log <文件>  -Force  -Strict
# 退出码：0 成功 / 2 未找到 IDE / 3 Qt 版本不符 / 4 IDE 正在运行 / 5 复制或校验失败 / 6 源 dll 缺失

[CmdletBinding()]
param(
    [ValidateSet('Check', 'Install', 'Rollback', 'Uninstall', 'Extract')]
    [string]$Action = 'Check',

    [string]$IdePath,
    [string]$Dll,
    [string]$ToolsRoot,
    [string]$Log,
    [string]$Only,

    [switch]$Force,
    [switch]$Purge,
    [switch]$Json,
    [switch]$Strict
)

$ErrorActionPreference = 'Stop'
$ExpectedQt   = '6.11'    # 与 IDE 内置 Qt 对齐（D7：只跟 20.0.2）
$PluginName   = 'McuPack.dll'
$script:Lines = @()

function Write-Line([string]$Text, [string]$Color = 'Gray') {
    $script:Lines += [pscustomobject]@{ Text = $Text; Color = $Color }
}

function Flush-Lines {
    foreach ($l in $script:Lines) {
        Write-Host $l.Text -ForegroundColor $l.Color
    }
    if ($Log) {
        $plain = ($script:Lines | ForEach-Object { $_.Text }) -join "`r`n"
        [IO.File]::WriteAllText($Log, $plain + "`r`n", (New-Object Text.UTF8Encoding $false))
    }
}

function Get-VersionText([string]$Path) {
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
        Write-Line ('[提示] 发现多个 IDE，已选 ' + $best + '（可用 -IdePath 指定）') 'Yellow'
        return $best
    }
    return $found[0]
}

function Resolve-SourceDll {
    if ($Dll) {
        if (Test-Path -LiteralPath $Dll) { return (Resolve-Path -LiteralPath $Dll).Path }
        return $null
    }
    $cands = @(
        (Join-Path $PSScriptRoot 'McuPack.dll'),
        (Join-Path $PSScriptRoot '..\..\build\lib\qtcreator\plugins\McuPack.dll'),
        (Join-Path $PSScriptRoot '..\..\build\McuPack.dll')
    )
    foreach ($c in $cands) { if (Test-Path -LiteralPath $c) { return (Resolve-Path -LiteralPath $c).Path } }
    return $null
}

function Get-ToolInfo([string]$Name, [string]$Exe, [string[]]$VersionArgs) {
    $ver = ''
    if ($Exe -and (Test-Path -LiteralPath $Exe)) {
        foreach ($a in $VersionArgs) {
            try {
                $out = & $Exe $a 2>&1 | Select-Object -First 2
                if ($out) { $ver = (($out -join ' ') -replace "`r|`n", ' ').Trim() }
                if ($ver) { break }
            } catch { }
        }
    }
    $ok = [bool]($Exe -and (Test-Path -LiteralPath $Exe))
    return [pscustomobject]@{ Name = $Name; Found = $ok; Path = $Exe; Version = $ver }
}

function Find-Under([string]$Root, [string]$Leaf, [int]$Depth = 3) {
    if (-not $Root) { return $null }
    if (-not (Test-Path -LiteralPath $Root)) { return $null }
    $hit = Get-ChildItem -LiteralPath $Root -Recurse -Depth $Depth -Filter $Leaf -File -ErrorAction SilentlyContinue |
           Sort-Object FullName -Descending | Select-Object -First 1
    if ($hit) { return $hit.FullName }
    return $null
}

function Get-Probes {
    $list = @()
    try {
        $devs = Get-PnpDevice -PresentOnly -ErrorAction Stop
        $keys = @('J-Link', 'ST-Link', 'STLink', 'CMSIS-DAP', 'DAPLink')
        foreach ($d in $devs) {
            if (-not $d.FriendlyName) { continue }
            foreach ($k in $keys) {
                if ($d.FriendlyName -like ('*' + $k + '*')) {
                    $list += [pscustomobject]@{ Probe = $d.FriendlyName; Status = [string]$d.Status }
                    break
                }
            }
        }
    } catch {
        return @([pscustomobject]@{ Probe = '(无法枚举：Get-PnpDevice 不可用)'; Status = 'unknown' })
    }
    if ($list.Count -eq 0) { return @([pscustomobject]@{ Probe = '(未检测到探针)'; Status = '-' }) }
    return $list
}

# ---------- 离线包解压（Extract）---------
# 目标布局：tools\sdk\<名称>\  （与附录 A 一致）
if (-not $ToolsRoot) { $ToolsRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path }
$PkgRoot = $ToolsRoot
if (Test-Path -LiteralPath (Join-Path $ToolsRoot 'tools')) { $PkgRoot = Join-Path $ToolsRoot 'tools' }
$SdkRoot = Join-Path $PkgRoot 'sdk'

$ExtractRules = @(
    [pscustomobject]@{ Key = 'gcc12';    Pattern = '^xpack-arm-none-eabi-gcc-12\.3\.1'; Target = 'gcc-12.3'; Probe = 'bin\arm-none-eabi-gcc.exe' },
    [pscustomobject]@{ Key = 'gcc10';    Pattern = '^xpack-arm-none-eabi-gcc-10\.3\.1'; Target = 'gcc-10.3'; Probe = 'bin\arm-none-eabi-gcc.exe' },
    [pscustomobject]@{ Key = 'gcc15';    Pattern = '^xpack-arm-none-eabi-gcc-15\.2\.1'; Target = 'gcc-15.2'; Probe = 'bin\arm-none-eabi-gcc.exe' },
    [pscustomobject]@{ Key = 'pyocd';    Pattern = '^pyocd-windows-';                  Target = 'pyocd';    Probe = 'pyocd.exe' },
    [pscustomobject]@{ Key = 'openocd';  Pattern = '^xpack-openocd-';                  Target = 'openocd';  Probe = 'bin\openocd.exe' },
    [pscustomobject]@{ Key = 'openocd2'; Pattern = '^openocd-xpack-';                  Target = 'openocd';  Probe = 'bin\openocd.exe' },
    [pscustomobject]@{ Key = 'aria2';    Pattern = '^aria2-1\.37\.0-win-64bit';         Target = 'aria2';    Probe = 'aria2c.exe' },
    [pscustomobject]@{ Key = 'ninja';    Pattern = '^ninja-win';                       Target = 'ninja';    Probe = 'ninja.exe' }
)

function Get-TargetPath($Rule) { return (Join-Path $SdkRoot $Rule.Target) }
function Test-Extracted($Rule) { return (Test-Path -LiteralPath (Join-Path (Get-TargetPath $Rule) $Rule.Probe)) }

function Expand-ToolPackage([string]$ZipPath, $Rule) {
    $target = Get-TargetPath $Rule
    # F7-5：旧实现直接 Remove-Item -Recurse -Force 目标目录。用户若往已解压
    # 的工具目录里放过自定义文件（配置/补丁/授权文件），-Force 重解压会静默
    # 抹掉。改为先改名留备份（可逆），解压失败时也能退回。
    if (Test-Path -LiteralPath $target) {
        $bak = $target + '.bak-' + (Get-Date -Format 'yyyyMMdd-HHmmss')
        Move-Item -LiteralPath $target -Destination $bak -Force
        Write-Line ('  [备份] 旧目录保留为 ' + $bak) 'DarkGray'
    }
    $tmp = Join-Path $SdkRoot ('_tmp-' + $Rule.Key)
    if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force }
    New-Item -ItemType Directory -Force -Path $SdkRoot | Out-Null

    try {
        try { Add-Type -AssemblyName System.IO.Compression.FileSystem -ErrorAction Stop } catch { }
        [System.IO.Compression.ZipFile]::ExtractToDirectory($ZipPath, $tmp)

        $entries = @(Get-ChildItem -LiteralPath $tmp -Force)
        if (($entries.Count -eq 1) -and $entries[0].PSIsContainer) {
            Move-Item -LiteralPath $entries[0].FullName -Destination $target
            Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue
        } else {
            Move-Item -LiteralPath $tmp -Destination $target
        }
    } catch {
        # 解压/移动失败：把旧目录改名退回，不留"目标缺失 + 只有备份"的半截状态
        if ($bak -and (Test-Path -LiteralPath $bak) -and -not (Test-Path -LiteralPath $target)) {
            Move-Item -LiteralPath $bak -Destination $target -Force
            Write-Line ('  [回滚] 解压失败，已恢复旧目录 ' + $target) 'Yellow'
        }
        if (Test-Path -LiteralPath $tmp) { Remove-Item -LiteralPath $tmp -Recurse -Force -ErrorAction SilentlyContinue }
        throw
    }
}

$ide = Find-Ide
if (-not $ide) {
    if ($Action -ne 'Extract') {
        Write-Line '[失败] 未找到 Qt Creator 安装目录（可用 -IdePath 指定；只解压离线包请用 -Action Extract）' 'Red'
        Flush-Lines
        if ($Json) { @{ ok = $false; error = 'ide_not_found' } | ConvertTo-Json -Depth 4 }
        exit 2
    }
    Write-Line '[提示] 未找到 IDE：本次只解压离线包，跳过 IDE 相关检查' 'Yellow'
}

$ideQt      = ''
if ($ide) { $ideQt = Get-VersionText (Join-Path $ide 'bin\Qt6Core.dll') }
$ideQtShort = ''
if ($ideQt -match '^\d+\.\d+') { $ideQtShort = $Matches[0] }
$qtMismatch = ($ideQtShort -ne $ExpectedQt)

$pluginDir    = ''
$dst          = ''
if ($ide) {
    $pluginDir = Join-Path $ide 'lib\qtcreator\plugins'
    $dst       = Join-Path $pluginDir $PluginName
}
$installed    = [bool]($dst -and (Test-Path -LiteralPath $dst))
$instHash     = ''
$instSize     = 0
$instTime     = ''
if ($installed) {
    $instHash = (Get-FileHash -LiteralPath $dst -Algorithm SHA256).Hash
    $instSize = (Get-Item -LiteralPath $dst).Length
    $instTime = (Get-Item -LiteralPath $dst).LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss')
}

$src = Resolve-SourceDll
$srcHash = ''
$srcSize = 0
if ($src) {
    $srcHash = (Get-FileHash -LiteralPath $src -Algorithm SHA256).Hash
    $srcSize = (Get-Item -LiteralPath $src).Length
}

if (-not $ToolsRoot) { $ToolsRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path }
$qtTools = 'D:\Qt\Tools'

$gcc = $null
foreach ($n in @('gcc-12.3', 'gcc-10.3', 'gcc-15.2')) {
    $cand = Join-Path $PkgRoot ('sdk\' + $n + '\bin\arm-none-eabi-gcc.exe')
    if (Test-Path -LiteralPath $cand) { $gcc = $cand; break }
}
if (-not $gcc) { $gcc = Find-Under $ToolsRoot 'arm-none-eabi-gcc.exe' 4 }
if (-not $gcc) { $gcc = Find-Under 'D:\Qt' 'arm-none-eabi-gcc.exe' 4 }
$pyocd   = Find-Under $ToolsRoot 'pyocd.exe' 4
$openocd = Find-Under $ToolsRoot 'openocd.exe' 4
$jlink   = Find-Under $ToolsRoot 'JLinkGDBServerCL.exe' 4
if (-not $jlink) { $jlink = Find-Under 'C:\Program Files\SEGGER' 'JLinkGDBServerCL.exe' 3 }

$cmake = Join-Path $qtTools 'CMake_64\bin\cmake.exe'
if (-not (Test-Path -LiteralPath $cmake)) { $cmake = (Get-Command cmake.exe -ErrorAction SilentlyContinue).Source }
$ninja = Join-Path $qtTools 'Ninja\ninja.exe'
if (-not (Test-Path -LiteralPath $ninja)) { $ninja = (Get-Command ninja.exe -ErrorAction SilentlyContinue).Source }

$tools = @(
    (Get-ToolInfo 'arm-none-eabi-gcc' $gcc @('--version')),
    (Get-ToolInfo 'pyOCD'            $pyocd @('--version')),
    (Get-ToolInfo 'OpenOCD'          $openocd @('--version')),
    (Get-ToolInfo 'J-Link GDB Server' $jlink @()),
    (Get-ToolInfo 'CMake'            $cmake @('--version')),
    (Get-ToolInfo 'Ninja'            $ninja @('--version'))
)

# 未解压的离线包（tools 里只有 zip 时的提示）
$zips = @(Get-ChildItem -LiteralPath $PkgRoot -Filter '*.zip' -File -ErrorAction SilentlyContinue |
         Where-Object { $_.Name -match 'gcc|pyocd|openocd|JLink' } | Select-Object -ExpandProperty Name)

$probes      = @(Get-Probes)
$ideRunning  = [bool](Get-Process -Name 'qtcreator' -ErrorAction SilentlyContinue)
$strayPlugins = @()
if ($pluginDir) {
    $strayPlugins = @(Get-ChildItem -LiteralPath $pluginDir -Filter 'McuPack*.dll' -ErrorAction SilentlyContinue |
                      Select-Object -ExpandProperty Name)
}
$upToDate = [bool]($installed -and $srcHash -and ($instHash -eq $srcHash))

$missingCount = @($tools | Where-Object { -not $_.Found }).Count

# ---------- 报告 ----------
Write-Line ''
Write-Line '== McuPack 安装 / 探测 ==' 'Cyan'
Write-Line ('IDE         : ' + $ide)
Write-Line ('IDE 内置 Qt : ' + $ideQt + '   (期望 ' + $ExpectedQt + '.x)') $(if ($qtMismatch) { 'Yellow' } else { 'Gray' })
Write-Line ('插件目录    : ' + $pluginDir)
if ($installed) {
    Write-Line ('已安装 dll  : ' + $instSize + ' B   ' + $instTime + '   sha256 ' + $instHash.Substring(0, 12))
} else {
    Write-Line  '已安装 dll  : (无)' 'Yellow'
}
if ($src) {
    Write-Line ('待装源 dll  : ' + $srcSize + ' B   sha256 ' + $srcHash.Substring(0, 12))
    Write-Line ('               ' + $src)
    if ($upToDate) { Write-Line '版本状态    : 已是最新（hash 一致）' 'Green' }
    else           { Write-Line '版本状态    : 需要更新（hash 不一致）' 'Yellow' }
} else {
    Write-Line '待装源 dll  : (未找到，可用 -Dll 指定)' 'Yellow'
}
if ($strayPlugins.Count -gt 1) {
    Write-Line ('[警告] 插件目录有多个 McuPack*.dll：' + ($strayPlugins -join ', ')) 'Yellow'
}
Write-Line ('IDE 运行中  : ' + $(if ($ideRunning) { '是（安装/卸载前需先关闭）' } else { '否' })) $(if ($ideRunning) { 'Yellow' } else { 'Gray' })

Write-Line ''
Write-Line '工具链与工具：' 'Cyan'
foreach ($t in $tools) {
    if ($t.Found) {
        $v = $t.Version
        if (-not $v) { $v = $t.Path }
        Write-Line ('  [OK]   ' + $t.Name.PadRight(20) + $v) 'Gray'
    } else {
        Write-Line ('  [缺失] ' + $t.Name.PadRight(20)) 'Yellow'
    }
}
if ($zips.Count -gt 0 -and $missingCount -gt 0) {
    Write-Line ''
    Write-Line '  说明：tools 里存在未解压的离线包，解压到 tools\sdk\<名称>\ 后即可被识别：' 'DarkYellow'
    foreach ($z in $zips) { Write-Line ('    - ' + $z) 'DarkGray' }
}

Write-Line ''
Write-Line '调试探针：' 'Cyan'
foreach ($p in $probes) { Write-Line ('  - ' + $p.Probe + '  [' + $p.Status + ']') 'Gray' }

Write-Line ''
if ($missingCount -eq 0) {
    Write-Line '结论：环境基本齐备（工具 6/6 + 插件目录可读）' 'Green'
} else {
    Write-Line ('结论：还缺 ' + $missingCount + ' 项工具；不影响装 dll，会影响"从源码编译/烧录调试"') 'Yellow'
}
Write-Line ''

# ---------- 动作 ----------
$result = [ordered]@{
    action       = $Action
    ide          = $ide
    ideQt        = $ideQt
    expectedQt   = $ExpectedQt
    pluginDir    = $pluginDir
    installed    = [ordered]@{ path = $dst; present = $installed; size = $instSize; time = $instTime; sha256 = $instHash }
    source       = [ordered]@{ path = $src; size = $srcSize; sha256 = $srcHash }
    upToDate     = $upToDate
    ideRunning   = $ideRunning
    strayDlls    = $strayPlugins
    tools        = $tools
    missingTools = $missingCount
    probes       = $probes
    ok           = $true
    message      = ''
}

switch ($Action) {
    'Extract' {
        $plan = @()
        $seen = @{}
        foreach ($r in $ExtractRules) {
            if ($Only -and ($r.Key -ne $Only)) { continue }
            if ($seen.ContainsKey($r.Target)) { continue }
            $z = Get-ChildItem -LiteralPath $PkgRoot -Filter '*.zip' -File -ErrorAction SilentlyContinue |
                 Where-Object { $_.Name -match $r.Pattern } | Sort-Object Name | Select-Object -First 1
            if (-not $z) { continue }
            $seen[$r.Target] = $true
            if ((Test-Extracted $r) -and -not $Force) {
                Write-Line ('  [跳过] ' + $r.Target + '（已就绪）') 'DarkGray'
                continue
            }
            $plan += [pscustomobject]@{ Rule = $r; Zip = $z.FullName; Size = $z.Length }
        }
        if ($plan.Count -eq 0) {
            Write-Line '没有需要解压的包（都已就绪，或 tools 里没有对应 zip）' 'Yellow'
            $result.message = 'nothing_to_extract'
            break
        }
        $need = ($plan | Measure-Object -Property Size -Sum).Sum
        $free = 0
        $q = Split-Path -Qualifier $ToolsRoot
        if ($q) { try { $free = (Get-PSDrive -Name $q.TrimEnd(':')).Free } catch { } }
        Write-Line ('准备解压 ' + $plan.Count + ' 个包，压缩体积 ' + [math]::Round($need / 1MB, 1) + ' MB；剩余空间 ' + [math]::Round($free / 1MB, 1) + ' MB') 'Cyan'
        if ($free -gt 0 -and ($need * 3) -gt $free) {
            Write-Line '[失败] 剩余空间不足（按 3 倍解压体积估算）' 'Red'
            $result.ok = $false
            $result.message = 'not_enough_space'
            break
        }
        $done = 0
        foreach ($it in $plan) {
            $r = $it.Rule
            Write-Line ('  [解压] ' + [IO.Path]::GetFileName($it.Zip) + '  ->  sdk\' + $r.Target + ' ...') 'Gray'
            try {
                Expand-ToolPackage $it.Zip $r
                if (Test-Extracted $r) {
                    $done++
                    Write-Line ('         OK   ' + $r.Probe) 'Green'
                } else {
                    Write-Line ('         警告：解压完成但未找到 ' + $r.Probe) 'Yellow'
                }
            } catch {
                Write-Line ('         失败：' + $_.Exception.Message) 'Red'
                $result.ok = $false
            }
        }
        $result.message = 'extracted=' + $done + '/' + $plan.Count
        Write-Line ''
        Write-Line ('[完成] 已就位 ' + $done + ' 个；再跑一次 Check 即可看到版本号') 'Green'
    }
    'Check' {
        $result.message = '仅探测，未改动任何文件'
    }
    'Install' {
        if (-not $src) {
            Write-Line '[失败] 找不到待安装的 McuPack.dll（用 -Dll 指定）' 'Red'
            $result.ok = $false; $result.message = 'source_dll_missing'
            break
        }
        if ($ideRunning -and -not $Force) {
            Write-Line '[失败] Qt Creator 正在运行，请先关闭（或加 -Force 由系统判定文件锁）' 'Red'
            $result.ok = $false; $result.message = 'ide_running'
            break
        }
        if ($qtMismatch -and $Strict) {
            Write-Line ('[失败] IDE 内置 Qt 为 ' + $ideQt + '，与期望 ' + $ExpectedQt + '.x 不符（-Strict）') 'Red'
            $result.ok = $false; $result.message = 'qt_version_mismatch'
            break
        }
        if ($upToDate -and -not $Force) {
            Write-Line '[跳过] 已安装的就是这一版（hash 一致）；要强制覆盖加 -Force' 'Yellow'
            $result.message = 'already_up_to_date'
            break
        }
        $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
        if ($installed) {
            $bak = $dst + '.bak-' + $stamp
            Copy-Item -LiteralPath $dst -Destination $bak -Force
            Write-Line ('[备份] ' + $bak) 'DarkGray'
            $result.message = 'backup=' + $bak
        }
        Copy-Item -LiteralPath $src -Destination $dst -Force
        $newHash = (Get-FileHash -LiteralPath $dst -Algorithm SHA256).Hash
        if ($newHash -ne $srcHash) {
            Write-Line ('[失败] 复制后校验不一致：期望 ' + $srcHash + '，实际 ' + $newHash) 'Red'
            $result.ok = $false; $result.message = 'hash_mismatch'
            break
        }
        # v2.64 M45：IDE 内置 Qt 6.11.2 不带 SerialPort 模块（bin 里没有 Qt6SerialPort.dll），
        # 而插件链了 Qt6::SerialPort —— 缺 dll = 插件加载即失败（§6.6.10 定盘 2）。
        # 装插件时顺手补齐：来源 tools/sdk/qt-serialport/（6.11.3 编译，同 minor ABI 兼容）。
        $serialSrc = Join-Path $PSScriptRoot '..\sdk\qt-serialport\Qt6SerialPort.dll'
        $serialDst = Join-Path $ide 'bin\Qt6SerialPort.dll'
        if (-not (Test-Path -LiteralPath $serialDst)) {
            if (Test-Path -LiteralPath $serialSrc) {
                Copy-Item -LiteralPath $serialSrc -Destination $serialDst -Force
                Write-Line ('[补充] 已部署 Qt6SerialPort.dll -> ' + $serialDst) 'Green'
            } else {
                Write-Line ('[警告] IDE 缺 Qt6SerialPort.dll 且仓库无备用件（' + $serialSrc + '）——串口终端不可用') 'Yellow'
            }
        }
        Write-Line ('[完成] 已安装到 ' + $dst) 'Green'
        Write-Line ('         ' + $srcSize + ' B   sha256 ' + $newHash.Substring(0, 12)) 'Green'
        Write-Line '[提示] 重启 Qt Creator 生效（插件不支持热加载）' 'Yellow'
        $result.ok = $true
        $result.installedSize = $srcSize
    }
    'Rollback' {
        if ($ideRunning -and -not $Force) {
            Write-Line '[失败] Qt Creator 正在运行，请先关闭' 'Red'
            $result.ok = $false; $result.message = 'ide_running'
            break
        }
        $baks = @(Get-ChildItem -LiteralPath $pluginDir -Filter ($PluginName + '.bak-*') -ErrorAction SilentlyContinue |
                  Sort-Object Name -Descending)
        if ($baks.Count -eq 0) {
            Write-Line '[失败] 没有可回滚的备份（*.bak-*）' 'Red'
            $result.ok = $false; $result.message = 'no_backup'
            break
        }
        $bak = $baks[0].FullName
        Copy-Item -LiteralPath $bak -Destination $dst -Force
        Write-Line ('[完成] 已回滚：' + $bak + ' -> ' + $dst) 'Green'
        Write-Line '[提示] 重启 Qt Creator 生效' 'Yellow'
        $result.message = 'rollback=' + $bak
    }
    'Uninstall' {
        if ($ideRunning -and -not $Force) {
            Write-Line '[失败] Qt Creator 正在运行，请先关闭' 'Red'
            $result.ok = $false; $result.message = 'ide_running'
            break
        }
        if (-not $installed) {
            Write-Line '[信息] 插件未安装，无需卸载' 'Yellow'
            $result.message = 'not_installed'
            break
        }
        if ($Purge) {
            Remove-Item -LiteralPath $dst -Force
            Get-ChildItem -LiteralPath $pluginDir -Filter ($PluginName + '.bak-*') -ErrorAction SilentlyContinue |
                Remove-Item -Force -ErrorAction SilentlyContinue
            Write-Line '[完成] 已删除插件与全部备份（-Purge）' 'Green'
            $result.message = 'purged'
        } else {
            $mv = $dst + '.bak-uninstalled-' + (Get-Date -Format 'yyyyMMdd-HHmmss')
            Move-Item -LiteralPath $dst -Destination $mv -Force
            Write-Line ('[完成] 已卸载（保留为 ' + [IO.Path]::GetFileName($mv) + '，改名回 .dll 即可恢复）') 'Green'
            $result.message = 'uninstalled=' + $mv
        }
    }
}

Flush-Lines
if ($Json) { $result | ConvertTo-Json -Depth 6 }
if ($result.ok) { exit 0 } else { exit 5 }
