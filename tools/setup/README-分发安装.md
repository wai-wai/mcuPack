# McuPack 插件 — 分发安装说明

本包是 **Qt Creator MCU 插件（McuPack）** 的自包含分发包。装好后可在 Qt Creator 里新建 MCU 裸机工程（ST / GD32 / Synwit 等 24 份芯片档案）、生成 CMake+Ninja 工程、编译、烧录与 F5 调试。

---

## 1. 目标电脑必须先有的环境（重要）

**一个 DLL 是不够的。** 本插件是 Qt Creator 的 C++ 插件，不是独立 exe。目标机必须满足：

| 依赖 | 要求 | 说明 |
|---|---|---|
| **操作系统** | Windows 10/11 **64 位** | DLL 是 x64（PE32+），32 位系统装不了 |
| **Qt Creator** | **20.0.2（64 位）**，建议与开发机一致 | 插件 import 了 `Core.dll`/`ProjectExplorer.dll`/`Debugger.dll`/`CMakeProjectManager.dll` 等 IDE 内部 DLL，版本必须匹配（CompatVersion 20.0.0） |
| **IDE 内置 Qt** | **Qt 6.11.x** | 插件用 Qt 6.11 头文件编译，ABI 必须一致。装完可用安装器 `Check` 探测 |
| **VC++ 运行库** | Microsoft Visual C++ 2015-2022 Redistributable (x64) | 提供 `MSVCP140.dll`/`VCRUNTIME140.dll`。多数开发机已有；没有会从 Windows Update 或 VS 安装包获取 |

> Qt Creator 20.0.2 官方安装包已包含上述 IDE、Qt 6.11 与 VC++ 运行库依赖，因此**装好官方 Qt Creator 20.0.2 (x64) 即满足前置条件**。

**本包自带**（无需目标机准备）：
- `McuPack.dll` — 插件主体
- `Qt6SerialPort.dll` — 串口终端模块（IDE 20.0.2 默认不带，随包装上）
- `mcupack_debug.exe` — F5/Run 的调试 CLI
- `arm-none-eabi.cmake` — 交叉工具链文件
- `ninja.exe` — 构建程序（Qt Creator 不自带）

**本包不自带、按需要另装**（体积大 / 许可原因）：
- **arm-none-eabi-gcc 交叉编译器**：生成工程后编译要用。可用任意 xpack-arm-none-eabi-gcc（10.3/12.3 已验证），在数据盘解压后把 `bin` 目录填进 Qt Creator 设置，或用插件的设备探测。
- **器件 pack（DFP）**：插件只生成工程结构，不重新分发任何厂商 pack。按向导提示从器件厂商官网下载对应 DFP。
- **调试探针驱动**：J-Link / ST-Link / CMSIS-DAP（pyOCD/OpenOCD 支持）按实际硬件安装。

---

## 2. 安装（3 步）

1. **关闭 Qt Creator**（插件不支持热加载）。
2. 解压本 zip 到任意目录（例如 `D:\McuPack-dist\`）。
3. **双击 `dist-install.cmd`**（等价 `Install`）。看到每个组件打印 `[安装] ... <hash>` 且退出码 0 即成功。

安装完成后启动 Qt Creator，`帮助 → 关于插件` 里应能看到 **MCU Pack** 已勾选加载；新建项目向导左侧出现 **MCU** 类别。

### 指定 IDE 路径（自动探测找不到时）

```cmd
dist-install.cmd Install -IdePath D:\Qt\qtcreator-20.0.2
```

### 先探测不改动

```cmd
dist-install.cmd Check
```

`Check` 会打印 IDE 版本、Qt 版本、每个组件当前是「未安装 / 需更新 / 已是最新」，以及 `payload` 是否齐全——**不写任何文件**。

---

## 3. 更新 / 回滚 / 卸载

```cmd
dist-install.cmd Install              :: 覆盖安装（旧文件自动留 .bak-<批次> 备份）
dist-install.cmd Check                :: 随时探测状态
dist-install.cmd Rollback             :: 回滚到最近一次安装前的备份
dist-install.cmd Uninstall            :: 卸载（保留 .bak-uninstalled-* 可恢复）
dist-install.cmd Uninstall -Purge     :: 彻底删除（含备份）
```

每个被覆盖的文件都按批次号留备份，出问题可精确回滚，不会一装就丢旧版本。

---

## 4. 常见问题

- **双击无反应 / 一闪而过**：右键 `dist-install.cmd` → 以管理员身份运行；或用 CMD 进目录手动执行看输出。
- **SmartScreen 拦截**：本包未做代码签名（自用/内网可接受）。Windows 提示时点「更多信息 → 仍要运行」。
- **`[失败] IDE 正在运行`**：先完全退出 Qt Creator（含托盘进程）再装。
- **`[失败] IDE 内置 Qt 不符`**：目标机 Qt Creator 版本不对。本包只匹配 Qt 6.11.x（Qt Creator 20.0.2），换其它版本需重新构建插件。
- **装完向导里没有 MCU 类别**：确认插件已加载（帮助→关于插件），并检查 `lib\qtcreator\plugins\McuPack.dll` 是否就位；重启 Qt Creator。
- **生成工程后编译失败**：缺 arm-none-eabi-gcc。装好编译器并在 Qt Creator 设置或工程 CMake 里指向其 `bin` 目录。

---

## 5. 文件校验

打包脚本 `build-dist.ps1` 会在构建时打印每个载荷的 SHA256。安装器在复制前后都会校验哈希，不一致即报错中止，杜绝「半截 DLL」。需要人工核对时用：

```cmd
certutil -hashfile payload\McuPack.dll SHA256
```
