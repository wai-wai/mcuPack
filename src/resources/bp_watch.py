# -*- coding: utf-8 -*-
# 断点自动武装脚本（gdb-py3 专用）：v2.108 M2 从 mcurunconfigurationfactory.cpp
# 的内嵌 C++ 原始串移入资源文件 :/mcupack/bp_watch.py（A7 收尾），运行期落盘到
# <工程>/mcupack/bp_watch.py，随 commandsAfterConnect 以 python 单行注入。
#
# 背景：pyOCD gdbserver 收到目标运行中的 Z1 断点包只登记进 pending 队列，真正
# 写 FPB 被推迟到下一次 halt/resume（flush）——全速运行期间新增的断点永远不
# 命中，直到人工暂停+继续（真机复现 + 源码证实，pyOCD 上游至今未修）。
# 更深一层：QtC 对 C++ 断点一律发 -break-insert -a -f（await 断点），这类断点
# 不出现在 gdb.breakpoints() Python 列表里、也不会随 resume 武装，只有符号
# 事件（load 的 breakpoint_re_set）才会落地——所以会话启动时已存在的断点能
# 命中，运行中新增的永远不命中。
#
# A8（2026-11-18）重构后的职责分工：
#   · 「何时该停目标」——交给 IDE 侧 McuBreakpointArmer：它监听 QtC 断点
#     model 的 rowsInserted，只在「会话在跑 + 目标全速 + 新增断点」时经
#     DebuggerEngine::handleExecInterrupt() 主动停一次。取代旧版每 300ms
#     轮询 info breakpoints 签名 + gdb.execute("interrupt")（真机确认会闪停）。
#   · 「停点把 await 断点落成真断点」——仍由本脚本的 gdb.events.stop hook 做：
#     扫描 info breakpoints 的 tracepoint 地址，逐个 gdb.Breakpoint("*addr")
#     同步写 FPB。这一步只能 gdb Python 做（C++ 无法写 FPB），必须保留。
#   · 「停点后是否续跑」——不再无条件 0.5s continue（旧版会顶掉用户手动
#     暂停），完全交给 IDE 侧按显式策略（autoResume，默认关）在 C++ 执行。
# 结论：本脚本现在只有 stop hook，无定时器、无主动 interrupt、无自动续跑。
# made 集合防止同一地址重复落断点；删除再重建同一地址不重武装属已知边角。
# J-Link/OpenOCD 在 RSP 层直接写比较器，无此问题，只对 pyOCD 注入。
import gdb
import re

_BP_LINE = re.compile(
    r"^\s*(\d+)\s+(tracepoint|breakpoint|hw-breakpoint)\s+(keep|del)\s+([yn])\s+(\S+)\s*(.*)")


class _BpArmWatcher(object):
    def __init__(self):
        self.made = set()
        gdb.events.stop.connect(self._on_stop)

    def _pending_addrs(self):
        # 停点扫描 await 断点地址：tracepoint 类型、地址已落地(0x 开头)。
        # 真断点(breakpoint/hw-breakpoint)不碰，避免同一地址重复武装。
        try:
            out = gdb.execute("info breakpoints", to_string=True)
        except Exception:
            return []
        addrs = []
        for line in out.splitlines():
            m = _BP_LINE.match(line)
            if not m:
                continue
            addr = m.group(5)
            if m.group(2) == "tracepoint" and addr.lower().startswith("0x"):
                addrs.append(addr)
        return addrs

    def _on_stop(self, event):
        # 任何停点（IDE armer 主动停 / 用户手动暂停 / 断点命中）都尝试把
        # 尚未武装的 await 断点落成真断点。不再 interrupt、不再自动 continue。
        try:
            for addr in self._pending_addrs():
                if addr in self.made:
                    continue
                self.made.add(addr)
                try:
                    gdb.Breakpoint("*" + addr, gdb.BP_BREAKPOINT)
                except Exception:
                    pass
        except Exception:
            pass


try:
    _MCUPACK_BP_WATCHER
except NameError:
    _MCUPACK_BP_WATCHER = _BpArmWatcher()
