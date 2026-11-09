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

**来源与许可**：Keil.STM32F1xx_DFP 由 Keil / Arm 发布，随包自带许可声明（`pdsc` 内的 `<license>` 文本）；本夹具仅用于本仓库单测，不随产品分发。

## `cmsis/Include/core_cm3.h`（110 KB）

CMSIS 5.9.0 的 `core_cm3.h`（V5.1.2，2021-06-04），**原文件逐字节复制**，文件头 SPDX 标识 `Apache-2.0` 予以保留。

生成器用例只要求这一颗头（`coreHeader()` 解析为 `core_cm3.h` 时会被拷进工程），不为了它把整包 30 个头都放进来。

## 用例怎么用

- `test_generator`：默认读 `tests/data/packs/mini-f1.pack` + `tests/data/cmsis/Include`；`MCUPACK_F1_PACK` 可覆盖。
- `test_pack_locator`：默认扫 `tests/data/packs`；`MCUPACK_PACK_PATH` 可覆盖。

环境变量只用于“换一份更大的真实 pack 做临时验证”，**默认路径永远能跑**，不再 QSKIP。
