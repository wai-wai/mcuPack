# -*- coding: utf-8 -*-
# bp_watch.py 的 Python 单测（v2.108 M2/A7）：假 gdb 桩驱动 stop hook、
# await 断点（tracepoint 0x）解析与 made 集合去重。经 ctest 的 bp_watch_py
# 跑，脚本路径由 MCUPACK_BP_WATCH_SRC 环境变量给出（tests/CMakeLists.txt 注入）。
import os
import sys
import types
import unittest


class FakeEvents:
    def __init__(self):
        self.handlers = []

    def connect(self, handler):
        self.handlers.append(handler)


class FakeGdb:
    BP_BREAKPOINT = 1

    def __init__(self, info_output=None, execute_error=None, breakpoint_error=None):
        self.events = types.SimpleNamespace(stop=FakeEvents())
        self.info_output = info_output
        self.execute_error = execute_error
        self.breakpoint_error = breakpoint_error
        self.breakpoints = []

    def execute(self, cmd, to_string=True):
        if self.execute_error:
            raise self.execute_error
        assert cmd == "info breakpoints"
        return self.info_output or ""

    def Breakpoint(self, location, breakpoint_type):
        if self.breakpoint_error:
            raise self.breakpoint_error
        self.breakpoints.append(location)


BP_INFO = """Num     Type           Disp Enb Address    What
1       breakpoint     keep y   0x08000188 in main at src/main.c:8
	info breakpoint 1 : breakpoint already hit 1 time
2       tracepoint     keep y   0x08000186 <blink+6> pending
3       hw-breakpoint  keep y   0x0800018c <delay+2>
4       tracepoint     keep y   <PENDING>  main.c:12
5       tracepoint     keep y   0X08000190 <tick> pending
"""


def load_script(namespace):
    src_path = os.environ["MCUPACK_BP_WATCH_SRC"]
    with open(src_path, "r", encoding="utf-8") as f:
        source = f.read()
    code = compile(source, src_path, "exec")
    exec(code, namespace)


class BpWatchTest(unittest.TestCase):
    def setUp(self):
        self.gdb = FakeGdb(info_output=BP_INFO)
        sys.modules["gdb"] = self.gdb
        self.ns = {"__name__": "bp_watch_under_test"}

    def tearDown(self):
        del sys.modules["gdb"]

    def test_parse_pending_tracepoints(self):
        load_script(self.ns)
        watcher = self.ns["_MCUPACK_BP_WATCHER"]
        addrs = watcher._pending_addrs()
        self.assertEqual(addrs, ["0x08000186", "0X08000190"])

    def test_on_stop_arms_once_and_dedups(self):
        load_script(self.ns)
        watcher = self.ns["_MCUPACK_BP_WATCHER"]
        watcher._on_stop(object())
        self.assertEqual(self.gdb.breakpoints,
                         ["*0x08000186", "*0X08000190"])
        watcher._on_stop(object())
        self.assertEqual(self.gdb.breakpoints,
                         ["*0x08000186", "*0X08000190"])

    def test_execute_failure_returns_empty(self):
        self.gdb.execute_error = RuntimeError("no target")
        load_script(self.ns)
        watcher = self.ns["_MCUPACK_BP_WATCHER"]
        self.assertEqual(watcher._pending_addrs(), [])
        watcher._on_stop(object())
        self.assertEqual(self.gdb.breakpoints, [])

    def test_breakpoint_failure_swallowed(self):
        self.gdb.breakpoint_error = RuntimeError("comparator full")
        load_script(self.ns)
        watcher = self.ns["_MCUPACK_BP_WATCHER"]
        watcher._on_stop(object())  # 不外抛
        self.assertEqual(watcher.made, {"0x08000186", "0X08000190"})

    def test_stop_hook_connected_once_per_exec(self):
        load_script(self.ns)
        load_script(self.ns)  # NameError 守卫：同一命名空间二次执行不重复注册
        self.assertEqual(len(self.gdb.events.stop.handlers), 1)

    def test_real_breakpoints_not_touched(self):
        only_real = ("Num     Type           Disp Enb Address    What\n"
                     "1       breakpoint     keep y   0x08000188 in main\n"
                     "2       hw-breakpoint  keep y   0x0800018c <delay+2>\n")
        self.gdb.info_output = only_real
        load_script(self.ns)
        watcher = self.ns["_MCUPACK_BP_WATCHER"]
        self.assertEqual(watcher._pending_addrs(), [])
        watcher._on_stop(object())
        self.assertEqual(self.gdb.breakpoints, [])


if __name__ == "__main__":
    unittest.main()
