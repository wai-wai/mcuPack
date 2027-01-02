#Requires -Version 5.1
<#
.SYNOPSIS
    构建 McuPack 插件（Qt Creator 20.0.2 外部插件路线）
.DESCRIPTION
    实测约束（见规划 §3.1 / §6.9 / §14）：
      - IDE 自带 Qt 6.11.2，插件必须用 Qt 6.11.x msvc2022_64 构建
      - IDE 要求 MSVC >= 19.30；本机 VS2026 有三套(14.29/14.44/14.52)，默认会选 14.29 → 固定 -vcvars_ver=14.44
      - 本机注册表 WindowsSdkDir 指向 C:\Program Files\Windows Kits\10（无 bin），
        真实 SDK 在 C:\Program Files (x86)\Windows Kits\10 → 必须显式注入 rc.exe / mt.exe
      - 本机 PATH 不含 System32，因此不通过 cmd 串命令，改为“导入 vcvars 环境 + 直连 cmake”
.PARAMETER Install
    构建成功后把 dll 拷到 <IDE>\lib\qtcreator\plugins
.PARAMETER Clean
    构建前删除 build 目录
.PARAMETER Test
    构建成功后跑 ctest（4 个用例 26 例断言；缺夹具即红灯，不再 skip），
    再跑 mcupack_packs 冒烟（D12：验证 CLI 产物可用 + 夹具 pack 未损坏），
    并用临时工程跑一遍 host_sim（main.c 的点灯/波特率 + system_clock.c 的两条超时分支）
.PARAMETER NoSim
    配合 -Test：跳过 host_sim（只跑 ctest），用于本机没有 MSVC cl 的场合
.PARAMETER NoCompile
    配合 -Test：跳过"真交叉编译"那一步（用夹具生成工程再 arm-none-eabi 编译）。
    默认不跳：ctest 只断言生成文本，`system_stm32f10x.h` 缺头这类问题它照不出来（M63）。
.EXAMPLE
    .\build.ps1 -Install -Test
.PARAMETER Package
    构建成功后把发布三件套（McuPack.dll + tools\setup\mcupack-setup.{ps1,cmd} + LICENSE）
    打成 dist\McuPack-<版本>.zip（版本读 src\McuPack.json）。不做签名（无证书，留项 M34）。
.PARAMETER 环境变量（CI / 换机器用）
    MCUPACK_SRC / MCUPACK_BUILD       源码根与构建目录（SRC 默认取脚本所在目录）
    MCUPACK_VCVARS / MCUPACK_MSVC_VER vcvars64.bat 路径与 -vcvars_ver
    MCUPACK_CMD                       cmd.exe 绝对路径
    MCUPACK_SDK_ROOT / MCUPACK_SDK_VER Windows SDK 根与版本
    MCUPACK_QTC_ROOT / MCUPACK_QT_ROOT Qt Creator 与 Qt 工具链根
    MCUPACK_CMAKE / MCUPACK_NINJA     cmake.exe 与 ninja.exe 绝对路径
    例（CI）：$env:MCUPACK_QTC_ROOT='C:\Qt\qc20'; .\build.ps1 -Clean -Test
#>
param(
    [switch]$Install,
    [switch]$Clean,
    [switch]$Test,
    [switch]$NoSim,
    [switch]$NoCompile,
    [switch]$Package
)

$ErrorActionPreference = 'Stop'

# ---- 路径配置：环境变量 > 本机默认值 ----------------------------------------
# M11b：换机器/CI runner 只设环境变量，不改脚本源码。默认值与参数化前逐字一致，
# 直接 .\build.ps1 的行为不变；SrcDir 默认取脚本所在目录（clone 到任意盘均可）。
function Env-Or {
    param([string]$Name, [string]$Fallback)
    $v = [Environment]::GetEnvironmentVariable($Name)
    if ([string]::IsNullOrWhiteSpace($v)) { return $Fallback }
    return $v
}
$SrcDir   = Env-Or 'MCUPACK_SRC'      $PSScriptRoot
$BuildDir = Env-Or 'MCUPACK_BUILD'    (Join-Path $SrcDir 'build')
$VcVars   = Env-Or 'MCUPACK_VCVARS'   'C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Auxiliary\Build\vcvars64.bat'
$MsvcVer  = Env-Or 'MCUPACK_MSVC_VER' '14.44'   # 19.44 >= 19.30；与 Qt 6.11.3 构建工具集一致
$CmdExe   = Env-Or 'MCUPACK_CMD'      (Join-Path $env:SystemRoot 'System32\cmd.exe')
$SdkVer   = Env-Or 'MCUPACK_SDK_VER'  '10.0.26100.0'
$SdkRoot  = Env-Or 'MCUPACK_SDK_ROOT' 'C:\Program Files (x86)\Windows Kits\10'
$SdkBin   = "$SdkRoot\bin\$SdkVer\x64"
$QtcRoot  = Env-Or 'MCUPACK_QTC_ROOT' 'D:\Qt\qtcreator-20.0.2'
$QtRoot   = Env-Or 'MCUPACK_QT_ROOT'  'D:\Qt\6.11.3\msvc2022_64'
$CMake    = Env-Or 'MCUPACK_CMAKE'    'D:\Qt\Tools\CMake_64\bin\cmake.exe'
$Ninja    = Env-Or 'MCUPACK_NINJA'    'D:\Qt\Tools\Ninja\ninja.exe'
# 子门禁脚本（FreeRTOS/LVGL 全链路）按当前构建目录与 Qt 根选 CLI，避免 v21
# 误用 v20 的 build\src\mcupack_gen.exe 与 Qt 6.11.3 DLL。
$env:MCUPACK_BUILD = $BuildDir
$env:MCUPACK_QT_ROOT = $QtRoot
# ---------------------------------------------------------------------------

foreach ($p in @($VcVars, $CmdExe, $CMake, $Ninja, "$SdkBin\rc.exe", "$SdkBin\mt.exe")) {
    if (-not (Test-Path -LiteralPath $p)) { throw "缺少必需组件: $p" }
}
foreach ($p in @($QtcRoot, $QtRoot)) {
    if (-not (Test-Path -LiteralPath $p)) { throw "缺少必需目录: $p" }
}

# ---- 把 vcvars 的环境变量导入当前 PowerShell 会话 ---------------------------
# D44：vcvars 三层静默吞（&& 短路 / 行过滤 / catch{}）曾让环境缺失的根因不可见——
# 后面 cmake 报一堆莫名其妙的编译器/头文件错。这里三层全部改成显式失败。
$envLines = & $CmdExe /c "`"$VcVars`" -vcvars_ver=$MsvcVer >nul && set"
if ($LASTEXITCODE -ne 0) {
    throw "vcvars 执行失败（exit=$LASTEXITCODE）：$VcVars -vcvars_ver=$MsvcVer"
}
if (-not $envLines) {
    throw "vcvars 未导出任何环境变量（cmd set 无输出）：$VcVars"
}
$seenInclude = $false; $seenLib = $false
foreach ($line in $envLines) {
    $eq = $line.IndexOf('=')
    if ($eq -lt 1) { continue }
    $name = $line.Substring(0, $eq)
    $value = $line.Substring($eq + 1)
    if ($name -ieq 'INCLUDE') { $seenInclude = $true }
    if ($name -ieq 'LIB') { $seenLib = $true }
    try {
        Set-Item -Path "Env:$name" -Value $value -ErrorAction Stop
    } catch {
        throw "写入 vcvars 环境变量 $name 失败：$($_.Exception.Message)"
    }
}
if (-not $seenInclude -or -not $seenLib) {
    throw "vcvars 输出缺少 INCLUDE/LIB（seenInclude=$seenInclude seenLib=$seenLib）：$VcVars"
}
# 注册表 SDK 根目录是坏的（指向没有 bin 的 C:\Program Files\Windows Kits\10），vcvars 因此
# 没设 WindowsSdkDir → INCLUDE/LIB/PATH 全缺 SDK 部分。这里显式补齐，不改注册表。
$env:Path = "$SdkBin;$(Split-Path -Parent $CmdExe);" + $env:Path
$env:INCLUDE = "$SdkRoot\Include\$SdkVer\ucrt;$SdkRoot\Include\$SdkVer\um;$SdkRoot\Include\$SdkVer\shared;$SdkRoot\Include\$SdkVer\winrt;" + $env:INCLUDE
$env:LIB = "$SdkRoot\Lib\$SdkVer\um\x64;$SdkRoot\Lib\$SdkVer\ucrt\x64;" + $env:LIB

if ($Clean -and (Test-Path -LiteralPath $BuildDir)) {
    Remove-Item -LiteralPath $BuildDir -Recurse -Force
}

$commonArgs = @(
    '-S', $SrcDir,
    '-B', $BuildDir,
    '-G', 'Ninja',
    '-DCMAKE_BUILD_TYPE=RelWithDebInfo',
    "-DCMAKE_PREFIX_PATH=$($QtcRoot -replace '\\','/');$($QtRoot -replace '\\','/')",
    "-DCMAKE_MAKE_PROGRAM=$Ninja",
    "-DCMAKE_RC_COMPILER=$(($SdkBin + '\rc.exe') -replace '\\','/')",
    "-DCMAKE_MT=$(($SdkBin + '\mt.exe') -replace '\\','/')"
)

Write-Host '[1/3] configure ...' -ForegroundColor Cyan
& $CMake @commonArgs
if ($LASTEXITCODE -ne 0) { throw "CMake configure 失败（退出码 $LASTEXITCODE）" }

Write-Host '[2/3] build ...' -ForegroundColor Cyan
& $CMake --build $BuildDir
if ($LASTEXITCODE -ne 0) { throw "CMake build 失败（退出码 $LASTEXITCODE）" }

# add_qtc_plugin 会按 IDE 的目录约定把产物放到 build\lib\qtcreator\plugins\
$dll = Join-Path $BuildDir 'lib\qtcreator\plugins\McuPack.dll'
if (-not (Test-Path -LiteralPath $dll)) {
    $dll = Join-Path $BuildDir 'McuPack.dll'   # 兜底：别的宏版本可能平铺输出
}
if (-not (Test-Path -LiteralPath $dll)) { throw "未找到产物 McuPack.dll（查过 build 与 build\lib\qtcreator\plugins）" }
$info = Get-Item -LiteralPath $dll
Write-Host ('[3/3] OK  ' + $info.FullName + '  ' + [math]::Round($info.Length / 1KB, 1) + ' KB') -ForegroundColor Green

if ($Package) {
    # v2.167（M34）：版本化发布 zip——三件套 + LICENSE，缺件即红灯。
    # 版本从 src\McuPack.json 读（manifest 是唯一版本事实源）。
    $manifest = Join-Path $SrcDir 'src\McuPack.json'
    $setupPs1 = Join-Path $SrcDir 'tools\setup\mcupack-setup.ps1'
    $setupCmd = Join-Path $SrcDir 'tools\setup\mcupack-setup.cmd'
    $license  = Join-Path $SrcDir 'LICENSE'
    foreach ($p in @($manifest, $setupPs1, $setupCmd, $license)) {
        if (-not (Test-Path -LiteralPath $p)) { throw "打包缺件: $p" }
    }
    $manifestText = Get-Content -LiteralPath $manifest -Raw -Encoding UTF8
    if ($manifestText -notmatch '"Version"\s*:\s*"(\d+\.\d+\.\d+)"') {
        throw "McuPack.json 里读不到 Version 字段: $manifest"
    }
    $version = $Matches[1]
    $distDir = Join-Path $SrcDir 'dist'
    if (-not (Test-Path -LiteralPath $distDir)) {
        New-Item -ItemType Directory -Path $distDir | Out-Null
    }
    $stage = Join-Path $env:Temp ("mcupack-pkg-" + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory -Path $stage | Out-Null
    try {
        # dll 平铺在包根（setup 脚本按 PluginName 找当前目录/指定路径）
        Copy-Item -LiteralPath $dll     (Join-Path $stage 'McuPack.dll')
        Copy-Item -LiteralPath $setupPs1 (Join-Path $stage 'mcupack-setup.ps1')
        Copy-Item -LiteralPath $setupCmd (Join-Path $stage 'mcupack-setup.cmd')
        Copy-Item -LiteralPath $license  (Join-Path $stage 'LICENSE')
        $zip = Join-Path $distDir ("McuPack-$version.zip")
        if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
        Compress-Archive -Path (Join-Path $stage '*') -DestinationPath $zip
    } finally {
        Remove-Item -LiteralPath $stage -Recurse -Force -ErrorAction SilentlyContinue
    }
    if (-not (Test-Path -LiteralPath $zip)) { throw "打包失败：未生成 $zip" }
    # 打包后自校验：zip 必须含四件（dll/ps1/cmd/LICENSE）
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $entries = [System.IO.Compression.ZipFile]::OpenRead($zip)
    try {
        $names = $entries.Entries | ForEach-Object { $_.Name }
    } finally {
        $entries.Dispose()
    }
    foreach ($need in @('McuPack.dll', 'mcupack-setup.ps1', 'mcupack-setup.cmd', 'LICENSE')) {
        if ($names -notcontains $need) { throw "zip 缺件: $need（实际 $($names -join ', ')）" }
    }
    $zipInfo = Get-Item -LiteralPath $zip
    Write-Host ('[package] OK  ' + $zipInfo.FullName + '  ' + [math]::Round($zipInfo.Length / 1KB, 1) + ' KB  entries=' + ($names -join ', ')) -ForegroundColor Green
}

if ($Test) {
    $ctest = Join-Path (Split-Path $CMake -Parent) 'ctest.exe'
    if (-not (Test-Path -LiteralPath $ctest)) { throw "缺少 ctest: $ctest" }
    # Qt6Test 的 dll 只在 Qt bin 下，ctest 跑用例时必须能加载
    $env:Path = (Join-Path $QtRoot 'bin') + ';' + $env:Path
    $env:MCUPACK_REPO = $SrcDir
    Write-Host '[test] ctest ...' -ForegroundColor Cyan
    & $ctest --test-dir $BuildDir --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw "ctest 失败（退出码 $LASTEXITCODE）" }

    # D12 冒烟：CLI 产物真跑一遍（验证 CLI 链路可用 + 夹具 pack 未损坏）。
    # 旧 CI 把这步放在 yml 父 shell 直接跑，Qt DLL 的 PATH 只在本进程内
    # 注入、脚本退出即消失 → 0xC0000135 恒红；并入此处后天然带着 PATH。
    $PacksExe = Join-Path $BuildDir 'src\mcupack_packs.exe'
    if (-not (Test-Path -LiteralPath $PacksExe)) { throw "缺少冒烟工具: $PacksExe" }
    $PackRoot = Join-Path $SrcDir 'tests\data\packs'
    if (-not (Test-Path -LiteralPath $PackRoot)) { throw "缺少冒烟夹具: $PackRoot" }
    Write-Host '[test] 冒烟 mcupack_packs（列出夹具 pack，需 ≥1 可用）...' -ForegroundColor Cyan
    & $PacksExe $PackRoot
    if ($LASTEXITCODE -ne 0) { throw "冒烟失败（退出码 $LASTEXITCODE）：夹具 pack 不可用" }

    $GenExe = Join-Path $BuildDir 'src\mcupack_gen.exe'
    if (-not (Test-Path -LiteralPath $GenExe)) { throw "缺少生成器: $GenExe" }
    $SimPack = Join-Path $SrcDir 'tests\data\packs\mini-f1.pack'
    if (-not (Test-Path -LiteralPath $SimPack)) { throw "缺少夹具: $SimPack" }

    # 真交叉编译：ctest 全是文本断言，"夹具缺了 system_stm32f10x.h 导致编不过"这类问题
    # 只要不进真编译器就永远看不见（M63）。这一步真的生成 + 真的 arm-none-eabi 编译。
    if (-not $NoCompile) {
        $GccDir = Join-Path $SrcDir 'tools\sdk\gcc-12.3'
        if (-not (Test-Path -LiteralPath $GccDir)) {
            Write-Host '[test] 跳过真交叉编译：没有 tools\sdk\gcc-12.3' -ForegroundColor Yellow
        } else {
            # 四套模板各过一遍真编译门（§9 P0-4 验收口径：同一 ZET6 工程四套全编过）。
            # REG 用夹具；SPL 的 StdPeriph 在真实 F1 DFP 里；LL/HAL 的 Cube 资产在
            # tools/sdk/cube。缺哪份资产就跳过哪套——资产齐的机器上四套都必须编过。
            # v2.47（M67）：F4 组合真编译门（hal/ll/reg + hal-peri）——SPL 对 F4 拒绝，
            # 由 test_generator 断言，不进编译门。
            $RealPack = Join-Path $SrcDir 'tools\Keil.STM32F1xx_DFP.2.4.0.pack'
            $RealPackF4 = Join-Path $SrcDir 'tools\Keil.STM32F4xx_DFP.2.17.1.pack'
            # v2.73：F2 REG 组合真编译门——F2 与 F4 寄存器位域同代（GPIO
            # MODER/AFR、PLLCFGR），已先经"F4 代码 + F2 原生头"离线真编译验证；
            # F2 无 Cube 拆分资产，LL/HAL 不进编译门（cubeDeviceDefine 为空自动拒绝）
            $RealPackF2 = Join-Path $SrcDir 'tools\Keil.STM32F2xx_DFP.2.9.0.pack'
            # v2.74：Air001 REG 组合真编译门——合宙 M0+（G0 风 RCC/GPIO 位域，ST 风设备头），
            # 已先经"生成形态 + Air001 原生头"离线真编译验证（HSI 24M 固定档 + 厂校
            # TRIM 模式按参考工程 air001_cmt2119a_ok 实锤）；无 Cube 拆分资产，LL/HAL
            # 不进编译门（cubeDeviceDefine 为空自动拒绝）
            $RealPackAir001 = Join-Path $SrcDir 'tools\Keil.AIR001_DFP.1.1.0.pack'
            # v2.76：H7 REG 组合真编译门——M7 16 项向量与 F7 同布局、GPIO 与 F4
            # 同代（复用 cm4_f4_pins.h）；H7 差异更大（PWR D3CR VOS0 + PLL1 家族
            # M-1/N-1 编码 + D1/D2/D3CFGR 总线分频 + AHB4ENR/APB1LENR + TXFE +
            # 无 TXE + DBGMCU APB3/4FZ1），已先经离线真编译实验实锤（tools/h7_exp）；
            # pack 不带 CMSIS Core 头（从本地 sdk/cmsis 补），LL/HAL 不进编译门
            #（cubeDeviceDefine 为空自动拒绝）
            $RealPackF7 = Join-Path $SrcDir 'tools\Keil.STM32F7xx_DFP.2.13.0.pack'
            $RealPackH7 = Join-Path $SrcDir 'tools\Keil.STM32H7xx_DFP.2.4.0.pack'
            # v2.77：F0 REG 组合真编译门——M0（无 FPU 无 MPU，比 Air001 的 M0+ 更老一代）；
            # F0 差异（离线真编译 tools/f0_exp 实锤）：core_cm0 无 VTOR（SystemInit 不写）、
            # GPIO 端口时钟 AHBENR、USART 新式 ISR/TDR、HSI 8M ÷2 ×12 = 48M（CFGR
            # 老结构 PLLSRC=0 + PLLMUL12）、FLASH 1 位 LATENCY=1WS + PRFTBE、
            # DBGMCU 成员 APB1FZ + 位宏 APB1_FZ_*；无 Cube 拆分资产，LL/HAL 不进编译门
            $RealPackF0 = Join-Path $SrcDir 'tools\Keil.STM32F0xx_DFP.2.1.1.pack'
            # v2.78：G0 REG 组合真编译门——M0+（同 Air001 底子但一批真实差异：
            # PLL RCC_PLLCFGR 的 M-1/N 直接值/R-1 编码、64 MHz=2WS、调试外设叫
            # DBG（DBGMCU_TypeDef 不存在）、USART TXE_TXFNF、APBENR1/2、IOPENR）；
            # 离线真编译 tools/g0_exp 已实锤（armv6S-M ELF 900B）；无 Cube 拆分资产，
            # LL/HAL 不进编译门
            $RealPackG0 = Join-Path $SrcDir 'tools\Keil.STM32G0xx_DFP.1.4.0.pack'
            # v2.83：C0 REG 组合真编译门——M0+ 无 PLL，48 MHz HSI 直达（清 SYSDIV÷1
            # + HSIDIV÷1）、FLASH LATENCY_1、DBG APBFZ1、IOPENR/APBENR1/2、
            # USART TXE_TXFNF、USART1=PB6/PB7 AF0 + USART2=PA2/PA3 AF1。
            # 离线真编译 tools/c0_exp 已实锤（armv6S-M ELF 11KB）；无 Cube 拆分资产，
            # LL/HAL 不进编译门。DFP 1.0.0（2.0.0+ 移除 compile device header）
            $RealPackC0 = Join-Path $SrcDir 'tools\Keil.STM32C0xx_DFP.1.0.0.pack'
            # v2.84：L0 REG 组合真编译门——M0+（时钟/串口寄存器形态与 G0/C0 都不同）：
            # 复位默认 MSI 2MHz → HSI16 ÷PLLDIV2 ×PLLMUL4 = 32MHz（PLLMUL 查表 index、
            # PLLDIV 写值+1=除数）、FLASH LATENCY 单 bit 1WS、DBGMCU APB1FZ、双 APB
            # PPRE1@8/PPRE2@11、USART 时钟 APB1ENR/APB2ENR（非 APBENR1/2）、裸 TXE@7、
            # USART1=PA9/PA10 AF4 + USART2=PA2/PA3 AF4。tools/l0_exp 已实锤
            # （1036B soft-float ELF）；无 Cube 拆分资产，LL/HAL 不进编译门。
            # DFP 2.3.0（3.0.0+ 移除 compile device header）
            $RealPackL0 = Join-Path $SrcDir 'tools\Keil.STM32L0xx_DFP.2.3.0.pack'
            # v2.79：GD32E23x REG 组合真编译门——M23（本项目第一个非 ST 寄存器 API
            # 档案：GD 宏式 REG32 函数宏 + 位宏，armv8-m.base 无 FPU）。
            # 72 MHz = HXTAL 8M ×9（PLLMF 编码=倍频-2）、FMC_WS 2WS+PFEN、
            # GPIO 宏式 CTL/PUD/AFSEL0/1 + GPIO_TG 翻转、USART_STAT_TBE/TDATA、
            # M23 布局 16 项核心向量同 M0+；设备头"壳 + 全家桶"（libopt 在
            # Device/Template）→ extraHeaderDirs 补拷。tools/gd32e23_exp 已实锤
            # （940B armv8-m.base ELF）；GD 固件库自有 API 体系，LL/HAL 不进编译门
            $RealPackGd32e23 = Join-Path $SrcDir 'tools\GigaDevice.GD32E23x_DFP.2.6.0.pack'
            # v2.85：GD32F4xx（CM4F，GD 宏式寄存器第二档案）。DFP 3.5.0 已在 tools/
            # （无需下载）；200 MHz = HXTAL25 ÷25 ×400 ÷2（独立 RCU_PLL + PMU 升压三步），
            # 设备头"壳 + 全家桶"但 libopt/外设头都在 Include 同目录（无需 extraHeaderDirs）。
            # tools/gd32f4_exp 已实锤（1408B hard-float ELF）；GD 固件库自有 API，LL/HAL 不进门
            $RealPackGd32f4 = Join-Path $SrcDir 'tools\GigaDevice.GD32F4xx_DFP.3.5.0.pack'
            # v2.169：HC32F460（CM4F，HDSC 自有寄存器 API 第三档案）。HDSC 1.0.7 已在 tools/
            # （无需下载）；200 MHz = XTAL8 ÷1 ×50 ÷2（VCO 400M）+ 超高速模式 DVS=00/MDSWCR
            # + FLWT=5 + SCFGR 二进制连续分频 + FCG 位=0 供时钟 + GPIO 无门控（头结构体
            # 只有 A/B 全口 → LED 选 A5）。tools/hc32f460_exp 已实锤（1436B hard-float
            # ELF）；HDSC 固件库自有 API，LL/HAL 不进门
            $RealPackHc32f460 = Join-Path $SrcDir 'tools\HDSC.HC32F460.1.0.7.pack'
            # v2.170：GD32F1x0（CM3，首个 CM3+GD 宏式组合，第三份 GD 宏式档案）。
            # DFP 3.7.0 已在 tools/（无需下载）；双主频按器件名前缀分档：门禁器件
            # GD32F130C8 = 48M（HXTAL8 ×6，MUL6=编码 4，1WS）/GD32F150x = 72M（×9，
            # 编码 7，2WS）；APB1 一律 DIV2（36M 上限）；FMC_WS 只有 WSCNT 无 PFEN
            #（E23 照抄会编译失败）；无 GPIO_TG 翻转寄存器 → LED 走 GPIO_OCTL 读改写；
            # USART1 PA2/PA3=AF2、USART0 PA9/PA10=AF1（Table 2-9 实锤，与 E23 不同）。
            # 设备头"壳 + 全家桶"（libopt 与设备头同目录）→ extraHeaderDirs 补拷。
            # tools/gd32f1x0_exp 已实锤（armv7E-M soft-float ELF）；GD 固件库自有
            # API，LL/HAL 不进门
            $RealPackGd32f1x0 = Join-Path $SrcDir 'tools\GigaDevice.GD32F1x0_DFP.3.7.0.pack'
            # v2.172：SWM181（CM0，SWM32 家族首站，7 系列中最简单一站）。DFP 2.0.0
            # 已在 tools/；48M = 内部 HRC 24M ×2（SYS_HRCCR.DB L@1），HSE 参数忽略；
            # Flash 0x0 起（IROM1 0x00000000 / IRAM1 0x20000000）；GPIOx->DATA 读写
            # 合一（LED A5）、SYS->CLKEN 统一门控、UART0 PA0/PA1 FUNMUX 任意映射、
            # BAUD=SystemCoreClock/16/baud-1、TXIDLE@0 轮询；设备头 SWM181.h 末尾
            # include 17 个外设头 → extraHeaderDirs 补拷 DeviceSupport + StdPeriph。
            # tools/swm181_exp 已实锤（armv6-m soft-float ELF）；CSL 固件库自有
            # API，SPL/LL/HAL 不进门
            # v2.174：SWM190（CM0，SWM32 家族第二站，另一代寄存器）。同 DFP 2.0.0；
            # 48M 内部 HRC 24M ×2（Dclock 64M 是 PLL 上限，首版不碰）；Flash 0x0 起；
            # GPIOx->ODR 电平（非 DATA）、SYS->CLKEN0/1 双门控、UART0 PA0=RX/PA1=TX、
            # BAUD+FRAC 双段、启动槽10 MEM_CONFIG=0；tools/swm190_exp 实锤。
            $RealPackSwm32 = Join-Path $SrcDir 'tools\Synwit.SWM32_DFP.2.0.0.pack'
            # v2.80：L5（CM33 + FPv5-SP FPU，TrustZone 关闭态）。DFP 1.4.0 从
            # keilpack.azureedge.net 直取（1.5+ 已 404）；110 MHz = MSI ×55 ÷2，
            # VOS Range 0 + AHB 两段式 + 5WS；tools/l5_exp 已实锤（1132B
            # hard-float ELF，__ARM_ARCH_8M_MAIN__ + __ARM_FP）；CubeL5 资产未扩，
            # LL/HAL 不进编译门
            $RealPackL5 = Join-Path $SrcDir 'tools\Keil.STM32L5xx_DFP.1.4.0.pack'
            # v2.81：U5（CM33 + FPv5-SP FPU，TrustZone 关闭态）。DFP 2.2.1 从
            # keilpack.azureedge.net 直取（3.0.0+ 移除 compile device header，
            # 同 F7/H7 须取旧版）；160 MHz = HSI16 ÷1 ×10 ÷1，PLL1 三输出
            # M/N/R-1 编码 + VOSR SCALE1 + AHB3ENR PWREN + LATENCY_4WS/PRFTEN；
            # tools/u5_exp 已实锤（11KB hard-float ELF）。CubeU5 资产未扩，
            # LL/HAL 不进编译门
            $RealPackU5 = Join-Path $SrcDir 'tools\Keil.STM32U5xx_DFP.2.2.1.pack'
            # v2.82：H5（CM33 + FPv5-SP FPU，TrustZone 关闭态）。DFP 1.3.0 从
            # keilpack.azureedge.net 直取（2.0.0 changelog 明确移除 compile device
            # header，同 U5/F7/H7 须取旧版）；250 MHz = HSE25 ÷5 ×100 ÷2，M 直接写
            # + N/P-1 + VCOSEL WIDE + VOSCR SCALE0 + LATENCY_5WS；
            # tools/h5_exp 已实锤（11KB hard-float ELF）。CubeH5 资产未扩，
            # LL/HAL 不进编译门
            $RealPackH5 = Join-Path $SrcDir 'tools\Keil.STM32H5xx_DFP.1.3.0.pack'
            $CubeDir = Join-Path $SrcDir 'tools\sdk\cube'
            # v2.46-B：基础集四套 + 勾选外设三套（spl 带 can/misc 随行、hal 带 tim_ex/rtc→pwr
            # 依赖、ll 带 ll_rtc 分频表）——外设导入的资产拷贝/conf 宏/链接依赖全走真编译器验
            $Templates = @(
                @{ id = 'reg'; pack = $SimPack; cube = $null; peri = $null; dev = 'STM32F103ZE'; elf = 'stm32f103ze.elf'; syshdr = 'system_stm32f10x.h' },
                @{ id = 'spl'; pack = $RealPack; cube = $null; peri = $null; dev = 'STM32F103ZE'; elf = 'stm32f103ze.elf'; syshdr = 'system_stm32f10x.h' },
                @{ id = 'll';  pack = $RealPack; cube = $CubeDir; peri = $null; dev = 'STM32F103ZE'; elf = 'stm32f103ze.elf'; syshdr = $null },
                @{ id = 'hal'; pack = $RealPack; cube = $CubeDir; peri = $null; dev = 'STM32F103ZE'; elf = 'stm32f103ze.elf'; syshdr = $null },
                @{ id = 'spl-peri'; pack = $RealPack; cube = $null; peri = 'adc,can,spi,exti'; dev = 'STM32F103ZE'; elf = 'stm32f103ze.elf'; syshdr = 'system_stm32f10x.h' },
                @{ id = 'll-peri';  pack = $RealPack; cube = $CubeDir; peri = 'adc,rtc,dma'; dev = 'STM32F103ZE'; elf = 'stm32f103ze.elf'; syshdr = $null },
                @{ id = 'hal-peri'; pack = $RealPack; cube = $CubeDir; peri = 'adc,spi,tim,rtc'; dev = 'STM32F103ZE'; elf = 'stm32f103ze.elf'; syshdr = $null },
                @{ id = 'reg-f4'; pack = $RealPackF4; cube = $null; peri = $null; dev = 'STM32F407VE'; elf = 'stm32f407ve.elf'; syshdr = 'system_stm32f4xx.h' },
                @{ id = 'reg-f2'; pack = $RealPackF2; cube = $null; peri = $null; dev = 'STM32F207ZG'; elf = 'stm32f207zg.elf'; syshdr = 'system_stm32f2xx.h' },
                # v2.74：Air001 REG 门——LED 用 PB0（Air001 只有 A/B/F 三个端口），
                # --hse 8000000 传入但档案固定 HSI 24M 档（参数进注释留痕）
                @{ id = 'reg-air001'; pack = $RealPackAir001; cube = $null; peri = $null; dev = 'AIR001Dev'; elf = 'air001dev.elf'; syshdr = 'system_air001xx.h'; led = 'B0' },
                # v2.75：F7 REG 门——216 MHz 上限 + PWR CR1 VOS Scale1 + 6WS；
                # LED 用默认 E5（F746ZG PE5 存在），fpv5-d16 hard（M7 DP FPU）
                @{ id = 'reg-f7'; pack = $RealPackF7; cube = $null; peri = $null; dev = 'STM32F746ZG'; elf = 'stm32f746zg.elf'; syshdr = 'system_stm32f7xx.h' },
                # v2.76：H7 REG 门——480 MHz 上限（rev V 硅）+ PWR D3CR VOS0 + 4WS；
                # LED 用默认 E5（H743ZGTx PE5 存在），fpv5-d16 hard（M7 DP FPU）
                @{ id = 'reg-h7'; pack = $RealPackH7; cube = $null; peri = $null; dev = 'STM32H743ZGTx'; elf = 'stm32h743zgtx.elf'; syshdr = 'system_stm32h7xx.h' },
                # v2.77：F0 REG 门——48 MHz 上限（HSI/2 ×12）+ 1WS；LED 用 A5
                #（Nucleo-F030R8 用户 LED = PA5），M0 无 FPU soft
                @{ id = 'reg-f0'; pack = $RealPackF0; cube = $null; peri = $null; dev = 'STM32F030R8Tx'; elf = 'stm32f030r8tx.elf'; syshdr = 'system_stm32f0xx.h'; led = 'A5' },
                # v2.78：G0 REG 门——64 MHz 上限（HSI/1 ×8 ÷2）；LED 用 A5
                #（Nucleo-G071RB 用户 LED = PA5），M0+ 无 FPU soft
                @{ id = 'reg-g0'; pack = $RealPackG0; cube = $null; peri = $null; dev = 'STM32G071RBTx'; elf = 'stm32g071rbtx.elf'; syshdr = 'system_stm32g0xx.h'; led = 'A5' },
                @{ id = 'reg-c0'; pack = $RealPackC0; cube = $null; peri = $null; dev = 'STM32C031C6Tx'; elf = 'stm32c031c6tx.elf'; syshdr = 'system_stm32c0xx.h'; led = 'A5' },
                @{ id = 'reg-l0'; pack = $RealPackL0; cube = $null; peri = $null; dev = 'STM32L072CZTx'; elf = 'stm32l072cztx.elf'; syshdr = 'system_stm32l0xx.h'; led = 'A5' },
                # v2.79：GD32E23x REG 门——72 MHz 上限（HXTAL ×9）；LED 用 PC13
                #（GD32E230C_START 用户 LED = PC13），M23 无 FPU soft（armv8-m.base）。
                # elf 名 = pdsc Dname（GD32E230C8——订购名 GD32E230C8T6 按前缀匹配后
                # target 名取 Dname，T6 封装码不进工程名）
                @{ id = 'reg-gd32e23'; pack = $RealPackGd32e23; cube = $null; peri = $null; dev = 'GD32E230C8T6'; elf = 'gd32e230c8.elf'; syshdr = 'system_gd32e23x.h'; led = 'C13' },
                @{ id = 'reg-gd32f4'; pack = $RealPackGd32f4; cube = $null; peri = $null; dev = 'GD32F407ZG'; elf = 'gd32f407zg.elf'; syshdr = 'system_gd32f4xx.h'; led = 'A5' },
                # v2.170：GD32F1x0 REG 门——48 MHz 档（HXTAL ×6，按器件名前缀分档，
                # F150x 则 ×9=72M）；LED 用 A5（PA5 存在于 F1x0 全系端口 A），M3 无
                # FPU soft（armv7E-M）。elf 名 = pdsc Dname（GD32F130C8，本 pack 无
                # T6 封装码尾缀）
                @{ id = 'reg-gd32f1x0'; pack = $RealPackGd32f1x0; cube = $null; peri = $null; dev = 'GD32F130C8'; elf = 'gd32f130c8.elf'; syshdr = 'system_gd32f1x0.h'; led = 'A5' },
                # v2.172：SWM181 REG 门——48 MHz 内部 HRC ×2（HSE 参数忽略）；LED 用
                # A5（PA5 在 SWM181 五端口 A..E 全存在）；M0 无 FPU soft（armv6-m）；
                # elf 名 = pdsc Dname（SWM181xC）
                @{ id = 'reg-swm181'; pack = $RealPackSwm32; cube = $null; peri = $null; dev = 'SWM181xC'; elf = 'swm181xc.elf'; syshdr = 'system_SWM181.h'; led = 'A5' },
                # v2.174：SWM190 REG 门——48 MHz 内部 HRC ×2（Dclock 64M 上限不碰）；LED 用
                # A5（PA5 在五端口 A..E 全存在）；M0 无 FPU soft（armv6-m）；启动槽10
                # MEM_CONFIG=0（Cache On + 20K SRAM）；elf 名 = pdsc Dname（SWM190xB）
                @{ id = 'reg-swm190'; pack = $RealPackSwm32; cube = $null; peri = $null; dev = 'SWM190xB'; elf = 'swm190xb.elf'; syshdr = 'system_SWM190.h'; led = 'A5' },
                # v2.175：SWM201 REG 门——60 MHz 内部 HRC ×2（pdsc Dclock 60M 即上限）；
                # LED 用 A5（PA5 在三端口 A/B/M 存在）；M0 无 FPU soft（armv6-m）；
                # 与 SWM211 共用 CSL/SWM2X1；启动槽 4..10/12..13 官方全 0；
                # elf 名 = pdsc Dname（SWM201x6）
                @{ id = 'reg-swm201'; pack = $RealPackSwm32; cube = $null; peri = $null; dev = 'SWM201x6'; elf = 'swm201x6.elf'; syshdr = 'system_SWM201.h'; led = 'A5' },
                # v2.176：SWM211 REG 门——官方默认 60M PLL（HRC 12M→PLL，等 PLLLOCK）+
                # ROM IAP Flash 适应（0x110004C1）+ UART0 func=3；LED 用 A5（PA5 在
                # 三端口 A/B/M 存在）；M0 无 FPU soft（armv6-m）；与 SWM201 共用
                # CSL/SWM2X1；启动槽 4..10/12..13 官方全 0；elf 名 = pdsc Dname（SWM211x8）
                @{ id = 'reg-swm211'; pack = $RealPackSwm32; cube = $null; peri = $null; dev = 'SWM211x8'; elf = 'swm211x8.elf'; syshdr = 'system_SWM211.h'; led = 'A5' },
                @{ id = 'reg-swm260'; pack = $RealPackSwm32; cube = $null; peri = $null; dev = 'SWM260xB'; elf = 'swm260xb.elf'; syshdr = 'system_SWM260.h'; led = 'A5' },
                @{ id = 'reg-swm320'; pack = $RealPackSwm32; cube = $null; peri = $null; dev = 'SWM320xC'; elf = 'swm320xc.elf'; syshdr = 'system_SWM320.h'; led = 'A0' },
                # v2.179：SWM341 REG 门——CM33+DSP+SP_FPU（fpv5-sp-d16/hard，
                # thumb/v8-m.main+fp/hard 同 cm33 站）；官方 XTAL 12M PLL 改走
                # HRC 20M IN5/FB60/OUT÷8=120M（hseHz 留痕）；ROM IAP 三参数五档
                # （0x11000431）；UART0 PA12=RX/PA13=TX func=1 + BAUD/FRAC 无
                # 波特率使能位；GPIO ODR（混合代际）；LED 用 A0（PA0 存在）。
                @{ id = 'reg-swm341'; pack = $RealPackSwm32; cube = $null; peri = $null; dev = 'SWM341xE'; elf = 'swm341xe.elf'; syshdr = 'system_SWM341.h'; led = 'A0' },
                # v2.169：HC32F460 REG 门——200 MHz 上限（XTAL8 ÷1 ×50 ÷2）+ 超高速模式
                #（DVS=00 + MDSWCR=0x10）+ FLWT=5；LED 用 A5（pack 头 PORT 结构体只有
                # A/B 全口，E5 无成员——exp 实锤），M4F hard FPU
                @{ id = 'reg-hc32f460'; pack = $RealPackHc32f460; cube = $null; peri = $null; dev = 'HC32F460JETA'; elf = 'hc32f460jeta.elf'; syshdr = 'system_hc32f460.h'; led = 'A5' },
                # v2.80：L5 REG 门——110 MHz 上限（MSI 4M ×55 ÷2）+ VOS0 + 5WS；
                # LED 用 PB13（Nucleo-L552ZE-Q 用户 LED），M33 FPv5-SP hard FPU
                @{ id = 'reg-l5'; pack = $RealPackL5; cube = $null; peri = $null; dev = 'STM32L552ZETxQ'; elf = 'stm32l552zetxq.elf'; syshdr = 'system_stm32l5xx.h'; led = 'B13' },
                # v2.81：U5 REG 门——160 MHz 上限（HSI16 ÷1 ×10 ÷1）+ VOSR SCALE1 +
                # LATENCY_4WS/PRFTEN；LED 用 PB13（Nucleo-U575ZI-Q 用户 LED），
                # M33 FPv5-SP hard FPU（与 L5 同内核、时钟/寄存器形态大不同）
                @{ id = 'reg-u5'; pack = $RealPackU5; cube = $null; peri = $null; dev = 'STM32U575ZITxQ'; elf = 'stm32u575zitxq.elf'; syshdr = 'system_stm32u5xx.h'; led = 'B13' },
                # v2.82：H5 REG 门——250 MHz 上限（HSE25 ÷5 ×100 ÷2）+ VOSCR SCALE0 +
                # LATENCY_5WS/PRFTEN；LED 用 PB13，M33 FPv5-SP hard FPU
                @{ id = 'reg-h5'; pack = $RealPackH5; cube = $null; peri = $null; dev = 'STM32H563ZITxQ'; elf = 'stm32h563zitxq.elf'; syshdr = 'system_stm32h5xx.h'; led = 'B13' },
                @{ id = 'll-f4';  pack = $RealPackF4; cube = $CubeDir; peri = $null; dev = 'STM32F407VE'; elf = 'stm32f407ve.elf'; syshdr = $null },
                @{ id = 'hal-f4'; pack = $RealPackF4; cube = $CubeDir; peri = $null; dev = 'STM32F407VE'; elf = 'stm32f407ve.elf'; syshdr = $null },
                @{ id = 'hal-peri-f4'; pack = $RealPackF4; cube = $CubeDir; peri = 'adc,spi,tim,rtc'; dev = 'STM32F407VE'; elf = 'stm32f407ve.elf'; syshdr = $null },
                # v2.48 M64：目标配置口真编译——F1 走宏/头目录/警告即错误/附加链接参数；
                # F4 走 RAM 覆写 + IRAM2（CCM 落 RAM2 区）+ 用户宏
                @{ id = 'm64-f1'; base = 'reg'; pack = $RealPack; cube = $null; peri = $null; dev = 'STM32F103ZE'; elf = 'stm32f103ze.elf'; syshdr = 'system_stm32f10x.h';
                   defs = @('APP_BUILD=1', 'MCUPACK_GATE'); incs = @('src/user'); warn = 'werror'; linkf = @('-Wl,--cref'); ram = $null; ram2 = $false },
                @{ id = 'm64-f4'; base = 'hal'; pack = $RealPackF4; cube = $CubeDir; peri = $null; dev = 'STM32F407VE'; elf = 'stm32f407ve.elf'; syshdr = $null;
                   defs = @('MCUPACK_GATE'); incs = $null; warn = $null; linkf = $null; ram = '0x20000'; ram2 = $true },
                # v2.49 M68 + 2026-12-24 定盘：Boot+App+Param 也出 boot / app_a 双目标
                #（跳转样板 + .partition_table 常量段 + 分区 MEMORY 区，两份 elf/bin 各链各的 ld）
                @{ id = 'm68-boot-f1'; base = 'reg'; pack = $RealPack; cube = $null; peri = $null; dev = 'STM32F103ZE'; elf = 'boot.elf'; syshdr = 'system_stm32f10x.h';
                   partitions = @('BOOT:boot:0x08000000:0x4000', 'APP:app:0x08004000:0x78000', 'PARAM:param:0x0807C000:0x4000'); active = 'BOOT';
                   multiElf = @('boot.elf', 'stm32f103ze.elf'); multiBin = @('boot.bin', 'stm32f103ze.bin') },
                # v2.50 M68-③：运行期分区表真编译——双 App + 参数区（boot 跳转样板带
                # rt_load/按名找 App + partition_store 双槽冗余 + F1 内置 Flash 驱动）
                @{ id = 'm68-rt-f1'; base = 'reg'; pack = $RealPack; cube = $null; peri = $null; dev = 'STM32F103ZE'; elf = 'boot.elf'; syshdr = 'system_stm32f10x.h';
                   partitions = @('BOOT:boot:0x08000000:0x4000', 'OTA_A:app:0x08004000:0x3C000', 'OTA_B:app:0x08040000:0x3C000', 'PARAM:param:0x0807C000:0x4000'); active = 'BOOT';
                   multiElf = @('boot.elf', 'stm32f103ze.elf', 'app_b.elf'); multiBin = @('boot.bin', 'stm32f103ze.bin', 'app_b.bin') },
                # v2.58 M70-④：多 target 真编译——boot+双 App+param 一次生成三目标
                #（boot/app_a/app_b 各链各的 ld），断言三 elf 三 bin 全产出
                @{ id = 'm70-multi-f1'; base = 'reg'; pack = $RealPack; cube = $null; peri = $null; dev = 'STM32F103ZE'; elf = 'boot.elf'; syshdr = 'system_stm32f10x.h';
                   partitions = @('BOOT:boot:0x08000000:0x4000', 'OTA_A:app:0x08004000:0x3C000', 'OTA_B:app:0x08040000:0x3C000', 'PARAM:param:0x0807C000:0x4000'); active = 'BOOT';
                   multiElf = @('boot.elf', 'stm32f103ze.elf', 'app_b.elf'); multiBin = @('boot.bin', 'stm32f103ze.bin', 'app_b.bin') },
                # v2.66 泛化真编译——双 BOOT + 双 App + 参数区（行序=地址序：BOOT2 夹在
                # 两个 App 之间），四目标 boot_a/boot_b/app_a/app_b 各链各的 ld
                @{ id = 'v266-dualboot-f1'; base = 'reg'; pack = $RealPack; cube = $null; peri = $null; dev = 'STM32F103ZE'; elf = 'boot_a.elf'; syshdr = 'system_stm32f10x.h';
                   partitions = @('BOOT:boot:0x08000000:0x4000', 'APP_A:app:0x08004000:0x38000', 'BOOT2:boot:0x0803C000:0x4000', 'APP_B:app:0x08040000:0x38000', 'PARAM:param:0x0807C000:0x4000'); active = 'BOOT';
                   multiElf = @('boot_a.elf', 'boot_b.elf', 'stm32f103ze.elf', 'app_b.elf'); multiBin = @('boot_a.bin', 'boot_b.bin', 'stm32f103ze.bin', 'app_b.bin') },
                # v2.63 M49：C++ 工程变体真编译——main.cpp 进 CXX 语言编译 + __libc_init_array
                # 跑静态构造（reg 快速门 + HAL 库模板门：库模式下 C++ 一样得编过链过）
                @{ id = 'reg-cpp'; base = 'reg'; pack = $SimPack; cube = $null; peri = $null; dev = 'STM32F103ZE'; elf = 'stm32f103ze.elf'; syshdr = 'system_stm32f10x.h'; cpp = $true },
                @{ id = 'hal-cpp'; base = 'hal'; pack = $RealPack; cube = $CubeDir; peri = $null; dev = 'STM32F103ZE'; elf = 'stm32f103ze.elf'; syshdr = $null; cpp = $true }
            )
            $env:Path = (Join-Path (Split-Path $Ninja -Parent) '') + ';' + $GccDir + '\bin;' + (Join-Path $QtRoot 'bin') + ';' + $env:Path
            foreach ($tpl in $Templates) {
                # 标签 → 模板 id：hal-peri / hal-peri-f4 都用 hal 模板；
                # m64-* 组合显式指定基模板（m64-f1→reg、m64-f4→hal）
                $tplId = if ($tpl.base) { $tpl.base } else { ($tpl.id -replace '-peri(-f[24])?$', '') -replace '-(f[0247]|g0|c0|l0|air001|h7|h5|gd32e23|gd32f4|gd32f1x0|swm181|swm190|swm201|swm211|swm260|swm320|swm341|hc32f460|l5|u5)$', '' }
                if (-not (Test-Path -LiteralPath $tpl.pack)) {
                    Write-Host ('[test] 跳过 ' + $tpl.id + ' 真编译：没有 pack ' + $tpl.pack) -ForegroundColor Yellow
                    continue
                }
                if ($tpl.cube -and -not (Test-Path -LiteralPath $tpl.cube)) {
                    Write-Host ('[test] 跳过 ' + $tpl.id + ' 真编译：没有 Cube 资产 ' + $tpl.cube) -ForegroundColor Yellow
                    continue
                }
                $XcOut = Join-Path $env:TEMP ('mcupack-build-xc-' + $tpl.id)
                if (Test-Path -LiteralPath $XcOut) { Remove-Item -LiteralPath $XcOut -Recurse -Force }
                Write-Host ('[test] 真交叉编译 [' + $tpl.id + ']：夹具生成 → cmake → arm-none-eabi-gcc ...') -ForegroundColor Cyan
                $GenArgs = @($tpl.pack, '--device', $tpl.dev, '--out', $XcOut,
                    '--hse', '8000000', '--led', $(if ($tpl.led) { $tpl.led } else { 'E5' }), '--led-active-low',
                    '--template', $tplId, '--gcc', $GccDir,
                    '--toolchain', (Join-Path $SrcDir 'cmake\arm-none-eabi.cmake'),
                    '--cmsis', (Join-Path $SrcDir 'tools\sdk\cmsis\Include'), '--force')
                if ($tpl.cube) { $GenArgs += @('--cube', $tpl.cube) }
                if ($tpl.peri) { $GenArgs += @('--peripherals', $tpl.peri) }
                if ($tpl.defs) { foreach ($d in $tpl.defs) { $GenArgs += @('--define', $d) } }
                if ($tpl.incs) { foreach ($d in $tpl.incs) { $GenArgs += @('--include-dir', $d) } }
                if ($tpl.warn) { $GenArgs += @('--warn-level', $tpl.warn) }
                if ($tpl.linkf) { foreach ($f in $tpl.linkf) { $GenArgs += @('--link-flag', $f) } }
                if ($tpl.ram) { $GenArgs += @('--ram-size', $tpl.ram) }
                if ($tpl.ram2) { $GenArgs += '--ram2' }
                if ($tpl.partitions) { foreach ($p in $tpl.partitions) { $GenArgs += @('--partition', $p) } }
                if ($tpl.active) { $GenArgs += @('--active-image', $tpl.active) }
                if ($tpl.cpp) { $GenArgs += '--cpp' }   # v2.63 M49：C++ 工程变体
                & $GenExe @GenArgs *> (Join-Path $BuildDir ('xc-gen-' + $tpl.id + '.log'))
                if ($LASTEXITCODE -ne 0) { throw ("真编译前生成失败 [" + $tpl.id + "]（退出码 $LASTEXITCODE，见 build\xc-gen-" + $tpl.id + ".log）") }

                # 生成器必须自己合成这张头：器件头无条件 include 它（M63）；LL/HAL 用 Cube 的
                # system_stm32f1xx.h（include/vendor），不走合成
                if ($tpl.syshdr) {
                    $SysHeader = Join-Path $XcOut ('include\' + $tpl.syshdr)
                    if (-not (Test-Path -LiteralPath $SysHeader)) { throw ("生成工程缺 " + $tpl.syshdr + "：夹具生成的工程编不过") }
                }

                Push-Location $XcOut
                try {
                    & $CMake --preset debug *> (Join-Path $BuildDir ('xc-cfg-' + $tpl.id + '.log'))
                    if ($LASTEXITCODE -ne 0) { throw ("真编译 configure 失败 [" + $tpl.id + "]（见 build\xc-cfg-" + $tpl.id + ".log）") }
                    # 限并行 2：HAL 大文件多文件并发编译在内存紧张的机器上会 cc1.exe OOM
                    #（v2.53 实测 hal-peri-f4 连续两轮 out of memory；编译门要的是确定性）
                    & $CMake --build --preset debug --parallel 2 *> (Join-Path $BuildDir ('xc-build-' + $tpl.id + '.log'))
                    if ($LASTEXITCODE -ne 0) { throw ("真编译失败 [" + $tpl.id + "]（见 build\xc-build-" + $tpl.id + ".log）") }
                } finally { Pop-Location }

                $XcElf = Join-Path $XcOut ('build\debug\' + $tpl.elf)
                if (-not (Test-Path -LiteralPath $XcElf)) { throw ("真编译没有产出 .elf [" + $tpl.id + "]：" + $XcElf + "（后缀由 target 属性给定，见生成器 cmakeListsSource）") }
                # M70-④：多 target 组合额外断言三个 elf + 三个 bin 全产出
                if ($tpl.multiElf) {
                    foreach ($e in @($tpl.multiElf) + @($tpl.multiBin)) {
                        $p = Join-Path $XcOut ('build\debug\' + $e)
                        if (-not (Test-Path -LiteralPath $p)) { throw ("多 target 缺产物 [" + $tpl.id + "]：" + $p) }
                    }
                }
                $XcSize = (Get-Item -LiteralPath $XcElf).Length
                Write-Host ('[test] 真编译 OK [' + $tpl.id + ']  ' + [math]::Round($XcSize / 1KB, 1) + ' KB  ' + $XcElf) -ForegroundColor Green
            }

            # F7-1：release-size 变体真编译门——上面的模板门只跑 --preset debug，
            # 优化等级 bug（-Os 被 CMake 默认 -O3 覆盖）在 debug 下不可见。这里
            # 用 C++ 变体工程跑 release-size，并直接读 build.ninja 的 FLAGS 断言
            # 最终编译命令是 -Os、且没有 -O3，避免只验 preset 文本（老用例只验 JSON）。
            $RsOut = Join-Path $env:TEMP 'mcupack-build-xc-release-size'
            if (Test-Path -LiteralPath $RsOut) { Remove-Item -LiteralPath $RsOut -Recurse -Force }
            $RsGen = @($RealPack, '--device', 'STM32F103ZE', '--out', $RsOut,
                '--hse', '8000000', '--led', 'E5', '--led-active-low',
                '--template', 'reg', '--gcc', $GccDir,
                '--toolchain', (Join-Path $SrcDir 'cmake\arm-none-eabi.cmake'),
                '--cmsis', (Join-Path $SrcDir 'tools\sdk\cmsis\Include'), '--cpp', '--force')
            & $GenExe @RsGen *> (Join-Path $BuildDir 'xc-gen-release-size.log')
            if ($LASTEXITCODE -ne 0) { throw "release-size 工程生成失败（见 build\xc-gen-release-size.log）" }
            $RsPresets = Join-Path $RsOut 'CMakePresets.json'
            if (-not (Test-Path -LiteralPath $RsPresets)) { throw "release-size 工程缺 CMakePresets.json" }
            if (-not ((Get-Content -LiteralPath $RsPresets -Raw) -match '"name"\s*:\s*"release-size"')) {
                throw "release-size 工程无 release-size preset（本机工具链应支持 nano）"
            }
            Push-Location $RsOut
            try {
                & $CMake --preset release-size *> (Join-Path $BuildDir 'xc-cfg-release-size.log')
                if ($LASTEXITCODE -ne 0) { throw "release-size configure 失败（见 build\xc-cfg-release-size.log）" }
                $RsNinja = Join-Path $RsOut 'build\release-size\build.ninja'
                if (-not (Test-Path -LiteralPath $RsNinja)) { throw "release-size 缺 build.ninja" }
                $flagsLines = @(Get-Content -LiteralPath $RsNinja | Where-Object { $_ -match '^\s*FLAGS = ' })
                if ($flagsLines.Count -eq 0) { throw "release-size 的 build.ninja 无 FLAGS 行" }
                $cxxFlags = @($flagsLines | Where-Object { $_ -match 'gnu\+\+' })
                $cFlags   = @($flagsLines | Where-Object { $_ -match 'gnu11' })
                if ($cxxFlags.Count -eq 0 -or $cFlags.Count -eq 0) { throw "release-size build.ninja 缺 C/CXX 编译 FLAGS 行" }
                foreach ($line in ($cxxFlags + $cFlags)) {
                    if ($line -notmatch '\-Os') { throw ("release-size 优化等级不是 -Os：" + $line) }
                    if ($line -match '\-O[0-3]') { throw ("release-size 出现多余 -O 覆盖（F7-1）：" + $line) }
                }
                & $CMake --build --preset release-size --parallel 2 *> (Join-Path $BuildDir 'xc-build-release-size.log')
                if ($LASTEXITCODE -ne 0) { throw "release-size 真编译失败（见 build\xc-build-release-size.log）" }
            } finally { Pop-Location }
            $RsElf = Join-Path $RsOut 'build\release-size\stm32f103ze.elf'
            if (-not (Test-Path -LiteralPath $RsElf)) { throw "release-size 真编译未产出 elf" }
            Write-Host ('[test] 真编译 OK [release-size]  C/CXX FLAGS 均为 -Os 无 -O3  ' + [math]::Round((Get-Item -LiteralPath $RsElf).Length / 1KB, 1) + ' KB') -ForegroundColor Green
        }

        # FreeRTOS 最小工程真编译门（集成地基）：验证 tools\sdk\freertos 受控资产 +
        # GCC ARM_CM3 port + heap_4 + 配置生成路径可真编译链接。资产缺失则跳过。
        # 用 ScriptBlock 读 UTF-8 执行（build.ps1 中文注释多，避免执行策略/编码坑）。
        $FrScript = Join-Path $SrcDir 'tests\data\freertos_min\build.ps1'
        if (-not (Test-Path -LiteralPath $FrScript)) {
            Write-Host '[test] 跳过 FreeRTOS 真编译：缺 freertos_min\build.ps1' -ForegroundColor Yellow
        } else {
            $FrBlock = [ScriptBlock]::Create([IO.File]::ReadAllText($FrScript, [Text.Encoding]::UTF8))
            $FrHere = Split-Path -Parent $FrScript
            Write-Host '[test] FreeRTOS 真编译 [CM3+heap_4]：受控资产 → arm-none-eabi-gcc ...' -ForegroundColor Cyan
            & $FrBlock -ScriptDir $FrHere
            if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "FreeRTOS 真编译失败（退出码 $LASTEXITCODE）" }
        }

        # LVGL 最小工程真编译门（集成地基）：验证 tools\sdk\lvgl v8.3.11 受控资产 +
        # lv_conf_cmsis.h + RTE 桩 + 桩显示驱动全量 192 源可真编译链接。资产缺失则跳过。
        $LvScript = Join-Path $SrcDir 'tests\data\lvgl_min\build.ps1'
        if (-not (Test-Path -LiteralPath $LvScript)) {
            Write-Host '[test] skip LVGL compile: missing lvgl_min\build.ps1' -ForegroundColor Yellow
        } else {
            $LvBlock = [ScriptBlock]::Create([IO.File]::ReadAllText($LvScript, [Text.Encoding]::UTF8))
            $LvHere = Split-Path -Parent $LvScript
            Write-Host '[test] LVGL compile [v8.3.11 full src]: controlled assets -> arm-none-eabi-gcc ...' -ForegroundColor Cyan
            & $LvBlock -ScriptDir $LvHere
            if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "LVGL compile failed (exit $LASTEXITCODE)" }
        }

        # FreeRTOS 集成全链路真编译门（阶段三）：CLI --freertos 生成完整工程 →
        # cmake → arm-none-eabi-gcc，验证受控资产拷贝 + 配置宏 + 向量重映射端到端可用。
        # 三内核 GCC port 全覆盖：CM3(F103ZE)/CM0(SWM181xC)/CM4F(F407VE，hard-float)，
        # 并断言 ELF 真含 port tick 符号与对应 CPU/FPU 编译选项。
        $FgScript = Join-Path $SrcDir 'tests\data\freertos_min\gen_build.ps1'
        if (Test-Path -LiteralPath $FgScript) {
            $FgBlock = [ScriptBlock]::Create([IO.File]::ReadAllText($FgScript, [Text.Encoding]::UTF8))
            $FgHere = Split-Path -Parent $FgScript
            $env:MCUPACK_TOOLS_ROOT = Join-Path $SrcDir 'tools'
            foreach ($frtCore in @('CM3', 'CM0', 'CM4F')) {
                Write-Host "[test] FreeRTOS 集成全链路真编译 [$frtCore CLI 生成→cmake]。" -ForegroundColor Cyan
                & $FgBlock -ScriptDir $FgHere -Core $frtCore
                if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "FreeRTOS $frtCore 全链路真编译失败（退出码 $LASTEXITCODE）" }
            }
            # HAL 模板 + FreeRTOS 冲突组合门：HAL main.c 自带 SysTick_Handler，
            # 与 FreeRTOS port 重映射后的向量同名；修复后 HAL 1ms 时基由弱
            # vApplicationTickHook 桥接 HAL_IncTick，真链接断言零重复定义。
            Write-Host '[test] FreeRTOS 集成全链路真编译 [HAL+CM3 SysTick 桥接门]。' -ForegroundColor Cyan
            & $FgBlock -ScriptDir $FgHere -Core 'CM3' -Template 'hal'
            if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "FreeRTOS HAL+CM3 桥接门失败（退出码 $LASTEXITCODE）" }
            # 可选调度器启动：main 创建示例任务并调 vTaskStartScheduler()，
            # 使内核 API 不再被 --gc-sections 裁空；ELF 断言调度器与任务符号。
            Write-Host '[test] FreeRTOS 集成全链路真编译 [GCC CM3 调度器启动门]。' -ForegroundColor Cyan
            & $FgBlock -ScriptDir $FgHere -Core 'CM3' -StartScheduler
            if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "FreeRTOS GCC CM3 调度器启动门失败（退出码 $LASTEXITCODE）" }
            Write-Host '[test] FreeRTOS 集成全链路真编译 [GCC HAL+CM3 调度器启动门]。' -ForegroundColor Cyan
            & $FgBlock -ScriptDir $FgHere -Core 'CM3' -Template 'hal' -StartScheduler
            if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "FreeRTOS GCC HAL+CM3 调度器启动门失败（退出码 $LASTEXITCODE）" }
            # AC6 方言真 armclang/armlink 门：--profile ac6 + scatter(.sct) + fromelf
            # 符号断言；复用官方 GCC port（CM0/CM3/CM4F 全覆盖，与 GCC/IAR 对称成
            # 三方言 x 三内核 = 9 门矩阵）。本机无 AC6 时按环境跳过（不虚报）。
            $Ac6Root = Env-Or 'MCUPACK_AC6_DIR' 'C:\Keil_v5\ARM\ARMCLANG'
            if (Test-Path -LiteralPath (Join-Path $Ac6Root 'bin\armclang.exe')) {
                foreach ($ac6Core in @('CM0', 'CM3', 'CM4F')) {
                    Write-Host "[test] FreeRTOS 集成全链路真编译 [AC6 $ac6Core armclang/armlink]。" -ForegroundColor Cyan
                    & $FgBlock -ScriptDir $FgHere -Core $ac6Core -Toolchain 'ac6'
                    if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "FreeRTOS AC6 $ac6Core 全链路真编译失败（退出码 $LASTEXITCODE）" }
                }
                # HAL 模板 + FreeRTOS 在 AC6 armlink 全量链接下暴露基础集漏拷
                # hal_flash_ex.c（FLASH_PageErase 定义）的 L6218E 缺陷，纳入自动门兜底。
                Write-Host '[test] FreeRTOS 集成全链路真编译 [AC6 HAL+CM3 SysTick 桥接门]。' -ForegroundColor Cyan
                & $FgBlock -ScriptDir $FgHere -Core 'CM3' -Template 'hal' -Toolchain 'ac6'
                if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "FreeRTOS AC6 HAL+CM3 桥接门失败（退出码 $LASTEXITCODE）" }
                Write-Host '[test] FreeRTOS 集成全链路真编译 [AC6 CM3 调度器启动门]。' -ForegroundColor Cyan
                & $FgBlock -ScriptDir $FgHere -Core 'CM3' -Toolchain 'ac6' -StartScheduler
                if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "FreeRTOS AC6 CM3 调度器启动门失败（退出码 $LASTEXITCODE）" }
            } else {
                Write-Host '[test] 跳过 FreeRTOS AC6 真编译：本机无 armclang.exe' -ForegroundColor Yellow
            }
            # IAR 方言真 iccarm/iasmarm/ilinkarm 门：官方 portable/IAR/ARM_CMx
            # （port.c + portasm.s）+ #pragma weak 钩子 + .icf + portasm.o 断言；
            # 三内核 CM0(SWM181xC)/CM3(F103ZE)/CM4F(F407VE) 全覆盖。
            $IarRootForFr = Env-Or 'MCUPACK_IAR_DIR' 'C:\Program Files (x86)\IAR Systems\Embedded Workbench 8.2\arm'
            if (Test-Path -LiteralPath (Join-Path $IarRootForFr 'bin\iccarm.exe')) {
                foreach ($iarCore in @('CM0', 'CM3', 'CM4F')) {
                    Write-Host "[test] FreeRTOS 集成全链路真编译 [IAR $iarCore iccarm/iasmarm/ilinkarm]。" -ForegroundColor Cyan
                    & $FgBlock -ScriptDir $FgHere -Core $iarCore -Toolchain 'iar'
                    if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "FreeRTOS IAR $iarCore 全链路真编译失败（退出码 $LASTEXITCODE）" }
                }
                Write-Host '[test] FreeRTOS 集成全链路真编译 [IAR HAL+CM3 SysTick 桥接门]。' -ForegroundColor Cyan
                & $FgBlock -ScriptDir $FgHere -Core 'CM3' -Template 'hal' -Toolchain 'iar'
                if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "FreeRTOS IAR HAL+CM3 桥接门失败（退出码 $LASTEXITCODE）" }
                Write-Host '[test] FreeRTOS 集成全链路真编译 [IAR CM3 调度器启动门]。' -ForegroundColor Cyan
                & $FgBlock -ScriptDir $FgHere -Core 'CM3' -Toolchain 'iar' -StartScheduler
                if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "FreeRTOS IAR CM3 调度器启动门失败（退出码 $LASTEXITCODE）" }
            } else {
                Write-Host '[test] 跳过 FreeRTOS IAR 真编译：本机无 iccarm.exe' -ForegroundColor Yellow
            }
        }

        # IAR EWARM (iccarm/ilinkarm) 方言基础真编译门：42 组模板门此前全是 GCC，
        # 本门验证 --profile iar 的 .icf / #pragma startup / cmsis_iccarm.h / DLIB
        # 端到端真编译链接；本机无 iccarm 时跳过不虚报。
        $IarScript = Join-Path $SrcDir 'tests\data\iar_min\gen_build.ps1'
        if (Test-Path -LiteralPath $IarScript) {
            $IarBlock = [ScriptBlock]::Create([IO.File]::ReadAllText($IarScript, [Text.Encoding]::UTF8))
            $IarHere = Split-Path -Parent $IarScript
            $IarRoot = Env-Or 'MCUPACK_IAR_DIR' 'C:\Program Files (x86)\IAR Systems\Embedded Workbench 8.2\arm'
            if (Test-Path -LiteralPath (Join-Path $IarRoot 'bin\iccarm.exe')) {
                $env:MCUPACK_IAR_DIR = $IarRoot
                foreach ($iarTpl in @('reg', 'll', 'hal')) {
                    Write-Host "[test] IAR 方言真交叉编译 [$iarTpl iccarm/ilinkarm + .icf]。" -ForegroundColor Cyan
                    & $IarBlock -ScriptDir $IarHere -Template $iarTpl
                    if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "IAR $iarTpl 真交叉编译失败（退出码 $LASTEXITCODE）" }
                }
            } else {
                Write-Host '[test] 跳过 IAR 方言真交叉编译：本机无 iccarm.exe' -ForegroundColor Yellow
            }
        }

        # AC6 (armclang/armlink) 方言基础真编译门：与 IAR 基础三门对称，
        # 覆盖 REG/LL/HAL 三模板 + --profile ac6 不传 --gcc 的开箱即用 preset
        # 注入（MCU_AC6_DIR）+ .sct scatter + fromelf 符号断言。
        $Ac6Script = Join-Path $SrcDir 'tests\data\ac6_min\gen_build.ps1'
        if (Test-Path -LiteralPath $Ac6Script) {
            $Ac6Block = [ScriptBlock]::Create([IO.File]::ReadAllText($Ac6Script, [Text.Encoding]::UTF8))
            $Ac6Here = Split-Path -Parent $Ac6Script
            $Ac6BaseRoot = Env-Or 'MCUPACK_AC6_DIR' 'C:\Keil_v5\ARM\ARMCLANG'
            if (Test-Path -LiteralPath (Join-Path $Ac6BaseRoot 'bin\armclang.exe')) {
                foreach ($ac6Tpl in @('reg', 'll', 'hal')) {
                    Write-Host "[test] AC6 方言真交叉编译 [$ac6Tpl armclang/armlink + .sct]。" -ForegroundColor Cyan
                    & $Ac6Block -ScriptDir $Ac6Here -Template $ac6Tpl
                    if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "AC6 $ac6Tpl 真交叉编译失败（退出码 $LASTEXITCODE）" }
                }
            } else {
                Write-Host '[test] 跳过 AC6 方言真交叉编译：本机无 armclang.exe' -ForegroundColor Yellow
            }
        }

        # 分区多 target 跨方言真编译门（GCC 模板门之外）：
        # AC6 .sct + IAR .icf 覆盖 Boot+App+Param / OTA 双 App / 双 BOOT 三布局，
        # 并钉死 IAR --require_prototypes 对 partition_flash_f1.c 的原型要求。
        # A27：家族维度补 GCC F4 / GCC GD32F4 分区双目标（GD 宏式 RCU 的
        # boot_deinit 分支此前直接编不过），AC6/IAR 家族由探测覆盖。
        # A28：再补 GCC F7 / H7 / HC32F460 三门——F7 落 RCC->AHBENR 兜底、
        # H7 生成 APB1ENR/CSSON（应为 APB1LENR/CSSHSEON/PLL1-3）、
        # HC32F460 生成 RCC->*（应为 MSTP/CMU 自有体系）此前全部编不过；
        # HC32 用 0 基布局（DFP 的 IROM1 在 0x00000000）与 A 口 LED。
        # A29：家族 x 方言矩阵补角——AC6/IAR × F7/H7/HC32F460 六门（探测全绿、
        # 零新缺陷，佐证 A27 修复生成方言中立 C 源、方言差异只在链接层）。
        $MtScript = Join-Path $SrcDir 'tests\data\multi_target_dialects\gen_build.ps1'
        if (Test-Path -LiteralPath $MtScript) {
            $MtBlock = [ScriptBlock]::Create([IO.File]::ReadAllText($MtScript, [Text.Encoding]::UTF8))
            $MtHere = Split-Path -Parent $MtScript
            $RealPackF4Mt = Join-Path $SrcDir 'tools\Keil.STM32F4xx_DFP.2.17.1.pack'
            $RealPackGd32f4Mt = Join-Path $SrcDir 'tools\GigaDevice.GD32F4xx_DFP.3.5.0.pack'
            $RealPackF7Mt = Join-Path $SrcDir 'tools\Keil.STM32F7xx_DFP.2.13.0.pack'
            $RealPackH7Mt = Join-Path $SrcDir 'tools\Keil.STM32H7xx_DFP.2.4.0.pack'
            $RealPackHc32Mt = Join-Path $SrcDir 'tools\HDSC.HC32F460.1.0.7.pack'
            $RealPackGd32f10xMt = Join-Path $SrcDir 'tools\GigaDevice.GD32F10x_DFP.2.0.3.pack'
            $RealPackG0Mt = Join-Path $SrcDir 'tools\Keil.STM32G0xx_DFP.1.4.0.pack'
            $RealPackC0Mt = Join-Path $SrcDir 'tools\Keil.STM32C0xx_DFP.1.0.0.pack'
            $RealPackL5Mt = Join-Path $SrcDir 'tools\Keil.STM32L5xx_DFP.1.4.0.pack'
            $RealPackU5Mt = Join-Path $SrcDir 'tools\Keil.STM32U5xx_DFP.2.2.1.pack'
            $RealPackH5Mt = Join-Path $SrcDir 'tools\Keil.STM32H5xx_DFP.1.3.0.pack'
            $RealPackF0Mt = Join-Path $SrcDir 'tools\Keil.STM32F0xx_DFP.2.1.1.pack'
            $RealPackF2Mt = Join-Path $SrcDir 'tools\Keil.STM32F2xx_DFP.2.9.0.pack'
            $RealPackL0Mt = Join-Path $SrcDir 'tools\Keil.STM32L0xx_DFP.2.3.0.pack'
            $RealPackE23Mt = Join-Path $SrcDir 'tools\GigaDevice.GD32E23x_DFP.2.6.0.pack'
            $RealPackGd32f1x0Mt = Join-Path $SrcDir 'tools\GigaDevice.GD32F1x0_DFP.3.7.0.pack'
            $RealPackAir001Mt = Join-Path $SrcDir 'tools\Keil.AIR001_DFP.1.1.0.pack'
            $RealPackApm32e1Mt = Join-Path $SrcDir 'tools\Geehy.APM32E1xx_DFP.1.0.4.pack'
            $RealPackSwm32Mt = Join-Path $SrcDir 'tools\Synwit.SWM32_DFP.2.0.0.pack'
            # A36：第二批国产/克隆家族（10 家族 × GCC/AC6/IAR = 30 门）
            $RealPackAt32Mt = Join-Path $SrcDir 'tools\ArteryTek.AT32F403_DFP.2.1.6.pack'
            $RealPackApm32f1Mt = Join-Path $SrcDir 'tools\Geehy.APM32F1xx_DFP.1.2.0.pack'
            $RealPackGd32f30xMt = Join-Path $SrcDir 'tools\GigaDevice.GD32F30x_DFP.2.2.1.pack'
            $RealPackHk32Mt = Join-Path $SrcDir 'tools\HKMicroChip.HK32F103xxxxA_DFP.1.0.1.pack'
            $RealPackAir32Mt = Join-Path $SrcDir 'tools\Keil.AIR32F103_DFP.1.1.6.pack'
            $RealPackCh32f1Mt = Join-Path $SrcDir 'tools\Keil.WCH32F1xx_DFP.1.0.2.pack'
            $RealPackCh32f2Mt = Join-Path $SrcDir 'tools\Keil.WCH32F2xx_DFP.1.0.3.pack'
            $RealPackMm32Mt = Join-Path $SrcDir 'tools\MindMotion.MM32F103x8xB_DFP.1.4.8.pack'
            $RealPackN32Mt = Join-Path $SrcDir 'tools\NSING.N32G430_DFP.1.1.1.pack'
            $RealPackCw32Mt = Join-Path $SrcDir 'tools\WHXY.CW32F030_DFP.1.0.5.pack'
            $RealPackPy32Mt = Join-Path $SrcDir 'tools\Puya.PY32F0xx_DFP.1.2.8.pack'
            $MtCases = @(
                @{ tc = 'ac6'; layout = 'bootapp' },
                @{ tc = 'iar'; layout = 'bootapp' },
                @{ tc = 'iar'; layout = 'ota' },
                @{ tc = 'iar'; layout = 'dualboot' },
                @{ tc = 'gcc'; layout = 'bootapp'; dev = 'STM32F407VE'; pack = $RealPackF4Mt; elfs = 'boot,stm32f407ve' },
                @{ tc = 'gcc'; layout = 'bootapp'; dev = 'GD32F407ZG'; pack = $RealPackGd32f4Mt; elfs = 'boot,gd32f407zg' },
                @{ tc = 'gcc'; layout = 'bootapp'; dev = 'STM32F746ZG'; pack = $RealPackF7Mt; elfs = 'boot,stm32f746zg' },
                @{ tc = 'gcc'; layout = 'bootapp'; dev = 'STM32H743ZGTx'; pack = $RealPackH7Mt; elfs = 'boot,stm32h743zgtx' },
                @{ tc = 'gcc'; layout = 'bootapp0'; dev = 'HC32F460JETA'; pack = $RealPackHc32Mt; elfs = 'boot,hc32f460jeta'; led = 'A5' },
                # A29：家族 x 方言矩阵补角——AC6/IAR 走同一方言中立 C 源 + per-target
                # .sct/.icf，探测六组合全绿后纳门（无新生成缺陷，佐证 A27 修复层位）。
                @{ tc = 'ac6'; layout = 'bootapp'; dev = 'STM32F746ZG'; pack = $RealPackF7Mt; elfs = 'boot,stm32f746zg' },
                @{ tc = 'ac6'; layout = 'bootapp'; dev = 'STM32H743ZGTx'; pack = $RealPackH7Mt; elfs = 'boot,stm32h743zgtx' },
                @{ tc = 'ac6'; layout = 'bootapp0'; dev = 'HC32F460JETA'; pack = $RealPackHc32Mt; elfs = 'boot,hc32f460jeta'; led = 'A5' },
                @{ tc = 'iar'; layout = 'bootapp'; dev = 'STM32F746ZG'; pack = $RealPackF7Mt; elfs = 'boot,stm32f746zg' },
                @{ tc = 'iar'; layout = 'bootapp'; dev = 'STM32H743ZGTx'; pack = $RealPackH7Mt; elfs = 'boot,stm32h743zgtx' },
                @{ tc = 'iar'; layout = 'bootapp0'; dev = 'HC32F460JETA'; pack = $RealPackHc32Mt; elfs = 'boot,hc32f460jeta'; led = 'A5' },
                # A30：矩阵最后两块补角——F7/H7 的 OTA 双 App / 双 BOOT（5 目标）
                # 布局 x GCC/AC6/IAR 十二门 + GD32F10x 的 AC6/IAR 两门，
                # 14 组合正式口径探测全绿、零新缺陷（A27/A28/A29 修复层位正确）。
                @{ tc = 'gcc'; layout = 'ota';      dev = 'STM32F746ZG';   pack = $RealPackF7Mt; elfs = 'boot,stm32f746zg,app_b' },
                @{ tc = 'gcc'; layout = 'dualboot'; dev = 'STM32F746ZG';   pack = $RealPackF7Mt; elfs = 'boot_a,boot_b,stm32f746zg,app_b' },
                @{ tc = 'gcc'; layout = 'ota';      dev = 'STM32H743ZGTx'; pack = $RealPackH7Mt; elfs = 'boot,stm32h743zgtx,app_b' },
                @{ tc = 'gcc'; layout = 'dualboot'; dev = 'STM32H743ZGTx'; pack = $RealPackH7Mt; elfs = 'boot_a,boot_b,stm32h743zgtx,app_b' },
                @{ tc = 'ac6'; layout = 'ota';      dev = 'STM32F746ZG';   pack = $RealPackF7Mt; elfs = 'boot,stm32f746zg,app_b' },
                @{ tc = 'ac6'; layout = 'dualboot'; dev = 'STM32F746ZG';   pack = $RealPackF7Mt; elfs = 'boot_a,boot_b,stm32f746zg,app_b' },
                @{ tc = 'ac6'; layout = 'ota';      dev = 'STM32H743ZGTx'; pack = $RealPackH7Mt; elfs = 'boot,stm32h743zgtx,app_b' },
                @{ tc = 'ac6'; layout = 'dualboot'; dev = 'STM32H743ZGTx'; pack = $RealPackH7Mt; elfs = 'boot_a,boot_b,stm32h743zgtx,app_b' },
                @{ tc = 'iar'; layout = 'ota';      dev = 'STM32F746ZG';   pack = $RealPackF7Mt; elfs = 'boot,stm32f746zg,app_b' },
                @{ tc = 'iar'; layout = 'dualboot'; dev = 'STM32F746ZG';   pack = $RealPackF7Mt; elfs = 'boot_a,boot_b,stm32f746zg,app_b' },
                @{ tc = 'iar'; layout = 'ota';      dev = 'STM32H743ZGTx'; pack = $RealPackH7Mt; elfs = 'boot,stm32h743zgtx,app_b' },
                @{ tc = 'iar'; layout = 'dualboot'; dev = 'STM32H743ZGTx'; pack = $RealPackH7Mt; elfs = 'boot_a,boot_b,stm32h743zgtx,app_b' },
                @{ tc = 'ac6'; layout = 'bootapp';  dev = 'GD32F103ZG';    pack = $RealPackGd32f10xMt; elfs = 'boot,gd32f103zg' },
                @{ tc = 'iar'; layout = 'bootapp';  dev = 'GD32F103ZG';    pack = $RealPackGd32f10xMt; elfs = 'boot,gd32f103zg' },
                # A31：M0+(G0/C0) 与 M33(L5/U5/H5) 架构家族五门——前两家族抓到
                # boot_deinit 兜底寄存器与 __set_FAULTMASK 两处缺陷并修复。
                @{ tc = 'gcc'; layout = 'bootapp128'; dev = 'STM32G071RBTx'; pack = $RealPackG0Mt; elfs = 'boot,stm32g071rbtx'; led = 'A5' },
                @{ tc = 'gcc'; layout = 'bootapp32';  dev = 'STM32C031C6Tx'; pack = $RealPackC0Mt; elfs = 'boot,stm32c031c6tx'; led = 'A5' },
                @{ tc = 'gcc'; layout = 'bootapp';    dev = 'STM32L552ZETxQ'; pack = $RealPackL5Mt; elfs = 'boot,stm32l552zetxq' },
                @{ tc = 'gcc'; layout = 'bootapp';    dev = 'STM32U575ZITxQ'; pack = $RealPackU5Mt; elfs = 'boot,stm32u575zitxq' },
                @{ tc = 'gcc'; layout = 'bootapp';    dev = 'STM32H563ZITxQ'; pack = $RealPackH5Mt; elfs = 'boot,stm32h563zitxq' },
                # A32：M0+/M33 五家族 AC6/IAR 方言矩阵十门——探测全绿，佐证
                # boot_deinit 参数化 C 源方言中立、差异只在 .sct/.icf 链接层。
                @{ tc = 'ac6'; layout = 'bootapp128'; dev = 'STM32G071RBTx'; pack = $RealPackG0Mt; elfs = 'boot,stm32g071rbtx'; led = 'A5' },
                @{ tc = 'iar'; layout = 'bootapp128'; dev = 'STM32G071RBTx'; pack = $RealPackG0Mt; elfs = 'boot,stm32g071rbtx'; led = 'A5' },
                @{ tc = 'ac6'; layout = 'bootapp32';  dev = 'STM32C031C6Tx'; pack = $RealPackC0Mt; elfs = 'boot,stm32c031c6tx'; led = 'A5' },
                @{ tc = 'iar'; layout = 'bootapp32';  dev = 'STM32C031C6Tx'; pack = $RealPackC0Mt; elfs = 'boot,stm32c031c6tx'; led = 'A5' },
                @{ tc = 'ac6'; layout = 'bootapp';    dev = 'STM32L552ZETxQ'; pack = $RealPackL5Mt; elfs = 'boot,stm32l552zetxq' },
                @{ tc = 'iar'; layout = 'bootapp';    dev = 'STM32L552ZETxQ'; pack = $RealPackL5Mt; elfs = 'boot,stm32l552zetxq' },
                @{ tc = 'ac6'; layout = 'bootapp';    dev = 'STM32U575ZITxQ'; pack = $RealPackU5Mt; elfs = 'boot,stm32u575zitxq' },
                @{ tc = 'iar'; layout = 'bootapp';    dev = 'STM32U575ZITxQ'; pack = $RealPackU5Mt; elfs = 'boot,stm32u575zitxq' },
                @{ tc = 'ac6'; layout = 'bootapp';    dev = 'STM32H563ZITxQ'; pack = $RealPackH5Mt; elfs = 'boot,stm32h563zitxq' },
                @{ tc = 'iar'; layout = 'bootapp';    dev = 'STM32H563ZITxQ'; pack = $RealPackH5Mt; elfs = 'boot,stm32h563zitxq' },
                # A32：Cortex-M0(F0)/M3(F2)/M0+(L0)/M23(GD32E23) 四家族——
                # 前三者暴露 __VTOR_PRESENT 门槛、F2 家族归位与 F1 FLASH->AR
                # 误生成、GD32E23 RCU_CTL0 宏式时钟树三处缺陷并修复。
                @{ tc = 'gcc'; layout = 'bootapp32';  dev = 'STM32F030R8Tx';  pack = $RealPackF0Mt;  elfs = 'boot,stm32f030r8tx';  led = 'A5' },
                @{ tc = 'gcc'; layout = 'bootapp';    dev = 'STM32F207ZG';    pack = $RealPackF2Mt;  elfs = 'boot,stm32f207zg' },
                @{ tc = 'gcc'; layout = 'bootapp128'; dev = 'STM32L072CZTx';  pack = $RealPackL0Mt;  elfs = 'boot,stm32l072cztx';  led = 'A5' },
                @{ tc = 'gcc'; layout = 'bootapp32';  dev = 'GD32E230C8T6';   pack = $RealPackE23Mt; elfs = 'boot,gd32e230c8';     led = 'C13' },
                # A33：新四家族 AC6/IAR 方言矩阵八门 + M33 三家族 OTA/双 BOOT
                # 布局 GCC 六门，共 14 组正式口径探测全绿零新缺陷。
                @{ tc = 'ac6'; layout = 'bootapp32';  dev = 'STM32F030R8Tx';  pack = $RealPackF0Mt;  elfs = 'boot,stm32f030r8tx';  led = 'A5' },
                @{ tc = 'iar'; layout = 'bootapp32';  dev = 'STM32F030R8Tx';  pack = $RealPackF0Mt;  elfs = 'boot,stm32f030r8tx';  led = 'A5' },
                @{ tc = 'ac6'; layout = 'bootapp';    dev = 'STM32F207ZG';    pack = $RealPackF2Mt;  elfs = 'boot,stm32f207zg' },
                @{ tc = 'iar'; layout = 'bootapp';    dev = 'STM32F207ZG';    pack = $RealPackF2Mt;  elfs = 'boot,stm32f207zg' },
                @{ tc = 'ac6'; layout = 'bootapp128'; dev = 'STM32L072CZTx';  pack = $RealPackL0Mt;  elfs = 'boot,stm32l072cztx';  led = 'A5' },
                @{ tc = 'iar'; layout = 'bootapp128'; dev = 'STM32L072CZTx';  pack = $RealPackL0Mt;  elfs = 'boot,stm32l072cztx';  led = 'A5' },
                @{ tc = 'ac6'; layout = 'bootapp32';  dev = 'GD32E230C8T6';   pack = $RealPackE23Mt; elfs = 'boot,gd32e230c8';     led = 'C13' },
                @{ tc = 'iar'; layout = 'bootapp32';  dev = 'GD32E230C8T6';   pack = $RealPackE23Mt; elfs = 'boot,gd32e230c8';     led = 'C13' },
                @{ tc = 'gcc'; layout = 'ota';      dev = 'STM32L552ZETxQ'; pack = $RealPackL5Mt; elfs = 'boot,stm32l552zetxq,app_b' },
                @{ tc = 'gcc'; layout = 'dualboot'; dev = 'STM32L552ZETxQ'; pack = $RealPackL5Mt; elfs = 'boot_a,boot_b,stm32l552zetxq,app_b' },
                @{ tc = 'gcc'; layout = 'ota';      dev = 'STM32U575ZITxQ'; pack = $RealPackU5Mt; elfs = 'boot,stm32u575zitxq,app_b' },
                @{ tc = 'gcc'; layout = 'dualboot'; dev = 'STM32U575ZITxQ'; pack = $RealPackU5Mt; elfs = 'boot_a,boot_b,stm32u575zitxq,app_b' },
                @{ tc = 'gcc'; layout = 'ota';      dev = 'STM32H563ZITxQ'; pack = $RealPackH5Mt; elfs = 'boot,stm32h563zitxq,app_b' },
                @{ tc = 'gcc'; layout = 'dualboot'; dev = 'STM32H563ZITxQ'; pack = $RealPackH5Mt; elfs = 'boot_a,boot_b,stm32h563zitxq,app_b' },
                # A33：M33 三家族 OTA/双 BOOT x AC6/IAR 十二门，探测全绿。
                @{ tc = 'ac6'; layout = 'ota';      dev = 'STM32L552ZETxQ'; pack = $RealPackL5Mt; elfs = 'boot,stm32l552zetxq,app_b' },
                @{ tc = 'iar'; layout = 'ota';      dev = 'STM32L552ZETxQ'; pack = $RealPackL5Mt; elfs = 'boot,stm32l552zetxq,app_b' },
                @{ tc = 'ac6'; layout = 'dualboot'; dev = 'STM32L552ZETxQ'; pack = $RealPackL5Mt; elfs = 'boot_a,boot_b,stm32l552zetxq,app_b' },
                @{ tc = 'iar'; layout = 'dualboot'; dev = 'STM32L552ZETxQ'; pack = $RealPackL5Mt; elfs = 'boot_a,boot_b,stm32l552zetxq,app_b' },
                @{ tc = 'ac6'; layout = 'ota';      dev = 'STM32U575ZITxQ'; pack = $RealPackU5Mt; elfs = 'boot,stm32u575zitxq,app_b' },
                @{ tc = 'iar'; layout = 'ota';      dev = 'STM32U575ZITxQ'; pack = $RealPackU5Mt; elfs = 'boot,stm32u575zitxq,app_b' },
                @{ tc = 'ac6'; layout = 'dualboot'; dev = 'STM32U575ZITxQ'; pack = $RealPackU5Mt; elfs = 'boot_a,boot_b,stm32u575zitxq,app_b' },
                @{ tc = 'iar'; layout = 'dualboot'; dev = 'STM32U575ZITxQ'; pack = $RealPackU5Mt; elfs = 'boot_a,boot_b,stm32u575zitxq,app_b' },
                @{ tc = 'ac6'; layout = 'ota';      dev = 'STM32H563ZITxQ'; pack = $RealPackH5Mt; elfs = 'boot,stm32h563zitxq,app_b' },
                @{ tc = 'iar'; layout = 'ota';      dev = 'STM32H563ZITxQ'; pack = $RealPackH5Mt; elfs = 'boot,stm32h563zitxq,app_b' },
                @{ tc = 'ac6'; layout = 'dualboot'; dev = 'STM32H563ZITxQ'; pack = $RealPackH5Mt; elfs = 'boot_a,boot_b,stm32h563zitxq,app_b' },
                @{ tc = 'iar'; layout = 'dualboot'; dev = 'STM32H563ZITxQ'; pack = $RealPackH5Mt; elfs = 'boot_a,boot_b,stm32h563zitxq,app_b' },
                # A33：小容量器件 OTA/双 BOOT 缩放布局十门（ota128/ota32/
                # dualboot32）。C0 dualboot32 的 AC6 因 8 KB App 分区装不下
                # 标准 libc（L6406E）属物理容量边界，不纳门。
                @{ tc = 'gcc'; layout = 'ota128';     dev = 'STM32G071RBTx'; pack = $RealPackG0Mt; elfs = 'boot,stm32g071rbtx,app_b'; led = 'A5' },
                @{ tc = 'ac6'; layout = 'ota128';     dev = 'STM32G071RBTx'; pack = $RealPackG0Mt; elfs = 'boot,stm32g071rbtx,app_b'; led = 'A5' },
                @{ tc = 'iar'; layout = 'ota128';     dev = 'STM32G071RBTx'; pack = $RealPackG0Mt; elfs = 'boot,stm32g071rbtx,app_b'; led = 'A5' },
                @{ tc = 'gcc'; layout = 'ota32';      dev = 'STM32C031C6Tx'; pack = $RealPackC0Mt; elfs = 'boot,stm32c031c6tx,app_b'; led = 'A5' },
                @{ tc = 'ac6'; layout = 'ota32';      dev = 'STM32C031C6Tx'; pack = $RealPackC0Mt; elfs = 'boot,stm32c031c6tx,app_b'; led = 'A5' },
                @{ tc = 'iar'; layout = 'ota32';      dev = 'STM32C031C6Tx'; pack = $RealPackC0Mt; elfs = 'boot,stm32c031c6tx,app_b'; led = 'A5' },
                @{ tc = 'gcc'; layout = 'dualboot32'; dev = 'STM32C031C6Tx'; pack = $RealPackC0Mt; elfs = 'boot_a,boot_b,stm32c031c6tx,app_b'; led = 'A5' },
                @{ tc = 'iar'; layout = 'dualboot32'; dev = 'STM32C031C6Tx'; pack = $RealPackC0Mt; elfs = 'boot_a,boot_b,stm32c031c6tx,app_b'; led = 'A5' },
                @{ tc = 'gcc'; layout = 'ota32';      dev = 'STM32F030R8Tx'; pack = $RealPackF0Mt; elfs = 'boot,stm32f030r8tx,app_b';  led = 'A5' },
                @{ tc = 'gcc'; layout = 'ota128';     dev = 'STM32L072CZTx'; pack = $RealPackL0Mt; elfs = 'boot,stm32l072cztx,app_b';  led = 'A5' },
                # A34：国产/克隆家族（GD32F1x0 / Air001 / APM32E1 / SWM32 全系）
                # 分区多目标 22 门——首探暴露 RCC-> 兜底、RCM/SYS 自有体系、
                # IAR 原型插在 #include 之前与 SWM CLKEN 分组四处真实缺陷并修复。
                # SWM32 的 IROM1 在 0x00000000，用 bootapp0* 零基布局。
                @{ tc = 'gcc'; layout = 'bootapp32';   dev = 'GD32F130C8';  pack = $RealPackGd32f1x0Mt; elfs = 'boot,gd32f130c8';  led = 'A5' },
                @{ tc = 'ac6'; layout = 'bootapp32';   dev = 'GD32F130C8';  pack = $RealPackGd32f1x0Mt; elfs = 'boot,gd32f130c8';  led = 'A5' },
                @{ tc = 'iar'; layout = 'bootapp32';   dev = 'GD32F130C8';  pack = $RealPackGd32f1x0Mt; elfs = 'boot,gd32f130c8';  led = 'A5' },
                @{ tc = 'gcc'; layout = 'bootapp32';   dev = 'AIR001Dev';   pack = $RealPackAir001Mt;   elfs = 'boot,air001dev';   led = 'B0' },
                @{ tc = 'ac6'; layout = 'bootapp32';   dev = 'AIR001Dev';   pack = $RealPackAir001Mt;   elfs = 'boot,air001dev';   led = 'B0' },
                @{ tc = 'iar'; layout = 'bootapp32';   dev = 'AIR001Dev';   pack = $RealPackAir001Mt;   elfs = 'boot,air001dev';   led = 'B0' },
                @{ tc = 'gcc'; layout = 'bootapp';     dev = 'APM32E103VE'; pack = $RealPackApm32e1Mt;  elfs = 'boot,apm32e103ve'; led = 'E5' },
                @{ tc = 'ac6'; layout = 'bootapp';     dev = 'APM32E103VE'; pack = $RealPackApm32e1Mt;  elfs = 'boot,apm32e103ve'; led = 'E5' },
                @{ tc = 'iar'; layout = 'bootapp';     dev = 'APM32E103VE'; pack = $RealPackApm32e1Mt;  elfs = 'boot,apm32e103ve'; led = 'E5' },
                @{ tc = 'gcc'; layout = 'bootapp0_128'; dev = 'SWM181xC';   pack = $RealPackSwm32Mt;    elfs = 'boot,swm181xc';    led = 'A5' },
                @{ tc = 'ac6'; layout = 'bootapp0_128'; dev = 'SWM181xC';   pack = $RealPackSwm32Mt;    elfs = 'boot,swm181xc';    led = 'A5' },
                @{ tc = 'iar'; layout = 'bootapp0_128'; dev = 'SWM181xC';   pack = $RealPackSwm32Mt;    elfs = 'boot,swm181xc';    led = 'A5' },
                @{ tc = 'gcc'; layout = 'bootapp0_32';  dev = 'SWM190xB';   pack = $RealPackSwm32Mt;    elfs = 'boot,swm190xb';    led = 'A5' },
                @{ tc = 'gcc'; layout = 'bootapp0_32';  dev = 'SWM201x6';   pack = $RealPackSwm32Mt;    elfs = 'boot,swm201x6';    led = 'A5' },
                @{ tc = 'ac6'; layout = 'bootapp0_32';  dev = 'SWM201x6';   pack = $RealPackSwm32Mt;    elfs = 'boot,swm201x6';    led = 'A5' },
                @{ tc = 'iar'; layout = 'bootapp0_32';  dev = 'SWM201x6';   pack = $RealPackSwm32Mt;    elfs = 'boot,swm201x6';    led = 'A5' },
                @{ tc = 'gcc'; layout = 'bootapp0_32';  dev = 'SWM211x8';   pack = $RealPackSwm32Mt;    elfs = 'boot,swm211x8';    led = 'A5' },
                @{ tc = 'gcc'; layout = 'bootapp0_128'; dev = 'SWM260xB';   pack = $RealPackSwm32Mt;    elfs = 'boot,swm260xb';    led = 'A5' },
                @{ tc = 'gcc'; layout = 'bootapp0_128'; dev = 'SWM320xC';   pack = $RealPackSwm32Mt;    elfs = 'boot,swm320xc';    led = 'A0' },
                @{ tc = 'gcc'; layout = 'bootapp0';     dev = 'SWM341xE';   pack = $RealPackSwm32Mt;    elfs = 'boot,swm341xe';    led = 'A0' },
                @{ tc = 'ac6'; layout = 'bootapp0';     dev = 'SWM341xE';   pack = $RealPackSwm32Mt;    elfs = 'boot,swm341xe';    led = 'A0' },
                @{ tc = 'iar'; layout = 'bootapp0';     dev = 'SWM341xE';   pack = $RealPackSwm32Mt;    elfs = 'boot,swm341xe';    led = 'A0' },
                # A35：国产/克隆家族 OTA/双 BOOT 布局 26 门（ota64/ota0/ota0_32/
                # ota0_64/ota0_128/dualboot0/dualboot0_32），探测全绿零新缺陷；
                # A35 另在校验器层封禁与 ld 全局符号冲突的分区名。
                @{ tc = 'gcc'; layout = 'ota64';        dev = 'GD32F130C8';  pack = $RealPackGd32f1x0Mt; elfs = 'boot,gd32f130c8,app_b';   led = 'A5' },
                @{ tc = 'ac6'; layout = 'ota64';        dev = 'GD32F130C8';  pack = $RealPackGd32f1x0Mt; elfs = 'boot,gd32f130c8,app_b';   led = 'A5' },
                @{ tc = 'iar'; layout = 'ota64';        dev = 'GD32F130C8';  pack = $RealPackGd32f1x0Mt; elfs = 'boot,gd32f130c8,app_b';   led = 'A5' },
                @{ tc = 'gcc'; layout = 'ota32';        dev = 'AIR001Dev';   pack = $RealPackAir001Mt;   elfs = 'boot,air001dev,app_b';    led = 'B0' },
                @{ tc = 'ac6'; layout = 'ota32';        dev = 'AIR001Dev';   pack = $RealPackAir001Mt;   elfs = 'boot,air001dev,app_b';    led = 'B0' },
                @{ tc = 'iar'; layout = 'ota32';        dev = 'AIR001Dev';   pack = $RealPackAir001Mt;   elfs = 'boot,air001dev,app_b';    led = 'B0' },
                @{ tc = 'gcc'; layout = 'ota';          dev = 'APM32E103VE'; pack = $RealPackApm32e1Mt;  elfs = 'boot,apm32e103ve,app_b';  led = 'E5' },
                @{ tc = 'ac6'; layout = 'ota';          dev = 'APM32E103VE'; pack = $RealPackApm32e1Mt;  elfs = 'boot,apm32e103ve,app_b';  led = 'E5' },
                @{ tc = 'iar'; layout = 'ota';          dev = 'APM32E103VE'; pack = $RealPackApm32e1Mt;  elfs = 'boot,apm32e103ve,app_b';  led = 'E5' },
                @{ tc = 'gcc'; layout = 'dualboot';     dev = 'APM32E103VE'; pack = $RealPackApm32e1Mt;  elfs = 'boot_a,boot_b,apm32e103ve,app_b'; led = 'E5' },
                @{ tc = 'ac6'; layout = 'dualboot';     dev = 'APM32E103VE'; pack = $RealPackApm32e1Mt;  elfs = 'boot_a,boot_b,apm32e103ve,app_b'; led = 'E5' },
                @{ tc = 'iar'; layout = 'dualboot';     dev = 'APM32E103VE'; pack = $RealPackApm32e1Mt;  elfs = 'boot_a,boot_b,apm32e103ve,app_b'; led = 'E5' },
                @{ tc = 'gcc'; layout = 'ota0_32';      dev = 'SWM201x6';    pack = $RealPackSwm32Mt;    elfs = 'boot,swm201x6,app_b';     led = 'A5' },
                @{ tc = 'ac6'; layout = 'ota0_32';      dev = 'SWM201x6';    pack = $RealPackSwm32Mt;    elfs = 'boot,swm201x6,app_b';     led = 'A5' },
                @{ tc = 'iar'; layout = 'ota0_32';      dev = 'SWM201x6';    pack = $RealPackSwm32Mt;    elfs = 'boot,swm201x6,app_b';     led = 'A5' },
                @{ tc = 'gcc'; layout = 'ota0_64';      dev = 'SWM211x8';    pack = $RealPackSwm32Mt;    elfs = 'boot,swm211x8,app_b';     led = 'A5' },
                @{ tc = 'ac6'; layout = 'ota0_64';      dev = 'SWM211x8';    pack = $RealPackSwm32Mt;    elfs = 'boot,swm211x8,app_b';     led = 'A5' },
                @{ tc = 'iar'; layout = 'ota0_64';      dev = 'SWM211x8';    pack = $RealPackSwm32Mt;    elfs = 'boot,swm211x8,app_b';     led = 'A5' },
                @{ tc = 'gcc'; layout = 'ota0_128';     dev = 'SWM181xC';    pack = $RealPackSwm32Mt;    elfs = 'boot,swm181xc,app_b';     led = 'A5' },
                @{ tc = 'ac6'; layout = 'ota0_128';     dev = 'SWM181xC';    pack = $RealPackSwm32Mt;    elfs = 'boot,swm181xc,app_b';     led = 'A5' },
                @{ tc = 'iar'; layout = 'ota0_128';     dev = 'SWM181xC';    pack = $RealPackSwm32Mt;    elfs = 'boot,swm181xc,app_b';     led = 'A5' },
                @{ tc = 'gcc'; layout = 'ota0';         dev = 'SWM341xE';    pack = $RealPackSwm32Mt;    elfs = 'boot,swm341xe,app_b';     led = 'A0' },
                @{ tc = 'ac6'; layout = 'ota0';         dev = 'SWM341xE';    pack = $RealPackSwm32Mt;    elfs = 'boot,swm341xe,app_b';     led = 'A0' },
                @{ tc = 'iar'; layout = 'ota0';         dev = 'SWM341xE';    pack = $RealPackSwm32Mt;    elfs = 'boot,swm341xe,app_b';     led = 'A0' },
                @{ tc = 'gcc'; layout = 'dualboot0_32'; dev = 'SWM201x6';    pack = $RealPackSwm32Mt;    elfs = 'boot_a,boot_b,swm201x6,app_b'; led = 'A5' },
                @{ tc = 'gcc'; layout = 'dualboot0';    dev = 'SWM341xE';    pack = $RealPackSwm32Mt;    elfs = 'boot_a,boot_b,swm341xe,app_b'; led = 'A0' }
                # A36：第二批国产/克隆家族 10 器件 × GCC/AC6/IAR 共 30 门——
                # 首探抓到 7 处真实生成缺陷并修复（boot_deinit 独立 TU + GPIO ODATA），
                # 30/30 正式口径真编译全绿后纳门。
                @{ tc = 'gcc'; layout = 'ota128';  dev = '-AT32F403CCT6'; pack = $RealPackAt32Mt;    elfs = 'boot,at32f403cct6,app_b'; led = 'E5' },
                @{ tc = 'ac6'; layout = 'ota128';  dev = '-AT32F403CCT6'; pack = $RealPackAt32Mt;    elfs = 'boot,at32f403cct6,app_b'; led = 'E5' },
                @{ tc = 'iar'; layout = 'ota128';  dev = '-AT32F403CCT6'; pack = $RealPackAt32Mt;    elfs = 'boot,at32f403cct6,app_b'; led = 'E5' },
                @{ tc = 'gcc'; layout = 'ota128';  dev = 'APM32F103RC';   pack = $RealPackApm32f1Mt; elfs = 'boot,apm32f103rc,app_b';  led = 'E5' },
                @{ tc = 'ac6'; layout = 'ota128';  dev = 'APM32F103RC';   pack = $RealPackApm32f1Mt; elfs = 'boot,apm32f103rc,app_b';  led = 'E5' },
                @{ tc = 'iar'; layout = 'ota128';  dev = 'APM32F103RC';   pack = $RealPackApm32f1Mt; elfs = 'boot,apm32f103rc,app_b';  led = 'E5' },
                @{ tc = 'gcc'; layout = 'ota128';  dev = 'GD32F303CB';    pack = $RealPackGd32f30xMt;elfs = 'boot,gd32f303cb,app_b';   led = 'E5' },
                @{ tc = 'ac6'; layout = 'ota128';  dev = 'GD32F303CB';    pack = $RealPackGd32f30xMt;elfs = 'boot,gd32f303cb,app_b';   led = 'E5' },
                @{ tc = 'iar'; layout = 'ota128';  dev = 'GD32F303CB';    pack = $RealPackGd32f30xMt;elfs = 'boot,gd32f303cb,app_b';   led = 'E5' },
                @{ tc = 'gcc'; layout = 'ota128';  dev = 'HK32F103RCT6';  pack = $RealPackHk32Mt;    elfs = 'boot,hk32f103rct6,app_b'; led = 'E5' },
                @{ tc = 'ac6'; layout = 'ota128';  dev = 'HK32F103RCT6';  pack = $RealPackHk32Mt;    elfs = 'boot,hk32f103rct6,app_b'; led = 'E5' },
                @{ tc = 'iar'; layout = 'ota128';  dev = 'HK32F103RCT6';  pack = $RealPackHk32Mt;    elfs = 'boot,hk32f103rct6,app_b'; led = 'E5' },
                @{ tc = 'gcc'; layout = 'ota';      dev = 'AIR32F103VE';  pack = $RealPackAir32Mt;   elfs = 'boot,air32f103ve,app_b';  led = 'E5' },
                @{ tc = 'ac6'; layout = 'ota';      dev = 'AIR32F103VE';  pack = $RealPackAir32Mt;   elfs = 'boot,air32f103ve,app_b';  led = 'E5' },
                @{ tc = 'iar'; layout = 'ota';      dev = 'AIR32F103VE';  pack = $RealPackAir32Mt;   elfs = 'boot,air32f103ve,app_b';  led = 'E5' },
                @{ tc = 'gcc'; layout = 'ota64';   dev = 'CH32F103C8';    pack = $RealPackCh32f1Mt;  elfs = 'boot,ch32f103c8,app_b';   led = 'A5' },
                @{ tc = 'ac6'; layout = 'ota64';   dev = 'CH32F103C8';    pack = $RealPackCh32f1Mt;  elfs = 'boot,ch32f103c8,app_b';   led = 'A5' },
                @{ tc = 'iar'; layout = 'ota64';   dev = 'CH32F103C8';    pack = $RealPackCh32f1Mt;  elfs = 'boot,ch32f103c8,app_b';   led = 'A5' },
                @{ tc = 'gcc'; layout = 'ota64';   dev = 'CH32F203C8';    pack = $RealPackCh32f2Mt;  elfs = 'boot,ch32f203c8,app_b';   led = 'A5' },
                @{ tc = 'ac6'; layout = 'ota64';   dev = 'CH32F203C8';    pack = $RealPackCh32f2Mt;  elfs = 'boot,ch32f203c8,app_b';   led = 'A5' },
                @{ tc = 'iar'; layout = 'ota64';   dev = 'CH32F203C8';    pack = $RealPackCh32f2Mt;  elfs = 'boot,ch32f203c8,app_b';   led = 'A5' },
                @{ tc = 'gcc'; layout = 'ota128';  dev = 'MM32F103CBT';   pack = $RealPackMm32Mt;    elfs = 'boot,mm32f103cbt,app_b';  led = 'E5' },
                @{ tc = 'ac6'; layout = 'ota128';  dev = 'MM32F103CBT';   pack = $RealPackMm32Mt;    elfs = 'boot,mm32f103cbt,app_b';  led = 'E5' },
                @{ tc = 'iar'; layout = 'ota128';  dev = 'MM32F103CBT';   pack = $RealPackMm32Mt;    elfs = 'boot,mm32f103cbt,app_b';  led = 'E5' },
                @{ tc = 'gcc'; layout = 'ota64';   dev = 'N32G430C8L7';   pack = $RealPackN32Mt;     elfs = 'boot,n32g430c8l7,app_b';  led = 'A5' },
                @{ tc = 'ac6'; layout = 'ota64';   dev = 'N32G430C8L7';   pack = $RealPackN32Mt;     elfs = 'boot,n32g430c8l7,app_b';  led = 'A5' },
                @{ tc = 'iar'; layout = 'ota64';   dev = 'N32G430C8L7';   pack = $RealPackN32Mt;     elfs = 'boot,n32g430c8l7,app_b';  led = 'A5' },
                @{ tc = 'gcc'; layout = 'ota0_64'; dev = 'CW32F030C8';    pack = $RealPackCw32Mt;    elfs = 'boot,cw32f030c8,app_b';   led = 'A5' },
                @{ tc = 'ac6'; layout = 'ota0_64'; dev = 'CW32F030C8';    pack = $RealPackCw32Mt;    elfs = 'boot,cw32f030c8,app_b';   led = 'A5' },
                @{ tc = 'iar'; layout = 'ota0_64'; dev = 'CW32F030C8';    pack = $RealPackCw32Mt;    elfs = 'boot,cw32f030c8,app_b';   led = 'A5' },
                # A36b：A36 六家族 5 目标双 BOOT（dualboot128/64/0_64）x GCC/AC6/IAR = 18 门，
                # 覆盖 A36 六套新时钟体系（CRM/RCM/RCU/CH32/RCC_Module/SYSCTRL）在 5 目标下的方言中立性。
                @{ tc = 'gcc'; layout = 'dualboot128';  dev = '-AT32F403CCT6'; pack = $RealPackAt32Mt;     elfs = 'boot_a,boot_b,at32f403cct6,app_b'; led = 'E5' },
                @{ tc = 'ac6'; layout = 'dualboot128';  dev = '-AT32F403CCT6'; pack = $RealPackAt32Mt;     elfs = 'boot_a,boot_b,at32f403cct6,app_b'; led = 'E5' },
                @{ tc = 'iar'; layout = 'dualboot128';  dev = '-AT32F403CCT6'; pack = $RealPackAt32Mt;     elfs = 'boot_a,boot_b,at32f403cct6,app_b'; led = 'E5' },
                @{ tc = 'gcc'; layout = 'dualboot128';  dev = 'APM32F103RC';   pack = $RealPackApm32f1Mt;  elfs = 'boot_a,boot_b,apm32f103rc,app_b';  led = 'E5' },
                @{ tc = 'ac6'; layout = 'dualboot128';  dev = 'APM32F103RC';   pack = $RealPackApm32f1Mt;  elfs = 'boot_a,boot_b,apm32f103rc,app_b';  led = 'E5' },
                @{ tc = 'iar'; layout = 'dualboot128';  dev = 'APM32F103RC';   pack = $RealPackApm32f1Mt;  elfs = 'boot_a,boot_b,apm32f103rc,app_b';  led = 'E5' },
                @{ tc = 'gcc'; layout = 'dualboot128';  dev = 'GD32F303CB';    pack = $RealPackGd32f30xMt; elfs = 'boot_a,boot_b,gd32f303cb,app_b';   led = 'E5' },
                @{ tc = 'ac6'; layout = 'dualboot128';  dev = 'GD32F303CB';    pack = $RealPackGd32f30xMt; elfs = 'boot_a,boot_b,gd32f303cb,app_b';   led = 'E5' },
                @{ tc = 'iar'; layout = 'dualboot128';  dev = 'GD32F303CB';    pack = $RealPackGd32f30xMt; elfs = 'boot_a,boot_b,gd32f303cb,app_b';   led = 'E5' },
                @{ tc = 'gcc'; layout = 'dualboot64';   dev = 'CH32F103C8';    pack = $RealPackCh32f1Mt;   elfs = 'boot_a,boot_b,ch32f103c8,app_b';   led = 'A5' },
                @{ tc = 'ac6'; layout = 'dualboot64';   dev = 'CH32F103C8';    pack = $RealPackCh32f1Mt;   elfs = 'boot_a,boot_b,ch32f103c8,app_b';   led = 'A5' },
                @{ tc = 'iar'; layout = 'dualboot64';   dev = 'CH32F103C8';    pack = $RealPackCh32f1Mt;   elfs = 'boot_a,boot_b,ch32f103c8,app_b';   led = 'A5' },
                @{ tc = 'gcc'; layout = 'dualboot64';   dev = 'N32G430C8L7';   pack = $RealPackN32Mt;      elfs = 'boot_a,boot_b,n32g430c8l7,app_b';  led = 'A5' },
                @{ tc = 'ac6'; layout = 'dualboot64';   dev = 'N32G430C8L7';   pack = $RealPackN32Mt;      elfs = 'boot_a,boot_b,n32g430c8l7,app_b';  led = 'A5' },
                @{ tc = 'iar'; layout = 'dualboot64';   dev = 'N32G430C8L7';   pack = $RealPackN32Mt;      elfs = 'boot_a,boot_b,n32g430c8l7,app_b';  led = 'A5' },
                @{ tc = 'gcc'; layout = 'dualboot0_64'; dev = 'CW32F030C8';    pack = $RealPackCw32Mt;     elfs = 'boot_a,boot_b,cw32f030c8,app_b';   led = 'A5' },
                @{ tc = 'ac6'; layout = 'dualboot0_64'; dev = 'CW32F030C8';    pack = $RealPackCw32Mt;     elfs = 'boot_a,boot_b,cw32f030c8,app_b';   led = 'A5' },
                @{ tc = 'iar'; layout = 'dualboot0_64'; dev = 'CW32F030C8';    pack = $RealPackCw32Mt;     elfs = 'boot_a,boot_b,cw32f030c8,app_b';   led = 'A5' },
                # A36c：A36 余下四家族（HK32/AIR32/CH32F2/MM32，均为 ST 式 RCC->AHBENR 体系）
                # 5 目标双 BOOT x GCC/AC6/IAR = 12 门，闭合 A36 十家族的 dualboot 布局矩阵。
                @{ tc = 'gcc'; layout = 'dualboot128';  dev = 'HK32F103RCT6';  pack = $RealPackHk32Mt;     elfs = 'boot_a,boot_b,hk32f103rct6,app_b'; led = 'E5' },
                @{ tc = 'ac6'; layout = 'dualboot128';  dev = 'HK32F103RCT6';  pack = $RealPackHk32Mt;     elfs = 'boot_a,boot_b,hk32f103rct6,app_b'; led = 'E5' },
                @{ tc = 'iar'; layout = 'dualboot128';  dev = 'HK32F103RCT6';  pack = $RealPackHk32Mt;     elfs = 'boot_a,boot_b,hk32f103rct6,app_b'; led = 'E5' },
                @{ tc = 'gcc'; layout = 'dualboot128';  dev = 'AIR32F103VE';   pack = $RealPackAir32Mt;    elfs = 'boot_a,boot_b,air32f103ve,app_b';  led = 'E5' },
                @{ tc = 'ac6'; layout = 'dualboot128';  dev = 'AIR32F103VE';   pack = $RealPackAir32Mt;    elfs = 'boot_a,boot_b,air32f103ve,app_b';  led = 'E5' },
                @{ tc = 'iar'; layout = 'dualboot128';  dev = 'AIR32F103VE';   pack = $RealPackAir32Mt;    elfs = 'boot_a,boot_b,air32f103ve,app_b';  led = 'E5' },
                @{ tc = 'gcc'; layout = 'dualboot64';   dev = 'CH32F203C8';    pack = $RealPackCh32f2Mt;   elfs = 'boot_a,boot_b,ch32f203c8,app_b';   led = 'A5' },
                @{ tc = 'ac6'; layout = 'dualboot64';   dev = 'CH32F203C8';    pack = $RealPackCh32f2Mt;   elfs = 'boot_a,boot_b,ch32f203c8,app_b';   led = 'A5' },
                @{ tc = 'iar'; layout = 'dualboot64';   dev = 'CH32F203C8';    pack = $RealPackCh32f2Mt;   elfs = 'boot_a,boot_b,ch32f203c8,app_b';   led = 'A5' },
                @{ tc = 'gcc'; layout = 'dualboot128';  dev = 'MM32F103CBT';   pack = $RealPackMm32Mt;     elfs = 'boot_a,boot_b,mm32f103cbt,app_b';  led = 'E5' },
                @{ tc = 'ac6'; layout = 'dualboot128';  dev = 'MM32F103CBT';   pack = $RealPackMm32Mt;     elfs = 'boot_a,boot_b,mm32f103cbt,app_b';  led = 'E5' },
                @{ tc = 'iar'; layout = 'dualboot128';  dev = 'MM32F103CBT';   pack = $RealPackMm32Mt;     elfs = 'boot_a,boot_b,mm32f103cbt,app_b';  led = 'E5' },
                # A37：PY32F0xx 三档分区多目标（F0 风格门控 + IOPENR，py32f003 无 PLL）x GCC/AC6/IAR = 9 门。
                @{ tc = 'gcc'; layout = 'ota64'; dev = 'PY32F030x8';   pack = $RealPackPy32Mt; elfs = 'boot,py32f030x8,app_b';  led = 'A5' },
                @{ tc = 'ac6'; layout = 'ota64'; dev = 'PY32F030x8';   pack = $RealPackPy32Mt; elfs = 'boot,py32f030x8,app_b';  led = 'A5' },
                @{ tc = 'iar'; layout = 'ota64'; dev = 'PY32F030x8';   pack = $RealPackPy32Mt; elfs = 'boot,py32f030x8,app_b';  led = 'A5' },
                @{ tc = 'gcc'; layout = 'ota64'; dev = 'PY32F003x8';   pack = $RealPackPy32Mt; elfs = 'boot,py32f003x8,app_b';  led = 'A5' },
                @{ tc = 'ac6'; layout = 'ota64'; dev = 'PY32F003x8';   pack = $RealPackPy32Mt; elfs = 'boot,py32f003x8,app_b';  led = 'A5' },
                @{ tc = 'iar'; layout = 'ota64'; dev = 'PY32F003x8';   pack = $RealPackPy32Mt; elfs = 'boot,py32f003x8,app_b';  led = 'A5' },
                @{ tc = 'gcc'; layout = 'ota64'; dev = 'PY32F040Cx8';  pack = $RealPackPy32Mt; elfs = 'boot,py32f040cx8,app_b'; led = 'A5' },
                @{ tc = 'ac6'; layout = 'ota64'; dev = 'PY32F040Cx8';  pack = $RealPackPy32Mt; elfs = 'boot,py32f040cx8,app_b'; led = 'A5' },
                @{ tc = 'iar'; layout = 'ota64'; dev = 'PY32F040Cx8';  pack = $RealPackPy32Mt; elfs = 'boot,py32f040cx8,app_b'; led = 'A5' },
                # A38：PY32 三档 5 目标双 BOOT（dualboot64）x GCC/AC6/IAR = 9 门。
                @{ tc = 'gcc'; layout = 'dualboot64'; dev = 'PY32F030x8';   pack = $RealPackPy32Mt; elfs = 'boot_a,boot_b,py32f030x8,app_b';  led = 'A5' },
                @{ tc = 'ac6'; layout = 'dualboot64'; dev = 'PY32F030x8';   pack = $RealPackPy32Mt; elfs = 'boot_a,boot_b,py32f030x8,app_b';  led = 'A5' },
                @{ tc = 'iar'; layout = 'dualboot64'; dev = 'PY32F030x8';   pack = $RealPackPy32Mt; elfs = 'boot_a,boot_b,py32f030x8,app_b';  led = 'A5' },
                @{ tc = 'gcc'; layout = 'dualboot64'; dev = 'PY32F003x8';   pack = $RealPackPy32Mt; elfs = 'boot_a,boot_b,py32f003x8,app_b';  led = 'A5' },
                @{ tc = 'ac6'; layout = 'dualboot64'; dev = 'PY32F003x8';   pack = $RealPackPy32Mt; elfs = 'boot_a,boot_b,py32f003x8,app_b';  led = 'A5' },
                @{ tc = 'iar'; layout = 'dualboot64'; dev = 'PY32F003x8';   pack = $RealPackPy32Mt; elfs = 'boot_a,boot_b,py32f003x8,app_b';  led = 'A5' },
                @{ tc = 'gcc'; layout = 'dualboot64'; dev = 'PY32F040Cx8';  pack = $RealPackPy32Mt; elfs = 'boot_a,boot_b,py32f040cx8,app_b'; led = 'A5' },
                @{ tc = 'ac6'; layout = 'dualboot64'; dev = 'PY32F040Cx8';  pack = $RealPackPy32Mt; elfs = 'boot_a,boot_b,py32f040cx8,app_b'; led = 'A5' },
                @{ tc = 'iar'; layout = 'dualboot64'; dev = 'PY32F040Cx8';  pack = $RealPackPy32Mt; elfs = 'boot_a,boot_b,py32f040cx8,app_b'; led = 'A5' },
                # A48: H7 128KB sector-aligned PARAM (256KB) — safe dual-slot geometry.
                @{ tc = 'gcc'; layout = 'bootapp_h7param'; dev = 'STM32H743ZGTx'; pack = $RealPackH7Mt; elfs = 'boot,stm32h743zgtx'; led = 'E5' },
                @{ tc = 'ac6'; layout = 'bootapp_h7param'; dev = 'STM32H743ZGTx'; pack = $RealPackH7Mt; elfs = 'boot,stm32h743zgtx'; led = 'E5' },
                @{ tc = 'iar'; layout = 'bootapp_h7param'; dev = 'STM32H743ZGTx'; pack = $RealPackH7Mt; elfs = 'boot,stm32h743zgtx'; led = 'E5' },
                # A49: F4 variable-sector map — PARAM in 128KB-sector region (256KB) safe dual-slot.
                @{ tc = 'gcc'; layout = 'bootapp_f4param'; dev = 'STM32F407VE'; pack = $RealPackF4Mt; elfs = 'boot,stm32f407ve' },
                @{ tc = 'ac6'; layout = 'bootapp_f4param'; dev = 'STM32F407VE'; pack = $RealPackF4Mt; elfs = 'boot,stm32f407ve' },
                @{ tc = 'iar'; layout = 'bootapp_f4param'; dev = 'STM32F407VE'; pack = $RealPackF4Mt; elfs = 'boot,stm32f407ve' },
                # A49: F7 variable-sector map — PARAM 512KB = 2x256KB (sector-aligned) safe dual-slot.
                @{ tc = 'gcc'; layout = 'bootapp_f7param'; dev = 'STM32F746ZG'; pack = $RealPackF7Mt; elfs = 'boot,stm32f746zg' },
                @{ tc = 'ac6'; layout = 'bootapp_f7param'; dev = 'STM32F746ZG'; pack = $RealPackF7Mt; elfs = 'boot,stm32f746zg' },
                @{ tc = 'iar'; layout = 'bootapp_f7param'; dev = 'STM32F746ZG'; pack = $RealPackF7Mt; elfs = 'boot,stm32f746zg' }
            )
            foreach ($mt in $MtCases) {
                $mtDev = if ($mt.dev) { $mt.dev } else { 'STM32F103ZET6' }
                Write-Host "[test] 分区多 target 真交叉编译 [$($mt.tc) / $($mt.layout) / $mtDev]。" -ForegroundColor Cyan
                if ($mt.dev) {
                    if ($mt.led) {
                        & $MtBlock -ScriptDir $MtHere -Toolchain $mt.tc -Layout $mt.layout `
                            -Device $mt.dev -Pack $mt.pack -ElfStems $mt.elfs -Led $mt.led
                    } else {
                        & $MtBlock -ScriptDir $MtHere -Toolchain $mt.tc -Layout $mt.layout `
                            -Device $mt.dev -Pack $mt.pack -ElfStems $mt.elfs
                    }
                } else {
                    & $MtBlock -ScriptDir $MtHere -Toolchain $mt.tc -Layout $mt.layout
                }
                if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) {
                    throw "分区多 target $($mt.tc)/$($mt.layout)/$mtDev 真交叉编译失败（退出码 $LASTEXITCODE）"
                }
            }
        }

        # LVGL 集成全链路真编译门：CLI --lvgl 生成完整工程 → cmake → arm-none-eabi-gcc。
        # REG/SPL×8.3.11(V8)/9.5.0(V9) 四门 + REG/8.4.0（V8 档新增版本只加
        # 表项验证）+ HAL/8.3.11 + LL/9.5.0（共用助手的 LL/HAL 模板互补覆盖）
        # + LVGL+FreeRTOS 组合门：验证全量资产拷贝、
        # 精简 lv_conf.h（64K RAM 适配）、按档渲染桩驱动、main.c 真调用
        # lvgl_port_init（否则 --gc-sections 裁空）、两组件共存端到端可用。
        $LgScript = Join-Path $SrcDir 'tests\data\lvgl_min\gen_build.ps1'
        if (Test-Path -LiteralPath $LgScript) {
            $LgBlock = [ScriptBlock]::Create([IO.File]::ReadAllText($LgScript, [Text.Encoding]::UTF8))
            $LgHere = Split-Path -Parent $LgScript
            $env:MCUPACK_TOOLS_ROOT = Join-Path $SrcDir 'tools'
            Write-Host '[test] LVGL 集成全链路真编译 [8.3.11 CLI 生成→cmake]。' -ForegroundColor Cyan
            & $LgBlock -ScriptDir $LgHere -Version '8.3.11'
            if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "LVGL 8.3.11 全链路真编译失败（退出码 $LASTEXITCODE）" }
            Write-Host '[test] LVGL 集成全链路真编译 [8.4.0 V8 档新增版本 CLI 生成→cmake]。' -ForegroundColor Cyan
            & $LgBlock -ScriptDir $LgHere -Version '8.4.0'
            if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "LVGL 8.4.0 全链路真编译失败（退出码 $LASTEXITCODE）" }
            Write-Host '[test] LVGL 集成全链路真编译 [9.5.0 V9 档 CLI 生成→cmake]。' -ForegroundColor Cyan
            & $LgBlock -ScriptDir $LgHere -Version '9.5.0'
            if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "LVGL 9.5.0 全链路真编译失败（退出码 $LASTEXITCODE）" }
            Write-Host '[test] LVGL 集成全链路真编译 [SPL 模板 8.3.11 CLI 生成→cmake]。' -ForegroundColor Cyan
            & $LgBlock -ScriptDir $LgHere -Version '8.3.11' -Template 'spl'
            if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "LVGL SPL/8.3.11 全链路真编译失败（退出码 $LASTEXITCODE）" }
            Write-Host '[test] LVGL 集成全链路真编译 [SPL 模板 9.5.0 V9 档 CLI 生成→cmake]。' -ForegroundColor Cyan
            & $LgBlock -ScriptDir $LgHere -Version '9.5.0' -Template 'spl'
            if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "LVGL SPL/9.5.0 全链路真编译失败（退出码 $LASTEXITCODE）" }
            # LL/HAL 模板共用 appendMainBody 助手：各取一版互补覆盖（真实 Cube 资产）。
            Write-Host '[test] LVGL 集成全链路真编译 [HAL 模板 8.3.11 CLI 生成→cmake]。' -ForegroundColor Cyan
            & $LgBlock -ScriptDir $LgHere -Version '8.3.11' -Template 'hal'
            if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "LVGL HAL/8.3.11 全链路真编译失败（退出码 $LASTEXITCODE）" }
            Write-Host '[test] LVGL 集成全链路真编译 [LL 模板 9.5.0 V9 档 CLI 生成→cmake]。' -ForegroundColor Cyan
            & $LgBlock -ScriptDir $LgHere -Version '9.5.0' -Template 'll'
            if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "LVGL LL/9.5.0 全链路真编译失败（退出码 $LASTEXITCODE）" }
            # 组合：LVGL + FreeRTOS 两组件同时启用，验证资产共存与真编译不冲突。
            Write-Host '[test] LVGL+FreeRTOS 组合真编译 [8.3.11 + CM3/Heap4 CLI 生成→cmake]。' -ForegroundColor Cyan
            & $LgBlock -ScriptDir $LgHere -Version '8.3.11' -Template 'reg' -WithRt
            if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "LVGL+FreeRTOS 组合真编译失败（退出码 $LASTEXITCODE）" }
            # AC6 方言 LVGL 门：8.3.11(V8) 与 9.5.0(V9) 单组件 + FreeRTOS 组合，
            # 验证 --profile ac6 时 preset 自动注入 AC6 工具链根（开箱即用无需
            # 外部 -D）、scatter(.sct) 与 64K RAM fit（armlink 全量链接）。
            $Ac6RootForLg = Env-Or 'MCUPACK_AC6_DIR' 'C:\Keil_v5\ARM\ARMCLANG'
            if (Test-Path -LiteralPath (Join-Path $Ac6RootForLg 'bin\armclang.exe')) {
                foreach ($lgVer in @('8.3.11', '8.4.0', '9.5.0')) {
                    Write-Host "[test] LVGL 集成全链路真编译 [AC6 armclang/armlink $lgVer CLI 生成→cmake]。" -ForegroundColor Cyan
                    & $LgBlock -ScriptDir $LgHere -Version $lgVer -Toolchain 'ac6'
                    if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "LVGL AC6 $lgVer 全链路真编译失败（退出码 $LASTEXITCODE）" }
                    Write-Host "[test] LVGL+FreeRTOS 组合真编译 [AC6 $lgVer + CM3/Heap4 CLI 生成→cmake]。" -ForegroundColor Cyan
                    & $LgBlock -ScriptDir $LgHere -Version $lgVer -Toolchain 'ac6' -WithRt
                    if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "LVGL+FreeRTOS AC6 $lgVer 组合真编译失败（退出码 $LASTEXITCODE）" }
                }
            }
            # IAR 方言 LVGL 门：8.3.11(V8) 与 9.5.0(V9) 覆盖两档 API 与精简配置，
            # 验证 LV_CONF_INCLUDE_SIMPLE + lvgl_port_init 原型的 iccarm 兼容性。
            $IarRoot = Env-Or 'MCUPACK_IAR_DIR' 'C:\Program Files (x86)\IAR Systems\Embedded Workbench 8.2\arm'
            if (Test-Path -LiteralPath (Join-Path $IarRoot 'bin\iccarm.exe')) {
                foreach ($lgVer in @('8.3.11', '8.4.0', '9.5.0')) {
                    Write-Host "[test] LVGL 集成全链路真编译 [IAR iccarm/ilinkarm $lgVer CLI 生成→cmake]。" -ForegroundColor Cyan
                    & $LgBlock -ScriptDir $LgHere -Version $lgVer -Toolchain 'iar'
                    if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "LVGL IAR $lgVer 全链路真编译失败（退出码 $LASTEXITCODE）" }
                }
                # IAR 组合门：LVGL 8.3.11(V8) / 9.5.0(V9) + FreeRTOS CM3/Heap4 共存。
                foreach ($lgVer in @('8.3.11', '8.4.0', '9.5.0')) {
                    Write-Host "[test] LVGL+FreeRTOS 组合真编译 [IAR $lgVer + CM3/Heap4 CLI 生成→cmake]。" -ForegroundColor Cyan
                    & $LgBlock -ScriptDir $LgHere -Version $lgVer -Toolchain 'iar' -WithRt
                    if ($LASTEXITCODE -ne 0 -and $LASTEXITCODE -ne $null) { throw "LVGL+FreeRTOS IAR $lgVer 组合真编译失败（退出码 $LASTEXITCODE）" }
                }
            }
        }
    }

    # 主机桩仿真：临时生成一份工程，跑 main.c（点灯/波特率）与 system_clock.c（两条超时分支）
    # 这一步是真执行生成出来的 C 代码，ctest 只断言生成文本，代替不了它。
    if (-not $NoSim) {
        $SimOut = Join-Path $env:TEMP 'mcupack-build-sim'
        if (Test-Path -LiteralPath $SimOut) { Remove-Item -LiteralPath $SimOut -Recurse -Force }

        Write-Host '[test] host_sim 生成临时工程 ...' -ForegroundColor Cyan
        & $GenExe $SimPack --device STM32F103ZET6 --out $SimOut --hse 8000000 --led E5 --led-active-low --cmsis (Join-Path $SrcDir 'tools\sdk\cmsis\Include') --force *> (Join-Path $BuildDir 'sim-gen.log')
        if ($LASTEXITCODE -ne 0) { throw "host_sim 工程生成失败（退出码 $LASTEXITCODE，见 build\sim-gen.log）" }

        $SimScript = Join-Path $SrcDir 'tests\host_sim\run-sim.ps1'
        # 用 ScriptBlock 执行而不是 & $SimScript：本机执行策略若是 Restricted，
        # 脚本文件会被拦（实测），-Command 里的代码块不受限；-ScriptDir 补上
        # ScriptBlock 场景下为空的脚本根目录（run-sim.ps1 靠它找兄弟源文件）
        $SimInvoke = [ScriptBlock]::Create([IO.File]::ReadAllText($SimScript, [Text.Encoding]::UTF8))
        $SimHere = Split-Path -Parent $SimScript
        Write-Host '[test] host_sim main.c（点灯/波特率/端口时钟）...' -ForegroundColor Cyan
        & $SimInvoke -Project $SimOut -ScriptDir $SimHere
        if ($LASTEXITCODE -ne 0) { throw "host_sim main 失败（退出码 $LASTEXITCODE）" }

        Write-Host '[test] host_sim system_clock.c（PLL 不锁 / SWS 切不过）...' -ForegroundColor Cyan
        & $SimInvoke -Project $SimOut -ScriptDir $SimHere -Clock
        if ($LASTEXITCODE -ne 0) { throw "host_sim 时钟分支失败（退出码 $LASTEXITCODE）" }

        Write-Host '[test] host_sim syscalls.c（USART1 BRR @ apb2）...' -ForegroundColor Cyan
        & $SimInvoke -Project $SimOut -ScriptDir $SimHere -Uart -Mode apb2
        if ($LASTEXITCODE -ne 0) { throw "host_sim uart（USART1/apb2）失败（退出码 $LASTEXITCODE）" }

        # USART2 在 APB1：BRR 必须按 CFGR 的 PPRE1 分频算——审核问题 7 的回归，
        # fallback 场景即「降级写回 HSI 后 CFGR 仍 ÷2，按主频硬算差 2 倍」的旧 bug。
        $SimOut2 = Join-Path $env:TEMP 'mcupack-build-sim-usart2'
        if (Test-Path -LiteralPath $SimOut2) { Remove-Item -LiteralPath $SimOut2 -Recurse -Force }
        & $GenExe $SimPack --device STM32F103ZET6 --out $SimOut2 --hse 8000000 --printf-uart USART2 --cmsis (Join-Path $SrcDir 'tools\sdk\cmsis\Include') --force *> (Join-Path $BuildDir 'sim-gen-usart2.log')
        if ($LASTEXITCODE -ne 0) { throw "host_sim USART2 工程生成失败（退出码 $LASTEXITCODE，见 build\sim-gen-usart2.log）" }
        foreach ($simMode in 'apb2', 'apb1div2', 'fallback') {
            Write-Host ('[test] host_sim syscalls.c（USART2 BRR @ ' + $simMode + '）...') -ForegroundColor Cyan
            & $SimInvoke -Project $SimOut2 -ScriptDir $SimHere -Uart -Mode $simMode
            if ($LASTEXITCODE -ne 0) { throw ("host_sim uart（USART2/" + $simMode + "）失败（退出码 $LASTEXITCODE）") }
        }

        # v2.63 M49：C++ 变体也过一遍主机桩——main.cpp 用 /TP 编（验证 extern "C" guard
        # 真实生效：不包 guard 的跨文件符号声明在 C++ TU 里会 mangle 出未解析引用）
        $SimOutCpp = Join-Path $env:TEMP 'mcupack-build-sim-cpp'
        if (Test-Path -LiteralPath $SimOutCpp) { Remove-Item -LiteralPath $SimOutCpp -Recurse -Force }
        Write-Host '[test] host_sim main.cpp（C++ 变体 /TP）...' -ForegroundColor Cyan
        & $GenExe $SimPack --device STM32F103ZET6 --out $SimOutCpp --hse 8000000 --led E5 --led-active-low --cpp --cmsis (Join-Path $SrcDir 'tools\sdk\cmsis\Include') --force *> (Join-Path $BuildDir 'sim-gen-cpp.log')
        if ($LASTEXITCODE -ne 0) { throw "host_sim C++ 工程生成失败（退出码 $LASTEXITCODE，见 build\sim-gen-cpp.log）" }
        & $SimInvoke -Project $SimOutCpp -ScriptDir $SimHere
        if ($LASTEXITCODE -ne 0) { throw "host_sim C++ 变体失败（退出码 $LASTEXITCODE）" }

        # A50：参数区存储语义主机仿真（partition_store.c 双槽/断电/回绕/几何保护）
        # 安全布局 F1（无家族几何校验）+ F4（A49 合规 PARAM 256KB @0x08020000 → SLOT=128KB）
        # 不安全布局 F4（PARAM 16KB 落在 128KB 扇区中间 → GEOM_OK 0 写路径必须拒绝）
        $SimCmsis = Join-Path $SrcDir 'tools\sdk\cmsis\Include'
        $SimPartF1 = Join-Path $env:TEMP 'mcupack-build-sim-partf1'
        if (Test-Path -LiteralPath $SimPartF1) { Remove-Item -LiteralPath $SimPartF1 -Recurse -Force }
        Write-Host '[test] host_sim partition_store.c（F1 双槽/断电/回绕/attempts）...' -ForegroundColor Cyan
        & $GenExe $SimPack --device STM32F103ZET6 --out $SimPartF1 --template reg --hse 8000000 --led E5 --led-active-low --active-image BOOT --partition BOOT:boot:0x08000000:0x4000 --partition APP:app:0x08004000:0x78000 --partition PARAM:param:0x0807C000:0x4000 --cmsis $SimCmsis --force *> (Join-Path $BuildDir 'sim-gen-partf1.log')
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition F1 工程生成失败（退出码 $LASTEXITCODE，见 build\sim-gen-partf1.log）" }
        & $SimInvoke -Project $SimPartF1 -ScriptDir $SimHere -Partition
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition F1 失败（退出码 $LASTEXITCODE）" }

        # A52/A53：F1 与克隆家族生成驱动运行期仿真（寄存器角色 ID → flash_ctl 控制器模型）
        # F1：高密度 2KB 页，STM32F10X_HD 让驱动 RT_PAGE_SIZE 与 partitions.h 槽距同源。
        Write-Host '[test] host_sim partition_flash_f1.c（A52 驱动寄存器序列/控制器模型）...' -ForegroundColor Cyan
        & $SimInvoke -Project $SimPartF1 -ScriptDir $SimHere -PartitionDrv -DrvDefs 'STM32F10X_HD'
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition F1 驱动仿真失败（退出码 $LASTEXITCODE）" }

        # A53：F1 位布局克隆家族驱动寄存器序列仿真——13 变体共用同一控制器模型
        #（host 分支只传寄存器角色 ID，不展开寄存器表达式，仿真 TU 不依赖厂商头）。
        # 覆盖半字/32 位字（N32G430）两种编程单元与 128B~2KB 五档页大小，并按器件
        # 代码区容量分三档布局（512KB 用 F1 大布局，256/128/64KB 各自收紧）；
        # ch32f203 与 ch32f103 生成同文本驱动（同 variant/页/半字），不重复跑。
        $SimDrvLayout512 = @('--partition', 'BOOT:boot:0x08000000:0x4000', '--partition', 'APP:app:0x08004000:0x78000', '--partition', 'PARAM:param:0x0807C000:0x4000')
        $SimDrvLayout256 = @('--partition', 'BOOT:boot:0x08000000:0x4000', '--partition', 'APP:app:0x08004000:0x18000', '--partition', 'PARAM:param:0x0801C000:0x4000')
        $SimDrvLayout128 = @('--partition', 'BOOT:boot:0x08000000:0x4000', '--partition', 'APP:app:0x08004000:0x10000', '--partition', 'PARAM:param:0x08014000:0x4000')
        $SimDrvLayout64  = @('--partition', 'BOOT:boot:0x08000000:0x2000', '--partition', 'APP:app:0x08002000:0x6000', '--partition', 'PARAM:param:0x08008000:0x2000')
        $SimDrvCases = @(
            @{ v = 'air32f103'; f = 'partition_flash_air32f103.c'; dev = 'AIR32F103VE';   pack = 'Keil.AIR32F103_DFP.1.1.6.pack';          page = 2048; unit = 2; led = 'E5';  L = $SimDrvLayout512 },
            @{ v = 'mm32f103';  f = 'partition_flash_mm32f103.c';  dev = 'MM32F103CBT';   pack = 'MindMotion.MM32F103x8xB_DFP.1.4.8.pack'; page = 1024; unit = 2; led = 'E5';  L = $SimDrvLayout128 },
            @{ v = 'ch32f1';    f = 'partition_flash_ch32f103.c';  dev = 'CH32F103C8';    pack = 'Keil.WCH32F1xx_DFP.1.0.2.pack';          page = 128;  unit = 2; led = 'A5';  L = $SimDrvLayout64 },
            @{ v = 'apm32f1';   f = 'partition_flash_apm32f1.c';   dev = 'APM32F103RC';   pack = 'Geehy.APM32F1xx_DFP.1.2.0.pack';         page = 2048; unit = 2; led = 'E5';  L = $SimDrvLayout256 },
            @{ v = 'gd32f30x';  f = 'partition_flash_gd32f30x.c';  dev = 'GD32F303CB';    pack = 'GigaDevice.GD32F30x_DFP.2.2.1.pack';     page = 2048; unit = 2; led = 'E5';  L = $SimDrvLayout128 },
            @{ v = 'at32f403';  f = 'partition_flash_at32f403.c';  dev = '-AT32F403CCT6'; pack = 'ArteryTek.AT32F403_DFP.2.1.6.pack';      page = 2048; unit = 2; led = 'E5';  L = $SimDrvLayout256 },
            @{ v = 'hk32f103a'; f = 'partition_flash_hk32f103a.c'; dev = 'HK32F103RCT6';  pack = 'HKMicroChip.HK32F103xxxxA_DFP.1.0.1.pack'; page = 2048; unit = 2; led = 'E5'; L = $SimDrvLayout256 },
            @{ v = 'n32g430';   f = 'partition_flash_n32g430.c';   dev = 'N32G430C8L7';   pack = 'NSING.N32G430_DFP.1.1.1.pack';           page = 2048; unit = 4; led = 'A5';  L = $SimDrvLayout64 },
            @{ v = 'gd32f10x';  f = 'partition_flash_gd32f10x.c';  dev = 'GD32F103ZG';    pack = 'GigaDevice.GD32F10x_DFP.2.0.3.pack';     page = 1024; unit = 2; led = 'E5';  L = $SimDrvLayout512 },
            @{ v = 'gd32f1x0';  f = 'partition_flash_gd32f1x0.c';  dev = 'GD32F130C8';    pack = 'GigaDevice.GD32F1x0_DFP.3.7.0.pack';     page = 1024; unit = 2; led = 'A5';  L = $SimDrvLayout64 },
            @{ v = 'gd32e23';   f = 'partition_flash_gd32e23.c';   dev = 'GD32E230C8T6';  pack = 'GigaDevice.GD32E23x_DFP.2.6.0.pack';     page = 1024; unit = 2; led = 'C13'; L = $SimDrvLayout64 },
            @{ v = 'apm32e1';   f = 'partition_flash_apm32e1.c';   dev = 'APM32E103VE';   pack = 'Geehy.APM32E1xx_DFP.1.0.4.pack';         page = 1024; unit = 2; led = 'E5';  L = $SimDrvLayout512 },
            @{ v = 'f0';        f = 'partition_flash_f0.c';        dev = 'STM32F030R8Tx'; pack = 'Keil.STM32F0xx_DFP.2.1.1.pack';          page = 1024; unit = 2; led = 'A5';  L = $SimDrvLayout64 }
        )
        foreach ($drvCase in $SimDrvCases) {
            $SimPartDrv = Join-Path $env:TEMP ('mcupack-build-sim-partdrv-' + $drvCase.v)
            if (Test-Path -LiteralPath $SimPartDrv) { Remove-Item -LiteralPath $SimPartDrv -Recurse -Force }
            $DrvPackPath = Join-Path $SrcDir ('tools\' + $drvCase.pack)
            if (-not (Test-Path -LiteralPath $DrvPackPath)) { throw "缺少夹具: $DrvPackPath" }
            Write-Host ('[test] host_sim ' + $drvCase.f + '（A53 驱动寄存器序列/控制器模型）...') -ForegroundColor Cyan
            & $GenExe $DrvPackPath --device $drvCase.dev --out $SimPartDrv --template reg --hse 8000000 --led $drvCase.led --led-active-low --active-image BOOT @($drvCase.L) --cmsis $SimCmsis --force *> (Join-Path $BuildDir ('sim-gen-partdrv-' + $drvCase.v + '.log'))
            if ($LASTEXITCODE -ne 0) { throw ('host_sim ' + $drvCase.v + ' 工程生成失败（退出码 ' + $LASTEXITCODE + '，见 build\sim-gen-partdrv-' + $drvCase.v + '.log）') }
            & $SimInvoke -Project $SimPartDrv -ScriptDir $SimHere -PartitionDrv `
                -DrvFile $drvCase.f -DrvPage $drvCase.page -DrvProgUnit $drvCase.unit
            if ($LASTEXITCODE -ne 0) { throw ('host_sim ' + $drvCase.v + ' 驱动仿真失败（退出码 ' + $LASTEXITCODE + '）') }
        }

        $SimPackF4 = Join-Path $SrcDir 'tools\Keil.STM32F4xx_DFP.2.17.1.pack'
        if (-not (Test-Path -LiteralPath $SimPackF4)) { throw "缺少夹具: $SimPackF4" }
        $SimPartF4 = Join-Path $env:TEMP 'mcupack-build-sim-partf4'
        if (Test-Path -LiteralPath $SimPartF4) { Remove-Item -LiteralPath $SimPartF4 -Recurse -Force }
        Write-Host '[test] host_sim partition_store.c（F4 合规槽距 128KB / 双槽）...' -ForegroundColor Cyan
        & $GenExe $SimPackF4 --device STM32F407VE --out $SimPartF4 --template reg --hse 8000000 --led E5 --led-active-low --active-image BOOT --partition BOOT:boot:0x08000000:0x10000 --partition APP:app:0x08010000:0x10000 --partition PARAM:param:0x08020000:0x40000 --cmsis $SimCmsis --force *> (Join-Path $BuildDir 'sim-gen-partf4.log')
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition F4 工程生成失败（退出码 $LASTEXITCODE，见 build\sim-gen-partf4.log）" }
        & $SimInvoke -Project $SimPartF4 -ScriptDir $SimHere -Partition
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition F4 失败（退出码 $LASTEXITCODE）" }

        # A54：扇区擦系（F2/F4/F7/GD32F4）生成驱动运行期仿真——寄存器角色 ID
        # 路由（CR=1 SR=2 KEY=3）+ 扇区控制器模型（SN 扇区号擦/PSIZE 字编程/
        # STRT 完成清/错误位写 1 清/1→0；GD32F4 走 SN 反重映射、F7 记 DSB 事件）。
        Write-Host '[test] host_sim partition_flash_f4.c（A54 扇区驱动寄存器序列/控制器模型）...' -ForegroundColor Cyan
        & $SimInvoke -Project $SimPartF4 -ScriptDir $SimHere -PartitionSector -DrvFile 'partition_flash_f4.c' `
            -SecSeg1 16384 -SecSeg2 65536 -SecSeg3 131072 -SecSnMask 31 -SecSnRemap 0 -SecExpectDsb 0
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition F4 驱动仿真失败（退出码 $LASTEXITCODE）" }

        $SimPartF4Bad = Join-Path $env:TEMP 'mcupack-build-sim-partf4bad'
        if (Test-Path -LiteralPath $SimPartF4Bad) { Remove-Item -LiteralPath $SimPartF4Bad -Recurse -Force }
        Write-Host '[test] host_sim partition_store.c（F4 不安全几何 GEOM_OK 0 写拒绝）...' -ForegroundColor Cyan
        & $GenExe $SimPackF4 --device STM32F407VE --out $SimPartF4Bad --template reg --hse 8000000 --led E5 --led-active-low --active-image BOOT --partition BOOT:boot:0x08000000:0x4000 --partition APP:app:0x08004000:0x78000 --partition PARAM:param:0x0807C000:0x4000 --cmsis $SimCmsis --force *> (Join-Path $BuildDir 'sim-gen-partf4bad.log')
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition F4 不安全工程生成失败（退出码 $LASTEXITCODE，见 build\sim-gen-partf4bad.log）" }
        & $SimInvoke -Project $SimPartF4Bad -ScriptDir $SimHere -Partition
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition F4 不安全几何失败（退出码 $LASTEXITCODE）" }

        # A51：几何矩阵扩展——扇区擦系 F7（32KB 最小单元 / 256KB 槽扇区）、
        # 最小粒度 L0（128B 页）、8KB 页 U5（M33），与 F1（2KB）/F4（16KB/128KB）
        # 凑成五级擦除粒度；仿真按槽所在扇区取整并做窗口外 0xA5 哨兵扫描。
        $SimPackF7 = Join-Path $SrcDir 'tools\Keil.STM32F7xx_DFP.2.13.0.pack'
        if (-not (Test-Path -LiteralPath $SimPackF7)) { throw "缺少夹具: $SimPackF7" }
        $SimPartF7 = Join-Path $env:TEMP 'mcupack-build-sim-partf7'
        if (Test-Path -LiteralPath $SimPartF7) { Remove-Item -LiteralPath $SimPartF7 -Recurse -Force }
        Write-Host '[test] host_sim partition_store.c（F7 合规槽距 256KB / 扇区取整）...' -ForegroundColor Cyan
        & $GenExe $SimPackF7 --device STM32F746ZGTx --out $SimPartF7 --template reg --hse 8000000 --led E5 --led-active-low --active-image BOOT --partition BOOT:boot:0x08000000:0x4000 --partition APP:app:0x08004000:0x3C000 --partition PARAM:param:0x08040000:0x80000 --cmsis $SimCmsis --force *> (Join-Path $BuildDir 'sim-gen-partf7.log')
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition F7 工程生成失败（退出码 $LASTEXITCODE，见 build\sim-gen-partf7.log）" }
        & $SimInvoke -Project $SimPartF7 -ScriptDir $SimHere -Partition
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition F7 失败（退出码 $LASTEXITCODE）" }

        # A54：F7 扇区驱动（SN 4 位掩码 + STRT 后 __DSB() 事件计数）
        Write-Host '[test] host_sim partition_flash_f7.c（A54 扇区驱动寄存器序列/控制器模型）...' -ForegroundColor Cyan
        & $SimInvoke -Project $SimPartF7 -ScriptDir $SimHere -PartitionSector -DrvFile 'partition_flash_f7.c' `
            -SecSeg1 32768 -SecSeg2 131072 -SecSeg3 262144 -SecSnMask 15 -SecSnRemap 0 -SecExpectDsb 1
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition F7 驱动仿真失败（退出码 $LASTEXITCODE）" }

        # A54：F2 扇区驱动（与 F4 同几何/同 errMask，寄存器 FLASH->CR/SR/KEYR）
        $SimPackF2 = Join-Path $SrcDir 'tools\Keil.STM32F2xx_DFP.2.9.0.pack'
        if (-not (Test-Path -LiteralPath $SimPackF2)) { throw "缺少夹具: $SimPackF2" }
        $SimPartF2 = Join-Path $env:TEMP 'mcupack-build-sim-partf2'
        if (Test-Path -LiteralPath $SimPartF2) { Remove-Item -LiteralPath $SimPartF2 -Recurse -Force }
        Write-Host '[test] host_sim partition_flash_f2.c（A54 扇区驱动寄存器序列/控制器模型）...' -ForegroundColor Cyan
        & $GenExe $SimPackF2 --device STM32F207ZG --out $SimPartF2 --template reg --hse 8000000 --led E5 --led-active-low --active-image BOOT --partition BOOT:boot:0x08000000:0x10000 --partition APP:app:0x08010000:0x10000 --partition PARAM:param:0x08020000:0x40000 --cmsis $SimCmsis --force *> (Join-Path $BuildDir 'sim-gen-partf2.log')
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition F2 工程生成失败（退出码 $LASTEXITCODE，见 build\sim-gen-partf2.log）" }
        & $SimInvoke -Project $SimPartF2 -ScriptDir $SimHere -PartitionSector -DrvFile 'partition_flash_f2.c' `
            -SecSeg1 16384 -SecSeg2 65536 -SecSeg3 131072 -SecSnMask 31 -SecSnRemap 0 -SecExpectDsb 0
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition F2 驱动仿真失败（退出码 $LASTEXITCODE）" }

        # A54：GD32F4 扇区驱动（FMC_CTL/FMC_STAT/FMC_KEY 宏式 REG32 + bank1 SN 重映射）
        $SimPackGd32f4 = Join-Path $SrcDir 'tools\GigaDevice.GD32F4xx_DFP.3.5.0.pack'
        if (-not (Test-Path -LiteralPath $SimPackGd32f4)) { throw "缺少夹具: $SimPackGd32f4" }
        $SimPartGd32f4 = Join-Path $env:TEMP 'mcupack-build-sim-partgd32f4'
        if (Test-Path -LiteralPath $SimPartGd32f4) { Remove-Item -LiteralPath $SimPartGd32f4 -Recurse -Force }
        Write-Host '[test] host_sim partition_flash_gd32f4.c（A54 扇区驱动寄存器序列/控制器模型）...' -ForegroundColor Cyan
        & $GenExe $SimPackGd32f4 --device GD32F407ZG --out $SimPartGd32f4 --template reg --hse 8000000 --led A5 --led-active-low --active-image BOOT --partition BOOT:boot:0x08000000:0x10000 --partition APP:app:0x08010000:0x10000 --partition PARAM:param:0x08020000:0x40000 --cmsis $SimCmsis --force *> (Join-Path $BuildDir 'sim-gen-partgd32f4.log')
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition GD32F4 工程生成失败（退出码 $LASTEXITCODE，见 build\sim-gen-partgd32f4.log）" }
        & $SimInvoke -Project $SimPartGd32f4 -ScriptDir $SimHere -PartitionSector -DrvFile 'partition_flash_gd32f4.c' `
            -SecSeg1 16384 -SecSeg2 65536 -SecSeg3 131072 -SecSnMask 31 -SecSnRemap 1 -SecExpectDsb 0
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition GD32F4 驱动仿真失败（退出码 $LASTEXITCODE）" }

        $SimPackL0 = Join-Path $SrcDir 'tools\Keil.STM32L0xx_DFP.2.3.0.pack'
        if (-not (Test-Path -LiteralPath $SimPackL0)) { throw "缺少夹具: $SimPackL0" }
        $SimPartL0 = Join-Path $env:TEMP 'mcupack-build-sim-partl0'
        if (Test-Path -LiteralPath $SimPartL0) { Remove-Item -LiteralPath $SimPartL0 -Recurse -Force }
        Write-Host '[test] host_sim partition_store.c（L0 128B 页最小粒度）...' -ForegroundColor Cyan
        & $GenExe $SimPackL0 --device STM32L072CZTx --out $SimPartL0 --template reg --hse 8000000 --led A5 --led-active-low --active-image BOOT --partition BOOT:boot:0x08000000:0x4000 --partition APP:app:0x08004000:0x10000 --partition PARAM:param:0x08014000:0x1000 --cmsis $SimCmsis --force *> (Join-Path $BuildDir 'sim-gen-partl0.log')
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition L0 工程生成失败（退出码 $LASTEXITCODE，见 build\sim-gen-partl0.log）" }
        & $SimInvoke -Project $SimPartL0 -ScriptDir $SimHere -Partition
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition L0 失败（退出码 $LASTEXITCODE）" }

        $SimPackU5 = Join-Path $SrcDir 'tools\Keil.STM32U5xx_DFP.2.2.1.pack'
        if (-not (Test-Path -LiteralPath $SimPackU5)) { throw "缺少夹具: $SimPackU5" }
        $SimPartU5 = Join-Path $env:TEMP 'mcupack-build-sim-partu5'
        if (Test-Path -LiteralPath $SimPartU5) { Remove-Item -LiteralPath $SimPartU5 -Recurse -Force }
        Write-Host '[test] host_sim partition_store.c（U5 8KB 扇区 M33）...' -ForegroundColor Cyan
        & $GenExe $SimPackU5 --device STM32U575ZITxQ --out $SimPartU5 --template reg --hse 8000000 --led E5 --led-active-low --active-image BOOT --partition BOOT:boot:0x08000000:0x10000 --partition APP:app:0x08010000:0x40000 --partition PARAM:param:0x08050000:0x4000 --cmsis $SimCmsis --force *> (Join-Path $BuildDir 'sim-gen-partu5.log')
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition U5 工程生成失败（退出码 $LASTEXITCODE，见 build\sim-gen-partu5.log）" }
        & $SimInvoke -Project $SimPartU5 -ScriptDir $SimHere -Partition
        if ($LASTEXITCODE -ne 0) { throw "host_sim partition U5 失败（退出码 $LASTEXITCODE）" }
    }
}

if ($Install) {
    $plugins = Join-Path $QtcRoot 'lib\qtcreator\plugins'
    if (-not (Test-Path -LiteralPath $plugins)) { throw "插件目录不存在: $plugins" }
    Copy-Item -LiteralPath $dll -Destination $plugins -Force
    Write-Host "已安装到 $plugins\McuPack.dll" -ForegroundColor Green

    # 审核问题 9：工具链文件随插件资源分发（GenerationDefaults::installedResourceRoot
    # 找的就是 <plugins>\McuPack\cmake\arm-none-eabi.cmake）。发布后仓库不在机器上，
    # 没这份拷贝生成器会按必需资产缺失拒绝生成。
    $tcSrc = Join-Path $SrcDir 'cmake\arm-none-eabi.cmake'
    $tcDst = Join-Path $plugins 'McuPack\cmake'
    if (Test-Path -LiteralPath $tcSrc) {
        New-Item -ItemType Directory -Force -Path $tcDst | Out-Null
        Copy-Item -LiteralPath $tcSrc -Destination $tcDst -Force
        Write-Host "已安装到 $tcDst\arm-none-eabi.cmake" -ForegroundColor Green
    } else {
        Write-Host "未找到 $tcSrc，安装态的生成会被必需资产检查拦下" -ForegroundColor Yellow
    }

    # ninja 不随 Qt/IDE 分发（用户机器没有），tools\ninja-win\ 是我们自己放的——
    # 一并装进插件资源目录，安装态由 GenerationDefaults::resolveNinja 兜底解析。
    $ninjaSrc = Join-Path $SrcDir 'tools\ninja-win\ninja.exe'
    $ninjaDst = Join-Path $plugins 'McuPack\bin'
    if (Test-Path -LiteralPath $ninjaSrc) {
        New-Item -ItemType Directory -Force -Path $ninjaDst | Out-Null
        Copy-Item -LiteralPath $ninjaSrc -Destination $ninjaDst -Force
        Write-Host "已安装到 $ninjaDst\ninja.exe" -ForegroundColor Green
    } else {
        Write-Host "未找到 $ninjaSrc，安装态 Ninja generator 会因缺构建程序失败" -ForegroundColor Yellow
    }

    # P0-3 第二片 b：Run 配置的 runnable() 要这个 CLI，它按 IDE bin 目录找
    # （McuRunConfiguration::debugToolPath 的第 2 条来路）。
    $dbgTool = Join-Path $BuildDir 'src\mcupack_debug.exe'
    $ideBin = Join-Path $QtcRoot 'bin'
    if (Test-Path -LiteralPath $dbgTool) {
        Copy-Item -LiteralPath $dbgTool -Destination $ideBin -Force
        Write-Host "已安装到 $ideBin\mcupack_debug.exe" -ForegroundColor Green
    } else {
        Write-Host "未找到 $dbgTool，F5 会因找不到调试工具被拦（先完整构建一次）" -ForegroundColor Yellow
    }
}
