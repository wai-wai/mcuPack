# tests/data —— 单测固定资产

这里的文件是**测试夹具**，不是产品资产：体积已压到最小（合计约 156 KB），保证 clone 后 `ctest` 不需要再下载任何东西。

## `packs/mini-f1.pack`（105 KB）

从 `Keil.STM32F1xx_DFP.2.4.0.pack` 里**只抽三个条目**重新打包而成：

| 条目 | 原大小 | 作用 |
|---|---|---|
| `Keil.STM32F1xx_DFP.pdsc` | 210 788 B | 器件/内存/编译宏/算法（95 个 device，全部保留，未裁剪） |
| `SVD/STM32F103xx.svd` | 867 312 B | 外设中断列表（67 项 → 去重 60） |
| `Device/Include/stm32f10x.h` | 637 444 B | 器件头（生成器会原样拷进 `<工程>/include/`） |

重新生成：

```powershell
python tests/data/make-mini-pack.py
```

（脚本读 `tools\Keil.STM32F1xx_DFP.2.4.0.pack`，源包不进仓库。）

**来源与许可**：Keil.STM32F1xx_DFP 2.4.0 由 Keil / Arm 发布，器件头与 StdPeriph 驱动来自 STMicroelectronics，
`Device/Include/stm32f10x.h` 头部明确指向包内的 `LICENSE` 文件，其条款为 **ST SLA0044 Rev5**
（允许源码再分发，须保留版权声明与条款清单/免责声明）。重新打包不改动任何条目内容，版权声明留在原文件内；
条款全文已随仓库提供于 `tests/data/ST-SLA0044.txt`，汇总见根目录 `THIRD-PARTY.md`。

注意：本仓库托管在**公开 Gitee**，推送即构成分发，因此夹具不能再用"仅内部使用、不随产品分发"作为免责
（旧版本此处写错过，已更正）。若后续要发布安装包，`mini-f1.pack` 不随包分发，仍只留在仓库做单测。

## `cmsis/Include/core_cm3.h`（110 KB）

CMSIS 5.9.0 的 `core_cm3.h`（V5.1.2，2021-06-04），**原文件逐字节复制**，文件头 SPDX 标识 `Apache-2.0` 予以保留。

生成器用例只要求这一颗头（`coreHeader()` 解析为 `core_cm3.h` 时会被拷进工程），不为了它把整包 30 个头都放进来。

## 用例怎么用

- `test_generator`：默认读 `tests/data/packs/mini-f1.pack` + `tests/data/cmsis/Include`；`MCUPACK_F1_PACK` 可覆盖。
- `test_pack_locator`：默认扫 `tests/data/packs`；`MCUPACK_PACK_PATH` 可覆盖。

环境变量只用于“换一份更大的真实 pack 做临时验证”，**默认路径永远能跑**，不再 QSKIP。
