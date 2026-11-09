# 第三方组件与许可

本仓库自身以 **GPL-3.0-or-later** 发布（全文见 `LICENSE`）。下列组件的版权归各自权利人，
按各自条款使用；本仓库**不含**任何第三方二进制工具，`tools/` 目录由 `.gitignore` 排除。

| 组件 | 位置 | 许可 | 随附副本 |
|---|---|---|---|
| Arm CMSIS 5.9.0 `core_cm3.h`（V5.1.2，2021-06-04） | `tests/data/cmsis/Include/core_cm3.h`（逐字节复制，保留 SPDX 头） | Apache-2.0 | `LICENSES/Apache-2.0.txt` |
| ST STM32F1xx 器件支持（`Keil.STM32F1xx_DFP` 2.4.0 中的 `Keil.STM32F1xx_DFP.pdsc`、`SVD/STM32F103xx.svd`、`Device/Include/stm32f10x.h`） | `tests/data/packs/mini-f1.pack`（重打包为单测夹具，内容未改） | ST SLA0044 Rev5（`stm32f10x.h` 头部指向的 `LICENSE` 文件；SLA0044 允许源码再分发，须保留版权声明与条款） | `tests/data/ST-SLA0044.txt`（自原包逐字节抽出） |

ST 条款要点（SLA0044 Rev5，全文见上表副本）：允许以源码或二进制形式再分发、复制与使用，
**条件是保留版权声明、条款清单与免责声明**，并在再分发时随附条款副本。本仓库对夹具只做
重新打包（zip 容器重写），不改动其中任何文件内容，版权声明保持在原文件内。

## 运行时依赖（不随本仓库分发）

| 组件 | 许可 | 说明 |
|---|---|---|
| Qt 6.11.x / Qt Creator 20.0.2 | LGPLv3 / GPLv3（或商业许可） | 插件以 GPLv3 兼容方式链接 IDE；用户自行安装 |
| arm-none-eabi-gcc | GPLv3 + newlib 各组件许可 | 用户自行安装，`tools/` 不入库 |
| pyOCD | Apache-2.0 | 默认烧录/调试后端，用户 `pip` 安装 |
| OpenOCD | GPL-2.0 | 兜底调试后端；若随包分发需附许可与源码获取方式（当前不分发） |
| J-Link GDB Server | SEGGER 条款 | 用户自行安装 |
| aria2 | GPL-2.0 | 可选下载器，不分发 |

## 变更记录

- 2026-11-09 首次建立：补 `LICENSE`（GPLv3 全文）、`LICENSES/Apache-2.0.txt`、
  `tests/data/ST-SLA0044.txt`，并修正 `tests/data/README.md` 中"不随产品分发"的错误说法
  —— 本仓库托管在公开 Gitee，推送即分发，夹具必须按上表随附条款。
