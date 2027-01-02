# 主机桩仿真：把生成工程的 C 代码在 PC 上跑起来（不需要硬件、不需要 Renode、不需要联网）
#
#   .\tests\host_sim\run-sim.ps1 -Project 'E:\work\mcuPlugin\out\board-m3s'
#   .\tests\host_sim\run-sim.ps1 -Project 'E:\work\mcuPlugin\out\board-m3s' -Clock
#   .\tests\host_sim\run-sim.ps1 -Project 'E:\work\mcuPlugin\out\board-m3s' -Uart -Mode fallback
#
# 默认模式：跑 src\main.c，验证「点灯极性与翻转 + 波特率参数 + 端口时钟」。
# -Clock 模式：跑 src\system_clock.c 的两条超时分支（PLL 不锁 / SWS 切不过），
#               断言都回退 HSI 并置降级标志，且第二处超时**必须把 SW 写回 HSI**（M56 回归）。
# -Uart 模式：跑 src\syscalls.c（CRT 同名符号用 /D 改名），断言 mcupack_uart_baud
#               写出的 BRR = 按 CFGR 的 PPRE1 分频后的 APB 时钟（审核问题 7 回归；
#               fallback 场景即「降级后 APB1 仍 ÷2、按主频算差 2 倍」的旧 bug）。
#
# build.ps1 以 ScriptBlock 方式执行本脚本（受限执行策略拦脚本文件），此时：
#   - 退出码经 $LASTEXITCODE 回传（ScriptBlock 里的 exit 会连带终止调用方，实测）；
#   - 脚本目录由调用方经 -ScriptDir 传入（$PSScriptRoot 为空）。
# 直接以 .ps1 文件方式运行时仍走 exit，便于手工使用。
#
# 退出码：0 通过；2 断言失败（见 stderr 的 SIM 行）；3 没跑到 4 个 tick / 没识别到 USART；4 编译失败
param(
    [Parameter(Mandatory = $true)][string]$Project,
    [switch]$Clock,
    [switch]$Uart,
    [switch]$Partition,
    [switch]$PartitionDrv,
    [switch]$PartitionSector,
    [string]$Mode = 'apb2',
    # A53：-PartitionDrv 的驱动变体参数——被测驱动文件名（生成工程 src 下）、
    # 擦除页大小与编程单元（须与生成驱动 RT_PAGE_SIZE/编程单元一致）、额外
    # 编译宏（F1 需 STM32F10X_HD 让 RT_PAGE_SIZE 与 partitions.h 槽距同源）。
    [string]$DrvFile = 'partition_flash_f1.c',
    [int]$DrvPage = 2048,
    [int]$DrvProgUnit = 2,
    [string]$DrvDefs = '',
    # A54：-PartitionSector 的扇区擦系参数——扇区几何（4×SEG1+SEG2+余 SEG3）、
    # SN 位域掩码（F2/F4/GD32F4=31，F7=15）、GD32F4 bank1 SN 重映射、F7 DSB 期望。
    [int]$SecSeg1 = 16384,
    [int]$SecSeg2 = 65536,
    [int]$SecSeg3 = 131072,
    [int]$SecSnMask = 31,
    [int]$SecSnRemap = 0,
    [int]$SecExpectDsb = 0,
    [string]$ScriptDir
)
$ErrorActionPreference = 'Stop'

# 环境里同时存在大小写互为镜像的重复变量（实测：宿主代理软件注入 HTTPS_PROXY +
# https_proxy）时，PS5.1 的 Start-Process 构造环境字典按不区分大小写去重会直接
# ArgumentException（"已添加项。字典中的关键字"）。这里把重复键合并成首次出现的
# 那个——子进程环境语义不变，Start-Process 不再炸。
$seenEnvKeys = @{}
foreach ($envName in @([System.Environment]::GetEnvironmentVariables().Keys)) {
    $envKey = $envName.ToUpperInvariant()
    if ($seenEnvKeys.ContainsKey($envKey)) {
        Remove-Item -LiteralPath ("Env:" + $envName) -ErrorAction SilentlyContinue
    } else {
        $seenEnvKeys[$envKey] = $true
    }
}

$CmdExe = 'C:\Windows\System32\cmd.exe'

# PS5.1 在 EAP=Stop 下把原生 exe stderr 的每一行包成 ErrorRecord 直接终止脚本，
# 2> 文件与 2>&1 | Out-File 两种写法都实测误杀 SIM 信息行；cmd /c 转发又会剥掉
# PS 补的外层引号，重定向路径残缺（"系统找不到指定的路径"）。统一用 Start-Process：
# 重定向发生在 CreateProcess 层，PS 全程不接触 sim 的 stderr 流。
# （下方 cl.exe 步骤仍用 2>&1 | Out-File：成功编译时 stderr 恒为空，实测可行。）
function Invoke-SimExe {
    param([string]$Exe, [string]$ErrFile, [string[]]$ExeArgs = @())
    # 受限沙箱里 Remove-Item 对一个不存在的路径会 fail-closed 抛异常（实测
    # safe-delete path-not-found），而首轮跑本来就没有 stderr 文件——先判存在
    # 再删，避免把"文件本就不存在"误报成致命错误。
    if (Test-Path -LiteralPath $ErrFile) {
        Remove-Item -LiteralPath $ErrFile -ErrorAction SilentlyContinue
    }
    $sp = @{ FilePath = $Exe; NoNewWindow = $true; Wait = $true; PassThru = $true;
             RedirectStandardError = $ErrFile }
    if ($ExeArgs.Count -gt 0) { $sp.ArgumentList = $ExeArgs }
    $proc = Start-Process @sp
    return $proc.ExitCode
}

# ---- 与 build.ps1 一致的 MSVC/SDK 环境（本机注册表 SDK 根目录是坏的，必须手工补 INCLUDE/LIB）----
$VcVars  = 'C:\Program Files\Microsoft Visual Studio\18\Insiders\VC\Auxiliary\Build\vcvars64.bat'
$MsvcVer = '14.44'
$SdkVer  = '10.0.26100.0'
$SdkRoot = 'C:\Program Files (x86)\Windows Kits\10'
$SdkBin  = "$SdkRoot\bin\$SdkVer\x64"

$Here = if (-not [string]::IsNullOrEmpty($ScriptDir)) { $ScriptDir }
        elseif ($PSScriptRoot) { $PSScriptRoot }
        else { Split-Path -Parent $MyInvocation.MyCommand.Path }
$Work = Join-Path $env:TEMP 'mcupack-host-sim'
New-Item -ItemType Directory -Force -Path $Work | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $Work 'obj') | Out-Null

# D44：与 build.ps1 同款——vcvars 三层静默吞改成显式失败，缺环境直接抛不可见错。
# v2.74 补充：build.ps1 以 ScriptBlock 执行本脚本时，vcvars 环境已经导入（INCLUDE/
# LIB 都在）——再跑一遍纯属冗余，而且 vcvars 内部的 reg.exe 探测在受限环境里会被
# 安全策略随机拦截（实测 build.ps1 顶部那遍能过、这里第三遍被拦）。环境齐就跳过。
if ([string]::IsNullOrEmpty($env:INCLUDE) -or [string]::IsNullOrEmpty($env:LIB)) {
    $envLines = & $CmdExe /c "`"$VcVars`" -vcvars_ver=$MsvcVer >nul 2>&1 && set"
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
}   # INCLUDE/LIB 已齐时跳过 vcvars（见上方注释）；SDK 路径补齐幂等，无条件执行
$env:Path    = "$SdkBin;C:\Windows\System32;" + $env:Path
$env:INCLUDE = "$SdkRoot\Include\$SdkVer\ucrt;$SdkRoot\Include\$SdkVer\um;$SdkRoot\Include\$SdkVer\shared;$SdkRoot\Include\$SdkVer\winrt;" + $env:INCLUDE
$env:LIB     = "$SdkRoot\Lib\$SdkVer\um\x64;$SdkRoot\Lib\$SdkVer\ucrt\x64;" + $env:LIB

function Invoke-SimRun {
    if ($Partition) {
        # ---- A50：参数区存储语义（partition_store.c 双槽 / 断电 / 回绕 / 几何保护）----
        # 生成工程 src/partition_store.c 以 /FI sim_partition_defs.h 定义 MCUPACK_HOST_SIM
        # 编译（x86 无 ARM 汇编、无 __attribute__((weak))），与 sim_partition.c 的模拟
        # Flash（VirtualAlloc 固定 0x08000000）和强符号擦写钩子链接成主机可执行。
        $StoreC = Join-Path $Project 'src\partition_store.c'
        if (-not (Test-Path -LiteralPath $StoreC)) { throw "找不到 $StoreC（先跑 mcupack_gen 生成带 PARAM 的工程）" }
        $SrcDir = Join-Path $Project 'src'
        $Defs = Join-Path $Here 'sim_partition_defs.h'

        $Exe = Join-Path $Work 'sim_partition.exe'
        # STM32F10X_HD：F1 工程按高密度 2KB 页取 MCUPACK_RT_SLOT_SIZE（与 F103ZE 一致）
        & cl.exe /nologo /W3 /utf-8 /c "/FI$Defs" '/DSTM32F10X_HD' "/I$SrcDir" "/I$Here" $StoreC "/Fo$Work\obj\store.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-store.log') -Encoding utf8
        $rc1 = $LASTEXITCODE
        & cl.exe /nologo /W3 /utf-8 /c "/FI$Defs" '/DSTM32F10X_HD' "/I$SrcDir" "/I$Here" (Join-Path $Here 'sim_partition.c') "/Fo$Work\obj\simpart.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-simpart.log') -Encoding utf8
        $rc2 = $LASTEXITCODE
        if ($rc1 -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-store.log') | Write-Host }
        if ($rc2 -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-simpart.log') | Write-Host }
        if ($rc1 -ne 0 -or $rc2 -ne 0) { return 4 }
        & cl.exe /nologo "/Fe$Exe" "/Fo$Work\obj\" "$Work\obj\store.obj" "$Work\obj\simpart.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-link.log') -Encoding utf8
        if ($LASTEXITCODE -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-link.log') | Write-Host; return 4 }

        $rc = Invoke-SimExe -Exe $Exe -ErrFile (Join-Path $Work 'run-part.err')
        Get-Content -LiteralPath (Join-Path $Work 'run-part.err') | Write-Host
        return $rc
    }

    if ($PartitionDrv) {
        # ---- A52/A53：F1 与克隆家族生成驱动运行期（寄存器序列经 flash_ctl 控制器模型）----
        # 生成工程原样编译 src/partition_store.c + src/partition_flash_<家族>.c：
        # 驱动的 RT_* 宏在 MCUPACK_HOST_SIM 下只展开寄存器角色 ID，路由到
        # sim_partition_driver.c 的 flash_ctl_* 控制器模型（解锁序列/页擦/BSY 自旋/
        # PGERR/WRPRTERR/1→0），store 直读记录仍走 VirtualAlloc 固定 0x08000000 的
        # 模拟 Flash。克隆家族寄存器名各异（CTLR/FMC_CTL0/FMC->CTRL2/ctrl…），
        # 角色路由让 13 变体共用同一模型；host TU 不 include 厂商器件头。
        $StoreC = Join-Path $Project 'src\partition_store.c'
        $DrvC = Join-Path $Project ('src\' + $DrvFile)
        if (-not (Test-Path -LiteralPath $StoreC)) { throw "找不到 $StoreC（先跑 mcupack_gen 生成带 PARAM 的工程）" }
        if (-not (Test-Path -LiteralPath $DrvC)) { throw "找不到 $DrvC（A53 需要带内置分区 Flash 驱动的工程）" }
        $SrcDir = Join-Path $Project 'src'
        $Defs = Join-Path $Here 'sim_partition_defs.h'

        $Exe = Join-Path $Work 'sim_partition_drv.exe'
        $DrvDefArgs = @()
        if (-not [string]::IsNullOrEmpty($DrvDefs)) { $DrvDefArgs = @("/D$DrvDefs") }
        & cl.exe /nologo /W3 /utf-8 /c "/FI$Defs" @DrvDefArgs "/I$SrcDir" "/I$Here" $StoreC "/Fo$Work\obj\drvstore.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-drvstore.log') -Encoding utf8
        $rc1 = $LASTEXITCODE
        & cl.exe /nologo /W3 /utf-8 /c "/FI$Defs" @DrvDefArgs "/I$SrcDir" "/I$Here" $DrvC "/Fo$Work\obj\drvflash.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-drvflash.log') -Encoding utf8
        $rc2 = $LASTEXITCODE
        & cl.exe /nologo /W3 /utf-8 /c "/FI$Defs" @DrvDefArgs "/DSIM_PAGE=$DrvPage" "/DSIM_PROG_UNIT=$DrvProgUnit" "/I$SrcDir" "/I$Here" (Join-Path $Here 'sim_partition_driver.c') "/Fo$Work\obj\drvmain.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-drvmain.log') -Encoding utf8
        $rc3 = $LASTEXITCODE
        foreach ($pair in @(@($rc1, 'cl-drvstore.log'), @($rc2, 'cl-drvflash.log'), @($rc3, 'cl-drvmain.log'))) {
            if ($pair[0] -ne 0) { Get-Content -LiteralPath (Join-Path $Work $pair[1]) | Write-Host }
        }
        if ($rc1 -ne 0 -or $rc2 -ne 0 -or $rc3 -ne 0) { return 4 }
        & cl.exe /nologo "/Fe$Exe" "/Fo$Work\obj\" "$Work\obj\drvstore.obj" "$Work\obj\drvflash.obj" "$Work\obj\drvmain.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-link.log') -Encoding utf8
        if ($LASTEXITCODE -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-link.log') | Write-Host; return 4 }

        $rc = Invoke-SimExe -Exe $Exe -ErrFile (Join-Path $Work 'run-partdrv.err')
        Get-Content -LiteralPath (Join-Path $Work 'run-partdrv.err') | Write-Host
        return $rc
    }

    if ($PartitionSector) {
        # ---- A54：扇区擦系（F2/F4/F7/GD32F4）生成驱动运行期（寄存器角色 ID 路由）----
        # 生成工程原样编译 src/partition_store.c + src/partition_flash_<家族>.c：
        # 扇区驱动的 RT_* 宏（含 RT_DSB）在 MCUPACK_HOST_SIM 下只展开角色 ID
        # （CR=1 SR=2 KEY=3），路由到 sim_partition_sector_drv.c 的 flash_ctl_*
        # 控制器模型（解锁序列 / SN 扇区擦 / STRT 完成清 STRT / PSIZE 字宽 /
        # EOP+错误位写 1 清 / 1→0 / DSB 计数）；GD32F4 走 SN 反重映射。
        $StoreC = Join-Path $Project 'src\partition_store.c'
        $DrvC = Join-Path $Project ('src\' + $DrvFile)
        if (-not (Test-Path -LiteralPath $StoreC)) { throw "找不到 $StoreC（先跑 mcupack_gen 生成带 PARAM 的工程）" }
        if (-not (Test-Path -LiteralPath $DrvC)) { throw "找不到 $DrvC（A54 需要扇区擦系内置分区 Flash 驱动工程）" }
        $SrcDir = Join-Path $Project 'src'
        $Defs = Join-Path $Here 'sim_partition_defs.h'

        $Exe = Join-Path $Work 'sim_partition_sec_drv.exe'
        & cl.exe /nologo /W3 /utf-8 /c "/FI$Defs" "/I$SrcDir" "/I$Here" $StoreC "/Fo$Work\obj\secstore.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-secstore.log') -Encoding utf8
        $rc1 = $LASTEXITCODE
        & cl.exe /nologo /W3 /utf-8 /c "/FI$Defs" "/I$SrcDir" "/I$Here" $DrvC "/Fo$Work\obj\secflash.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-secflash.log') -Encoding utf8
        $rc2 = $LASTEXITCODE
        & cl.exe /nologo /W3 /utf-8 /c "/FI$Defs" "/DSIM_SEG1=$SecSeg1" "/DSIM_SEG2=$SecSeg2" "/DSIM_SEG3=$SecSeg3" `
            "/DSIM_SN_MASK=$SecSnMask" "/DSIM_SN_REMAP=$SecSnRemap" "/DSIM_EXPECT_DSB=$SecExpectDsb" `
            "/I$SrcDir" "/I$Here" (Join-Path $Here 'sim_partition_sector_drv.c') "/Fo$Work\obj\secmain.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-secmain.log') -Encoding utf8
        $rc3 = $LASTEXITCODE
        foreach ($pair in @(@($rc1, 'cl-secstore.log'), @($rc2, 'cl-secflash.log'), @($rc3, 'cl-secmain.log'))) {
            if ($pair[0] -ne 0) { Get-Content -LiteralPath (Join-Path $Work $pair[1]) | Write-Host }
        }
        if ($rc1 -ne 0 -or $rc2 -ne 0 -or $rc3 -ne 0) { return 4 }
        & cl.exe /nologo "/Fe$Exe" "/Fo$Work\obj\" "$Work\obj\secstore.obj" "$Work\obj\secflash.obj" "$Work\obj\secmain.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-link.log') -Encoding utf8
        if ($LASTEXITCODE -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-link.log') | Write-Host; return 4 }

        $rc = Invoke-SimExe -Exe $Exe -ErrFile (Join-Path $Work 'run-partsec.err')
        Get-Content -LiteralPath (Join-Path $Work 'run-partsec.err') | Write-Host
        return $rc
    }

    if ($Clock) {
        # ---- 时钟失败分支（M56）：跑生成工程的 system_clock.c ----
        $ClockC = Join-Path $Project 'src\system_clock.c'
        if (-not (Test-Path -LiteralPath $ClockC)) { throw "找不到 $ClockC（先跑 mcupack_gen 生成工程）" }

        $Exe = Join-Path $Work 'sim_clock.exe'
        & cl.exe /nologo /W3 /utf-8 /c "/I$Here" $ClockC "/Fo$Work\obj\clock.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-clock.log') -Encoding utf8
        $rc1 = $LASTEXITCODE
        & cl.exe /nologo /W3 /utf-8 /c "/I$Here" (Join-Path $Here 'sim_clock.c') "/Fo$Work\obj\sim_clock.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-simclock.log') -Encoding utf8
        $rc2 = $LASTEXITCODE
        if ($rc1 -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-clock.log') | Write-Host }
        if ($rc2 -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-simclock.log') | Write-Host }
        if ($rc1 -ne 0 -or $rc2 -ne 0) { return 4 }
        & cl.exe /nologo "/Fe$Exe" "/Fo$Work\obj\" "$Work\obj\clock.obj" "$Work\obj\sim_clock.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-link.log') -Encoding utf8
        if ($LASTEXITCODE -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-link.log') | Write-Host; return 4 }

        $rc = Invoke-SimExe -Exe $Exe -ErrFile (Join-Path $Work 'run-clock.err')
        Get-Content -LiteralPath (Join-Path $Work 'run-clock.err') | Write-Host
        return $rc
    }

    if ($Uart) {
        # ---- syscalls 的波特率与发送路径（审核问题 7）：跑生成工程的 syscalls.c ----
        # newlib 的 _write/_read/… 与 MSVC CRT 同名同义不同签名，头文件里没有这些声明
        # （syscalls.c 只 include errno/stdint/sys/stat），所以 /D 改名不撞声明、链接不撞 CRT。
        $UartC = Join-Path $Project 'src\syscalls.c'
        if (-not (Test-Path -LiteralPath $UartC)) { throw "找不到 $UartC（先跑 mcupack_gen 生成工程）" }

        $Exe = Join-Path $Work 'sim_uart.exe'
        & cl.exe /nologo /W3 /utf-8 /c "/I$Here" `
            '/D_write=mcupack_sim_write' '/D_read=mcupack_sim_read' '/D_sbrk=mcupack_sim_sbrk' `
            '/D_close=mcupack_sim_close' '/D_fstat=mcupack_sim_fstat' '/D_isatty=mcupack_sim_isatty' `
            '/D_lseek=mcupack_sim_lseek' '/D_kill=mcupack_sim_kill' '/D_getpid=mcupack_sim_getpid' `
            $UartC "/Fo$Work\obj\uart.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-uart.log') -Encoding utf8
        $rc1 = $LASTEXITCODE
        & cl.exe /nologo /W3 /utf-8 /c "/I$Here" (Join-Path $Here 'sim_uart.c') "/Fo$Work\obj\sim_uart.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-simuart.log') -Encoding utf8
        $rc2 = $LASTEXITCODE
        if ($rc1 -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-uart.log') | Write-Host }
        if ($rc2 -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-simuart.log') | Write-Host }
        if ($rc1 -ne 0 -or $rc2 -ne 0) { return 4 }
        & cl.exe /nologo "/Fe$Exe" "/Fo$Work\obj\" "$Work\obj\uart.obj" "$Work\obj\sim_uart.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-link.log') -Encoding utf8
        if ($LASTEXITCODE -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-link.log') | Write-Host; return 4 }

        $rc = Invoke-SimExe -Exe $Exe -ErrFile (Join-Path $Work 'run-uart.err') -ExeArgs @($Mode)
        Get-Content -LiteralPath (Join-Path $Work 'run-uart.err') | Write-Host
        return $rc
    }

    # v2.46-A：main.c 挪进 src\user\（用户代码区）
    # M49：C++ 变体工程没有 main.c——找 main.cpp 用 /TP 强制按 C++ 编（验证
    # extern "C" guard 真实生效：不包 guard 的跨文件符号声明在 C++ 下链接会炸）
    $MainC = Join-Path $Project 'src\user\main.c'
    $MainCpp = Join-Path $Project 'src\user\main.cpp'
    $isCpp = Test-Path -LiteralPath $MainCpp
    if ($isCpp) {
        $MainC = $MainCpp
    } elseif (-not (Test-Path -LiteralPath $MainC)) {
        throw "找不到 $MainC（先跑 mcupack_gen 生成工程）"
    }

    $Exe = Join-Path $Work 'sim_main.exe'
    # 分两次编译：/D 只作用于生成代码，不能污染 sim_main.c
    $mainLang = if ($isCpp) { '/TP' } else { '/TC' }
    # M49 C++：/Dmain=mcupack_app_main 改名后的 C++ 符号被 mangle（?mcupack_app_main@@YAHXZ），
    # 而 sim_main.c（C TU）按 C 名调用——链接期用 /ALTERNATENAME 把 mangled 名指回 C 名。
    # mangled 串由 main 模板签名 int (void) + cdecl 唯一决定，签名变了会当场链接炸（fail loud）。
    & cl.exe /nologo /W3 /utf-8 /c /Dmain=mcupack_app_main $mainLang "/I$Here" $MainC "/Fo$Work\obj\main.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-main.log') -Encoding utf8
    $rc1 = $LASTEXITCODE
    & cl.exe /nologo /W3 /utf-8 /c "/I$Here" (Join-Path $Here 'sim_main.c') "/Fo$Work\obj\sim_main.obj" 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-sim.log') -Encoding utf8
    $rc2 = $LASTEXITCODE
    if ($rc1 -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-main.log') | Write-Host }
    if ($rc2 -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-sim.log') | Write-Host }
    if ($rc1 -ne 0 -or $rc2 -ne 0) { return 4 }
    # /ALTERNATENAME 是 link 选项，cl 要经 /link 透传；方向=未解析的 C 名=指向 mangled 定义
    $linkExtra = if ($isCpp) { @('/link', '/ALTERNATENAME:mcupack_app_main=?mcupack_app_main@@YAHXZ') } else { @() }
    & cl.exe /nologo "/Fe$Exe" "/Fo$Work\obj\" "$Work\obj\main.obj" "$Work\obj\sim_main.obj" @linkExtra 2>&1 | Out-File -LiteralPath (Join-Path $Work 'cl-link.log') -Encoding utf8
    if ($LASTEXITCODE -ne 0) { Get-Content -LiteralPath (Join-Path $Work 'cl-link.log') | Write-Host; return 4 }

    $rc = Invoke-SimExe -Exe $Exe -ErrFile (Join-Path $Work 'run.err')
    Get-Content -LiteralPath (Join-Path $Work 'run.err') | Write-Host
    return $rc
}

$rc = Invoke-SimRun
if (-not [string]::IsNullOrEmpty($MyInvocation.MyCommand.Path)) {
    # 以脚本文件方式运行：直接设进程退出码
    exit $rc
}
# ScriptBlock 方式（build.ps1）：exit 会终止调用方，回填 $LASTEXITCODE 供其检查
$global:LASTEXITCODE = $rc
