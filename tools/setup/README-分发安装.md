# McuPack 插件 — 分发安装说明

本包是 **Qt Creator MCU 插件（McuPack）** 的自包含分发包。装好后可在 Qt Creator 里新建 MCU 裸机工程（ST / GD32 / Synwit 等 24 份芯片档案）、生成 CMake+Ninja 工程、编译、烧录与 F5 调试。

---

## 1. 目标电脑必须先有的环境（重要）

**一个 DLL 是不够的。** 本插件是 Qt Creator 的 C++ 插件，不是独立 exe。目标机必须满足：

| 依赖 | 要求 | 说明 |
|---|---|---|
| **操作系统** | Windows 10/11 **64 位** | DLL 是 x64（PE32+），32 位系统装不了 |
| **Qt Creator** | **20.0.2（64 位）**，主版本必须是 **20.x** | 插件 import 了 `Core.dll`/`ProjectExplorer.dll`/`Debugger.dll`/`CMakeProjectManager.dll` 等 IDE 内部 DLL，版本必须匹配（CompatVersion 20.0.0）。安装器会强校验主版本 20.x 与 x64，非 20.x / 32 位直接拒绝（退出码 7） |
| **IDE 内置 Qt** | **Qt 6.11.x** | 插件用 Qt 6.11 头文件编译，ABI 必须一致。装完可用安装器 `Check` 探测；不符退出码 3 |
| **VC++ 运行库** | Microsoft Visual C++ 2015-2022 Redistributable (x64) | 提供 `MSVCP140.dll`/`VCRUNTIME140.dll`。多数开发机已有；没有会从 Windows Update 或 VS 安装包获取 |

> Qt Creator 20.0.2 官方安装包已包含上述 IDE、Qt 6.11 与 VC++ 运行库依赖，因此**装好官方 Qt Creator 20.0.2 (x64) 即满足前置条件**。
>
> **不要把 Qt Creator 升级到 20 以外的大版本（如 19/21）后再装本包**。插件是 C++ 二进制插件，不是跨版本通用的配置文件；版本不对时安装器会拒绝，强塞进去的结果就是“装了但向导里没有 MCU 类别”。

**本包自带**（无需目标机准备）：
- `McuPack.dll` — 插件主体
- `Qt6SerialPort.dll` — 串口终端模块（IDE 20.0.2 默认不带，随包装上）
- `mcupack_debug.exe` — F5/Run 的调试 CLI
- `arm-none-eabi.cmake` — 交叉工具链文件
- `ninja.exe` — 构建程序（Qt Creator 不自带）
- CMSIS Core 头（`core_cm3.h` 等 30 个）— 工程生成必需，随包装进插件资源目录
- **pyOCD（`pyocd.exe`，PyInstaller 单文件）** — 默认调试后端，随包装进插件资源 `bin\` 并把该目录注册进**用户 PATH**（卸载时自动移除）。安装后 Qt Creator 重启一次，P5 的 MCU-E030 即消失；ST-Link / CMSIS-DAP / DAPLink 无需再装 pyOCD

**本包不自带、按需要另装**（体积大 / 许可原因）：
- **arm-none-eabi-gcc 交叉编译器**：生成工程后编译要用。可用任意 xpack-arm-none-eabi-gcc（10.3/12.3 已验证），在数据盘解压后把 `bin` 目录填进 Qt Creator 设置，或用插件的设备探测。
- **器件 pack（DFP）**：插件只生成工程结构，不重新分发任何厂商 pack。按向导提示从器件厂商官网下载对应 DFP。
- **OpenOCD / J-Link**：若不用 pyOCD 后端再按需安装；J-Link 装官方包后自动按版本目录探测。

---

## 2. 安装（3 步）

1. **关闭 Qt Creator**（插件不支持热加载）。
2. 解压本 zip 到任意目录（例如 `D:\McuPack-dist\`）。
3. **双击 `McuPackSetup.exe`**（v2.181 起 GUI 安装器，推荐）——自动探测 IDE、校验 20.0.2 x64 + Qt 6.11、显示组件状态，点「安装」即可；卸载/回滚/彻底卸载都在同一个窗口里。无控制台黑窗，图标为绿色芯片；标题带版本号。

也可以**双击 `dist-install.cmd`**（批处理版，等价 `Install`）。看到每个组件打印 `[安装] ... <hash>` 且退出码 0 即成功。

安装完成后启动 Qt Creator，`帮助 → 关于插件` 里应能看到 **MCU Pack** 已勾选加载；新建项目向导左侧出现 **MCU** 类别。

### 指定 IDE 路径（自动探测找不到时）

```cmd
dist-install.cmd Install -IdePath D:\Qt\qtcreator-20.0.2
```

### 先探测不改动

```cmd
dist-install.cmd Check
```

`Check` 会打印 IDE 版本/架构、Qt 版本、每个组件当前是「未安装 / 需更新 / 已是最新」，以及 `payload` 是否齐全——**不写任何文件**。它同时是硬预检：IDE 不是 20.x x64、Qt 不是 6.11.x 或载荷缺件时，会明确失败并返回非零退出码；兼容时返回 0。

**推荐流程**：解压后先 `dist-install.cmd Check`。看到 `IDE 版本 : 20.0.2 (期望 20.x x64)` 且退出码 0，再双击安装。

---

## 3. 更新 / 回滚 / 卸载

```cmd
dist-install.cmd Install              :: 覆盖安装（旧文件自动留 .bak-<批次> 备份）
dist-install.cmd Check                :: 随时探测状态
dist-install.cmd Rollback             :: 回滚到最近一次安装前的备份
dist-install.cmd Uninstall            :: 卸载（保留 .bak-uninstalled-* 可恢复）
dist-install.cmd Uninstall -Purge     :: 彻底删除（含备份）
```

> **PowerShell 窗口里运行必须加 `.\` 前缀**：`.\dist-install.cmd Uninstall -Purge`。PowerShell 默认不从当前目录解析命令，直接敲 `dist-install.cmd` 会报 `CommandNotFoundException`（CMD 窗口无此限制）。

每个被覆盖的文件都按批次号留备份，出问题可精确回滚，不会一装就丢旧版本。

### 退出码

| 码 | 含义 | 处理 |
|---|---|---|
| 0 | 成功（或 Check 预检通过） | 继续 |
| 2 | 未找到兼容 IDE | 装 Qt Creator 20.0.2 x64，或用 `-IdePath` 指定 |
| 3 | Qt 版本不符（非 6.11.x） | 换匹配的 Qt Creator；不要硬装 |
| 4 | IDE 仍在运行 | 完全退出 qtcreator.exe 后重试 |
| 5 | 复制/hash 校验失败或批次参数错误 | 看日志，必要时 `Rollback` |
| 6 | payload 缺件 / 目录不对 | 重新完整解压 zip |
| 7 | IDE 主版本不是 20.x 或不是 x64 | 先清理错误安装，再装到 20.0.2 x64 |

> `Rollback` / `Uninstall` 不校验 IDE 版本，专门用来清理装错版本的残留。

---

## 4. 常见问题

- **双击无反应 / 一闪而过**：右键 `dist-install.cmd` → 以管理员身份运行；或用 CMD 进目录手动执行看输出。
- **PowerShell 里报"无法将 dist-install.cmd 识别为 cmdlet"**：加 `.\` 前缀，即 `.\dist-install.cmd <参数>`；或改用 CMD 窗口。
- **SmartScreen 拦截**：本包未做代码签名（自用/内网可接受）。Windows 提示时点「更多信息 → 仍要运行」。
- **`[失败] IDE 正在运行`**：先完全退出 Qt Creator（含托盘进程）再装。
- **`[失败] IDE 不兼容（退出码 7）`**：目标机 Qt Creator 主版本不是 20.x，或装的是 32 位。本包只匹配 20.0.2 x64（CompatVersion 20.0.0）。先执行 `dist-install.cmd Uninstall -Purge -IdePath <错误IDE目录>` 清理，再装官方 20.0.2 x64。
- **`[失败] IDE 内置 Qt 不符（退出码 3）`**：IDE 内不是 Qt 6.11.x。通常是 Qt Creator 版本不对；换回 20.0.2，换其它版本需重新构建插件。
- **装完向导里没有 MCU 类别**：**先跑 `dist-install.cmd Check`**。
  - 若报退出码 7：DLL 装到了错误版本的 IDE，按上一条清理重装——这是最常见原因。
  - 若 Check 通过：确认 `帮助 → 关于插件` 里 **MCU Pack** 已勾选加载，并检查 `lib\qtcreator\plugins\McuPack.dll` 是否就位；重启 Qt Creator（插件不支持热加载）。
- **生成工程后编译失败**：缺 arm-none-eabi-gcc。装好编译器并在 Qt Creator 设置或工程 CMake 里指向其 `bin` 目录。

---

## 5. 文件校验

打包脚本 `build-dist.ps1` 会在构建时打印每个载荷的 SHA256。安装器在复制前后都会校验哈希，不一致即报错中止，杜绝「半截 DLL」。需要人工核对时用：

```cmd
certutil -hashfile payload\McuPack.dll SHA256
```
