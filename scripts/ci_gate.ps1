#Requires -Version 5.1
# =============================================================================
# D81（2026-12-04）：Gitee Go CI 门禁入口。
# 背景见 .workflow/MasterPipeline.yml：shell@agent 的 runner 默认 shell 在
# Windows 上无官方定论（第三方资料 CMD/PowerShell 两种说法都有），cmd 专属
# 语法（setlocal/%VAR%/errorlevel）在 PowerShell 下整段失效。修法是把所有
# shell 敏感逻辑收进本文件，yml script 只留一行
#   powershell -NoProfile -ExecutionPolicy Bypass -File scripts\ci_gate.ps1
# ——该行在 CMD 与 PowerShell 下逐字符一致、行为一致（都是启动 powershell.exe
# -File），shell 差异被物理消除。variables 注入的环境变量两种 shell 都会传给
# 子进程，本文件统一用 $env:* 读取。
# =============================================================================
$ErrorActionPreference = 'Stop'

if ($env:MCUPACK_SRC) {
    Set-Location $env:MCUPACK_SRC
} else {
    # 兜底：变量没注入时按 yml 默认值（C:\gitee\mcu-pack）
    Set-Location 'C:\gitee\mcu-pack'
}

# EXTRA_ARGS 形如 "-NoCompile -NoSim"（有资产的主机在 yml 里置空串开启全量门）。
# 按空白拆成独立参数再 splat——PowerShell 里 $var 含空格只会作为一个参数整体
# 传递，不拆开会让 build.ps1 的参数解析收到 "-NoCompile -NoSim" 这种非法单参。
$extra = @($env:EXTRA_ARGS -split '\s+' | Where-Object { $_ })

& powershell -NoProfile -ExecutionPolicy Bypass -File .\build.ps1 -Clean -Test @extra
if ($LASTEXITCODE -ne 0) {
    exit 1
}
Write-Host 'BUILD_OK'
