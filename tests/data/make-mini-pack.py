# -*- coding: utf-8 -*-
"""从本机真实 pack 里抽出单测夹具（只留 pdsc + F103 SVD）。

用法（仓库根目录）：
    python tests/data/make-mini-pack.py

源包 tools\\Keil.STM32F1xx_DFP.2.4.0.pack 不进仓库（见 .gitignore），
产物 tests/data/packs/mini-f1.pack 入库（46 KB）。
"""

import os
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
SRC = os.path.join(REPO, "tools", "Keil.STM32F1xx_DFP.2.4.0.pack")
DST = os.path.join(HERE, "packs", "mini-f1.pack")

KEEP = [
    "Keil.STM32F1xx_DFP.pdsc",        # 器件/内存/宏（95 个 device，不裁剪）
    "SVD/STM32F103xx.svd",            # 外设中断（67 项）
    "Device/Include/stm32f10x.h",     # 器件头（生成器会拷进 <工程>/include/）
]


def main() -> int:
    if not os.path.isfile(SRC):
        raise SystemExit("缺少源包：%s" % SRC)
    os.makedirs(os.path.dirname(DST), exist_ok=True)
    src = zipfile.ZipFile(SRC)
    with zipfile.ZipFile(DST, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as out:
        for name in KEEP:
            out.writestr(name, src.read(name), compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    print("written %s (%d bytes)" % (DST, os.path.getsize(DST)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
