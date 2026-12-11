<?xml version='1.0' encoding='utf-8'?>
<TS version="2.1" language="en_US">
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="383" />
            <source>调试：找不到 MCU Pack 运行配置</source>
            <translation>Debug: no MCU Pack run configuration found</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="388" />
            <source>调试：读不到 mcupack/mcu_project.json：%1</source>
            <translation>Debug: cannot read mcupack/mcu_project.json: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="400" />
            <source>调试：工程里「下载后」选的是「复位运行（纯烧录）」，与 F5 调试会话冲突。请在 Run 页改回「停在 main 断点（调试）」或「仅连接」；纯烧录请用工具菜单或 mcupack_debug --run 命令行。</source>
            <translation>Debug: "Reset and Run (flash only)" is selected under "After Download", which conflicts with the F5 debug session. Set it back to "Break at main (debug)" or "Attach only" on the Run page; for flash-only use the tools menu or the mcupack_debug --run command line.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="422" />
            <source>MCU Debug (%1)</source>
            <translation>MCU Debug (%1)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="440" />
            <source>仅连接模式：不下载、不复位；gdb 连到目标当前状态，可直接看寄存器/手动暂停下断点</source>
            <translation>Attach-only mode: no download, no reset; gdb connects to the target current state. Inspect registers or pause manually to set breakpoints.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="444" />
            <source>运行时间测量已开启：观察窗口加 *(unsigned int*)0xE0001004，两次停点差值 ÷ SystemCoreClock = 秒</source>
            <translation>Cycle measurement enabled: add *(unsigned int*)0xE0001004 to Watchers; (delta between stops) / SystemCoreClock = seconds</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurundebugrecipe.cpp" line="61" />
            <source>调试：找不到 arm-none-eabi-gdb（工具链目录 %1）</source>
            <translation>Debug: arm-none-eabi-gdb not found (toolchain dir %1)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurundebugrecipe.cpp" line="143" />
            <source>未找到 pyOCD 探针序列号，全芯片擦除回退为区域擦除</source>
            <translation>No pyOCD probe serial found; chip erase falls back to sector erase</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurundebugrecipe.cpp" line="195" />
            <source>调试目标 buildKey=%1，镜像=%2，软启动=%3</source>
            <translation>Debug target buildKey=%1, image=%2, soft start=%3</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurundebugrecipe.cpp" line="197" />
            <source>跳过（仅连接）</source>
            <translation>Skipped (attach only)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurundebugrecipe.cpp" line="198" />
            <source>不注入（复位直达）</source>
            <translation>No injection (reset straight to target)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurundebugrecipe.cpp" line="199" />
            <source>注入 SP/PC</source>
            <translation>Inject SP/PC</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurundebugrecipe.cpp" line="227" />
            <source>断点即时生效脚本（pyOCD 运行中下断点）落盘或存在性校验失败，运行中新增断点要等下次暂停才会武装</source>
            <translation>Failed to write or verify the instant-breakpoint script (pyOCD set-while-running); breakpoints added while running only arm at the next pause</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurundebugrecipe.cpp" line="251" />
            <source>外设寄存器视图不可用（不影响调试）：拿不到工程目录</source>
            <translation>Peripheral registers view unavailable (debugging unaffected): cannot get the project directory</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurundebugrecipe.cpp" line="262" />
            <source>外设寄存器视图：SVD 已就绪（%1）。工具条「外设」开关可显隐浮动外设面板；内置 Peripheral Registers 面板仍可右键 → View Groups 选择外设</source>
            <translation>Peripheral registers view: SVD ready (%1). Toggle "Peripherals" on the toolbar to show/hide the floating panel; the built-in Peripheral Registers dock still supports right-click → View Groups</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurundebugrecipe.cpp" line="268" />
            <source>浮动外设面板解析 SVD 失败，内置 Peripheral Registers 不受影响</source>
            <translation>Failed to parse SVD for the floating peripherals panel; built-in Peripheral Registers unaffected</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurundebugrecipe.cpp" line="272" />
            <source>外设寄存器视图不可用（不影响调试）：%1</source>
            <translation>Peripheral registers view unavailable (debugging unaffected): %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurundebugrecipe.cpp" line="311" />
            <source>调试服务器 %1 秒内未报告就绪，仍继续启动调试器。</source>
            <translation>Debug server did not report ready within %1 s; starting the debugger anyway.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurundebugrecipe.cpp" line="328" />
            <source>全芯片擦除（pyocd erase --chip）进行中…</source>
            <translation>Chip erase (pyocd erase --chip) in progress…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="84" />
            <source>器件不在包里</source>
            <translation>Device not in pack</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/pack_updates_dialog.cpp" line="33" />
            <source>%1.%2：已装 %3 → 最新 %4%5</source>
            <translation>%1.%2: installed %3 → latest %4%5</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/mcupack_settings_widget.cpp" line="60" />
            <source>环境与路径</source>
            <translation>Environment and Paths</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/mcupack_settings_widget.cpp" line="61" />
            <source>生成默认</source>
            <translation>Generation Defaults</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/mcupack_settings_widget.cpp" line="62" />
            <source>调试与烧录</source>
            <translation>Debug &amp; Flash</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/mcupack_settings_widget.cpp" line="63" />
            <source>网络与下载</source>
            <translation>Network &amp; Download</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/mcupack_settings_widget.cpp" line="64" />
            <source>诊断与日志</source>
            <translation>Diagnostics &amp; Logs</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/mcupack_settings_widget.cpp" line="163" />
            <source>上一次诊断还在进行，请稍等…</source>
            <translation>Previous diagnosis still running, please wait…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/mcupack_settings_widget.cpp" line="176" />
            <source>诊断中…</source>
            <translation>Diagnosing…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="57" />
            <source>选择目录</source>
            <translation>Select Directory</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="58" />
            <source>选择文件</source>
            <translation>Select File</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="83" />
            <source>本期未实现</source>
            <translation>Not implemented in this release</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="137" />
            <source>界面语言（重启生效）</source>
            <translation>UI language (takes effect after restart)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="140" />
            <source>跟随系统</source>
            <translation>Follow System</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="141" />
            <source>中文</source>
            <translation>Chinese</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="142" />
            <source>English</source>
            <translation>English</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="149" />
            <source>路径</source>
            <translation>Path</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="160" />
            <source>探测</source>
            <translation>Detect</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="161" />
            <source>在常见位置找含 sdk/gcc-* 的目录；找不到就留空手填</source>
            <translation>Looks for a directory containing sdk/gcc-* in common locations; leave empty to fill in manually if none found</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="170" />
            <source>选择工具根目录（其下应有 sdk/ 与 packs/）</source>
            <translation>Select tools root directory (should contain sdk/ and packs/)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="185" />
            <source>工具根目录</source>
            <translation>Tools root directory</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="191" />
            <source>每行一个目录；留空则用 &lt;工具根&gt;/packs 与 &lt;工具根&gt;</source>
            <translation>One directory per line; empty = use &lt;tools root&gt;/packs and &lt;tools root&gt;</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="193" />
            <source>Pack 根目录</source>
            <translation>Pack root directories</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="195" />
            <source>启动时扫描根目录并建器件索引</source>
            <translation>Scan roots at startup and build the device index</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="201" />
            <source>arm-none-eabi 工具链</source>
            <translation>arm-none-eabi toolchain</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="206" />
            <source>目录名里的版本，如 12.3（只用于找 sdk/gcc-&lt;x&gt;）</source>
            <translation>Version in the directory name, e.g. 12.3 (only used to locate sdk/gcc-&lt;x&gt;)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="207" />
            <source>优先工具链版本</source>
            <translation>Preferred toolchain version</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="211" />
            <source>CMSIS Core 头</source>
            <translation>CMSIS Core headers</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="215" />
            <source>外部工具（留空 = 自动探测 PATH）</source>
            <translation>External tools (empty = auto-detect from PATH)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="219" />
            <source>pyOCD（目录）</source>
            <translation>pyOCD (directory)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="222" />
            <source>J-Link（目录）</source>
            <translation>J-Link (directory)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="225" />
            <source>OpenOCD（目录）</source>
            <translation>OpenOCD (directory)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="228" />
            <source>aria2c 路径</source>
            <translation>aria2c path</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="232" />
            <source>运行诊断</source>
            <translation>Run Diagnosis</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="240" />
            <source>点「运行诊断」：验证路径、工具链版本、pack、调试后端；红 = 缺了跑不了，黄 = 部分功能不可用</source>
            <translation>Click "Run Diagnosis" to verify paths, toolchain versions, packs and debug backends; red = blocking, yellow = partial functionality</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="362" />
            <source>默认模板</source>
            <translation>Default template</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="368" />
            <source>晶振 HSE</source>
            <translation>Crystal (HSE)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="374" />
            <source>栈</source>
            <translation>Stack</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="380" />
            <source>堆</source>
            <translation>Heap</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="385" />
            <source>调试优化等级</source>
            <translation>Debug optimization level</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="390" />
            <source>发布优化等级</source>
            <translation>Release optimization level</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="395" />
            <source>C 标准</source>
            <translation>C standard</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="402" />
            <source>语言</source>
            <translation>Language</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="409" />
            <source>printf 串口</source>
            <translation>printf UART</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="413" />
            <source>A5 / E5 / -（- 表示不点灯）</source>
            <translation>A5 / E5 / - (- = no LED)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="414" />
            <source>示例 LED 引脚</source>
            <translation>Example LED pin</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="416" />
            <source>生成后立即 configure + build</source>
            <translation>Configure + build right after generation</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="420" />
            <source>目标目录非空时覆盖</source>
            <translation>Overwrite when target directory is non-empty</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="471" />
            <source>烧录/调试后端</source>
            <translation>Flash/debug backend</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="476" />
            <source>探针优先级</source>
            <translation>Probe priority</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="481" />
            <source>GDB Server 起始端口</source>
            <translation>GDB server base port</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="483" />
            <source>调试时冻结看门狗（IWDG）</source>
            <translation>Freeze watchdog (IWDG) while debugging</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="494" />
            <source>烧录后校验（compare-sections）</source>
            <translation>Verify after flash (compare-sections)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="500" />
            <source>烧录擦除（sector=区域 / chip=全芯片）</source>
            <translation>Flash erase (sector = by region / chip = whole chip)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="505" />
            <source> 秒</source>
            <translation> s</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="506" />
            <source>只烧录超时</source>
            <translation>Flash-only timeout</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="510" />
            <source>运行中加断点自动武装后自动续跑</source>
            <translation>Auto-resume after arming breakpoints set while running</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="512" />
            <source>pyOCD 后端运行中新下的断点需要「暂停→写入闪存断点寄存器→恢复」一次（约半秒的停走闪烁）才生效。默认关：武装后保持暂停；勾上则自动恢复全速运行。仅 pyOCD 后端需要，J-Link/OpenOCD 不受影响。</source>
            <translation>On pyOCD, a breakpoint set while running needs one "halt → write flash breakpoint registers → resume" cycle (about half a second of stop-go flicker) to take effect. Default off: stays paused after arming; checked: resumes running automatically. Only needed for the pyOCD backend; J-Link/OpenOCD are unaffected.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="554" />
            <source>离线模式（不联网、不用镜像）</source>
            <translation>Offline mode (no network, no mirrors)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="561" />
            <source>代理</source>
            <translation>Proxy</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="566" />
            <source>例如 127.0.0.1</source>
            <translation>e.g. 127.0.0.1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="567" />
            <source>代理主机</source>
            <translation>Proxy host</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="571" />
            <source>未填</source>
            <translation>Not set</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="572" />
            <source>代理端口</source>
            <translation>Proxy port</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="585" />
            <source>例如 https://ghfast.top/（空 = 关闭）</source>
            <translation>e.g. https://ghfast.top/ (empty = off)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="586" />
            <source>GitHub 加速前缀</source>
            <translation>GitHub acceleration prefix</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="591" />
            <source>并发下载数</source>
            <translation>Concurrent downloads</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="596" />
            <source> 天</source>
            <translation> days</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="597" />
            <source>缓存保留</source>
            <translation>Keep cache</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="636" />
            <source>日志级别</source>
            <translation>Log level</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="642" />
            <source>日志保留</source>
            <translation>Keep logs</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="656" />
            <source>上次自检结论：
%1</source>
            <translation>Last self-check verdict:
%1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="657" />
            <source>（无）</source>
            <translation>(none)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="34" />
            <source>== 变换说明 ==</source>
            <translation>== Change summary ==</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="52" />
            <source>== 将删除（%1）==</source>
            <translation>== Will delete (%1) ==</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="54" />
            <source>== 将移动，内容一字不改（%1）==</source>
            <translation>== Will move, content unchanged (%1) ==</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="56" />
            <source>== 将写入/重写生成物（%1）==</source>
            <translation>== Will write/rewrite generated files (%1) ==</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="41" />
            <source>pyOCD（默认）</source>
            <translation>pyOCD (default)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="43" />
            <source>OpenOCD（兜底）</source>
            <translation>OpenOCD (fallback)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="178" />
            <source>%1（%2 款）</source>
            <translation>%1 (%2 devices)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1022" />
            <source>该分区</source>
            <translation>This partition</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1023" />
            <source>尾部分区</source>
            <translation>Tail partition</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <source>路径含非 ASCII 字符：中文路径下 ninja/gcc 偶发失败。请换纯英文目录，例如 C:\mcupack-projects。</source>
            <translation>Path contains non-ASCII characters: ninja/gcc fail intermittently under non-ASCII paths. Use an ASCII-only directory, e.g. C:\mcupack-projects.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="43" />
            <source>目录名「%1」以空格或点结尾：Windows 会把它剥掉，构建时路径就对不上了。</source>
            <translation>Directory name "%1" ends with a space or dot: Windows strips it and the build path no longer matches.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="51" />
            <source>路径 %1 个字符，太长：构建产物会再加深几层，会撞 Windows 260 字符上限。请换更短的目录。</source>
            <translation>Path is %1 characters, too long: build artifacts add more depth and will hit the Windows 260-character limit. Use a shorter directory.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="67" />
            <source>路径偏长（%1 个字符），建议换短一些的目录。</source>
            <translation>Path is long (%1 characters); a shorter directory is recommended.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <source>路径里有空格：多数情况没事，个别工具会吃掉引号，编译报错时先怀疑它。</source>
            <translation>Path contains spaces: usually fine, but some tools eat quotes — suspect this first when compilation fails.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="53" />
            <source>%1（未实现：%2）</source>
            <translation>%1 (not implemented: %2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <source>%1（显示/隐藏，关掉后点这里找回）</source>
            <translation>%1 (show/hide; click here to bring back after closing)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/debug_toolbar.cpp" line="342" />
            <source>工具条还原：geo=%1 结果=%2 pos=%3,%4</source>
            <translation>Toolbar restore: geo=%1 result=%2 pos=%3,%4</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/debug_toolbar.cpp" line="349" />
            <source>McuPack：调试工具条已还原上次位置</source>
            <translation>McuPack: debug toolbar restored to last position</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/debug_toolbar.cpp" line="354" />
            <source>McuPack：调试工具条上次位置还原失败，已用默认位置</source>
            <translation>McuPack: failed to restore the debug toolbar last position; default used</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="168" />
            <source>探测全失败</source>
            <translation>Probe detection failed</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="168" />
            <source>探测通过</source>
            <translation>Probe detection passed</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="192" />
            <source>[envFixes] ninja 不存在或为空：%1</source>
            <translation>[envFixes] ninja missing or empty: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <source>[envFixes] 写入 kit 环境改动 %1 条</source>
            <translation>[envFixes] wrote %1 kit environment changes</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="243" />
            <source>[presets] 打不开 CMakePresets.json，跳过接管</source>
            <translation>[presets] cannot open CMakePresets.json, skipping adoption</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="249" />
            <source>[presets] CMakePresets.json 里没有 configurePresets</source>
            <translation>[presets] no configurePresets in CMakePresets.json</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="252" />
            <source>[presets] 发现 %1 个 preset，准备重建构建配置</source>
            <translation>[presets] found %1 presets, rebuilding build configurations</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="273" />
            <source>[presets] 移除旧接管构建配置 %1</source>
            <translation>[presets] removed stale adopted build configuration %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="334" />
            <source>[presets] 接管 %1 → %2（初始参数 %3 条，环境改动 %4 条，构建步骤 %5 个）</source>
            <translation>[presets] adopted %1 → %2 (%3 initial params, %4 env changes, %5 build steps)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="387" />
            <source>[kit] Debugger aspect 修到 %1</source>
            <translation>[kit] debugger aspect healed to %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="407" />
            <source>[kit] 复用已有 kit：%1</source>
            <translation>[kit] reusing existing kit: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <source>[kit] 新建 kit 失败：cc 存在=%1 cmake='%2'</source>
            <translation>[kit] failed to create kit: cc exists=%1 cmake='%2'</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="431" />
            <source>[kit] 工具链注册被拒（rejected list），新建 kit 失败</source>
            <translation>[kit] toolchain registration rejected (rejected list); kit creation failed</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="456" />
            <source>[kit] registerKit 异常：%1</source>
            <translation>[kit] registerKit exception: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="460" />
            <source>[kit] registerKit 未知异常</source>
            <translation>[kit] registerKit unknown exception</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="464" />
            <source>[kit] 新建 kit 成功：%1</source>
            <translation>[kit] kit created: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="484" />
            <source>[attach] 活动 RC 已钉到 McuPack.RunConfig</source>
            <translation>[attach] active run configuration pinned to McuPack.RunConfig</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="520" />
            <source>[attach] 工程解析中，延后接管</source>
            <translation>[attach] project still parsing, adoption deferred</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="536" />
            <source>[attach] 工程已打开，target=%1，开始接管构建配置</source>
            <translation>[attach] project open, target=%1, adopting build configurations</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="537" />
            <source>&lt;空&gt;</source>
            <translation>&lt;empty&gt;</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="541" />
            <source>[attach] 接管完成，耗时 %1 ms</source>
            <translation>[attach] adoption finished in %1 ms</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="603" />
            <source>[openFix] 活动 BC 无构建步骤，重新接管修复</source>
            <translation>[openFix] active build configuration has no build steps, re-adopting to repair</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="209" />
            <source>[rc] 清掉 %1 条不可用运行配置（主应用=%2）</source>
            <translation>[rc] removed %1 unusable run configurations (main app=%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="106" />
            <source>&amp;MCU Pack</source>
            <translation>&amp;MCU Pack</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="112" />
            <source>新建 MCU Pack 工程…</source>
            <translation>New MCU Pack Project…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <source>环境诊断（P0-2）</source>
            <translation>Environment Diagnosis (P0-2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <source>设置…（P0-2）</source>
            <translation>Settings… (P0-2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <source>解析 Pack（P0-1 实测）</source>
            <translation>Parse Pack (P0-1 check)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="184" />
            <source>工具链下载中心…</source>
            <translation>Toolchain Download Center…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="194" />
            <source>检查 Pack 更新…</source>
            <translation>Check Pack Updates…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="201" />
            <source>OTA：更新备用槽…</source>
            <translation>OTA: Update Standby Slot…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="216" />
            <source>调整分区…</source>
            <translation>Adjust Partitions…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="222" />
            <source>调整分区</source>
            <translation>Adjust Partitions</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="223" />
            <source>先打开一个 McuPack 工程（生成过的工程目录里有 mcupack/mcu_project.json）。</source>
            <translation>Open an McuPack project first (generated project dirs contain mcupack/mcu_project.json).</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="234" />
            <source>升级为 Boot + 双 App…</source>
            <translation>Upgrade to Boot + Dual App…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="240" />
            <source>结构升级</source>
            <translation>Structure Upgrade</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="241" />
            <source>先打开一个 McuPack 生成的单 App 工程（工程目录里有 mcupack/mcu_project.json）。</source>
            <translation>Open a single-App project generated by McuPack first (the project dir contains mcupack/mcu_project.json).</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="260" />
            <source>导出诊断包…</source>
            <translation>Export Diagnostic Bundle…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="272" />
            <source>导出诊断包</source>
            <translation>Export Diagnostic Bundle</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="274" />
            <source>Zip 压缩包 (*.zip)</source>
            <translation>Zip archive (*.zip)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="333" />
            <source>写入失败：%1</source>
            <translation>Write failed: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="338" />
            <source>已导出 %1 个文件到：
%2

请确认内容后发送（设置里的敏感项已脱敏）。</source>
            <translation>Exported %1 files to:
%2

Review before sending (sensitive settings are redacted).</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="348" />
            <source>MCU Pack</source>
            <translation>MCU Pack</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="349" />
            <source>上一次环境诊断还在进行，请稍等。</source>
            <translation>Previous environment diagnosis still running, please wait.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="370" />
            <source>MCU Pack 环境诊断</source>
            <translation>MCU Pack Environment Diagnosis</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="387" />
            <source>上一次 Pack 解析还在进行，请稍等。</source>
            <translation>Previous pack parsing still running, please wait.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="392" />
            <source>选择 CMSIS-Pack</source>
            <translation>Select CMSIS-Pack</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="393" />
            <source>CMSIS-Pack (*.pack);;所有文件 (*)</source>
            <translation>CMSIS-Pack (*.pack);;All files (*)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="489" />
            <source>检查 Pack 更新</source>
            <translation>Check Pack Updates</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="494" />
            <source>尚未安装任何 pack。可在向导的 Pack 页或 Pack 商店里安装。</source>
            <translation>No packs installed yet. Install from the wizard Pack page or the Pack Store.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="495" />
            <source>已安装 %1 个 pack，商店索引里没有更新的版本。</source>
            <translation>%1 packs installed; no newer versions in the store index.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="92" />
            <source>十六进制</source>
            <translation>Hexadecimal</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="93" />
            <source>切换：局部变量 / 观察窗口的值按十六进制或十进制显示（十六进制=勾选，外设寄存器不受影响）</source>
            <translation>Toggle: show Locals/Watchers values in hex or decimal (checked = hex; peripheral registers unaffected)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_viewer.cpp" line="59" />
            <source>%1 — 外设寄存器（%2）</source>
            <translation>%1 — Peripheral Registers (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_viewer.cpp" line="134" />
            <source>查看窗口还原 %1：geo=%2 结果=%3 pos=%4,%5</source>
            <translation>View restore %1: geo=%2 result=%3 pos=%4,%5</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_viewer.cpp" line="139" />
            <source>查看窗口 %1：无保存数据，用级联位置</source>
            <translation>View %1: no saved geometry, using cascaded position</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="454" />
            <source>（外设）</source>
            <translation> (peripheral)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/debug_views.cpp" line="440" />
            <source>外设寄存器</source>
            <translation>Peripheral Registers</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/debug_views.cpp" line="443" />
            <source>F5 启动调试后自动载入外设列表</source>
            <translation>Auto-load the peripheral list after F5 starts debugging</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/debug_views.cpp" line="458" />
            <source>外设</source>
            <translation>Peripheral</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/debug_views.cpp" line="459" />
            <source>显示/隐藏外设寄存器面板（展开外设即把它的寄存器挂进观察，收起自动移除）</source>
            <translation>Show/hide the peripheral registers panel (expanding a peripheral attaches its registers to Watchers, collapsing removes them)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/wizard_factory/wizard_factory_adapter.cpp" line="168" />
            <source>[generate] 渲染失败：%1</source>
            <translation>[generate] render failed: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/wizard_factory/wizard_factory_adapter.cpp" line="171" />
            <source>[generate] 渲染成功：%1 个文件</source>
            <translation>[generate] rendered %1 files</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/wizard_factory/wizard_factory_adapter.cpp" line="218" />
            <source>[postGenerate] ensureArmKit 返回空 kit</source>
            <translation>[postGenerate] ensureArmKit returned an empty kit</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/wizard_factory/wizard_factory_adapter.cpp" line="220" />
            <source>[postGenerate] 已挂接工程打开后的 target 接管回调</source>
            <translation>[postGenerate] project-open target adoption callback attached</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/pack_report.cpp" line="16" />
            <source>pack：%1 %2（vendor=%3）</source>
            <translation>pack: %1 %2 (vendor=%3)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/pack_report.cpp" line="18" />
            <source>pdsc：%1（%2 字节）</source>
            <translation>pdsc: %1 (%2 bytes)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/pack_report.cpp" line="19" />
            <source>文件条目：%1</source>
            <translation>file entries: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/pack_report.cpp" line="20" />
            <source>器件数：%1</source>
            <translation>devices: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="182" />
            <source>gdb 输出含失败标记「%1」</source>
            <translation>gdb output contains failure marker "%1"</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <source>没看到 gdb 连上 server 的证据（Remote debugging using …）</source>
            <translation>No evidence of gdb connecting to the server (Remote debugging using …)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="212" />
            <source>没看到 Loading section / Transfer rate，elf 可能没下载</source>
            <translation>No "Loading section / Transfer rate" seen — the ELF was probably not downloaded</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="517" />
            <source>%1认不出的探针类型（%2），无法选 OpenOCD interface 配置</source>
            <translation>%1Unrecognized probe type (%2); cannot pick an OpenOCD interface config</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="521" />
            <source>%1认不出的器件家族（%2），没有对应的 OpenOCD target 配置</source>
            <translation>%1Unrecognized device family (%2); no matching OpenOCD target config</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="611" />
            <source>%1没找到调试服务器可执行文件（%2）</source>
            <translation>%1Debug server executable not found (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="618" />
            <source>器件名为空，无法推导调试目标（mcu_project.json 的 device.name）</source>
            <translation>Device name is empty; cannot derive the debug target (device.name in mcu_project.json)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="647" />
            <source>看门狗冻结：pyOCD 侧要靠 target 的 SVD/device 描述，本版未接线</source>
            <translation>Watchdog freeze: on the pyOCD side this needs the target SVD/device description; not wired up in this version</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="660" />
            <source>J-Link 不认 .pack：flash 算法走 SEGGER 自家库</source>
            <translation>J-Link does not read .pack files: flash algorithms come from the SEGGER library</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="662" />
            <source>J-Link GDB Server 没有 --connect 等价参数，连接模式 %1 仅对 pyOCD 生效</source>
            <translation>J-Link GDB Server has no --connect equivalent; connect mode %1 only applies to pyOCD</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="671" />
            <source>OpenOCD 认不出探针类型 "%1"（可用：cmsis-dap / stlink / jlink）</source>
            <translation>OpenOCD does not recognize probe type "%1" (available: cmsis-dap / stlink / jlink)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="677" />
            <source>%1OpenOCD 暂不支持器件 "%2"（家族→target cfg 映射没有这条）</source>
            <translation>%1OpenOCD does not support device "%2" yet (no family→target cfg mapping for it)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="706" />
            <source>OpenOCD 不吃 .pack：target cfg 按器件家族映射（%1）</source>
            <translation>OpenOCD does not consume .pack files: target cfg mapped from the device family (%1)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="709" />
            <source>OpenOCD 没有 pyOCD --connect 等价参数，连接模式 %1 仅对 pyOCD 生效</source>
            <translation>OpenOCD has no pyOCD --connect equivalent; connect mode %1 only applies to pyOCD</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="969" />
            <source>调试服务器参数不完整</source>
            <translation>Debug server parameters incomplete</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="992" />
            <source>%1端口 %2 被占用，自定义命令行里无法替换端口；请换一个 --port 再试</source>
            <translation>%1Port %2 is occupied and cannot be replaced inside a custom command line; pick another --port and retry</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="1010" />
            <source>GDB 端口 %1 被占用，顺延到 %2</source>
            <translation>GDB port %1 occupied, falling back to %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="1033" />
            <source>%1调试服务器启动失败：%2</source>
            <translation>%1Failed to start the debug server: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="1043" />
            <source>%1调试服务器异常退出</source>
            <translation>%1Debug server exited abnormally</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="1045" />
            <source>%1调试服务器退出（code %2）</source>
            <translation>%1Debug server exited (code %2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="1057" />
            <source>%1调试服务器没能启动</source>
            <translation>%1Debug server did not start</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="1068" />
            <source>%1调试服务器 %2 ms 内没有报 listening 端口</source>
            <translation>%1Debug server reported no listening port within %2 ms</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/diagnostic_bundle.cpp" line="100" />
            <source>注意：本包可能含工程路径与设置，请确认后再对外发送。</source>
            <translation>Note: this bundle may contain project paths and settings; review it before sharing.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/diagnostic_bundle.cpp" line="116" />
            <source>诊断包条目路径非法（需相对路径、正斜杠、无 ..）：%1</source>
            <translation>Invalid diagnostic bundle entry path (must be relative, forward slashes, no ..): %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/diagnostic_bundle.cpp" line="121" />
            <source>诊断包条目名重复：%1</source>
            <translation>Duplicate diagnostic bundle entry name: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/diagnostic_bundle.cpp" line="129" />
            <source>诊断包保留条目名 manifest.txt，不可占用</source>
            <translation>"manifest.txt" is reserved by the diagnostic bundle and cannot be used</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/diagnostic_bundle.cpp" line="147" />
            <source>诊断包缓冲区打开失败</source>
            <translation>Failed to open the diagnostic bundle buffer</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/diagnostic_bundle.cpp" line="160" />
            <source>诊断包压缩结果为空</source>
            <translation>Diagnostic bundle compressed to an empty result</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="54" />
            <source>输出路径不能经过符号链接或目录联接：%1</source>
            <translation>Output path must not pass through a symlink or junction: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="56" />
            <source>输出路径类型冲突：%1</source>
            <translation>Output path type conflict: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="62" />
            <source>输出根目录不存在：%1</source>
            <translation>Output root directory does not exist: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="93" />
            <source>无法创建输出目录：%1</source>
            <translation>Cannot create the output directory: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="123" />
            <source>文件已被外部修改，未撤回：%1</source>
            <translation>File was modified externally; not reverted: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="125" />
            <source>无法撤回新文件：%1</source>
            <translation>Cannot revert the new file: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="129" />
            <source>无法恢复 %1，原文件保存在 %2</source>
            <translation>Cannot restore %1; the original was kept at %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="133" />
            <source>无法移除已创建的目录：%1</source>
            <translation>Cannot remove the created directory: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="139" />
            <source>；回滚未完成，保留恢复目录 %1：%2</source>
            <translation>; rollback incomplete, recovery directory kept at %1: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="140" />
            <source>未指定输出目录</source>
            <translation>No output directory specified</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="386" />
            <source>输出目录非空，未指定 force：%1</source>
            <translation>Output directory not empty and force not specified: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="165" />
            <source>非法输出相对路径：%1</source>
            <translation>Invalid output relative path: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="168" />
            <source>重复的输出路径：%1</source>
            <translation>Duplicate output path: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="182" />
            <source>无法创建生成暂存目录：%1</source>
            <translation>Cannot create the generation staging directory: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="189" />
            <source>暂存文件失败：%1（%2）</source>
            <translation>Failed to stage the file: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="203" />
            <source>输出文件已存在：%1</source>
            <translation>Output file already exists: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="213" />
            <source>备份原文件失败：%1（%2）</source>
            <translation>Failed to back up the original file: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="222" />
            <source>提交生成文件失败：%1（%2）</source>
            <translation>Failed to commit the generated file: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="265" />
            <source>移动后的文件已被外部修改，未撤回：%1</source>
            <translation>Moved file was modified externally; not reverted: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="267" />
            <source>无法撤回移动：%1</source>
            <translation>Cannot undo the move: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="278" />
            <source>新文件已被外部修改，未撤回：%1</source>
            <translation>New file was modified externally; not reverted: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="311" />
            <source>输出根目录不存在或不是目录：%1</source>
            <translation>Output root does not exist or is not a directory: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="321" />
            <source>非法相对路径：%1</source>
            <translation>Invalid relative path: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="336" />
            <source>写入目标不是普通文件：%1</source>
            <translation>Write target is not a regular file: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="344" />
            <source>重复的移动源：%1</source>
            <translation>Duplicate move source: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="347" />
            <source>移动的源不是普通文件：%1</source>
            <translation>Move source is not a regular file: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="349" />
            <source>移动目标已存在，不覆盖用户文件：%1</source>
            <translation>Move target already exists; user files are not overwritten: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="356" />
            <source>删除目标不是普通文件（目录不删）：%1</source>
            <translation>Delete target is not a regular file (directories are never deleted): %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="359" />
            <source>重复的删除路径：%1</source>
            <translation>Duplicate delete path: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="365" />
            <source>同一路径既是移动源又是输出/删除目标：%1</source>
            <translation>Same path is both a move source and an output/delete target: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="369" />
            <source>同一路径既删除又写入：%1</source>
            <translation>Same path is both deleted and written: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="374" />
            <source>无法创建升级暂存目录：%1</source>
            <translation>Cannot create the upgrade staging directory: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="386" />
            <source>暂存新文件失败：%1（%2）</source>
            <translation>Failed to stage the new file: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="412" />
            <source>备份待删文件失败：%1（%2）</source>
            <translation>Failed to back up the file pending deletion: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="422" />
            <source>移动用户文件失败：%1 → %2（%3）</source>
            <translation>Failed to move the user file: %1 → %2 (%3)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/fs/file_writer.cpp" line="448" />
            <source>提交新文件失败：%1（%2）</source>
            <translation>Failed to commit the new file: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="126" />
            <source>已有下载在进行中</source>
            <translation>A download is already in progress</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="132" />
            <source>出于安全考虑只允许 https 下载（%1）</source>
            <translation>For security reasons only https downloads are allowed (%1)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="137" />
            <source>没有可用的下载地址或目标路径为空</source>
            <translation>No download URL available or target path is empty</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="176" />
            <source>已取消</source>
            <translation>Cancelled</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="246" />
            <source>aria2c 进程启动失败</source>
            <translation>Failed to start the aria2c process</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="248" />
            <source>aria2c 进程退出</source>
            <translation>The aria2c process exited</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="252" />
            <source>aria2c 进程提前退出</source>
            <translation>The aria2c process exited prematurely</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="305" />
            <source>aria2 RPC 无响应</source>
            <translation>aria2 RPC not responding</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="309" />
            <source>aria2 RPC 轮询失败</source>
            <translation>aria2 RPC polling failed</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="319" />
            <source>aria2 RPC 错误</source>
            <translation>aria2 RPC error</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="321" />
            <source>aria2 RPC 拒绝请求</source>
            <translation>aria2 RPC rejected the request</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="329" />
            <source>aria2 未返回 gid</source>
            <translation>aria2 returned no gid</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="353" />
            <source>下载超过大小上限（%1 MB）</source>
            <translation>Download exceeds the size limit (%1 MB)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="368" />
            <source>下载失败</source>
            <translation>Download failed</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="416" />
            <source>找不到 aria2c.exe（设置 → 环境与路径 可指定，或放 tools/sdk/aria2/）</source>
            <translation>aria2c.exe not found (set it under Settings → Environment &amp; Paths, or place it in tools/sdk/aria2/)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/aria2_downloader.cpp" line="460" />
            <source>下载失败（aria2c 退出码 %1）</source>
            <translation>Download failed (aria2c exit code %1)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/pack_downloader.cpp" line="118" />
            <source>当前处于离线模式（设置 → 网络与下载）,请关闭离线模式或改用本地文件安装</source>
            <translation>Offline mode is on (Settings → Network &amp; Download); turn it off or install from a local file</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/pack_downloader.cpp" line="128" />
            <source>没有可用的下载地址</source>
            <translation>No download URL available</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/pack_downloader.cpp" line="132" />
            <source>下载目标路径为空</source>
            <translation>Download target path is empty</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/pack_downloader.cpp" line="286" />
            <source>下载失败：%1</source>
            <translation>Download failed: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/pack_downloader.cpp" line="292" />
            <source>下载内容为空</source>
            <translation>Downloaded content is empty</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/pack_downloader.cpp" line="269" />
            <source>无法写入下载文件：%1（%2）</source>
            <translation>Cannot write the downloaded file: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/pack_downloader.cpp" line="402" />
            <source>无法写入分片文件（磁盘空间不足？）</source>
            <translation>Cannot write the chunk file (disk full?)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/net/pack_downloader.cpp" line="437" />
            <source>分片落盘失败</source>
            <translation>Failed to flush the chunk to disk</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_archive.cpp" line="26" />
            <source>pack 打不开或不是合法 zip：%1（status=%2）</source>
            <translation>Pack cannot be opened or is not a valid zip: %1 (status=%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_archive.cpp" line="47" />
            <source>条目数超限：%1 条 &gt; 上限 %2（疑似 zip 条目爆炸）</source>
            <translation>Entry count over the limit: %1 &gt; %2 (possible zip entry bomb)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_archive.cpp" line="60" />
            <source>声明的解压总量超限：&gt; %1 MB（上限 %2 MB，疑似 zip bomb）</source>
            <translation>Declared unpacked size over the limit: &gt; %1 MB (limit %2 MB, possible zip bomb)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_archive.cpp" line="110" />
            <source>pack 未打开</source>
            <translation>Pack is not open</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_archive.cpp" line="118" />
            <source>单条解压大小超限：%1 声明 %2 MB（上限 %3 MB）</source>
            <translation>Single-entry unpacked size over the limit: %1 declares %2 MB (limit %3 MB)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_archive.cpp" line="129" />
            <source>pack 内不存在：%1</source>
            <translation>Not present in the pack: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_archive.cpp" line="154" />
            <source>单条解压大小超限：%1 实际 %2 MB（上限 %3 MB）</source>
            <translation>Single-entry unpacked size over the limit: %1 is actually %2 MB (limit %3 MB)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_archive.cpp" line="162" />
            <source>累计解压总量超限：已读 %1 MB（上限 %2 MB）</source>
            <translation>Total unpacked size over the limit: read %1 MB (limit %2 MB)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_archive.cpp" line="278" />
            <source>拒绝可疑路径：%1</source>
            <translation>Rejected suspicious path: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_archive.cpp" line="284" />
            <source>目标路径越界：%1</source>
            <translation>Target path escapes the destination: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <source>读取失败：%1</source>
            <translation>Read failed: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_archive.cpp" line="296" />
            <source>写文件失败：%1（%2）</source>
            <translation>Failed to write the file: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_archive.cpp" line="298" />
            <source>写入不完整：%1</source>
            <translation>Write incomplete: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_index.cpp" line="39" />
            <source>索引超出大小上限（%1 字节）</source>
            <translation>Index exceeds the size limit (%1 bytes)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_index.cpp" line="51" />
            <source>索引元素数超出上限（%1）</source>
            <translation>Index element count over the limit (%1)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_index.cpp" line="77" />
            <source>索引 XML 解析失败：%1（行 %2）</source>
            <translation>Index XML parse failed: %1 (line %2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_index.cpp" line="84" />
            <source>索引里没有可用的 pack 条目</source>
            <translation>No usable pack entries in the index</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_index.cpp" line="130" />
            <source>未知时间</source>
            <translation>unknown time</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_index.cpp" line="133" />
            <source>%1 分钟前</source>
            <translation>%1 min ago</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_index.cpp" line="136" />
            <source>%1 小时前</source>
            <translation>%1 h ago</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_index.cpp" line="137" />
            <source>%1 天前</source>
            <translation>%1 d ago</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_index.cpp" line="145" />
            <source>无法读取本地索引缓存：%1</source>
            <translation>Cannot read the local index cache: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_index.cpp" line="159" />
            <source>无法写入索引缓存：%1</source>
            <translation>Cannot write the index cache: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_index.cpp" line="164" />
            <source>索引缓存写入失败：%1</source>
            <translation>Failed to write the index cache: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_locator.cpp" line="24" />
            <source>%1 %2（%3 器件）</source>
            <translation>%1 %2 (%3 devices)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_locator.cpp" line="31" />
            <source>%1 %2  vendor=%3  器件=%4  %5%6</source>
            <translation>%1 %2  vendor=%3  devices=%4  %5%6</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_locator.cpp" line="36" />
            <source>（pdsc 由 %1 解出）</source>
            <translation>(pdsc parsed from %1)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_locator.cpp" line="82" />
            <source>%1 不是目录；</source>
            <translation>%1 is not a directory; </translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_locator.cpp" line="103" />
            <source>无法打开</source>
            <translation>cannot open</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_locator.cpp" line="110" />
            <source>包内无 .pdsc</source>
            <translation>no .pdsc inside the pack</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_locator.cpp" line="118" />
            <source>pdsc 读取为空</source>
            <translation>pdsc read is empty</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_locator.cpp" line="135" />
            <source>该包不含器件描述（驱动/中间件包）</source>
            <translation>The pack has no device descriptions (driver/middleware pack)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="132" />
            <source>pack 不存在：%1</source>
            <translation>Pack does not exist: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_locator.cpp" line="187" />
            <source>包内无 .pdsc：%1</source>
            <translation>No .pdsc inside the pack: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="26" />
            <source>
... (截断)</source>
            <translation>
... (truncated)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="156" />
            <source>pyocd list 退出码 %1</source>
            <translation>pyocd list exit code %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="175" />
            <source>认不出 pyocd list 的输出（既没有表头也没有「无探针」提示）</source>
            <translation>Unrecognized pyocd list output (neither a table header nor a "no probes" hint)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="191" />
            <source>J-Link Commander 退出码 %1：%2</source>
            <translation>J-Link Commander exit code %1: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="382" />
            <source>%1: 失败 —— %2</source>
            <translation>%1: failed — %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="384" />
            <source>%1: 没有可用探针%2</source>
            <translation>%1: no probes available%2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="385" />
            <source>（工具明确报告 0 个）</source>
            <translation> (the tool explicitly reported 0)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="387" />
            <source>%1: %2 个探针</source>
            <translation>%1: %2 probes</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="631" />
            <source>无法创建 J-Link 命令脚本（临时目录不可写）</source>
            <translation>Cannot create the J-Link command script (temp directory not writable)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="642" />
            <source>未配置可执行文件</source>
            <translation>No executable configured</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="654" />
            <source>未找到 %1</source>
            <translation>%1 not found</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="666" />
            <source>%1 没能跑起来（未安装 / 不在 PATH / 超时）</source>
            <translation>%1 could not run (not installed / not on PATH / timed out)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="694" />
            <source>合计: %1 个探针</source>
            <translation>Total: %1 probes</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_selector.cpp" line="59" />
            <source>其他</source>
            <translation>Other</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_selector.cpp" line="102" />
            <source>探针扫描失败：%1</source>
            <translation>Probe scan failed: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_selector.cpp" line="104" />
            <source>本机没有插探针（工具都正常回答了“没有”）</source>
            <translation>No probes plugged in (the tools all answered "none")</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_selector.cpp" line="106" />
            <source>%1；另有 %2 个后端扫描失败</source>
            <translation>%1; %2 more backend scan(s) failed</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_selector.cpp" line="107" />
            <source>本机没有插探针</source>
            <translation>No probes plugged in</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_selector.cpp" line="109" />
            <source>列出了探针但没有一个带序列号，无法按 D30 选择</source>
            <translation>Probes listed but none carries a serial number; cannot select per D30</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_selector.cpp" line="124" />
            <source>按上次使用的序列号选中</source>
            <translation>Selected by the last-used serial number</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_selector.cpp" line="129" />
            <source>上次用的序列号 %1 这次不在位</source>
            <translation>Last-used serial number %1 is not present this time</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_selector.cpp" line="140" />
            <source>按优先级选中（%1 优先）</source>
            <translation>Selected by priority (%1 first)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_selector.cpp" line="142" />
            <source>；上次用的序列号不在位</source>
            <translation>; last-used serial number not present</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_selector.cpp" line="151" />
            <source>没有匹配的探针类型，取第一个列出的</source>
            <translation>No probe of the matching type; taking the first listed one</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/serial/serial_link.cpp" line="24" />
            <source>%1串口设备不存在（可能已拔出）</source>
            <translation>%1Serial device does not exist (unplugged?)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/serial/serial_link.cpp" line="27" />
            <source>%1无法打开串口：权限被拒绝（被其他程序占用？）</source>
            <translation>%1Cannot open the serial port: permission denied (in use by another program?)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/serial/serial_link.cpp" line="30" />
            <source>%1串口已被打开</source>
            <translation>%1Serial port already open</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/serial/serial_link.cpp" line="33" />
            <source>串口写入错误</source>
            <translation>Serial write error</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/serial/serial_link.cpp" line="35" />
            <source>串口读取错误</source>
            <translation>Serial read error</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/serial/serial_link.cpp" line="37" />
            <source>%1串口资源错误（设备可能已拔出）</source>
            <translation>%1Serial resource error (device may have been unplugged)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/serial/serial_link.cpp" line="40" />
            <source>串口不支持该操作</source>
            <translation>The serial port does not support this operation</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/serial/serial_link.cpp" line="42" />
            <source>%1串口操作超时</source>
            <translation>%1Serial operation timed out</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/serial/serial_link.cpp" line="45" />
            <source>串口未打开</source>
            <translation>Serial port not open</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/serial/serial_link.cpp" line="50" />
            <source>未知串口错误</source>
            <translation>Unknown serial error</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/serial/serial_link.cpp" line="93" />
            <source>串口读写出错，已自动重连 %1 @%2</source>
            <translation>Serial I/O error; reconnected automatically to %1 @%2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/serial/serial_link.cpp" line="118" />
            <source>%1串口设备已消失（已拔出）</source>
            <translation>%1Serial device has disappeared (unplugged)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/toolchain_probe.cpp" line="53" />
            <source>(未取到)</source>
            <translation>(not captured)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/toolchain_probe.cpp" line="64" />
            <source>缺程序    : </source>
            <translation>missing   : </translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/toolchain_probe.cpp" line="66" />
            <source>降级      : </source>
            <translation>degraded  : </translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/toolchain_probe.cpp" line="67" />
            <source>结论      : </source>
            <translation>verdict   : </translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/toolchain_probe.cpp" line="67" />
            <source>可用</source>
            <translation>available</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/toolchain_probe.cpp" line="67" />
            <source>不可用</source>
            <translation>unavailable</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/toolchain_probe.cpp" line="191" />
            <source>无 nano.specs：退回全量 newlib，Flash 占用变大（可编译，需提示）</source>
            <translation>No nano.specs: falls back to full newlib; Flash footprint grows (compiles, worth a hint)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/toolchain_probe.cpp" line="193" />
            <source>无 nosys.specs：改用模板自带的 syscalls.c 顶上（附录 I.7）</source>
            <translation>No nosys.specs: the template's own syscalls.c takes over (Appendix I.7)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/toolchain_probe.cpp" line="196" />
            <source>nano.specs 在，但 libm_nano.a 缺失：浮点运算会拉入全量 libm</source>
            <translation>nano.specs present but libm_nano.a missing: float math pulls in the full libm</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/toolchain_probe.cpp" line="200" />
            <source>nano.specs 与 nosys.specs 都没有：编译能过但链接会缺 _write 等符号</source>
            <translation>Neither nano.specs nor nosys.specs: it compiles but the link misses _write and friends</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="1204" />
            <source>[log] 调试服务器输出不是 UTF-8，本会话按本地代码页解码</source>
            <translation>[log] Debug server output is not UTF-8; decoding with the local code page for this session</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_archive.cpp" line="144" />
            <source>QZipReader 解不出 %1，且系统里找不到可用的解压工具（tar / bsdtar / 7z）</source>
            <translation>QZipReader cannot unpack %1 and no usable unpacker (tar / bsdtar / 7z) found on the system</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="148" />
            <source>pyocd list 异常退出（退出码 %1），输出被截断；探针按已收到的内容识别</source>
            <translation>pyocd list exited abnormally (exit code %1); output truncated — probes identified from what was received</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/toolchain_probe.cpp" line="175" />
            <source>无 gdb：只能编译+烧录，不能调试</source>
            <translation>no gdb: build+flash only, no debugging</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/toolchain_probe.cpp" line="176" />
            <source>无 size：产物体积只能靠 objdump 粗估</source>
            <translation>no size: image size can only be estimated via objdump</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/toolchain_probe.cpp" line="177" />
            <source>无 objcopy：生成不了 .hex/.bin</source>
            <translation>no objcopy: cannot generate .hex/.bin</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="177" />
            <source>[警告]</source>
            <translation>[warning]</translation>
        </message>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="178" />
            <source>没探测到工具根：请手动选择包含 &lt;b&gt;sdk/gcc-*/bin/arm-none-eabi-gcc.exe&lt;/b&gt; 的目录</source>
            <translation>No tools root detected: manually select the directory containing &lt;b&gt;sdk/gcc-*/bin/arm-none-eabi-gcc.exe&lt;/b&gt;</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="194" />
            <source>[envFixes] 合并后 kit 环境改动 %1 条</source>
            <translation>[envFixes] merged kit environment changes: %1 item(s)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="161" />
            <source>；</source>
            <translation>; </translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_archive.cpp" line="36" />
            <source>%1：%2</source>
            <translation>%1: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_locator.cpp" line="23" />
            <source>%1（%2）</source>
            <translation>%1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="389" />
            <source>（%1）</source>
            <translation> (%1)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="48" />
            <source>警告</source>
            <translation>Warning</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="50" />
            <source>错误</source>
            <translation>Error</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="57" />
            <source>[%1] %2：%3</source>
            <translation>[%1] %2: %3</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="86" />
            <source>结论：%1 个错误，%2 个警告。%3</source>
            <translation>Conclusion: %1 error(s), %2 warning(s). %3</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="89" />
            <source>可以生成工程。</source>
            <translation>Ready to generate the project.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="90" />
            <source>先修掉错误项再生成。</source>
            <translation>Fix the error items first, then generate.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="129" />
            <source>未设置（设置项 McuPack/paths/toolsRoot 或环境变量 MCUPACK_TOOLS_ROOT）；pack/gcc/cmsis 的默认值无从推导</source>
            <translation>Not set (setting McuPack/paths/toolsRoot or environment variable MCUPACK_TOOLS_ROOT); defaults for pack/gcc/cmsis cannot be derived</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="133" />
            <source>%1目录不存在：%2</source>
            <translation>%1Directory does not exist: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="143" />
            <source>%1没有任何 pack 根目录；生成器拿不到器件事实</source>
            <translation>%1No pack root directories; the generator cannot obtain device facts</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="159" />
            <source>%1不存在：%2</source>
            <translation>%1Does not exist: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="164" />
            <source>目录可访问，但没找到 *.pack：%1</source>
            <translation>Directory is accessible but contains no *.pack: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="168" />
            <source>%1 个目录，%2 个 .pack</source>
            <translation>%1 director(y/ies), %2 .pack file(s)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="187" />
            <source>%1未探测到；请指定 gcc 根目录（其下有 bin/ 与 arm-none-eabi/）</source>
            <translation>%1Not detected; specify the gcc root directory (containing bin/ and arm-none-eabi/)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="191" />
            <source>%1缺少 bin/arm-none-eabi-gcc.exe：%2</source>
            <translation>%1Missing bin/arm-none-eabi-gcc.exe: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="195" />
            <source>版本未取到</source>
            <translation>Version not obtained</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="199" />
            <source> · %1</source>
            <translation> · %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="202" />
            <source>%1%2（%3）</source>
            <translation>%1%2 (%3)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="206" />
            <source>工具链程序完整性</source>
            <translation>Toolchain program completeness</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="209" />
            <source>必需程序齐全（%1 个：cc/cxx/ar/ld/objcopy/size）</source>
            <translation>All required programs present (%1: cc/cxx/ar/ld/objcopy/size)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="211" />
            <source>缺少：%1</source>
            <translation>Missing: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="217" />
            <source>nano.specs 有</source>
            <translation>nano.specs present</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="217" />
            <source>nano.specs 缺</source>
            <translation>nano.specs missing</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="218" />
            <source>nosys.specs 有</source>
            <translation>nosys.specs present</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="218" />
            <source>nosys.specs 缺</source>
            <translation>nosys.specs missing</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="221" />
            <source>newlib 能力（生成器据此开关）</source>
            <translation>newlib capabilities (the generator switches on these)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <source>未设置（M4 内核的工程会用到 core_cm4.h）</source>
            <translation>Not set (core_cm4.h is needed by M4-core projects)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="236" />
            <source>目录里没有 core_cm3.h：%1</source>
            <translation>No core_cm3.h in the directory: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="248" />
            <source>PATH、工具目录与插件资源里都没有 ninja.exe；generator 为 Ninja 时会失败</source>
            <translation>ninja.exe not found in PATH, tool directories or plugin resources; generation fails when the generator is Ninja</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="254" />
            <source>PATH 里没有 cmake；生成后无法一键构建</source>
            <translation>cmake not in PATH; one-click build after generation is unavailable</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="284" />
            <source>未找到（默认烧录后端）；可用 pip 安装或指定目录</source>
            <translation>Not found (default flashing backend); install via pip or specify a directory</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="286" />
            <source>未找到（J-Link 探针需要它；只影响该后端）</source>
            <translation>Not found (required by J-Link probes; only affects that backend)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="288" />
            <source>未找到（兜底后端）</source>
            <translation>Not found (fallback backend)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="290" />
            <source>未找到（下载器；缺了走 Qt 原生下载）</source>
            <translation>Not found (downloader; without it Qt native download is used)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="336" />
            <source>没有可用的枚举工具（pyOCD / J-Link 都没装）</source>
            <translation>No enumeration tool available (neither pyOCD nor J-Link installed)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="339" />
            <source>调试探针（真枚举）</source>
            <translation>Debug probes (real enumeration)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="341" />
            <source>%1 个：%2</source>
            <translation>%1: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="342" />
            <source>（上电并接好 SWD 后再试）</source>
            <translation>(power the board and connect SWD, then retry)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/executable_locator.cpp" line="31" />
            <source>构建目标产物：%1</source>
            <translation>Build target artifact: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/executable_locator.cpp" line="32" />
            <source>构建产物：%1</source>
            <translation>Build artifact: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/executable_locator.cpp" line="34" />
            <source>还没构建产物（%1）；先 Build 一次</source>
            <translation>No build artifact yet (%1); run Build first</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/installed_packs.cpp" line="58" />
            <source>无法读取已装索引：%1</source>
            <translation>Cannot read the installed index: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/installed_packs.cpp" line="64" />
            <source>已装索引格式损坏：%1</source>
            <translation>Installed index is corrupted: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/installed_packs.cpp" line="87" />
            <source>无法写入已装索引：%1</source>
            <translation>Cannot write the installed index: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/installed_packs.cpp" line="95" />
            <source>已装索引写入失败：%1</source>
            <translation>Failed to write the installed index: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/installed_packs.cpp" line="117" />
            <source>无法锁定已装索引（另一个安装正在进行？）</source>
            <translation>Cannot lock the installed index (another installation in progress?)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/mcu_project_file.cpp" line="106" />
            <source>%1 非法：%2；期望 %3..%4 的整数（缺该键时用默认 %5）</source>
            <translation>%1 is invalid: %2; expected an integer in %3..%4 (default %5 when the key is absent)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/mcu_project_file.cpp" line="114" />
            <source>不是数字（读到 "%1"）</source>
            <translation>Not a number (read "%1")</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/mcu_project_file.cpp" line="117" />
            <source>读到 %1</source>
            <translation>Read %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/mcu_project_file.cpp" line="119" />
            <source>读到 %1，小于下限</source>
            <translation>Read %1, below the lower bound</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/mcu_project_file.cpp" line="129" />
            <source>打不开 %1</source>
            <translation>Cannot open %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/mcu_project_file.cpp" line="141" />
            <source>JSON 解析失败（偏移 %1）：%2</source>
            <translation>JSON parse failed (offset %1): %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/mcu_project_file.cpp" line="147" />
            <source>顶层不是对象</source>
            <translation>Top level is not an object</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/mcu_project_file.cpp" line="158" />
            <source>不是 mcupack/1 或 mcupack/2（读到 "%1"）</source>
            <translation>Not mcupack/1 or mcupack/2 (read "%1")</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/mcu_project_file.cpp" line="172" />
            <source>device.name 为空（生成的 json 不完整）</source>
            <translation>device.name is empty (generated json is incomplete)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/mcu_project_file.cpp" line="178" />
            <source>顶层 projectName 为空（v2.22 之前生成的旧工程，用当前生成器重生成一次）</source>
            <translation>Top-level projectName is empty (a legacy project generated before v2.22; regenerate it with the current generator)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/mcu_project_file.cpp" line="318" />
            <source>写不开 %1</source>
            <translation>Cannot open %1 for writing</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/mcu_project_file.cpp" line="325" />
            <source>提交 %1 失败</source>
            <translation>Failed to commit %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/pack_store_task.cpp" line="112" />
            <source>安装已取消</source>
            <translation>Installation cancelled</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/pack_store_task.cpp" line="142" />
            <source>正在下载 %1…</source>
            <translation>Downloading %1…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/pack_store_task.cpp" line="163" />
            <source>没有指定下载地址或本地 pack 文件</source>
            <translation>Neither a download URL nor a local pack file was specified</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="145" />
            <source>未知模板</source>
            <translation>Unknown template</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="149" />
            <source>%1 模板本期未实现：%2</source>
            <translation>%1 template is not implemented in this release: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="157" />
            <source>打不开 pack：%1</source>
            <translation>Cannot open the pack: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="162" />
            <source>pack 里没有 .pdsc：%1</source>
            <translation>No .pdsc in the pack: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="170" />
            <source>该 pack 不含器件描述（驱动/中间件包），无法生成工程</source>
            <translation>This pack contains no device descriptions (driver/middleware pack); a project cannot be generated</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="171" />
            <source>pdsc 解析失败：%1</source>
            <translation>pdsc parse failed: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="176" />
            <source>pack 里没有器件 %1（已按器件名/订购型号/前缀三级匹配）</source>
            <translation>Device %1 not found in the pack (matched by device name / ordering part number / prefix)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="184" />
            <source>订购型号 %1 按前缀匹配到器件 %2</source>
            <translation>Ordering part number %1 matched device %2 by prefix</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="219" />
            <source>%1 模板不支持该器件：%2</source>
            <translation>%1 template does not support this device: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="232" />
            <source>器件 %1 没有匹配的内核档案，无法生成</source>
            <translation>Device %1 has no matching core profile; cannot generate</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="242" />
            <source>%1%2 模板的必需资产缺失，拒绝生成：
  - %3</source>
            <translation>%1required assets of the %2 template are missing; generation refused:
  - %3</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="254" />
            <source>pdsc 的 compile define 含非法字符，拒绝生成：%1</source>
            <translation>The pdsc compile define contains illegal characters; generation refused: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="260" />
            <source>设备头文件名含非法字符，拒绝生成：%1</source>
            <translation>The device header file name contains illegal characters; generation refused: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="266" />
            <source>ledPort 只支持 %1（当前内核档案的 GPIO），留空或“-”表示不点灯；当前：%2</source>
            <translation>ledPort supports only %1 (GPIOs of the current core profile); leave empty or "-" to disable the LED; current: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="271" />
            <source>ledPin 必须在 0~15（当前：%1）</source>
            <translation>ledPin must be 0~15 (current: %1)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="280" />
            <source>非法工程名：%1。只允许英文字母、数字、下划线、连字符和点，不能以点开头或结尾，也不能使用系统保留名。</source>
            <translation>Invalid project name: %1. Only letters, digits, underscores, hyphens and dots are allowed; it must not start or end with a dot and must not be a reserved system name.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="112" />
            <source>设备头里抽不出 IRQn_Type（%1），中断向量退回 SVD。</source>
            <translation>Cannot extract IRQn_Type from the device header (%1); interrupt vectors fall back to SVD.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="113" />
            <source>枚举缺失</source>
            <translation>Missing enum</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="116" />
            <source>pack 内找不到设备头 %1，中断向量退回 SVD。</source>
            <translation>Device header %1 not found in the pack; interrupt vectors fall back to SVD.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="125" />
            <source>SVD 没抽到中断（%1）：%2</source>
            <translation>SVD yielded no interrupts (%1): %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="128" />
            <source>pdsc 未给出 SVD，startup 只有 16 个系统异常</source>
            <translation>The pdsc provides no SVD; startup keeps only the 16 system exceptions</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="157" />
            <source>RAM 覆写 0x%1 不小于器件 RAM 0x%2，已按 pack 默认走（只允许缩小）</source>
            <translation>RAM override 0x%1 is not smaller than the device RAM 0x%2; the pack default is used (only shrinking is allowed)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="174" />
            <source>器件 %1 没有第二块 RAM（IRAM2/CCM），RAM2 勾选被忽略</source>
            <translation>Device %1 has no second RAM (IRAM2/CCM); the RAM2 option is ignored</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="186" />
            <source>分区布局不合法：%1</source>
            <translation>Invalid partition layout: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="194" />
            <source>生成链接脚本失败：%1</source>
            <translation>Failed to generate the linker script: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="232" />
            <source>工具链没有 nano.specs：preset 里 MCU_USE_NANO=OFF（退回全量 newlib）</source>
            <translation>Toolchain has no nano.specs: MCU_USE_NANO=OFF in the preset (falls back to full newlib)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="234" />
            <source>工具链没有 nosys.specs：preset 里 MCU_USE_NOSYS=OFF（靠模板自带 syscalls.c）</source>
            <translation>Toolchain has no nosys.specs: MCU_USE_NOSYS=OFF in the preset (relies on the template's syscalls.c)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="236" />
            <source>工具链缺程序：%1</source>
            <translation>Toolchain is missing programs: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="293" />
            <source>用户宏 %1 含非法字符，已忽略（只允许 NAME 或 NAME=VALUE）</source>
            <translation>User define %1 contains illegal characters and was ignored (only NAME or NAME=VALUE allowed)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="304" />
            <source>用户宏 %1 与器件/模板宏重复，已合并为一</source>
            <translation>User define %1 duplicates a device/template define; merged into one</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_plan.cpp" line="316" />
            <source>警告等级 %1 认不出（可用 none/normal/all/werror），已回落 all</source>
            <translation>Warning level %1 unrecognized (available: none/normal/all/werror); fell back to all</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="313" />
            <source>头目录 %1 含非法字符，已忽略</source>
            <translation>Include directory %1 contains illegal characters and was ignored</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="69" />
            <source>勾选的外设 %1 不在外设目录里，已跳过</source>
            <translation>Selected peripheral %1 is not in the peripheral catalog and was skipped</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="73" />
            <source>SPL 模板没有 %1（%2），已跳过</source>
            <translation>SPL template lacks %1 (%2); skipped</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="88" />
            <source>pack 条目 %1 文件名不合法，已忽略</source>
            <translation>Pack entry %1 has an invalid file name and was ignored</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="96" />
            <source>SPL 源读取失败：%1（%2）</source>
            <translation>Failed to read the SPL source: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="130" />
            <source>读 Cube 头失败：%1</source>
            <translation>Failed to read the Cube header: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="140" />
            <source>读 Cube Legacy 头失败：%1</source>
            <translation>Failed to read the Cube Legacy header: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="155" />
            <source>读 Cube 器件头失败：%1</source>
            <translation>Failed to read the Cube device header: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="170" />
            <source>读 Cube 源失败：%1</source>
            <translation>Failed to read the Cube source: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="201" />
            <source>LL 模板没有 %1（%2），已跳过</source>
            <translation>LL template lacks %1 (%2); skipped</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="243" />
            <source>HAL 模板没有 %1（%2），已跳过</source>
            <translation>HAL template lacks %1 (%2); skipped</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="263" />
            <source>读 Cube conf 模板失败：%1</source>
            <translation>Failed to read the Cube conf template: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="446" />
            <source>pack 的 Device/Include 下没有头文件，REG 模板没有可编译的设备头</source>
            <translation>No headers under the pack's Device/Include; the REG template has no compilable device header</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="455" />
            <source>设备头为空或读取失败：%1（%2）</source>
            <translation>Device header is empty or unreadable: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="488" />
            <source>设备头读取失败：%1（%2）</source>
            <translation>Failed to read the device header: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="498" />
            <source>pack 的 Device/Include 里没有 %1，已按 src/system_clock.c 的实现合成一份声明头</source>
            <translation>%1 not found under the pack's Device/Include; a declaration header was synthesized to match src/system_clock.c</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="549" />
            <source>%1CMSIS Core 必需头缺失：%2（目录 %3）</source>
            <translation>%1Required CMSIS Core headers missing: %2 (directory %3)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="562" />
            <source>CMSIS Core 头缺失（按需手动补）：%1</source>
            <translation>CMSIS Core headers missing (add manually as needed): %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="567" />
            <source>读 CMSIS 头失败：%1</source>
            <translation>Failed to read the CMSIS header: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="572" />
            <source>读 CMSIS 头失败：%1（%2）</source>
            <translation>Failed to read the CMSIS header: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="592" />
            <source>读工具链文件失败：%1（%2）</source>
            <translation>Failed to read the toolchain file: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator_assets.cpp" line="602" />
            <source>%1工具链文件缺失（%2）：没有它生成的工程无法交叉编译</source>
            <translation>%1Toolchain file missing (%2); generated projects cannot cross-compile without it</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_generator.cpp" line="407" />
            <source>已生成 %1（%2，%3 个外设中断，%4 个文件）</source>
            <translation>Generated %1 (%2, %3 peripheral interrupts, %4 files)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="44" />
            <source>layout.%1 缺 %2 或不是整数</source>
            <translation>layout.%1 lacks %2 or it is not an integer</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="50" />
            <source>layout.%1 的 %2 不是 32 位无符号整数（读到 %3）</source>
            <translation>layout.%1's %2 is not a 32-bit unsigned integer (read %3)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="97" />
            <source>mcu_project.json 的 layout 段不是对象</source>
            <translation>The layout section of mcu_project.json is not an object</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="106" />
            <source>layout.schema 是「%1」，本版本只认 %2</source>
            <translation>layout.schema is "%1"; this version only accepts %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="107" />
            <source>(空)</source>
            <translation>(empty)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="115" />
            <source>layout.multiTarget 缺失或不是布尔值</source>
            <translation>layout.multiTarget is missing or not a boolean</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="122" />
            <source>layout.activeImage 缺失或为空</source>
            <translation>layout.activeImage is missing or empty</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="128" />
            <source>layout.partitions 缺失或不是数组</source>
            <translation>layout.partitions is missing or not an array</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="139" />
            <source>layout.%1 缺 name</source>
            <translation>layout.%1 lacks name</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="145" />
            <source>layout.%1 的 kind 只认 boot/app/param（读到「%2」）</source>
            <translation>layout.%1's kind accepts only boot/app/param (read "%2")</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="171" />
            <source>mcu_project.json 缺 layout 段（结构升级必须回写布局）</source>
            <translation>mcu_project.json lacks the layout section (the structure upgrade must write the layout back)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="173" />
            <source>layout.schema 是「%1」，应为 %2</source>
            <translation>layout.schema is "%1"; expected %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="176" />
            <source>layout.multiTarget 与结构升级结果不一致</source>
            <translation>layout.multiTarget disagrees with the structure upgrade result</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="178" />
            <source>layout.activeImage「%1」与实际启动镜像「%2」不一致</source>
            <translation>layout.activeImage "%1" disagrees with the actual boot image "%2"</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="181" />
            <source>layout.partitions 有 %1 项，实际布局有 %2 项</source>
            <translation>layout.partitions has %1 entries; the actual layout has %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_layout_record.cpp" line="188" />
            <source>layout.partitions[%1] 与实际布局不一致（JSON：%2/%3/0x%4/0x%5；实际：%6/%7/0x%8/0x%9）</source>
            <translation>layout.partitions[%1] disagrees with the actual layout (JSON: %2/%3/0x%4/0x%5; actual: %6/%7/0x%8/0x%9)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/svd_cache.cpp" line="41" />
            <source>拒绝可疑的 SVD 路径：%1</source>
            <translation>Rejected a suspicious SVD path: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/svd_parser.cpp" line="161" />
            <source>无法打开 SVD：%1</source>
            <translation>Cannot open the SVD: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/svd_parser.cpp" line="209" />
            <source>SVD 中解析不到任何寄存器：%1</source>
            <translation>No registers parsed from the SVD: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog.cpp" line="226" />
            <source>寄存器（REG）</source>
            <translation>Register (REG)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog.cpp" line="230" />
            <source>设备头（pdsc 的 header 字段）</source>
            <translation>Device header (pdsc header field)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog.cpp" line="231" />
            <source>CMSIS Core 头（core_cm3.h）</source>
            <translation>CMSIS Core header (core_cm3.h)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog.cpp" line="241" />
            <source>标准外设库（SPL）</source>
            <translation>Standard Peripheral Library (SPL)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog.cpp" line="256" />
            <source>%1 系列不支持 ST 调用式的标准外设库模板（本插件只对 ST F1 实现了 SPL 渲染；该 pack 不带 StdPeriph_Driver，或带的是厂商自有 API 的库），请用寄存器（REG）模板；ST 线可选 LL 或 HAL 模板</source>
            <translation>The %1 series does not support the ST-style Standard Peripheral Library template (SPL rendering is implemented for ST F1 only; the pack ships no StdPeriph_Driver, or only a vendor-specific API library); use the register (REG) template, or LL/HAL for ST lines</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog_peripherals.cpp" line="57" />
            <source>ADC 模数转换</source>
            <translation>ADC analog-to-digital conversion</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog_peripherals.cpp" line="69" />
            <source>DAC 数模转换</source>
            <translation>DAC digital-to-analog conversion</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog_peripherals.cpp" line="81" />
            <source>CAN 总线</source>
            <translation>CAN bus</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog_peripherals.cpp" line="117" />
            <source>TIM 定时器</source>
            <translation>TIM timer</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog_peripherals.cpp" line="130" />
            <source>EXTI 外部中断</source>
            <translation>EXTI external interrupt</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog_peripherals.cpp" line="154" />
            <source>RTC 实时时钟</source>
            <translation>RTC real-time clock</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog_peripherals.cpp" line="180" />
            <source>PWR 电源管理</source>
            <translation>PWR power management</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog_peripherals.cpp" line="191" />
            <source>IWDG 独立看门狗</source>
            <translation>IWDG independent watchdog</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog_peripherals.cpp" line="201" />
            <source>WWDG 窗口看门狗</source>
            <translation>WWDG window watchdog</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog_peripherals.cpp" line="211" />
            <source>FSMC/FMC 外部存储</source>
            <translation>FSMC/FMC external memory</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog_peripherals.cpp" line="224" />
            <source>BKP 备份寄存器</source>
            <translation>BKP backup registers</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog_peripherals.cpp" line="237" />
            <source>FLASH 闪存编程</source>
            <translation>FLASH programming</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog_peripherals.cpp" line="246" />
            <source>DBGMCU 调试支持</source>
            <translation>DBGMCU debug support</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog_peripherals.cpp" line="255" />
            <source>SDIO 存储卡</source>
            <translation>SDIO memory card</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog.cpp" line="486" />
            <source>pdsc 未给出设备头（header 字段为空）。所选 pack %1 %2 可能是纯 Flash 算法包（不带头文件），请改用带设备头的版本</source>
            <translation>The pdsc provides no device header (header field empty). The selected pack %1 %2 may be a pure flash-algorithm pack (no headers); use a version that ships device headers</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog.cpp" line="489" />
            <source>pack 内找不到设备头：%1</source>
            <translation>Device header not found in the pack: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog.cpp" line="502" />
            <source>pack 内找不到 %1（所选 pack %2 %3 可能不含标准外设库）</source>
            <translation>%1 not found in the pack (the selected pack %2 %3 may not include the Standard Peripheral Library)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog.cpp" line="511" />
            <source>找不到 Cube HAL 驱动目录：需要 &lt;Cube 目录&gt;/%1（拆分仓库）或 &lt;Cube 目录&gt;/Drivers/STM32F%2xx_HAL_Driver（整包），当前 Cube 目录：%3</source>
            <translation>Cube HAL driver directory not found: need &lt;Cube dir&gt;/%1 (split repo) or &lt;Cube dir&gt;/Drivers/STM32F%2xx_HAL_Driver (full package); current Cube dir: %3</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog.cpp" line="516" />
            <source>（未配置）</source>
            <translation>(not configured)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog.cpp" line="518" />
            <source>找不到 Cube %1 器件头目录：需要 &lt;Cube 目录&gt;/%2（拆分仓库）或 &lt;Cube 目录&gt;/Drivers/CMSIS/Device/ST/STM32F%3xx（整包）</source>
            <translation>Cube %1 device header directory not found: need &lt;Cube dir&gt;/%2 (split repo) or &lt;Cube dir&gt;/Drivers/CMSIS/Device/ST/STM32F%3xx (full package)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog.cpp" line="541" />
            <source>Cube 资产缺失：%1（%2）</source>
            <translation>Cube assets missing: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog.cpp" line="555" />
            <source>%1 模板需要匹配的内核档案；器件 %2 没有可用档案（已注册：%3），生成也不会可运行。</source>
            <translation>The %1 template requires a matching core profile; device %2 has none (registered: %3). Generation would not be runnable anyway.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/template_catalog.cpp" line="562" />
            <source>器件 %1 推不出 Cube 器件 define（STM32F103xE / STM32F407xx 形态），LL/HAL 模板无法为它选器件头。</source>
            <translation>Cannot derive the Cube device define for device %1 (STM32F103xE / STM32F407xx shapes); the LL/HAL templates cannot pick a device header for it.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/tool_catalog.cpp" line="78" />
            <source>arm-none-eabi-gcc（xPack）</source>
            <translation>arm-none-eabi-gcc (xPack)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/tool_catalog.cpp" line="84" />
            <source>OpenOCD（xPack）</source>
            <translation>OpenOCD (xPack)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/tool_catalog.cpp" line="96" />
            <source>J-Link 工具包</source>
            <translation>J-Link toolkit</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/tool_catalog.cpp" line="114" />
            <source>aria2（可选下载器）</source>
            <translation>aria2 (optional downloader)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/tool_catalog.cpp" line="127" />
            <source>Releases 响应不是有效 JSON</source>
            <translation>Releases response is not valid JSON</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/tool_catalog.cpp" line="132" />
            <source>GitHub：%1</source>
            <translation>GitHub: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/tool_catalog.cpp" line="138" />
            <source>Releases 响应缺 tag_name</source>
            <translation>Releases response lacks tag_name</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/tool_catalog.cpp" line="163" />
            <source>最新版本 %1 没有 Windows x64 zip 资产</source>
            <translation>Latest version %1 has no Windows x64 zip asset</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/cmake_block_scan.h" line="23" />
            <source>读 %1 失败：%2</source>
            <translation>Failed to read %1: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="52" />
            <source>CMakeLists.txt 为空或读不到</source>
            <translation>CMakeLists.txt is empty or unreadable</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="64" />
            <source>确定不了工程名（CMakeLists.txt 缺 project()，mcu_project.json 也没有 projectName）</source>
            <translation>Cannot determine the project name (CMakeLists.txt lacks project(), and mcu_project.json has no projectName)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="289" />
            <source>这不是 McuPack 生成的工程（%1：%2）</source>
            <translation>This is not a McuPack-generated project (%1: %2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="291" />
            <source>读不到</source>
            <translation>Unreadable</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="298" />
            <source>该工程未启用分区（src/partitions.c 不存在），无可调整项</source>
            <translation>This project has no partitions enabled (src/partitions.c does not exist); nothing to adjust</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="304" />
            <source>解析 src/partitions.c 失败：%1</source>
            <translation>Failed to parse src/partitions.c: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="353" />
            <source>分区 %1 的类型变了：类型变化要重新生成工程</source>
            <translation>Partition %1 changed kind: kind changes require regenerating the project</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="367" />
            <source>至少要保留 1 个 BOOT 分区与 1 个 App 分区（多 target 工程的最小形态）</source>
            <translation>Keep at least 1 BOOT partition and 1 App partition (the minimum shape of a multi-target project)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="382" />
            <source>还原不出发起镜像（src/partitions.h 缺 MCUPACK_ACTIVE_IMAGE 行）</source>
            <translation>Cannot restore the boot image (src/partitions.h lacks the MCUPACK_ACTIVE_IMAGE line)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="452" />
            <source>CMakeLists.txt 为空（损坏？），拒绝自动调整分区</source>
            <translation>CMakeLists.txt is empty (corrupted?); refusing to auto-adjust partitions</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="453" />
            <source>读 CMakeLists.txt 失败：%1</source>
            <translation>Failed to read CMakeLists.txt: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="479" />
            <source>多 target 工程必须至少一个 BOOT 与一个 App 分区（工程现状与布局不符）</source>
            <translation>A multi-target project needs at least one BOOT and one App partition (project state disagrees with the layout)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="536" />
            <source>mcupack/mcu_project.json 为空</source>
            <translation>mcupack/mcu_project.json is empty</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="541" />
            <source>mcupack/mcu_project.json 不是合法 JSON：%1</source>
            <translation>mcupack/mcu_project.json is not valid JSON: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="571" />
            <source>mcu_project.json 的 link.script 为空，无法重挂链接脚本</source>
            <translation>mcu_project.json's link.script is empty; cannot reattach the linker script</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="587" />
            <source>CMakeLists.txt 里找不到 add_executable(${PROJECT_NAME} 块，无法补运行期表源；请重新生成工程</source>
            <translation>No add_executable(${PROJECT_NAME} block in CMakeLists.txt; cannot add the runtime table source; regenerate the project</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="597" />
            <source>CMakeLists.txt 里定位不到运行期表源行，无法摘除；请重新生成工程</source>
            <translation>Cannot locate the runtime table source line in CMakeLists.txt; cannot remove it; regenerate the project</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="43" />
            <source>%1 不是合法 JSON 对象（偏移 %2）：%3</source>
            <translation>%1 is not a valid JSON object (offset %2): %3</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="102" />
            <source>工程 JSON 读不回来：%1</source>
            <translation>Cannot read the project JSON back: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="109" />
            <source>CMakeLists.txt 为空</source>
            <translation>CMakeLists.txt is empty</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="112" />
            <source>CMakePresets.json 为空</source>
            <translation>CMakePresets.json is empty</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="115" />
            <source>mcu_project.json 为空</source>
            <translation>mcu_project.json is empty</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="135" />
            <source>解析不出单 target 的 add_executable(${PROJECT_NAME} ...) 块；CMakeLists.txt 可能被手工改过，为避免丢失配置，本次升级放弃</source>
            <translation>Cannot parse the single-target add_executable(${PROJECT_NAME} ...) block; CMakeLists.txt may have been hand-edited. To avoid losing configuration, the upgrade is aborted</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="156" />
            <source>CMakeLists.txt 的 include / defines 块是单行写法，升级解析不出芯片配置，为避免丢失器件宏与头目录，本次升级放弃</source>
            <translation>The include / defines blocks in CMakeLists.txt use single-line form; the chip configuration cannot be parsed. To avoid losing device defines and include directories, the upgrade is aborted</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="193" />
            <source>CMakePresets.json 里没有 configurePresets，无法确定哪些 preset 挂了全局链接脚本</source>
            <translation>No configurePresets in CMakePresets.json; cannot determine which presets carry the global linker script</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="218" />
            <source>mcupack/mcu_project.json 缺 link.script，无法判定旧链接脚本路径</source>
            <translation>mcupack/mcu_project.json lacks link.script; cannot determine the old linker script path</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="233" />
            <source>器件描述里没有 compileHeader，无法确定 src/boot/main 要包含哪个器件头</source>
            <translation>The device description has no compileHeader; cannot determine which device header src/boot/main includes</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="271" />
            <source>目标结构：1 BOOT + 2 App%1，启动镜像 = %2</source>
            <translation>Target structure: 1 BOOT + 2 App%1, boot image = %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="272" />
            <source> + 参数区 %1（运行期活动镜像表）</source>
            <translation> + param area %1 (runtime active-image table)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="273" />
            <source>（无参数区）</source>
            <translation> (no param area)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="276" />
            <source>参数区 %1：boot 与 app 目标都挂 src/partition_store.c%2（M70-⑤：app 侧可调 mcupack_rt_confirm/switch_to 写表）</source>
            <translation>Param area %1: both boot and app targets link src/partition_store.c%2 (M70-⑤: the app side can write the table via mcupack_rt_confirm/switch_to)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="279" />
            <source> + src/partition_flash_f1.c（F1 Flash 驱动）</source>
            <translation> + src/partition_flash_f1.c (F1 flash driver)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="282" />
            <source>从现有 CMakeLists.txt 复原：%1 条器件宏、%2 条头目录、%3 个附加源文件</source>
            <translation>Recovered from the existing CMakeLists.txt: %1 device define(s), %2 include dir(s), %3 extra source file(s)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="284" />
            <source>CMakePresets.json：移除 %1 处 MCU_LD_SCRIPT（多 target 三份 ld 各挂各的），其余原样</source>
            <translation>CMakePresets.json: removed %1 MCU_LD_SCRIPT entries (multi-target ships one ld per target); the rest kept as-is</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="286" />
            <source>mcu_project.json：link.script %1 → ld/boot.ld；新增 layout 段回写布局/启动镜像/多 target 标记（%2），其余字段原样</source>
            <translation>mcu_project.json: link.script %1 → ld/boot.ld; a new layout section writes back the layout/boot image/multi-target flag (%2); other fields kept as-is</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="289" />
            <source>顶层 schema 保持 mcupack/1：layout 段带自己的子版本，现有读取端忽略未知段，不会因升版拒绝工程</source>
            <translation>Top-level schema stays mcupack/1: the layout section carries its own sub-version, existing readers ignore unknown sections, and the upgrade will not reject the project</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/build_upgrade_artifacts.cpp" line="291" />
            <source>用户代码 src/user/ → src/app/ 只搬不改；旧链接脚本 %1 将被删除（若存在）</source>
            <translation>User code src/user/ → src/app/ moved as-is; the old linker script %1 will be deleted (if present)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/check_pack_updates.cpp" line="83" />
            <source>本地没有可用的商店索引缓存（%1）。请先打开 Pack 商店刷新一次。</source>
            <translation>No local store-index cache available (%1). Open the Pack Store once to refresh it.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/chip_catalog.cpp" line="71" />
            <source>(无系列)</source>
            <translation>(no series)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/create_project.cpp" line="32" />
            <source>输出目录为空</source>
            <translation>Output directory is empty</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/create_project.cpp" line="36" />
            <source>还没选 pack / 器件</source>
            <translation>No pack/device selected yet</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/create_project.cpp" line="49" />
            <source>生成失败（生成器未给出原因）</source>
            <translation>Generation failed (the generator gave no reason)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="38" />
            <source>pack 文件不存在：%1</source>
            <translation>Pack file does not exist: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="43" />
            <source>文件大小不符：实际 %1 字节，索引声明 %2 字节（下载可能不完整）</source>
            <translation>File size mismatch: actual %1 bytes, index declares %2 bytes (download may be incomplete)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="50" />
            <source>正在打开 pack…</source>
            <translation>Opening the pack…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="53" />
            <source>%1无法打开 pack（不是有效的 zip 包？）：%2</source>
            <translation>%1Cannot open the pack (not a valid zip?): %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="59" />
            <source>%1pack 里没有找到 .pdsc 描述文件，无法入库</source>
            <translation>%1No .pdsc descriptor found in the pack; cannot install it</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="64" />
            <source>正在解析 %1…</source>
            <translation>Parsing %1…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="68" />
            <source>读取 %1 失败：%2</source>
            <translation>Failed to read %1: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="73" />
            <source>pdsc 缺少 vendor/pack/version，无法确定落库位置</source>
            <translation>The pdsc lacks vendor/pack/version; the install location cannot be determined</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="88" />
            <source>pdsc 的 vendor/pack/version 含非法字符，拒绝落库："%1"</source>
            <translation>The pdsc's vendor/pack/version contains illegal characters; installation refused: "%1"</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="96" />
            <source>该包不含器件描述（驱动/中间件包），已安装但不会出现在器件向导的器件列表里</source>
            <translation>This pack contains no device descriptions (driver/middleware pack); it is installed but will not appear in the wizard's device list</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="103" />
            <source>该版本已安装：%1</source>
            <translation>This version is already installed: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="107" />
            <source>正在解压到 %1…</source>
            <translation>Extracting to %1…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="116" />
            <source>解压 %1 失败：%2</source>
            <translation>Failed to extract %1: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="127" />
            <source>正在计算 sha256…</source>
            <translation>Computing sha256…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="130" />
            <source>无法读回 pack 计算 sha256：%1</source>
            <translation>Cannot read the pack back to compute sha256: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/ota_slots.cpp" line="47" />
            <source>src/partitions.c 里没有认出分区表——该文件应由 McuPack 生成，请确认选的是工程源码目录</source>
            <translation>No partition table recognized in src/partitions.c — this file is generated by McuPack; make sure the project source directory is selected</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/ota_slots.cpp" line="73" />
            <source>该工程没有参数分区（PARAM），无处保存运行期表——请在向导分区页加一个 PARAM 分区后重新生成</source>
            <translation>This project has no param partition (PARAM) to store the runtime table — add a PARAM partition on the wizard's partition page and regenerate</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/ota_slots.cpp" line="76" />
            <source>该工程未启用双分区，无备用槽可更新（分区表里 App 分区不足两个）</source>
            <translation>This project does not have dual App partitions; no backup slot to update (fewer than two App partitions)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/ota_slots.cpp" line="133" />
            <source>分区表里只认出一个 App 分区，无法确定备用槽</source>
            <translation>Only one App partition recognized; the spare slot cannot be determined</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/run_selfcheck.cpp" line="21" />
            <source>先修掉 %1 个错误项再生成（另有 %2 个警告）</source>
            <translation>Fix %1 error item(s) first, then generate (and %2 warning(s))</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/run_selfcheck.cpp" line="25" />
            <source>可以生成工程，但有 %1 个警告项值得先看一眼</source>
            <translation>Ready to generate, but %1 warning item(s) deserve a look first</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/run_selfcheck.cpp" line="28" />
            <source>可以生成工程</source>
            <translation>Ready to generate</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/scan_devices.cpp" line="33" />
            <source>%1 不是目录</source>
            <translation>%1 is not a directory</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/scan_devices.cpp" line="51" />
            <source>pack 路径为空</source>
            <translation>Pack path is empty</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/scan_devices.cpp" line="60" />
            <source>不是有效的 zip 包？</source>
            <translation>not a valid zip?</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/scan_devices.cpp" line="62" />
            <source>%1无法打开 pack：%2</source>
            <translation>%1Cannot open the pack: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/scan_devices.cpp" line="69" />
            <source>%1包内找不到 .pdsc：%2</source>
            <translation>%1No .pdsc found in the pack: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/scan_devices.cpp" line="93" />
            <source>该包不含器件描述（驱动/中间件包），无法选择器件</source>
            <translation>This pack contains no device descriptions (driver/middleware pack); no device can be selected</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="76" />
            <source>这不是可读的 McuPack 工程（%1：%2）</source>
            <translation>This is not a readable McuPack project (%1: %2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="100" />
            <source>分区表 %1 不可读（%2）——升级前提证据不全，请先重新生成分区工程或手动检查该文件</source>
            <translation>Partition table %1 is unreadable (%2) — the upgrade's prerequisite evidence is incomplete; regenerate the partitioned project first or inspect the file manually</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="117" />
            <source>工程已经是 Boot + 双 App 多 target 结构，无需升级；只改容量/基址请用「调整分区…」</source>
            <translation>The project already has the Boot + dual-App multi-target structure; no upgrade needed. To change sizes/addresses only, use "Adjust Partitions…"</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="122" />
            <source>工程现状自相矛盾（分区表与 ld/boot.ld 对不上），不能自动升级；请先重新生成工程</source>
            <translation>The project state is self-contradictory (the partition table disagrees with ld/boot.ld); cannot auto-upgrade. Regenerate the project first</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="129" />
            <source>找不到可迁移的用户代码（%1 为空或不存在）；工程可能被手工改过，不能判定用户代码边界</source>
            <translation>No user code found to migrate (%1 is empty or missing); the project may have been hand-edited and the user-code boundary cannot be determined</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="136" />
            <source>src/app/ 下已有 %1 个文件，为避免覆盖用户代码，本次升级整体放弃</source>
            <translation>%1 file(s) already exist under src/app/; to avoid overwriting user code, the upgrade is aborted</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="141" />
            <source>src/boot/ 下已有 %1 个文件，为避免覆盖用户代码，本次升级整体放弃</source>
            <translation>%1 file(s) already exist under src/boot/; to avoid overwriting user code, the upgrade is aborted</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="177" />
            <source>目标布局在 %1 上放不下：%2</source>
            <translation>The target layout does not fit in %1: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="190" />
            <source>缺少生成物 mcupack/mcu_project.json（需要把 link.script 改为 ld/boot.ld）</source>
            <translation>Missing the generated mcupack/mcu_project.json (link.script must be changed to ld/boot.ld)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="193" />
            <source>待写入的 mcupack/mcu_project.json 解析失败：%1</source>
            <translation>Failed to parse the mcupack/mcu_project.json to be written: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="196" />
            <source>待写入的 mcupack/mcu_project.json 的 link.script 是「%1」，多 target 工程必须是 ld/boot.ld</source>
            <translation>The mcupack/mcu_project.json to be written has link.script "%1"; a multi-target project must use ld/boot.ld</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="204" />
            <source>待写入的 mcu_project.json 的 layout 段非法：%1</source>
            <translation>The layout section of the mcu_project.json to be written is invalid: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="208" />
            <source>待写入的 mcu_project.json 的布局与实际升级布局不一致：%1</source>
            <translation>The layout of the mcu_project.json to be written disagrees with the actual upgrade layout: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="212" />
            <source>缺少生成物 CMakeLists.txt（必须是 boot/app_a/app_b 三目标版本）</source>
            <translation>Missing the generated CMakeLists.txt (must be the boot/app_a/app_b three-target version)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="215" />
            <source>缺少生成物 CMakePresets.json（多 target 不能挂全局 MCU_LD_SCRIPT）</source>
            <translation>Missing the generated CMakePresets.json (multi-target must not carry a global MCU_LD_SCRIPT)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="217" />
            <source>缺少器件头文件名，无法生成 src/boot/main</source>
            <translation>Missing the device header file name; src/boot/main cannot be generated</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="227" />
            <source>生成物 %1 由编排层生成/由用户代码迁移产生，不要在 artifacts 里重复提供</source>
            <translation>Generated artifact %1 is produced by the orchestration layer / user-code migration; do not provide it in artifacts again</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="247" />
            <source>生成三份链接脚本失败：%1</source>
            <translation>Failed to generate the three linker scripts: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="264" />
            <source>原工程 link.script「%1」不在 ld/ 下，拒绝删除</source>
            <translation>The original project's link.script "%1" is not under ld/; refusing to delete it</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="270" />
            <source>未找到旧链接脚本 %1，跳过删除</source>
            <translation>Old linker script %1 not found; deletion skipped</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/upgrade_project_structure.cpp" line="307" />
            <source>已重置构建缓存 %1（链接脚本体系变了，下次构建全量重编）</source>
            <translation>Build cache %1 reset (the linker script scheme changed; the next build recompiles everything)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/ota_slots.cpp" line="82" />
            <source>分区表里出现没有名字的 App 分区——src/partitions.c 应由 McuPack 生成后使用</source>
            <translation>An App partition in the table has no name — src/partitions.c should be generated by McuPack before use</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/install_pack.cpp" line="142" />
            <source>sha256 校验不符：实际 %1…，期望 %2…（安装已回滚）</source>
            <translation>sha256 mismatch: got %1..., expected %2... (install rolled back)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="355" />
            <source>[kit] 新建 kit 异常，已撤销注册回滚</source>
            <translation>[kit] exception while creating the kit, registration rolled back</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="530" />
            <source>[attach] Kit 已被删除，放弃接管</source>
            <translation>[attach] kit was deleted, adoption abandoned</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="450" />
            <source>未配置探针 uid，自动选定唯一在线探针 %1（%2）</source>
            <translation>No probe uid configured; auto-selected the only online probe %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="454" />
            <source>在线探针有 %1 个而未配置 uid，无法自动选定，请在设置里选一个：
%2</source>
            <translation>%1 probes are online but no uid is configured; cannot auto-select. Pick one in Settings:
%2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="482" />
            <source>配置的探针 uid %1 不在线，也没有其他 pyOCD 探针在线。确认探针已接 USB 后重试</source>
            <translation>Configured probe uid %1 is offline and no other pyOCD probe is online. Reconnect the probe USB and retry</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="488" />
            <source>配置的探针 uid %1 没匹配上（探针重插后序列号可能变化），已自动切到唯一在线探针 %2（%3）</source>
            <translation>Configured probe uid %1 did not match (serial may change after re-plugging); auto-switched to the only online probe %2 (%3)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="502" />
            <source>配置的探针 uid %1 没匹配上，按公共前缀唯一匹配到 %2（%3）</source>
            <translation>Configured probe uid %1 did not match; uniquely matched %2 (%3) by common prefix</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="506" />
            <source>配置的探针 uid %1 不在线，且在线探针有 %2 个、无法唯一区分，请在设置里重新选择：
%3</source>
            <translation>Configured probe uid %1 is offline and the %2 online probes cannot be told apart. Re-select in Settings:
%3</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/probe/probe_detector.cpp" line="531" />
            <source>pyOCD 探针枚举失败（%1），无法核对配置的 uid %2</source>
            <translation>pyOCD probe enumeration failed (%1); cannot verify configured uid %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="34" />
            <source>调试器设置</source>
            <translation>Debugger Settings</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="46" />
            <source>CMSIS-DAP（默认）</source>
            <translation>CMSIS-DAP (default)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="51" />
            <source>正常连接</source>
            <translation>Normal connect</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="52" />
            <source>连接期间保持复位（under-reset，老 ST-Link 适用）</source>
            <translation>Connect under reset (under-reset; older ST-Links)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="54" />
            <source>连接前先复位一次（pre-reset，固件改过调试脚时用）</source>
            <translation>Reset once before connecting (pre-reset; for firmware that changed the debug pins)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="58" />
            <source>探针序列号；留空 = 自动选（多探针时要求唯一或前缀匹配）</source>
            <translation>Probe serial; empty = auto-select (multiple probes require a unique or prefix match)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="62" />
            <source>还没探测——点右边的按钮</source>
            <translation>Not probed yet — click the button on the right</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="64" />
            <source>探测探针</source>
            <translation>Detect Probes</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="72" />
            <source>调试后端：</source>
            <translation>Debug backend:</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="73" />
            <source>探针序列号：</source>
            <translation>Probe serial:</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="78" />
            <source>探针类型（仅 OpenOCD）：</source>
            <translation>Probe kind (OpenOCD only):</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="79" />
            <source>连接模式：</source>
            <translation>Connect mode:</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="94" />
            <source>🔴 读不到 mcupack/mcu_project.json：%1</source>
            <translation>Cannot read mcupack/mcu_project.json: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="133" />
            <source>OpenOCD 靠「探针类型」选 interface 配置，pyOCD/J-Link 不用这一项。</source>
            <translation>OpenOCD picks its interface config from the probe kind; pyOCD/J-Link ignore this field.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="137" />
            <source>pyOCD：探针序列号留空自动选；填前缀（≥8 位）可容忍重插后序列号尾段漂移。</source>
            <translation>pyOCD: leave the serial empty to auto-select; a prefix (8+ chars) tolerates tail drift after re-plugging.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="139" />
            <source>J-Link：序列号来自 J-Link Commander；留空 = 自动选唯一探针。</source>
            <translation>J-Link: serial comes from J-Link Commander; empty = auto-select the only probe.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="148" />
            <source>正在探测探针（pyOCD / J-Link，几秒钟）…</source>
            <translation>Probing probes (pyOCD / J-Link, a few seconds)…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="180" />
            <source>没有可选的探针</source>
            <translation>No probes available</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="195" />
            <source>✅ 探测到 %1 个可用探针；点选后自动填进序列号框。</source>
            <translation>Found %1 usable probe(s); picking one fills the serial field.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="199" />
            <source>未探测到可用探针（检查 USB 与驱动）</source>
            <translation>No usable probe found (check USB and drivers)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="200" />
            <source>🔴 探测失败：%1</source>
            <translation>Scan failed: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/debugger_settings_dialog.cpp" line="227" />
            <source>🔴 保存失败：%1</source>
            <translation>Save failed: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/debug_toolbar.cpp" line="260" />
            <source>%1窗口（显示/隐藏；关掉后点这里找回）</source>
            <translation>%1 window (show/hide; click here to reopen after closing)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/debug_toolbar.cpp" line="276" />
            <source>十六进制/十进制显示切换（作用于局部变量与观察窗口的值）</source>
            <translation>Hex/decimal value toggle (applies to Locals and Watch windows)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/debug_toolbar.cpp" line="286" />
            <source>外设寄存器面板（显示/隐藏；勾选外设即挂进观察）</source>
            <translation>Peripheral register panel (show/hide; checking a peripheral attaches it to Watch)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="141" />
            <source>调试器设置…（后端/探针）</source>
            <translation>Debugger Settings… (backend/probe)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="148" />
            <source>先打开一个 McuPack 工程（工程目录里有 mcupack/mcu_project.json）。</source>
            <translation>Open an McuPack project first (its directory contains mcupack/mcu_project.json).</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="475" />
            <source>路径为空，无法拼进 OpenOCD 命令</source>
            <translation>Path is empty; cannot build the OpenOCD command.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="481" />
            <source>路径含 { } 或换行，无法安全写进 OpenOCD 命令（Tcl 花括号字面量限制）：%1</source>
            <translation>Path contains { }, or a newline, and cannot be safely written into the OpenOCD command (Tcl braced-literal limit): %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="494" />
            <source>路径为空，无法拼进 J-Link commander 脚本</source>
            <translation>Path is empty; cannot build the J-Link commander script.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="499" />
            <source>路径含双引号或换行，无法安全写进 J-Link commander 脚本：%1</source>
            <translation>Path contains a double quote or newline and cannot be safely written into the J-Link commander script: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="537" />
            <source>探针序列号无法写进 OpenOCD 命令：%1</source>
            <translation>Probe serial cannot be written into the OpenOCD command: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="61" />
            <source>路径含空格：工具链对空格路径支持不完整，请换不含空格的目录，例如 C:\mcupack-projects。</source>
            <translation>Path contains spaces: toolchain support for spaces is incomplete. Use a directory without spaces, e.g. C:\mcupack-projects.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="419" />
            <source>[kit] 新建 kit 失败：cc 存在=%1 cxx 存在=%2 cmake='%3'</source>
            <translation>[kit] Kit creation failed: cc exists=%1 cxx exists=%2 cmake='%3'</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="123" />
            <source>环境诊断</source>
            <translation>Environment Diagnostics</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="129" />
            <source>设置…</source>
            <translation>Settings...</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="177" />
            <source>解析 Pack</source>
            <translation>Parse Pack</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/environment_check.cpp" line="233" />
            <source>未设置（M3 内核的工程会用到 core_cm3.h）</source>
            <translation>Not set (projects with M3 cores will use core_cm3.h)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/regenerate_preview_dialog.cpp" line="21" />
            <source>再生成预览</source>
            <translation>Regenerate Preview</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/regenerate_preview_dialog.cpp" line="30" />
            <source>将写入 %1 个生成物；%2 个保护区已回填；%3 个用户代码文件跳过（不动）。</source>
            <translation>Will write %1 generated file(s); %2 protected region(s) backfilled; %3 user code file(s) skipped (untouched).</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/regenerate_preview_dialog.cpp" line="35" />
            <source>[跳过] %1</source>
            <translation>[Skipped] %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/regenerate_preview_dialog.cpp" line="40" />
            <source>[未变] %1</source>
            <translation>[Unchanged] %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/regenerate_preview_dialog.cpp" line="44" />
            <source>[警告] %1</source>
            <translation>[Warning] %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/regenerate_preview_dialog.cpp" line="46" />
            <source>确认后覆盖生成物；USER CODE 保护区内的改动会保留。</source>
            <translation>Confirm to overwrite generated files; edits inside USER CODE protected regions are preserved.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="252" />
            <source>再生成工程…</source>
            <translation>Regenerate Project…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="428" />
            <source>再生成</source>
            <translation>Regenerate</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="474" />
            <source>落盘失败：%1</source>
            <translation>Failed to write to disk: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/mcu_project_file.cpp" line="323" />
            <source>写入 %1 失败：%2</source>
            <translation>Failed to write %1: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_document.cpp" line="44" />
            <source>保护区嵌套：%1 在 %2 内</source>
            <translation>Nested protected regions: %1 is inside %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_document.cpp" line="54" />
            <source>USER CODE END「%1」没有配对的 BEGIN（行 %2）</source>
            <translation>USER CODE END "%1" has no matching BEGIN (line %2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_document.cpp" line="63" />
            <source>保护区 %1 缺少 USER CODE END</source>
            <translation>Protected region %1 is missing USER CODE END</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_document.cpp" line="100" />
            <source>工程元数据无效，无法回填</source>
            <translation>Invalid project metadata; cannot backfill</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_document.cpp" line="108" />
            <source>模板 id「%1」不认识，无法回填（reg/spl/ll/hal 之一）</source>
            <translation>Unknown template id "%1"; cannot backfill (must be one of reg/spl/ll/hal)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_document.cpp" line="180" />
            <source>工程 JSON 不含工具链文件，已用调用方提供的空路径</source>
            <translation>Project JSON has no toolchain file; using the empty path provided by the caller</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_document.cpp" line="183" />
            <source>probeKind 属运行配置、不参与生成，保持工程现状</source>
            <translation>probeKind belongs to the run configuration and is not generated; keeping the project as-is</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/regenerate_project.cpp" line="75" />
            <source>读不到工程元数据</source>
            <translation>Cannot read project metadata</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/regenerate_project.cpp" line="123" />
            <source>%1 的保护区标记畸形，本文件跳过：%2</source>
            <translation>Malformed protected-region markers in %1; skipping this file: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/regenerate_project.cpp" line="179" />
            <source>再生成计划无效</source>
            <translation>Invalid regeneration plan</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="213" />
            <source>没看到 gdb 与 server 交互的证据（连接 banner / detach 行 / monitor 回显）</source>
            <translation>No evidence of gdb interacting with the server (connect banner / detach line / monitor reply)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/pack/pack_locator.cpp" line="71" />
            <source>扫描被打断，未完成；</source>
            <translation>Scan was interrupted and is incomplete; </translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="434" />
            <source>上一次再生成还在计算，请稍等。</source>
            <translation>Previous regeneration still computing, please wait.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <source>%1 的保护区 %2 在新模板中已不存在，原用户代码未回填，请人工检查</source>
            <translation>Protected region %2 in %1 no longer exists in the new template; custom code there was not restored. Please review manually.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/project_document.cpp" line="173" />
            <source>工具链 nano/nosys 开关按工程 JSON 还原（本机未探测）</source>
            <translation>Toolchain nano/nosys switches restored from the project JSON (no local probe result).</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <source># McuPack 再生成抢救的用户代码（模板升级后保护区已不存在）
</source>
            <translation># McuPack recovered user code (protected region no longer exists in the new template)
</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <source># 来源：%1  保护区：%2
</source>
            <translation># Source: %1  Region: %2
</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/regenerate_project.cpp" line="145" />
            <source>%1 的保护区 %2 在新模板中已不存在，原用户代码已抢救到 %3，请人工检查</source>
            <translation>Protected region %2 in %1 no longer exists in the new template; the original user code was recovered to %3. Please review manually.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/regenerate_project.cpp" line="50" />
            <source># McuPack 再生成抢救的用户代码（模板升级后保护区已不存在）</source>
            <translation># McuPack recovered user code (protected region no longer exists in the new template)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/regenerate_project.cpp" line="51" />
            <source># 来源：%1  保护区：%2</source>
            <translation># Source: %1  Region: %2</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="76" />
            <source>路径含非 ASCII 字符：中文路径已真机验证全链路可用，不拦；若个别工具链偶发编码问题，可换纯英文目录。</source>
            <translation>Path contains non-ASCII characters: the full chain on Chinese paths is verified on real hardware and allowed; if an individual toolchain hits encoding issues, switch to a pure-English directory.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/adjust_partitions.cpp" line="433" />
            <source>器件描述里没有 compileHeader，无法生成 F1 运行期 Flash 驱动</source>
            <translation>The device description has no compileHeader; cannot generate the F1 runtime flash driver</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/ota_slots.cpp" line="39" />
            <source>src/partitions.c 里有超出 32 位的地址或容量，拒绝解析</source>
            <translation>src/partitions.c contains an address or capacity exceeding 32 bits; parsing rejected</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/ota_slots.cpp" line="91" />
            <source>参数分区的基址或容量不合法，容不下双槽运行期表</source>
            <translation>The data partition base or capacity is invalid; cannot fit the dual-slot runtime table</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/use_cases/ota_slots.cpp" line="94" />
            <source>分区表里出现几何无效的 App 分区</source>
            <translation>The partition table contains an App partition with invalid geometry</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../infra/debugserver/debug_server_supervisor.cpp" line="1145" />
            <source>[log] 调试服务器进程未在回收窗口内退出，已放弃等待</source>
            <translation>[log] Debug server process did not exit within the reap window; giving up waiting</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::DebugFloatingToolbar</name>
        <message>
            <location filename="../ide/debug_toolbar.cpp" line="200" />
            <source>MCU 调试工具条</source>
            <translation>MCU Debug Toolbar</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeriphViewer</name>
        <message>
            <location filename="../ide/peripherals_viewer.cpp" line="66" />
            <source>名称</source>
            <translation>Name</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeriphViewer</name>
        <message>
            <location filename="../ide/peripherals_viewer.cpp" line="66" />
            <source>值</source>
            <translation>Value</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeriphViewer</name>
        <message>
            <location filename="../ide/peripherals_viewer.cpp" line="66" />
            <source>地址</source>
            <translation>Address</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeriphViewer</name>
        <message>
            <location filename="../ide/peripherals_viewer.cpp" line="75" />
            <source>—</source>
            <translation>—</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeriphViewer</name>
        <message>
            <location filename="../ide/peripherals_viewer.cpp" line="80" />
            <source>访问：%1</source>
            <translation>Access: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="125" />
            <source>勾选外设 = 挂进观察取值 + 打开独立寄存器窗口；右侧明细随左侧选中项显示该外设的寄存器与位域</source>
            <translation>Check a peripheral to attach it to the watch view and open its register window; the details pane shows the selected peripheral's registers and bit fields</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="139" />
            <source>外设</source>
            <translation>Peripheral</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="139" />
            <source>地址</source>
            <translation>Address</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="183" />
            <source>名称</source>
            <translation>Name</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="183" />
            <source>值</source>
            <translation>Value</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="183" />
            <source>位域</source>
            <translation>Bit fields</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="363" />
            <source>选择左侧外设查看寄存器明细</source>
            <translation>Select a peripheral on the left to see its register details</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="373" />
            <source>%1 @ %2 — 已打开（停点自动刷新）</source>
            <translation>%1 @ %2 — open (auto-refresh at halts)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="374" />
            <source>%1 @ %2 — 未打开（勾选左侧外设后取值）</source>
            <translation>%1 @ %2 — not open (check it on the left to fetch values)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="382" />
            <source>访问：%1</source>
            <translation>Access: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="435" />
            <source>McuPack：%1 已排队——目标运行中建观察取不到值，下一个停点自动打开</source>
            <translation>McuPack: %1 queued — watch entries cannot be created while the target runs; opens automatically at the next halt</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="475" />
            <source>McuPack：已打开外设 %1（观察窗口出现同名行；可同时勾选多个外设）</source>
            <translation>McuPack: peripheral %1 opened (a row with the same name appears in the watch window; multiple peripherals can be checked)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="525" />
            <source>未打开外设：勾选任意外设即打开（可多选）</source>
            <translation>No peripherals open: check any peripheral to open one (multi-select supported)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="527" />
            <source>已打开：%1（取消勾选即移除）</source>
            <translation>Open: %1 (uncheck to remove)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::RegistersViewWidget</name>
        <message>
            <location filename="../ide/debug_views.cpp" line="237" />
            <source>寄存器</source>
            <translation>Register</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::RegistersViewWidget</name>
        <message>
            <location filename="../ide/debug_views.cpp" line="237" />
            <source>值</source>
            <translation>Value</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::RegistersViewWidget</name>
        <message>
            <location filename="../ide/debug_views.cpp" line="305" />
            <source>CPU（寄存器）</source>
            <translation>CPU (registers)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPane</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="326" />
            <source>MCU 串口</source>
            <translation>MCU Serial</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="53" />
            <source>文本</source>
            <translation>Text</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="55" />
            <source>连接</source>
            <translation>Connect</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="57" />
            <source>清屏</source>
            <translation>Clear</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="58" />
            <source>自动滚动</source>
            <translation>Auto-scroll</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="60" />
            <source>时间戳</source>
            <translation>Timestamp</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="62" />
            <source>行首加本地时间 HH:mm:ss.zzz</source>
            <translation>Prefix lines with local time HH:mm:ss.zzz</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="88" />
            <source>连接串口后，MCU 的 printf 输出会显示在这里。</source>
            <translation>After connecting a serial port, MCU printf output appears here.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="113" />
            <source>[连接失败：%1]</source>
            <translation>[connect failed: %1]</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="129" />
            <source>[已连接 %1 @%2]</source>
            <translation>[connected %1 @%2]</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="135" />
            <source>[串口错误] %1 · [已断开]</source>
            <translation>[serial error] %1 · [disconnected]</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="138" />
            <source>[已断开]</source>
            <translation>[disconnected]</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="143" />
            <source>[串口错误] %1</source>
            <translation>[serial error] %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="146" />
            <source>[串口] %1</source>
            <translation>[serial] %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="221" />
            <source>断开</source>
            <translation>Disconnect</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="29" />
            <source>调整分区（McuPack）</source>
            <translation>Adjust Partitions (McuPack)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="40" />
            <source>应用新布局</source>
            <translation>Apply New Layout</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="43" />
            <source>关闭</source>
            <translation>Close</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="60" />
            <source>无法打开工程：</source>
            <translation>Cannot open project:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="68" />
            <source>多 target 工程（boot/app_a/app_b，重写 5 个生成物：ld/boot.ld、ld/app_a.ld、ld/app_b.ld、src/partitions.h、src/partitions.c）</source>
            <translation>Multi-target project (boot/app_a/app_b; rewrites 5 artifacts: ld/boot.ld, ld/app_a.ld, ld/app_b.ld, src/partitions.h, src/partitions.c)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="69" />
            <source>单 target 工程（重写 3 个生成物：%1、src/partitions.h、src/partitions.c）</source>
            <translation>Single-target project (rewrites 3 artifacts: %1, src/partitions.h, src/partitions.c)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="71" />
            <source>调整分区几何（容量/拖动），或在剩余空间新增参数区；boot/app 的数量与类型保持不变——换结构请重新生成工程。
用户代码（src/boot、src/app、src/user）不会被碰。本次重写：%1</source>
            <translation>Adjust partition geometry (size/drag) or add a param partition in the remaining space; the count and types of boot/app stay the same — regenerate the project to change structure.
User code (src/boot, src/app, src/user) is never touched. This run rewrites: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="81" />
            <source>打不开器件描述（%1 @ %2）：%3。ld 重建需要它——确认 pack 还在原位，或先在环境诊断里刷新。</source>
            <translation>Cannot open device description (%1 @ %2): %3. The ld rebuild needs it — check the pack is still in place, or refresh it in Environment Diagnosis first.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="109" />
            <source>当前布局已载入（启动镜像 = %1）。改容量、拖边界、上移/下移调位置，「添加分区」可加 boot/app/param（boot≤2、app≤2），「删除选中行」删分区（至少留 1 boot + 1 app，删参数区会同步摘掉运行期表源），点「应用新布局」写回生成物。</source>
            <translation>Current layout loaded (boot image = %1). Change sizes, drag boundaries, move up/down to reorder; "Add Partition" adds boot/app/param (boot&lt;=2, app&lt;=2); "Delete Selected Row" removes partitions (keep at least 1 boot + 1 app; deleting the param partition also removes the runtime table source); click "Apply New Layout" to write back the artifacts.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="113" />
            <source>(未记录)</source>
            <translation>(not recorded)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="137" />
            <source>调整分区</source>
            <translation>Adjust Partitions</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="138" />
            <source>打不开器件描述：%1</source>
            <translation>Cannot open device description: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="138" />
            <source>器件不在包里</source>
            <translation>Device not in pack</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="171" />
            <source>· %1：已删除（该区域闲置）</source>
            <translation>· %1: deleted (area now idle)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="173" />
            <source>· %1：几何未变，该分区镜像无需重烧</source>
            <translation>· %1: geometry unchanged; its image does not need reflashing</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="175" />
            <source>· %1：几何有变（0x%2 + %3 KB → 0x%4 + %5 KB），需重烧该分区镜像</source>
            <translation>· %1: geometry changed (0x%2 + %3 KB -&gt; 0x%4 + %5 KB); reflash this partition image</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="191" />
            <source>· %1：新增分区（随 boot 分区表生效，该区域首次使用）</source>
            <translation>· %1: new partition (takes effect with the boot partition table; area used for the first time)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::AdjustPartitionsDialog</name>
        <message>
            <location filename="../ui/adjust_partitions_dialog.cpp" line="196" />
            <source>已更新 %1 个文件：
%2

重烧范围（分区表编译在 boot 镜像里，boot 必须重烧；其余按下面标注）：
%3

flash 里的旧镜像不会自动搬家。</source>
            <translation>Updated %1 files:
%2

Reflash scope (the partition table is compiled into the boot image, so boot must be reflashed; the rest as noted below):
%3

Old images in flash are not moved automatically.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="72" />
            <source>MCU Pack 调试</source>
            <translation>MCU Pack Debug</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="111" />
            <source>调试后端</source>
            <translation>Debug backend</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="113" />
            <source>pyOCD</source>
            <translation>pyOCD</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="114" />
            <source>J-Link</source>
            <translation>J-Link</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="115" />
            <source>OpenOCD</source>
            <translation>OpenOCD</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="119" />
            <source>探针序列号</source>
            <translation>Probe serial number</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="121" />
            <source>留空 = 烧录时自动扫描</source>
            <translation>Empty = auto-scan when flashing</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="125" />
            <source>连接模式</source>
            <translation>Connect mode</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="127" />
            <source>自动</source>
            <translation>Auto</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="128" />
            <source>复位下连接</source>
            <translation>Connect under reset</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="129" />
            <source>预复位</source>
            <translation>Pre-reset</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="133" />
            <source>擦除方式</source>
            <translation>Erase mode</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="135" />
            <source>区域擦除</source>
            <translation>Sector erase</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="136" />
            <source>全片擦除</source>
            <translation>Chip erase</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="140" />
            <source>烧录校验</source>
            <translation>Flash verify</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="141" />
            <source>下载后 compare-sections 校验</source>
            <translation>compare-sections verify after download</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="146" />
            <source>下载后</source>
            <translation>After download</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="148" />
            <source>停在 main 断点（调试）</source>
            <translation>Halt at main breakpoint (debug)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="149" />
            <source>复位运行（纯烧录）</source>
            <translation>Run after reset (flash only)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="152" />
            <source>仅连接（不烧录）</source>
            <translation>Attach only (no flash)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="155" />
            <source>停在 main 断点 / 复位运行仅命令行、菜单烧录（mcupack_debug --run）生效，F5 调试会话始终停在 main 断点；选「仅连接」时 F5 不下载、不复位，直接连到目标当前状态。</source>
            <translation>"Halt at main" / "Run after reset" only apply to command-line / menu flashing (mcupack_debug --run); the F5 debug session always halts at main. Selecting "Attach only" makes F5 skip download and reset and connect to the target current state.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="163" />
            <source>复位类型</source>
            <translation>Reset type</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="165" />
            <source>默认</source>
            <translation>Default</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="176" />
            <source>SWD 速率</source>
            <translation>SWD clock</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="178" />
            <source> kHz</source>
            <translation> kHz</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="179" />
            <source>自动（后端默认）</source>
            <translation>Auto (backend default)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="180" />
            <source>0 = 不覆盖，用各后端默认（J-Link 4000 kHz）；非 0 按后端方言下发：pyOCD --frequency、J-Link -speed、OpenOCD adapter speed。</source>
            <translation>0 = do not override (backend default, J-Link 4000 kHz); non-zero is passed per backend syntax: pyOCD --frequency, J-Link -speed, OpenOCD adapter speed.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="166" />
            <source>硬件复位（复位引脚）</source>
            <translation>Hardware reset (reset pin)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="167" />
            <source>SYSRESETREQ</source>
            <translation>SYSRESETREQ</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="168" />
            <source>内核复位</source>
            <translation>Core reset</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="169" />
            <source>矢量复位</source>
            <translation>Vector reset</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="170" />
            <source>仅 J-Link / OpenOCD 生效；pyOCD 无等价参数，自动忽略。</source>
            <translation>Only J-Link / OpenOCD support this; pyOCD has no equivalent and it is ignored.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="300" />
            <source>McuPack：调试设置写回 mcu_project.json 失败，本次改动未保存：%1</source>
            <translation>McuPack: failed to write debug settings back to mcu_project.json; changes were not saved: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="452" />
            <source>读不到 mcupack/mcu_project.json：%1</source>
            <translation>Cannot read mcupack/mcu_project.json: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="458" />
            <source>没有构建配置</source>
            <translation>No build configuration</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="473" />
            <source>找不到 mcupack_debug.exe：把它放进 IDE 的 bin 目录或 PATH，或设环境变量 MCUPACK_DEBUG_TOOL</source>
            <translation>mcupack_debug.exe not found: put it in the IDE's bin directory or PATH, or set the MCUPACK_DEBUG_TOOL environment variable</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfigurationFactory</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="268" />
            <source>MCU Pack 调试（主应用）</source>
            <translation>MCU Pack Debug (main app)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfigurationFactory</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="269" />
            <source>MCU Pack 调试（boot）</source>
            <translation>MCU Pack Debug (boot)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfigurationFactory</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="270" />
            <source>MCU Pack 调试（app_b）</source>
            <translation>MCU Pack Debug (app_b)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfigurationFactory</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="272" />
            <source>MCU Pack 调试</source>
            <translation>MCU Pack Debug</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="38" />
            <source>OTA：更新备用槽</source>
            <translation>OTA: Update Backup Slot</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="41" />
            <source>把新镜像烧进备用 App 槽，并把运行期表切到它——复位后生效，旧槽仍在，异常可回切（回滚 = 槽互换再执行一次）。</source>
            <translation>Flash the new image into the backup App slot and switch the runtime table to it — effective after reset; the old slot remains and can be switched back (rollback = swap slots and run once more).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="48" />
            <source>McuPack 生成的工程目录（含 mcupack/mcu_project.json）</source>
            <translation>McuPack-generated project directory (contains mcupack/mcu_project.json)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="49" />
            <source>浏览…</source>
            <translation>Browse…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="50" />
            <source>工程目录：</source>
            <translation>Project directory:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="56" />
            <source>新固件 .bin（按槽基址落位，不含地址信息）</source>
            <translation>New firmware .bin (placed at the slot base address, no address info)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="58" />
            <source>镜像文件：</source>
            <translation>Image file:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="62" />
            <source>先点「检测槽」——读取参数区运行期表，确定活动/备用槽。</source>
            <translation>Click "Detect Slots" first — it reads the runtime table from the param partition to determine active/backup slots.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="65" />
            <source>检测槽</source>
            <translation>Detect Slots</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="66" />
            <source>开始更新</source>
            <translation>Start Update</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="68" />
            <source>关闭</source>
            <translation>Close</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="114" />
            <source>选择工程目录</source>
            <translation>Select Project Directory</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="122" />
            <source>选择固件镜像</source>
            <translation>Select Firmware Image</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="124" />
            <source>二进制镜像 (*.bin);;所有文件 (*)</source>
            <translation>Binary image (*.bin);;All Files (*)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="144" />
            <source>先选工程目录（McuPack 生成的那个，里面有 mcupack/mcu_project.json）</source>
            <translation>Select the project directory first (the McuPack-generated one, containing mcupack/mcu_project.json)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="147" />
            <source>%1 不存在——这里要选 McuPack 生成的工程目录</source>
            <translation>%1 does not exist — select the McuPack-generated project directory here</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="154" />
            <source>%1 不存在——该工程不是带分区的 McuPack 工程</source>
            <translation>%1 does not exist — this is not an McuPack project with partitions</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="157" />
            <source>读不开 %1：%2</source>
            <translation>Cannot read %1: %2</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="169" />
            <source>该工程没有参数分区（PARAM），无处保存运行期表——请在向导分区页加一个 PARAM 分区后重新生成</source>
            <translation>This project has no param partition (PARAM) to store the runtime table — add a PARAM partition on the wizard's partition page and regenerate</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="176" />
            <source>该工程未启用双分区，无备用槽可更新（分区表里 App 分区不足两个）</source>
            <translation>This project does not have dual App partitions; no backup slot to update (fewer than two App partitions)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="179" />
            <source>先选固件镜像 .bin</source>
            <translation>Select a firmware .bin image first</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="181" />
            <source>镜像不存在：%1</source>
            <translation>Image does not exist: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="185" />
            <source>没找到 mcupack_debug（装插件时它会挨着 IDE，或用环境变量 MCUPACK_DEBUG_TOOL 指定）</source>
            <translation>mcupack_debug not found (installed next to the IDE with the plugin, or set MCUPACK_DEBUG_TOOL)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="189" />
            <source>没找到 arm-none-eabi-gdb（%1）——在设置里选好 GCC 工具链目录</source>
            <translation>arm-none-eabi-gdb not found (%1) — select the GCC toolchain directory in Settings</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="243" />
            <source>读参数区运行期表（%1 字节）…</source>
            <translation>Reading the runtime table from the param partition (%1 bytes)…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="266" />
            <source>检测槽失败——探针没连上？看下面的输出。</source>
            <translation>Slot detection failed — probe not connected? See the output below.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="268" />
            <source>读运行期表失败（退出码 %1）。确认探针已接、器件已上电，或先用「烧录调试」验证链路。</source>
            <translation>Failed to read the runtime table (exit code %1). Check the probe is connected and the board powered, or verify the link with "Debug &amp; Flash" first.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="284" />
            <source>读回的数据不完整，重试一次。</source>
            <translation>Read-back data incomplete; retrying once.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="330" />
            <source>运行期表有效（seq=%1）</source>
            <translation>Runtime table valid (seq=%1)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="331" />
            <source>无有效运行期表（首次更新，boot 回落第一个 App）</source>
            <translation>No valid runtime table (first update; boot falls back to the first App)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="332" />
            <source>活动：%1 @ 0x%2　→　备用：%3 @ 0x%4　（%5；表记录将写入 0x%6）</source>
            <translation>Active: %1 @ 0x%2  -&gt;  Backup: %3 @ 0x%4 (%5; table record will be written to 0x%6)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="346" />
            <source>烧备用槽失败（退出码 %1）——运行期表没有动，当前固件不受影响。</source>
            <translation>Failed to flash the backup slot (exit code %1) — the runtime table was not touched; current firmware is unaffected.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="356" />
            <source>备用槽名「%1」不是 Latin1 字符，写不进运行期表。分区名只允许英文字母、数字、下划线。</source>
            <translation>Backup slot name "%1" contains non-Latin1 characters and cannot be written into the runtime table. Partition names allow only letters, digits and underscores.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="367" />
            <source>落临时记录文件失败：%1</source>
            <translation>Failed to write the temporary record file: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="376" />
            <source>写运行期表（seq=%1，active=%2，槽 0x%3）…</source>
            <translation>Writing the runtime table (seq=%1, active=%2, slot 0x%3)…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="388" />
            <source>镜像已烧进备用槽，但运行期表写入失败（退出码 %1）——复位后仍启动旧槽，可重试写表。</source>
            <translation>The image was flashed into the backup slot, but writing the runtime table failed (exit code %1) — the old slot boots after reset; retry writing the table.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="392" />
            <source>完成：%1 已就绪，复位后生效。旧槽（%2）仍在，异常可回切（回滚 = 槽互换再执行一次）。</source>
            <translation>Done: %1 is ready and takes effect after reset. The old slot (%2) remains; switch back if anything goes wrong (rollback = swap slots and run once more).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="396" />
            <source>更新完成：新镜像已在备用槽、运行期表已切换。复位（重新上电或按复位键）后生效，旧槽仍在，异常可回切。</source>
            <translation>Update complete: the new image is in the backup slot and the runtime table switched. Effective after reset (power cycle or reset button); the old slot remains and can be switched back.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="407" />
            <source>先点「检测槽」。</source>
            <translation>Click "Detect Slots" first.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="415" />
            <source>检测后工程目录已改动——槽基址可能已失效，请重新点「检测槽」。</source>
            <translation>Project directory changed after detection — the slot base address may be stale. Click "Detect Slots" again.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="417" />
            <source>[warn] %1</source>
            <translation>[warn] %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="427" />
            <source>烧备用槽 %1 @ 0x%2 …</source>
            <translation>Flashing backup slot %1 @ 0x%2 …</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="443" />
            <source>工具启动失败：%1 打不开（文件不存在或无执行权限）</source>
            <translation>Failed to start tool: %1 cannot be opened (missing or not executable)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="446" />
            <source>[error] %1</source>
            <translation>[error] %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::PackUpdatesDialog</name>
        <message>
            <location filename="../ui/pack_updates_dialog.cpp" line="24" />
            <source>Pack 更新提示</source>
            <translation>Pack Update Notice</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::PackUpdatesDialog</name>
        <message>
            <location filename="../ui/pack_updates_dialog.cpp" line="27" />
            <source>以下已安装的 pack 在商店索引里有更新的版本（仅提示，不自动更新）：</source>
            <translation>These installed packs have newer versions in the store index (notice only; no auto-update):</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::PackUpdatesDialog</name>
        <message>
            <location filename="../ui/pack_updates_dialog.cpp" line="39" />
            <source>打开 Pack 商店…</source>
            <translation>Open Pack Store…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::PackUpdatesDialog</name>
        <message>
            <location filename="../ui/pack_updates_dialog.cpp" line="40" />
            <source>关闭</source>
            <translation>Close</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="42" />
            <source>工具链下载中心</source>
            <translation>Toolchain Download Center</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="49" />
            <source>工具</source>
            <translation>Tool</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="49" />
            <source>本地</source>
            <translation>Local</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="49" />
            <source>官方最新</source>
            <translation>Official latest</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="49" />
            <source>资产大小</source>
            <translation>Asset size</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="63" />
            <source>查询最新版本</source>
            <translation>Query Latest Versions</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="64" />
            <source>下载安装</source>
            <translation>Download &amp;&amp; Install</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="65" />
            <source>从本地文件安装…</source>
            <translation>Install from Local File…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="66" />
            <source>打开官网</source>
            <translation>Open Website</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="95" />
            <source>未装</source>
            <translation>Not installed</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="97" />
            <source>已装</source>
            <translation>Installed</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="116" />
            <source>正在查询 GitHub Releases…</source>
            <translation>Querying GitHub Releases…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="127" />
            <source>仅官网链接</source>
            <translation>Website link only</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="129" />
            <source>离线模式</source>
            <translation>Offline mode</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="158" />
            <source>—（%1）</source>
            <translation>— (%1)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="176" />
            <source>无法访问 GitHub（离线/限流/防火墙）：已切换手动安装模式，仍可用「从本地文件安装…」与「打开官网」。</source>
            <translation>GitHub unreachable (offline/rate-limited/firewall): switched to manual install mode; "Install from Local File…" and "Open Website" still work.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="182" />
            <source>查询完成：%1/%2 个工具有最新版本信息。</source>
            <translation>Query done: %1/%2 tools have latest-version info.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="193" />
            <source>先「查询最新版本」并选中一行。</source>
            <translation>Run "Query Latest Versions" and select a row first.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="198" />
            <source>该行没有可下载资产（%1）。</source>
            <translation>The row has no downloadable asset (%1).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="199" />
            <source>未查询</source>
            <translation>Not queried</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="215" />
            <source>正在下载 %1…</source>
            <translation>Downloading %1…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="227" />
            <source>下载失败：%1。可「打开官网」手动下载后「从本地文件安装…」。</source>
            <translation>Download failed: %1. Use "Open Website" to download manually, then "Install from Local File…".</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="236" />
            <source>安装完成（解压到 %1）。路径可在「设置 → 环境与路径」里指定。</source>
            <translation>Install complete (extracted to %1). Set paths in "Settings -&gt; Environment and Paths".</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="241" />
            <source>解压失败：%1</source>
            <translation>Extraction failed: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="255" />
            <source>离线模式不联网下载</source>
            <translation>Offline mode does not download</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="338" />
            <source>从本地文件安装</source>
            <translation>Install from Local File</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="339" />
            <source>压缩包 (*.zip)</source>
            <translation>Archive (*.zip)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="352" />
            <source>安装完成（%1）。</source>
            <translation>Install complete (%1).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::UpgradePartitionsDialog</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="66" />
            <source>升级为 Boot + 双 App（McuPack）</source>
            <translation>Upgrade to Boot + Dual App (McuPack)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::UpgradePartitionsDialog</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="71" />
            <source>把「单 App 工程」升级成 boot + app_a + app_b 三目标结构：用户代码 src/user/ 会整体搬到 src/app/（内容一字不改），新建 src/boot/ 跳转样板，删除旧链接脚本，并重写 CMakeLists.txt / CMakePresets.json / mcupack/mcu_project.json。
目标结构为 1 BOOT + 2 App，可勾选「包含参数区」再加 1 个 PARAM（运行期活动镜像表，OTA 才可用）；类型/名字锁定，分区行可增删（至少留 1 BOOT + 1 App）与调容量基址。切换参数区会重算默认布局。落盘前请先核对下方清单，任一校验失败会整体放弃、不留半拉子工程。</source>
            <translation>Upgrade a "single-App project" into a boot + app_a + app_b three-target structure: user code src/user/ is moved wholesale to src/app/ (content untouched), a new src/boot/ jump template is created, old linker scripts are deleted, and CMakeLists.txt / CMakePresets.json / mcupack/mcu_project.json are rewritten.
The target structure is 1 BOOT + 2 Apps; check "Include param partition" to add 1 PARAM (the runtime active-image table, required for OTA); types/names are locked, partition rows can be added/removed (keep at least 1 BOOT + 1 App) and resized. Toggling the param partition recomputes the default layout. Review the list below before applying; any validation failure aborts the whole upgrade, leaving no half-done project.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::UpgradePartitionsDialog</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="82" />
            <source>包含参数区 PARAM（运行期活动镜像表 / OTA 可用；切换会重算默认分区）</source>
            <translation>Include param partition PARAM (runtime active-image table / required for OTA; toggling recomputes default partitions)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::UpgradePartitionsDialog</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="114" />
            <source>刷新预览</source>
            <translation>Refresh Preview</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::UpgradePartitionsDialog</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="117" />
            <source>应用升级…</source>
            <translation>Apply Upgrade…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::UpgradePartitionsDialog</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="120" />
            <source>关闭</source>
            <translation>Close</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::UpgradePartitionsDialog</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="171" />
            <source>打不开器件描述（%1 @ %2）：%3。确认 pack 还在原位，或先在环境诊断里刷新。</source>
            <translation>Cannot open device description (%1 @ %2): %3. Check the pack is still in place, or refresh it in Environment Diagnosis first.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::UpgradePartitionsDialog</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="173" />
            <source>器件不在包里</source>
            <translation>Device not in pack</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::UpgradePartitionsDialog</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="183" />
            <source>器件的代码区放不下 16 KB BOOT + 两个 App 分区，无法自动给出目标布局。</source>
            <translation>The device's code region cannot fit a 16 KB BOOT plus two App partitions; no target layout can be proposed automatically.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::UpgradePartitionsDialog</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="254" />
            <source>预览已生成：删除 %1 / 移动 %2 / 写入 %3 个文件。启动镜像 = %4；请逐项核对后再点「应用升级」。</source>
            <translation>Preview ready: delete %1 / move %2 / write %3 files. Boot image = %4; review each item, then click "Apply Upgrade".</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::UpgradePartitionsDialog</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="273" />
            <source>将删除 %1 个文件、移动 %2 个用户文件、写入 %3 个生成物（清单见预览）。

· 用户代码 src/user/ → src/app/ 只搬不改；src/app/ 或 src/boot/ 已有文件时整体拒绝。
· CMakeLists.txt / CMakePresets.json / mcupack/mcu_project.json 会被重写。
· 分区几何是编译期事实：升级后必须重新构建并全烧 boot + app_a + app_b 三个镜像，flash 里的旧单 App 镜像不会自动搬家。

确定继续吗？</source>
            <translation>Will delete %1 files, move %2 user files and write %3 artifacts (see the preview list).

· User code src/user/ -&gt; src/app/ is moved without modification; if src/app/ or src/boot/ already has files, the upgrade is refused entirely.
· CMakeLists.txt / CMakePresets.json / mcupack/mcu_project.json will be rewritten.
· Partition geometry is a compile-time fact: after upgrading you must rebuild and reflash all three images (boot + app_a + app_b); old single-App images in flash are not moved automatically.

Continue?</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::UpgradePartitionsDialog</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="280" />
            <source>确认结构升级</source>
            <translation>Confirm Structure Upgrade</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::UpgradePartitionsDialog</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="288" />
            <source>结构升级</source>
            <translation>Structure Upgrade</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::UpgradePartitionsDialog</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="293" />
            <source>已完成：删除 %1 / 移动 %2 / 写入 %3 个文件，用户代码内容未改动。

接下来请重新构建工程（boot / app_a / app_b 三个目标）并全部重烧；flash 里的旧镜像不会自动搬家。</source>
            <translation>Done: deleted %1 / moved %2 / wrote %3 files; user code content unchanged.

Next: rebuild the project (boot / app_a / app_b targets) and reflash all three; old images in flash are not moved automatically.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::WizardFactoryAdapter</name>
        <message>
            <location filename="../ide/wizard_factory/wizard_factory_adapter.cpp" line="47" />
            <source>MCU Pack 工程</source>
            <translation>MCU Pack Project</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::WizardFactoryAdapter</name>
        <message>
            <location filename="../ide/wizard_factory/wizard_factory_adapter.cpp" line="48" />
            <source>从 CMSIS-Pack 的器件事实生成一个能直接 cmake --preset debug 的裸机工程。</source>
            <translation>Generate a bare-metal project straight from CMSIS-Pack device facts that works with cmake --preset debug.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::WizardFactoryAdapter</name>
        <message>
            <location filename="../ide/wizard_factory/wizard_factory_adapter.cpp" line="50" />
            <source>MCU</source>
            <translation>MCU</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::WizardFactoryAdapter</name>
        <message>
            <location filename="../ide/wizard_factory/wizard_factory_adapter.cpp" line="58" />
            <source>新建 MCU Pack 工程</source>
            <translation>New MCU Pack Project</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::WizardFactoryAdapter</name>
        <message>
            <location filename="../ide/wizard_factory/wizard_factory_adapter.cpp" line="101" />
            <source>向导页面不完整，无法生成。</source>
            <translation>The wizard pages are incomplete; cannot generate.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::WizardFactoryAdapter</name>
        <message>
            <location filename="../ide/wizard_factory/wizard_factory_adapter.cpp" line="152" />
            <source>目录为空。</source>
            <translation>The directory is empty.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::WizardFactoryAdapter</name>
        <message>
            <location filename="../ide/wizard_factory/wizard_factory_adapter.cpp" line="154" />
            <source>还没选 pack / 器件。</source>
            <translation>No pack / device selected yet.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="34" />
            <source>P5 · 调试与烧录</source>
            <translation>P5 · Debug and Flashing</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <source>这些值会写进 mcupack/mcu_project.json 的 debug 段；真正启动调试在 P0-3。</source>
            <translation>These values go into the debug section of mcupack/mcu_project.json; debugging actually starts in P0-3.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <source>探针序列号；留空 = 按优先级自动选（D30）</source>
            <translation>Probe serial number; empty = pick automatically by priority (D30)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="35" />
            <source>这些值会写进 mcupack/mcu_project.json 的 debug 段。编码阶段用不上调试器——探针可以先不配，编译完 F5 下载时自动扫描在线探针，之后随时从 MCU Pack 菜单的「调试器设置…」修改。</source>
            <translation>These values go into the debug section of mcupack/mcu_project.json. No debugger is needed while coding — you can leave the probe unconfigured; it is scanned automatically when you press F5 to download after building, and can be changed anytime via MCU Pack menu &gt; Debugger Settings.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="54" />
            <source>可以先留空 = 下载时自动扫描（多探针时要求唯一或前缀匹配）</source>
            <translation>Can stay empty = scanned automatically at download time (multiple probes require a unique or prefix match)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="60" />
            <source>还没探测——点右边的按钮</source>
            <translation>Not probed yet — click the button on the right</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="62" />
            <source>探测探针</source>
            <translation>Detect Probes</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="67" />
            <source>正常连接</source>
            <translation>Normal connect</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="68" />
            <source>连接期间保持复位（under-reset，老 ST-Link 适用）</source>
            <translation>Connect under reset (under-reset; older ST-Links)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="70" />
            <source>连接前先复位一次（pre-reset，固件改过调试脚时用）</source>
            <translation>Reset once before connecting (pre-reset; for firmware that changed the debug pins)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="76" />
            <source>区域擦除（按扇区，速度快）</source>
            <translation>Sector erase (per sector, fast)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="77" />
            <source>全芯片擦除（整片抹平，慢；换镜像/救砖用）</source>
            <translation>Chip erase (whole chip, slow; for image swap / recovery)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="86" />
            <source> 秒</source>
            <translation> s</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="89" />
            <source>调试时冻结 IWDG（D31 建议③）</source>
            <translation>Freeze IWDG during debug (D31 recommendation ③)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="92" />
            <source>烧录后校验（读回比对）</source>
            <translation>Verify after flashing (read-back compare)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="102" />
            <source>后端：</source>
            <translation>Backend:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="107" />
            <source>探针（可选）：</source>
            <translation>Probe (optional):</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <source>探针：</source>
            <translation>Probe:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="109" />
            <source>连接模式：</source>
            <translation>Connect mode:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="110" />
            <source>烧录擦除：</source>
            <translation>Flash erase:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="111" />
            <source>GDB Server 起始端口：</source>
            <translation>GDB server base port:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="112" />
            <source>调试超时：</source>
            <translation>Debug timeout:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="214" />
            <source>🔴 没找到 %1（设置目录、工具根 sdk、PATH 都没有）；生成不受影响，但 P0-3 之前点不了调试。</source>
            <translation>🔴 %1 not found (not in the settings directory, the tools root sdk, or PATH); generation is unaffected, but debug is unavailable before P0-3.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="220" />
            <source>🟢 找到：%1</source>
            <translation>🟢 Found: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="237" />
            <source>正在探测探针（pyOCD / J-Link，几秒钟）…</source>
            <translation>Probing probes (pyOCD / J-Link, a few seconds)…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="256" />
            <source>没有可选的探针</source>
            <translation>No probes available</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="258" />
            <source>🔴 %1</source>
            <translation>🔴 %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="301" />
            <source>🟢 已选 %1 —— %2</source>
            <translation>🟢 Selected %1 — %2</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="31" />
            <source>P2 · 芯片与器件</source>
            <translation>P2 · Chip and Device</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="32" />
            <source>按厂家·系列选芯片，或直接搜索器件名/订购型号；非芯片包自动过滤。</source>
            <translation>Pick chips by vendor · series, or search device names / order codes directly; non-chip packs are filtered out.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="38" />
            <source>搜索器件或订购型号（当前系列内过滤；输入厂家名如 apm32 可跨系列搜索）</source>
            <translation>Search devices or order codes (filtered within the current series; a vendor name like apm32 searches across series)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="46" />
            <source>选中器件后显示 Flash/RAM/算法/SVD 等事实</source>
            <translation>After selecting a device, facts like Flash/RAM/algorithms/SVD are shown</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="58" />
            <source>芯片系列：</source>
            <translation>Chip series:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="60" />
            <source>在线下载…</source>
            <translation>Download online…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="61" />
            <source>打开 Pack 商店：从 Keil 官方索引下载安装 pack，装完自动重扫</source>
            <translation>Open the Pack Store: download and install packs from the Keil official index; rescans automatically when done</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="85" />
            <source>没有 pack 根目录：先到「工具 → 选项 → MCU Pack → 环境与路径」设一个，或设环境变量 MCUPACK_TOOLS_ROOT。</source>
            <translation>No pack root directory: set one in "Tools -&gt; Options -&gt; MCU Pack -&gt; Environment and Paths", or set MCUPACK_TOOLS_ROOT.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="115" />
            <source>正在扫描 %1 个目录…</source>
            <translation>Scanning %1 directories…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="134" />
            <source>扫到 %1 个 .pack，但没有一个能解析出器件。</source>
            <translation>Found %1 .pack files, but none yielded devices.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="146" />
            <source>正在解析 %1 个芯片包…</source>
            <translation>Parsing %1 chip packs…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="160" />
            <source>已过滤非芯片包：%1</source>
            <translation>Filtered out non-chip packs: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="160" />
            <source>、</source>
            <translation>, </translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="162" />
            <source>%1 个包解析失败</source>
            <translation>%1 packs failed to parse</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="163" />
            <source>扫到 %1 个芯片包，聚合为 %2 系列 / %3 款器件。%4</source>
            <translation>Found %1 chip packs, aggregated into %2 series / %3 devices. %4</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="167" />
            <source>；</source>
            <translation>; </translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="185" />
            <source>没有可用的芯片包：见上方过滤/失败说明。</source>
            <translation>No usable chip packs: see the filter/failure notes above.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="220" />
            <source>订购型号：%1</source>
            <translation>Order code: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="254" />
            <source>当前系列无匹配，已跨系列搜索（可输入厂家名如 stm32 / apm32）</source>
            <translation>No match in the current series; searched across series (enter a vendor name like stm32 / apm32)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="260" />
            <source>没有匹配的器件：%1</source>
            <translation>No matching devices: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="292" />
            <source>来源：%1 %2</source>
            <translation>Source: %1 %2</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="298" />
            <source>%1（按系列档案 %2）</source>
            <translation>%1 (per series profile %2)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="300" />
            <source>(pack 未写，默认 cortex-m3)</source>
            <translation>(pack missing; default cortex-m3)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="302" />
            <source>内核：%1</source>
            <translation>Core: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="303" />
            <source>Flash：%1 KB @ 0x%2</source>
            <translation>Flash: %1 KB @ 0x%2</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="305" />
            <source>RAM：%1 KB</source>
            <translation>RAM: %1 KB</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="306" />
            <source>编译宏：%1</source>
            <translation>Compile defines: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="307" />
            <source>core 头：%1</source>
            <translation>Core headers: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="308" />
            <source>SVD：%1</source>
            <translation>SVD: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="308" />
            <source>(无)</source>
            <translation>(none)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="309" />
            <source>Flash 算法：%1 个</source>
            <translation>Flash algorithms: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="43" />
            <source>Pack 商店</source>
            <translation>Pack Store</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="46" />
            <source>刷新</source>
            <translation>Refresh</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="48" />
            <source>关键字过滤（厂商 / pack 名）</source>
            <translation>Keyword filter (vendor / pack name)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="54" />
            <source>厂商</source>
            <translation>Vendor</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="54" />
            <source>Pack</source>
            <translation>Pack</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="54" />
            <source>版本</source>
            <translation>Version</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="54" />
            <source>大小</source>
            <translation>Size</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="54" />
            <source>日期</source>
            <translation>Date</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="55" />
            <source>状态</source>
            <translation>Status</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="66" />
            <source>下载安装</source>
            <translation>Download &amp;&amp; Install</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="67" />
            <source>手动 URL…</source>
            <translation>Manual URL…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="68" />
            <source>从本地文件安装…</source>
            <translation>Install from Local File…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="69" />
            <source>关闭</source>
            <translation>Close</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="113" />
            <source>已加载本地缓存索引（%1 个 pack 版本）。</source>
            <translation>Loaded cached local index (%1 pack versions).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="118" />
            <source>当前处于离线模式：缓存索引更新于 %1。仍可「手动 URL…」或「从本地文件安装…」。</source>
            <translation>Offline mode: the cached index was updated %1. "Manual URL…" and "Install from Local File…" still work.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="127" />
            <source>当前处于离线模式：无法获取索引。仍可「手动 URL…」或「从本地文件安装…」。</source>
            <translation>Offline mode: cannot fetch the index. "Manual URL…" and "Install from Local File…" still work.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="133" />
            <source>正在下载索引 %1…</source>
            <translation>Downloading index %1…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="159" />
            <source>索引下载失败：%1。当前显示的是更新于 %2 的缓存索引，仍可「手动 URL…」或「从本地文件安装…」。</source>
            <translation>Index download failed: %1. Showing the cached index updated %2; "Manual URL…" and "Install from Local File…" still work.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="167" />
            <source>索引解析失败：%1</source>
            <translation>Index parsing failed: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="172" />
            <source>索引已更新：%1 个 pack 版本。</source>
            <translation>Index updated: %1 pack versions.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="202" />
            <source>未知</source>
            <translation>Unknown</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="220" />
            <source>已装</source>
            <translation>Installed</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="223" />
            <source>最新</source>
            <translation>Latest</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="223" />
            <source>可更新（已装 %1）</source>
            <translation>Updatable (installed %1)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="232" />
            <source>先在树里选一个具体版本。</source>
            <translation>Select a specific version in the tree first.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="241" />
            <source>手动 URL 安装</source>
            <translation>Manual URL Install</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="242" />
            <source>pack 下载地址（https）：</source>
            <translation>Pack download URL (https):</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="251" />
            <source>从本地文件安装</source>
            <translation>Install from Local File</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="251" />
            <source>CMSIS Pack (*.pack *.zip)</source>
            <translation>CMSIS Pack (*.pack *.zip)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="314" />
            <source>安装仍在进行，取消并关闭？</source>
            <translation>Installation still in progress. Cancel and close?</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="324" />
            <source>正在取消安装…</source>
            <translation>Cancelling installation…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="342" />
            <source>安装已取消。</source>
            <translation>Installation cancelled.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="345" />
            <source>安装失败</source>
            <translation>Install failed</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="351" />
            <source>安装完成：%1（%2）</source>
            <translation>Install complete: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="353" />
            <source>安装完成：%1。向导立即可选。</source>
            <translation>Install complete: %1. Selectable in the wizard immediately.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionBar</name>
        <message>
            <location filename="../ui/wizard/partition_bar.cpp" line="216" />
            <source>选好器件后在这里拖动划分区（当前无代码区信息）</source>
            <translation>After selecting a device, drag here to lay out partitions (no code-region info yet)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionBar</name>
        <message>
            <location filename="../ui/wizard/partition_bar.cpp" line="244" />
            <source>%1
%2 KB</source>
            <translation>%1
%2 KB</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionBar</name>
        <message>
            <location filename="../ui/wizard/partition_bar.cpp" line="267" />
            <source>%1 %2 KB</source>
            <translation>%1 %2 KB</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionBar</name>
        <message>
            <location filename="../ui/wizard/partition_bar.cpp" line="276" />
            <source>｜%1 %2 KB</source>
            <translation>|%1 %2 KB</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="39" />
            <source>分区布局（可选）</source>
            <translation>Partition Layout (optional)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="40" />
            <source>默认单镜像，和没有这一页完全一样；要 boot + app + 参数区（含双 App OTA）时在这里划。地址按代码区（IROM1/startup）校验，非法布局会在本页被拦下，不会带病生成。</source>
            <translation>Default is a single image, exactly the same as without this page; lay out partitions here for boot + app + param (incl. dual-App OTA). Addresses are validated against the code region (IROM1/startup); illegal layouts are blocked on this page and never generate.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="44" />
            <source>名称</source>
            <translation>Name</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="44" />
            <source>类型</source>
            <translation>Type</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="44" />
            <source>起始地址</source>
            <translation>Start Address</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="44" />
            <source>大小 (KB)</source>
            <translation>Size (KB)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="53" />
            <source>添加分区</source>
            <translation>Add Partition</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="55" />
            <source>删除选中行</source>
            <translation>Delete Selected Row</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="58" />
            <source>上移</source>
            <translation>Move Up</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="60" />
            <source>把选中分区在地址序里前移（起始地址更靠前）。</source>
            <translation>Move the selected partition earlier in address order (lower start address).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="61" />
            <source>下移</source>
            <translation>Move Down</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="63" />
            <source>把选中分区在地址序里后移（起始地址更靠后）。</source>
            <translation>Move the selected partition later in address order (higher start address).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="65" />
            <source>预设：单镜像</source>
            <translation>Preset: Single Image</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="66" />
            <source>预设：Boot+App+Param</source>
            <translation>Preset: Boot+App+Param</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="67" />
            <source>预设：双 App OTA</source>
            <translation>Preset: Dual-App OTA</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="79" />
            <source>本工程生成的代码（.text/.rodata/拷贝表）落到启动镜像分区：
· 选 BOOT：本工程是引导——生成跳转样板 + 运行期表查询，负责把 App 带起来；
· 选 App（如 OTA_A）：本工程是应用——代码落到该槽，OTA「更新备用槽」烧的就是这份 bin；
· 单镜像工程只有一项，怎么选都一样。</source>
            <translation>The project's generated code (.text/.rodata/copy table) goes into the boot-image partition:
· BOOT: this project is a bootloader — generates the jump template + runtime table lookup and brings the App up;
· App (e.g. OTA_A): this project is an application — code goes into that slot; OTA "Update Backup Slot" flashes this bin;
· Single-image projects have one item; any choice is the same.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="89" />
            <source>默认取 pack（KB）</source>
            <translation>Default from pack (KB)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="92" />
            <source>启用第二 RAM 块（IRAM2/CCM，落 .data2/.bss2）</source>
            <translation>Enable a second RAM block (IRAM2/CCM; outputs .data2/.bss2)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="96" />
            <source>勾选后链接脚本落 RAM2 区与 .data2/.bss2 段；变量用 __attribute__((section(".data2"))) 放进去。注意 CCM 不宜放栈（DMA 不可达），栈仍在主 RAM。</source>
            <translation>When checked, the linker script gets the RAM2 region and .data2/.bss2 sections; place variables with __attribute__((section(".data2"))). Note: CCM is not suitable for the stack (unreachable by DMA); the stack stays in main RAM.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="113" />
            <source>启动镜像：</source>
            <translation>Boot image:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="117" />
            <source>RAM 覆写 (KB)：</source>
            <translation>RAM override (KB):</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="154" />
            <source>boot 分区（最多 2 个）</source>
            <translation>boot partitions (max 2)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="155" />
            <source>app 分区（最多 2 个）</source>
            <translation>app partitions (max 2)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="156" />
            <source>param 分区（数量不限）</source>
            <translation>param partitions (unlimited)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="179" />
            <source>🟡 先点选要移动的分区（点该行的容量框即可选中），再上移。</source>
            <translation>🟡 Select the partition to move first (click its size box to select it), then Move Up.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="187" />
            <source>🟡 已是第一个分区，无法再上移。</source>
            <translation>🟡 Already the first partition; cannot move up.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="194" />
            <source>🟡 先点选要移动的分区（点该行的容量框即可选中），再下移。</source>
            <translation>🟡 Select the partition to move first (click its size box to select it), then Move Down.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="202" />
            <source>🟡 已是最后一个分区，无法再下移。</source>
            <translation>🟡 Already the last partition; cannot move down.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="231" />
            <source>默认取 pack：0x%1 (%2 KB)</source>
            <translation>Default from pack: 0x%1 (%2 KB)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="360" />
            <source>%1 类型分区已达上限（%2 个）——OTA 双槽/引导双 bank的语义边界，请先删除或重新生成工程。</source>
            <translation>%1 partitions have reached the limit (%2) — the semantic boundary of OTA dual slots / dual-bank boot; delete some or regenerate the project.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="364" />
            <source>🟡 %1</source>
            <translation>🟡 %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="367" />
            <source>无法添加分区</source>
            <translation>Cannot add partition</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="410" />
            <source>当前布局已占满代码区，剩余空间不足 1 KB，无法新增分区。

现布局：
%1

请先把某个分区改小腾出空间，再点「添加分区」；要参数区也可以直接勾选上方「含参数区」，自动从 App 尾部切出。</source>
            <translation>The current layout fills the code region; less than 1 KB remains, so no partition can be added.

Current layout:
%1

Shrink a partition first, then click "Add Partition"; for a param partition you can also check "Include param partition" above to cut it from the App tail automatically.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="415" />
            <source>🟡 剩余空间不足 1 KB，无法新增分区（已用到 %1，代码区上限 %2）——请先缩小某个分区。</source>
            <translation>🟡 Less than 1 KB remains, cannot add a partition (%1 used, code region limit %2) — shrink a partition first.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="420" />
            <source>代码区已满，无法添加分区</source>
            <translation>Code region full; cannot add partition</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="460" />
            <source>boot</source>
            <translation>boot</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="461" />
            <source>app</source>
            <translation>app</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="462" />
            <source>param</source>
            <translation>param</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="569" />
            <source>🟡 先选中要删除的分区行（或点进某一行），再点「删除选中行」。</source>
            <translation>🟡 Select the partition row to delete first (or click into a row), then click "Delete Selected Row".</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="591" />
            <source>至少要保留 1 个 BOOT 分区与 1 个 App 分区（多 target 工程的最小形态）——当前选择会删空其中一类。</source>
            <translation>At least 1 BOOT partition and 1 App partition must remain (the minimal multi-target form) — the current selection would empty one of them.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="596" />
            <source>无法删除分区</source>
            <translation>Cannot delete partition</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="637" />
            <source>🟡 代码区 %1 KB 放不下 16K boot + 16K param，请手动划或换器件。</source>
            <translation>🟡 The %1 KB code region cannot fit 16K boot + 16K param; lay it out manually or pick another device.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="652" />
            <source>🟡 代码区 %1 KB 划不出两个 App 区，请手动划或换器件。</source>
            <translation>🟡 The %1 KB code region cannot fit two App regions; lay them out manually or pick another device.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="783" />
            <source>第 %1 行类型控件丢失</source>
            <translation>Row %1: type widget missing</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="795" />
            <source>第 %1 行起始地址不是合法十六进制（形如 0x08004000）</source>
            <translation>Row %1: start address is not valid hex (e.g. 0x08004000)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="802" />
            <source>第 %1 行大小控件丢失</source>
            <translation>Row %1: size widget missing</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1018" />
            <source>🟡 为容纳 %1 的新容量，%2 已自动缩至 %3 KB（代码区 %4 KB，分区仍合法）。</source>
            <translation>🟡 To fit %1's new size, %2 was auto-shrunk to %3 KB (code region %4 KB; layout still valid).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1057" />
            <source>🟡 %1 最大可设 %2 KB：其余分区已占 %3 KB / 代码区 %4 KB，已按上限钳制。</source>
            <translation>🟡 %1 can be at most %2 KB: other partitions occupy %3 KB / code region %4 KB; clamped to the limit.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1103" />
            <source>🔴 RAM 覆写不是合法的 KB 数字（留空 = 默认取 pack）。</source>
            <translation>🔴 RAM override is not a valid KB number (empty = default from pack).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1113" />
            <source>🔴 %1</source>
            <translation>🔴 %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1121" />
            <source>🟢 单镜像（不分区）：与既有行为一致</source>
            <translation>🟢 Single image (no partitions): same as the existing behavior</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1129" />
            <source>🟡 已填分区但还没选器件：回上一页选 pack / 器件后才能按代码区校验。</source>
            <translation>🟡 Partitions filled but no device selected: go back and select a pack / device to validate against the code region.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1175" />
            <source>🟢 %1 个分区共 %2 KB / 代码区 %3 KB；多 target：%4 一次编出（每 BOOT/App 分区一个目标，用户代码放 src/boot/ 与 src/app/，启动镜像不用选）。</source>
            <translation>🟢 %1 partitions totaling %2 KB / code region %3 KB; multi-target: %4 built in one pass (one target per BOOT/App partition; user code goes to src/boot/ and src/app/; no boot-image selection needed).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1183" />
            <source>🟢 %1 个分区共 %2 KB / 代码区 %3 KB；启动镜像 %4。生成时链接脚本按分区改写，并额外产出 src/partitions.h。</source>
            <translation>🟢 %1 partitions totaling %2 KB / code region %3 KB; boot image %4. The linker script is rewritten per partition and src/partitions.h is generated.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1193" />
            <source>
⚠ 分区 %1 载入时大小不足整 KB，已按 KB 取整显示——保存将缩界。</source>
            <translation>
⚠ Partition %1 loaded with a size under 1 KB and was rounded up for display; saving will shrink boundaries.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="90" />
            <source>P1 · 工程</source>
            <translation>P1 · Project</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="91" />
            <source>工程名与目录。留空则用器件名小写；目标目录已有文件时需要显式勾选覆盖。</source>
            <translation>Project name and directory. Empty name uses the lowercase device name; overwriting a non-empty target directory requires an explicit check.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="96" />
            <source>例如 stm32f103ze-blink</source>
            <translation>e.g. stm32f103ze-blink</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="101" />
            <source>浏览…</source>
            <translation>Browse…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="106" />
            <source>目标目录已有文件时覆盖</source>
            <translation>Overwrite when the target directory has files</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="109" />
            <source>全部用默认</source>
            <translation>Use all defaults</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="110" />
            <source>工程名留空（用器件名）、目录用文档目录、参数取设置页默认值</source>
            <translation>Empty project name (device name), documents directory, and defaults from the settings page</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="117" />
            <source>工程名：</source>
            <translation>Project name:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="118" />
            <source>目录：</source>
            <translation>Directory:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="206" />
            <source>选择工程目录</source>
            <translation>Select Project Directory</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="239" />
            <source>工程名留空 → 生成时用器件名小写。</source>
            <translation>Empty project name -&gt; the lowercase device name is used at generation.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="242" />
            <source>目录不存在或不可写：%1</source>
            <translation>Directory does not exist or is not writable: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="244" />
            <source>目标目录已有文件：%1（勾选“覆盖”才能继续）</source>
            <translation>Target directory has files: %1 (check "Overwrite" to continue)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="246" />
            <source>将创建：%1</source>
            <translation>Will create: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="34" />
            <source>P6 · 汇总</source>
            <translation>P6 · Summary</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="35" />
            <source>点「完成」后才会写盘：清单先在内存里渲染，落盘交给 Qt Creator，覆盖前逐文件询问。</source>
            <translation>Nothing is written until you click "Finish": the list is rendered in memory first, and Qt Creator asks per file before overwriting.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="47" />
            <source>将要生成</source>
            <translation>To be generated</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="51" />
            <source>目录：</source>
            <translation>Directory:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="54" />
            <source>工程名：留空 → 用器件名小写</source>
            <translation>Project name: empty -&gt; lowercase device name</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="56" />
            <source>工程名：%1</source>
            <translation>Project name: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="61" />
            <source>冲突：目标目录已有文件，且没有勾选覆盖 → 生成会被拒绝</source>
            <translation>Conflict: the target directory has files and "Overwrite" is unchecked -&gt; generation will be refused</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="66" />
            <source>器件：%1（%2）</source>
            <translation>Device: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="68" />
            <source>Flash / RAM：%1 KB / %2 KB</source>
            <translation>Flash / RAM: %1 KB / %2 KB</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="71" />
            <source>还没选器件</source>
            <translation>No device selected yet</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="79" />
            <source>模板：%1；HSE %2 MHz</source>
            <translation>Template: %1; HSE %2 MHz</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="80" />
            <source>栈 %1 KB / 堆 %2 KB</source>
            <translation>Stack %1 KB / Heap %2 KB</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="82" />
            <source>printf：%1</source>
            <translation>printf: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="83" />
            <source>关闭</source>
            <translation>Close</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="85" />
            <source>LED：%1</source>
            <translation>LED: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="86" />
            <source>不点灯</source>
            <translation>No LED</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="90" />
            <source>（低电平点亮）</source>
            <translation>(lit at low level)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="98" />
            <source>外设导入：%1</source>
            <translation>Peripheral import: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="99" />
            <source>无（仅基础集）</source>
            <translation>None (base set only)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="105" />
            <source>分区：单镜像（不分区）</source>
            <translation>Partitions: single image (no partitions)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="119" />
            <source>分区：%1；启动镜像 %2，共 %3 KB</source>
            <translation>Partitions: %1; boot image %2, %3 KB total</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="126" />
            <source>RAM：默认取 pack%1；IRAM2：%2</source>
            <translation>RAM: default from pack%1; IRAM2: %2</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="127" />
            <source>（覆写 %1 KB）</source>
            <translation>(override %1 KB)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="128" />
            <source>启用（.data2/.bss2）</source>
            <translation>Enabled (.data2/.bss2)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="128" />
            <source>不启用</source>
            <translation>Disabled</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="132" />
            <source>gcc：%1（%2）</source>
            <translation>gcc: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="134" />
            <source>已探测可用</source>
            <translation>Probed, available</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="135" />
            <source>探测不可用</source>
            <translation>Probed, unavailable</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="136" />
            <source>未探测，生成器会再探一次</source>
            <translation>Not probed; the generator probes again</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="137" />
            <source>优化：debug %1 / release %2；C 标准 %3；语言 %4</source>
            <translation>Optimization: debug %1 / release %2; C standard %3; language %4</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="142" />
            <source>用户宏：%1；头目录：%2；警告等级：%3</source>
            <translation>User defines: %1; include dirs: %2; warning level: %3</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="148" />
            <source>调试：%1；端口 %2；超时 %3 s；%4%5%6</source>
            <translation>Debug: %1; port %2; timeout %3 s; %4%5%6</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="152" />
            <source>冻结看门狗；</source>
            <translation>Freeze watchdog; </translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="153" />
            <source>烧录校验；</source>
            <translation>Flash verify; </translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="153" />
            <source>不校验；</source>
            <translation>No verify; </translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="154" />
            <source>全芯片擦除</source>
            <translation>Chip erase</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="155" />
            <source>区域擦除</source>
            <translation>Sector erase</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="158" />
            <source>生成器会落盘这些（实际清单以生成结果为准）：</source>
            <translation>The generator will write these (the actual list is what generation produces):</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::SummaryPage</name>
        <message>
            <location filename="../ui/wizard/summary_page.cpp" line="173" />
            <source>实际 Flash/RAM 占用要等编译后才知道（生成阶段没有 size 结果），所以这里不给预测数字。</source>
            <translation>Actual Flash/RAM usage is only known after compiling (no size results at generation time), so no prediction is shown here.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="38" />
            <source>P3 · 模板与时钟</source>
            <translation>P3 · Template and Clock</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="39" />
            <source>模板决定源码形态；HSE、栈/堆、printf 串口与 LED 引脚都会写进生成的工程。</source>
            <translation>The template decides the source layout; HSE, stack/heap, printf UART and LED pin all go into the generated project.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="46" />
            <source>模板</source>
            <translation>Template</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="69" />
            <source>自定义（手动填写）</source>
            <translation>Custom (enter manually)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="77" />
            <source>自定义</source>
            <translation>Custom</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="122" />
            <source>关闭（不用 printf）</source>
            <translation>Off (no printf)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="137" />
            <source>不点灯</source>
            <translation>No LED</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="159" />
            <source>低电平点亮（阳极接 3.3V）</source>
            <translation>Lit at low level (anode to 3.3V)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="165" />
            <source>外设导入（随库一起拷进工程并开好配置）</source>
            <translation>Peripheral import (copied into the project with the library, pre-configured)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="171" />
            <source>板级预设：</source>
            <translation>Board preset:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="172" />
            <source>HSE：</source>
            <translation>HSE:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="173" />
            <source>栈：</source>
            <translation>Stack:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="174" />
            <source>堆：</source>
            <translation>Heap:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="175" />
            <source>printf 串口：</source>
            <translation>printf UART:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="178" />
            <source>引脚</source>
            <translation>Pin</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="182" />
            <source>LED：</source>
            <translation>LED:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="418" />
            <source>模板不存在。</source>
            <translation>Template does not exist.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="420" />
            <source>该模板本期未实现：%1</source>
            <translation>Template not implemented in this release: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="422" />
            <source>HSE 必须在 1~50 MHz（当前 %1 MHz）。</source>
            <translation>HSE must be 1-50 MHz (current %1 MHz).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="424" />
            <source>栈+堆 %1 KB 超过 RAM 的 1/4（%2 KB）。</source>
            <translation>Stack+heap %1 KB exceeds 1/4 of RAM (%2 KB).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="429" />
            <source>将使用 %1，HSE %2 MHz，栈 %3 KB + 堆 %4 KB%5。</source>
            <translation>Will use %1, HSE %2 MHz, stack %3 KB + heap %4 KB%5.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="434" />
            <source>，导入外设 %1/%2</source>
            <translation>, importing peripherals %1/%2</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="27" />
            <source>P4 · 工具链与构建</source>
            <translation>P4 · Toolchain and Build</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="28" />
            <source>gcc 目录决定 preset 里的 MCU_GCC_DIR；探测只读（跑 --version，不改任何文件）。</source>
            <translation>The gcc directory sets MCU_GCC_DIR in the presets; probing is read-only (runs --version, changes nothing).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <source>例如 E:\work\mcuPlugin\tools\sdk\gcc-12.3</source>
            <translation>e.g. E:\work\mcuPlugin\tools\sdk\gcc-12.3</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="32" />
            <source>例如 D:\tools\sdk\gcc-12.3（或留空用扫描）</source>
            <translation>e.g. D:\tools\sdk\gcc-12.3 (or leave empty to scan)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="34" />
            <source>浏览…</source>
            <translation>Browse…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="35" />
            <source>探测</source>
            <translation>Detect</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="36" />
            <source>在后台跑 arm-none-eabi-gcc --version 等检查，不阻塞界面</source>
            <translation>Runs arm-none-eabi-gcc --version and similar checks in the background without blocking the UI</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="63" />
            <source>C</source>
            <translation>C</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="64" />
            <source>C++（.cpp，静态构造生效）</source>
            <translation>C++ (.cpp; static initializers work)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="70" />
            <source>可选，空格分隔，如：BOOTLOADER APP_VERSION=2</source>
            <translation>Optional, space-separated, e.g. BOOTLOADER APP_VERSION=2</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="72" />
            <source>只允许标识符或 NAME=VALUE；含引号、括号、$、分号、空白或换行的项会被忽略（防止注入 CMakeLists）。</source>
            <translation>Only identifiers or NAME=VALUE allowed; entries with quotes, parentheses, $, semicolons, whitespace or newlines are ignored (prevents CMakeLists injection).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="78" />
            <source>可选，分号分隔，如：src/user;D:/libs/middleware/include</source>
            <translation>Optional, semicolon-separated, e.g. src/user;D:/libs/middleware/include</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="79" />
            <source>支持中文/空格与绝对路径；含引号、$、分号或换行的目录会被忽略（防止注入 CMakeLists）。</source>
            <translation>Non-ASCII/spaces and absolute paths are supported; directories with quotes, $, semicolons or newlines are ignored (prevents CMakeLists injection).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="84" />
            <source>无（-W 不开）</source>
            <translation>None (-W off)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="85" />
            <source>默认（-Wall）</source>
            <translation>Default (-Wall)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="86" />
            <source>全部（-Wall -Wextra）</source>
            <translation>All (-Wall -Wextra)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="87" />
            <source>全部 + 警告即错误（-Werror）</source>
            <translation>All + warnings as errors (-Werror)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="92" />
            <source>还没探测。生成器会自己再探一次（同一份 ToolchainProbe），这里只是让你早点看到红黄绿。</source>
            <translation>Not probed yet. The generator probes again on its own (same ToolchainProbe); this just shows red/yellow/green earlier.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="96" />
            <source>gcc 目录：</source>
            <translation>gcc directory:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="97" />
            <source>debug 优化：</source>
            <translation>Debug optimization:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="98" />
            <source>release 优化：</source>
            <translation>Release optimization:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="99" />
            <source>C 标准：</source>
            <translation>C standard:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="100" />
            <source>语言：</source>
            <translation>Language:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="101" />
            <source>用户宏：</source>
            <translation>User defines:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="102" />
            <source>头目录：</source>
            <translation>Include dirs:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="103" />
            <source>警告等级：</source>
            <translation>Warning level:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="111" />
            <source>生成后由 IDE 打开 CMakeLists.txt；「生成后立即构建」尚未接线（P0-3 与调试/构建一起做）。</source>
            <translation>After generation the IDE opens CMakeLists.txt; "build right after generation" is not wired yet (P0-3, together with debug/build).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="124" />
            <source>路径变了，需要重新探测。</source>
            <translation>The path changed; re-probe needed.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="201" />
            <source>选择 ARM GNU 工具链根目录（其下有 bin/）</source>
            <translation>Select the ARM GNU toolchain root (contains bin/)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="209" />
            <source>上一次探测还在进行，请稍等。</source>
            <translation>Previous probing is still running, please wait.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="213" />
            <source>先填 gcc 目录。</source>
            <translation>Fill in the gcc directory first.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="217" />
            <source>探测中…（后台线程）</source>
            <translation>Probing… (background thread)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="228" />
            <source>编译版本：%1</source>
            <translation>Compiler version: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="228" />
            <source>(未取到)</source>
            <translation>(not captured)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="230" />
            <source>target：%1</source>
            <translation>target: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="233" />
            <source>缺程序：%1</source>
            <translation>Missing program: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="235" />
            <source>缺能力：%1</source>
            <translation>Missing capability: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="237" />
            <source>降级：%1</source>
            <translation>Downgraded: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="251" />
            <source>🟢 可用：</source>
            <translation>🟢 Available:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ToolchainPage</name>
        <message>
            <location filename="../ui/wizard/toolchain_page.cpp" line="251" />
            <source>🔴 不可用：</source>
            <translation>🔴 Unavailable:</translation>
        </message>
    </context>
</TS>
