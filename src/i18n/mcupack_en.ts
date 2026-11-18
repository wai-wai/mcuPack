<?xml version='1.0' encoding='utf-8'?>
<TS version="2.1" language="en_US">
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="441" />
            <source>调试：找不到 MCU Pack 运行配置</source>
            <translation>Debug: MCU Pack run configuration not found</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="446" />
            <source>调试：读不到 mcupack/mcu_project.json：%1</source>
            <translation>Debug: cannot read mcupack/mcu_project.json: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="453" />
            <source>调试：工程里「下载后」选的是「复位运行（纯烧录）」，与 F5 调试会话冲突。请在 Run 页改回「停在 main 断点（调试）」；纯烧录请用工具菜单或 mcupack_debug --run 命令行。</source>
            <translation>Debug: the project's "After download" is set to "Run after reset (flash only)", which conflicts with the F5 debug session. Set it back to "Halt at main breakpoint (debug)" on the Run page; for flash-only use the Tools menu or the mcupack_debug --run command line.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="477" />
            <source>调试：找不到 arm-none-eabi-gdb（工具链目录 %1）</source>
            <translation>Debug: arm-none-eabi-gdb not found (toolchain directory %1)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="510" />
            <source>MCU Debug (%1)</source>
            <translation>MCU Debug (%1)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="551" />
            <source>未找到 pyOCD 探针序列号，全芯片擦除回退为区域擦除</source>
            <translation>No pyOCD probe serial number found; chip erase falls back to sector erase</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="585" />
            <source>调试目标 buildKey=%1，镜像=%2，软启动=%3</source>
            <translation>Debug target buildKey=%1, image=%2, soft start=%3</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="587" />
            <source>不注入（复位直达）</source>
            <translation>No injection (reset straight to run)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="588" />
            <source>注入 SP/PC</source>
            <translation>Inject SP/PC</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="613" />
            <source>断点即时生效脚本（pyOCD 运行中下断点）落盘或存在性校验失败，运行中新增断点要等下次暂停才会武装</source>
            <translation>Failed to write or verify the instant-breakpoint script (pyOCD breakpoints while running); breakpoints added while running are armed only at the next halt</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="619" />
            <source>运行时间测量已开启：观察窗口加 *(unsigned int*)0xE0001004，两次停点差值 ÷ SystemCoreClock = 秒</source>
            <translation>Run-time measurement enabled: add *(unsigned int*)0xE0001004 to the watch window; delta between two halts / SystemCoreClock = seconds</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="644" />
            <source>外设寄存器视图：SVD 已就绪（%1）。工具条「外设」开关可显隐浮动外设面板；内置 Peripheral Registers 面板仍可右键 → View Groups 选择外设</source>
            <translation>Peripheral register view: SVD ready (%1). The toolbar "Peripherals" toggle shows/hides the floating panel; the built-in Peripheral Registers panel still lists peripherals via right-click -&gt; View Groups</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="650" />
            <source>浮动外设面板解析 SVD 失败，内置 Peripheral Registers 不受影响</source>
            <translation>Floating peripheral panel failed to parse the SVD; the built-in Peripheral Registers panel is unaffected</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="654" />
            <source>外设寄存器视图不可用（不影响调试）：%1</source>
            <translation>Peripheral register view unavailable (debug unaffected): %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="689" />
            <source>调试服务器 %1 秒内未报告就绪，仍继续启动调试器。</source>
            <translation>Debug server did not report ready within %1 s; starting the debugger anyway.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="711" />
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
            <translation>%1.%2: installed %3 -&gt; latest %4%5</translation>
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
            <translation>Debug and Flashing</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/mcupack_settings_widget.cpp" line="63" />
            <source>网络与下载</source>
            <translation>Network and Downloads</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/mcupack_settings_widget.cpp" line="64" />
            <source>诊断与日志</source>
            <translation>Diagnostics and Logs</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/mcupack_settings_widget.cpp" line="153" />
            <source>上一次诊断还在进行，请稍等…</source>
            <translation>Previous diagnosis is still running, please wait…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/mcupack_settings_widget.cpp" line="166" />
            <source>诊断中…</source>
            <translation>Diagnosing…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="55" />
            <source>选择目录</source>
            <translation>Select Directory</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="56" />
            <source>选择文件</source>
            <translation>Select File</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="81" />
            <source>本期未实现</source>
            <translation>Not implemented in this release</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="135" />
            <source>界面语言（重启生效）</source>
            <translation>UI language (takes effect after restart)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="138" />
            <source>跟随系统</source>
            <translation>Follow system</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="139" />
            <source>中文</source>
            <translation>Chinese</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="140" />
            <source>English</source>
            <translation>English</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="147" />
            <source>路径</source>
            <translation>Paths</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="158" />
            <source>探测</source>
            <translation>Detect</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="159" />
            <source>在常见位置找含 sdk/gcc-* 的目录；找不到就留空手填</source>
            <translation>Look for directories containing sdk/gcc-* in common locations; leave empty to fill in manually</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="168" />
            <source>选择工具根目录（其下应有 sdk/ 与 packs/）</source>
            <translation>Select the tools root directory (should contain sdk/ and packs/)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="183" />
            <source>工具根目录</source>
            <translation>Tools root directory</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="189" />
            <source>每行一个目录；留空则用 &lt;工具根&gt;/packs 与 &lt;工具根&gt;</source>
            <translation>One directory per line; empty = use &lt;tools root&gt;/packs and &lt;tools root&gt;</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="191" />
            <source>Pack 根目录</source>
            <translation>Pack root directories</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="193" />
            <source>启动时扫描根目录并建器件索引</source>
            <translation>Scan root directories at startup and build the device index</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="199" />
            <source>arm-none-eabi 工具链</source>
            <translation>arm-none-eabi toolchain</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="204" />
            <source>目录名里的版本，如 12.3（只用于找 sdk/gcc-&lt;x&gt;）</source>
            <translation>Version in the directory name, e.g. 12.3 (only used to locate sdk/gcc-&lt;x&gt;)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="205" />
            <source>优先工具链版本</source>
            <translation>Preferred toolchain version</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="209" />
            <source>CMSIS Core 头</source>
            <translation>CMSIS Core headers</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="213" />
            <source>外部工具（留空 = 自动探测 PATH）</source>
            <translation>External tools (empty = auto-detect from PATH)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="217" />
            <source>pyOCD（目录）</source>
            <translation>pyOCD (directory)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="220" />
            <source>J-Link（目录）</source>
            <translation>J-Link (directory)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="223" />
            <source>OpenOCD（目录）</source>
            <translation>OpenOCD (directory)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="226" />
            <source>aria2c 路径</source>
            <translation>aria2c path</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="230" />
            <source>运行诊断</source>
            <translation>Run Diagnosis</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="238" />
            <source>点「运行诊断」：验证路径、工具链版本、pack、调试后端；红 = 缺了跑不了，黄 = 部分功能不可用</source>
            <translation>Click "Run Diagnosis" to verify paths, toolchain versions, packs and debug backends; red = missing and blocking, yellow = partially unavailable</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="360" />
            <source>默认模板</source>
            <translation>Default template</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="366" />
            <source>晶振 HSE</source>
            <translation>HSE crystal</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="372" />
            <source>栈</source>
            <translation>Stack</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="378" />
            <source>堆</source>
            <translation>Heap</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="383" />
            <source>调试优化等级</source>
            <translation>Debug optimization level</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="388" />
            <source>发布优化等级</source>
            <translation>Release optimization level</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="393" />
            <source>C 标准</source>
            <translation>C standard</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="400" />
            <source>语言</source>
            <translation>Language</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="407" />
            <source>printf 串口</source>
            <translation>printf UART</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="411" />
            <source>A5 / E5 / -（- 表示不点灯）</source>
            <translation>A5 / E5 / - (- = no LED)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="412" />
            <source>示例 LED 引脚</source>
            <translation>Example LED pin</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="414" />
            <source>生成后立即 configure + build</source>
            <translation>Configure + build right after generation</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="418" />
            <source>目标目录非空时覆盖</source>
            <translation>Overwrite when the target directory is not empty</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="469" />
            <source>烧录/调试后端</source>
            <translation>Flash/debug backend</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="474" />
            <source>探针优先级</source>
            <translation>Probe priority</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="479" />
            <source>GDB Server 起始端口</source>
            <translation>GDB server base port</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="481" />
            <source>调试时冻结看门狗（IWDG）</source>
            <translation>Freeze watchdog during debug (IWDG)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="492" />
            <source>烧录后校验（compare-sections）</source>
            <translation>Verify after flashing (compare-sections)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="498" />
            <source>烧录擦除（sector=区域 / chip=全芯片）</source>
            <translation>Flash erase (sector = per area / chip = full chip)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="503" />
            <source> 秒</source>
            <translation> s</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="504" />
            <source>只烧录超时</source>
            <translation>Flash-only timeout</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="540" />
            <source>离线模式（不联网、不用镜像）</source>
            <translation>Offline mode (no network, no mirrors)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="547" />
            <source>代理</source>
            <translation>Proxy</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="552" />
            <source>例如 127.0.0.1</source>
            <translation>e.g. 127.0.0.1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="553" />
            <source>代理主机</source>
            <translation>Proxy host</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="557" />
            <source>未填</source>
            <translation>Not set</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="558" />
            <source>代理端口</source>
            <translation>Proxy port</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="571" />
            <source>例如 https://ghfast.top/（空 = 关闭）</source>
            <translation>e.g. https://ghfast.top/ (empty = off)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="572" />
            <source>GitHub 加速前缀</source>
            <translation>GitHub acceleration prefix</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="577" />
            <source>并发下载数</source>
            <translation>Concurrent downloads</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="582" />
            <source> 天</source>
            <translation> days</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="583" />
            <source>缓存保留</source>
            <translation>Cache retention</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="622" />
            <source>日志级别</source>
            <translation>Log level</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="628" />
            <source>日志保留</source>
            <translation>Log retention</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="642" />
            <source>上次自检结论：
%1</source>
            <translation>Last self-check result:
%1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/settings_page/settings_tabs.cpp" line="643" />
            <source>（无）</source>
            <translation>(none)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="34" />
            <source>== 变换说明 ==</source>
            <translation>== Changes ==</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="52" />
            <source>== 将删除（%1）==</source>
            <translation>== To delete (%1) ==</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="54" />
            <source>== 将移动，内容一字不改（%1）==</source>
            <translation>== To move, content untouched (%1) ==</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/upgrade_partitions_dialog.cpp" line="56" />
            <source>== 将写入/重写生成物（%1）==</source>
            <translation>== To write/rewrite (%1) ==</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="42" />
            <source>pyOCD（默认）</source>
            <translation>pyOCD (default)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="44" />
            <source>OpenOCD（兜底）</source>
            <translation>OpenOCD (fallback)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="166" />
            <source>%1（%2 款）</source>
            <translation>%1 (%2 devices)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="993" />
            <source>该分区</source>
            <translation>this partition</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="994" />
            <source>尾部分区</source>
            <translation>the last partition</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="40" />
            <source>路径含非 ASCII 字符：中文路径下 ninja/gcc 偶发失败。请换纯英文目录，例如 C:\mcupack-projects。</source>
            <translation>Path contains non-ASCII characters: ninja/gcc fail intermittently under non-ASCII paths. Use a plain-English directory, e.g. C:\mcupack-projects.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="51" />
            <source>目录名「%1」以空格或点结尾：Windows 会把它剥掉，构建时路径就对不上了。</source>
            <translation>Directory name "%1" ends with a space or dot: Windows strips it, so build paths will not match.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="59" />
            <source>路径 %1 个字符，太长：构建产物会再加深几层，会撞 Windows 260 字符上限。请换更短的目录。</source>
            <translation>Path is %1 characters, too long: build artifacts add several more levels and will hit the Windows 260-character limit. Use a shorter directory.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="66" />
            <source>路径偏长（%1 个字符），建议换短一些的目录。</source>
            <translation>Path is rather long (%1 characters); consider a shorter directory.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="71" />
            <source>路径里有空格：多数情况没事，个别工具会吃掉引号，编译报错时先怀疑它。</source>
            <translation>Path contains spaces: usually fine, but some tools eat quotes; suspect it first when the build errors.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="51" />
            <source>%1（未实现：%2）</source>
            <translation>%1 (not implemented: %2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/debug_toolbar.cpp" line="211" />
            <source>%1（显示/隐藏，关掉后点这里找回）</source>
            <translation>%1 (show/hide; click here to bring it back after closing)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/debug_toolbar.cpp" line="275" />
            <source>工具条还原：geo=%1 结果=%2 pos=%3,%4</source>
            <translation>Toolbar restore: geo=%1 result=%2 pos=%3,%4</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/debug_toolbar.cpp" line="282" />
            <source>McuPack：调试工具条已还原上次位置</source>
            <translation>McuPack: debug toolbar restored to its last position</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/debug_toolbar.cpp" line="287" />
            <source>McuPack：调试工具条上次位置还原失败，已用默认位置</source>
            <translation>McuPack: failed to restore the debug toolbar's last position; using default</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="162" />
            <source>探测全失败</source>
            <translation>All probes failed detection</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="162" />
            <source>探测通过</source>
            <translation>Probe detection passed</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="173" />
            <source>[envFixes] ninja 不存在或为空：%1</source>
            <translation>[envFixes] ninja missing or empty: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="175" />
            <source>[envFixes] 写入 kit 环境改动 %1 条</source>
            <translation>[envFixes] wrote %1 kit environment changes</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="221" />
            <source>[presets] 打不开 CMakePresets.json，跳过接管</source>
            <translation>[presets] cannot open CMakePresets.json; skipping takeover</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="227" />
            <source>[presets] CMakePresets.json 里没有 configurePresets</source>
            <translation>[presets] no configurePresets in CMakePresets.json</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="230" />
            <source>[presets] 发现 %1 个 preset，准备重建构建配置</source>
            <translation>[presets] found %1 presets; rebuilding build configurations</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="251" />
            <source>[presets] 移除旧接管构建配置 %1</source>
            <translation>[presets] removed old takeover build configuration %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="307" />
            <source>[presets] 接管 %1 → %2（初始参数 %3 条，环境改动 %4 条，构建步骤 %5 个）</source>
            <translation>[presets] takeover %1 -&gt; %2 (%3 initial params, %4 env changes, %5 build steps)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="338" />
            <source>[kit] Debugger aspect 修到 %1</source>
            <translation>[kit] Debugger aspect set to %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="358" />
            <source>[kit] 复用已有 kit：%1</source>
            <translation>[kit] reusing existing kit: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="367" />
            <source>[kit] 新建 kit 失败：cc 存在=%1 cmake='%2'</source>
            <translation>[kit] failed to create kit: cc exists=%1 cmake='%2'</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="377" />
            <source>[kit] 工具链注册被拒（rejected list），新建 kit 失败</source>
            <translation>[kit] toolchain registration rejected (rejected list); failed to create kit</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="402" />
            <source>[kit] registerKit 异常：%1</source>
            <translation>[kit] registerKit exception: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="405" />
            <source>[kit] registerKit 未知异常</source>
            <translation>[kit] registerKit unknown exception</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="408" />
            <source>[kit] 新建 kit 成功：%1</source>
            <translation>[kit] kit created: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="428" />
            <source>[attach] 活动 RC 已钉到 McuPack.RunConfig</source>
            <translation>[attach] active RC pinned to McuPack.RunConfig</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="461" />
            <source>[attach] 工程解析中，延后接管</source>
            <translation>[attach] project still parsing; takeover deferred</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="472" />
            <source>[attach] 工程已打开，target=%1，开始接管构建配置</source>
            <translation>[attach] project open, target=%1; taking over build configurations</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="473" />
            <source>&lt;空&gt;</source>
            <translation>&lt;empty&gt;</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="477" />
            <source>[attach] 接管完成，耗时 %1 ms</source>
            <translation>[attach] takeover finished in %1 ms</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/kit_setup/mcu_kit_setup.cpp" line="536" />
            <source>[openFix] 活动 BC 无构建步骤，重新接管修复</source>
            <translation>[openFix] active BC has no build steps; re-taking over to fix</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="271" />
            <source>[rc] 清掉 %1 条不可用运行配置（主应用=%2）</source>
            <translation>[rc] removed %1 unusable run configurations (main app=%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="69" />
            <source>&amp;MCU Pack</source>
            <translation>&amp;MCU Pack</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="75" />
            <source>新建 MCU Pack 工程…</source>
            <translation>New MCU Pack Project…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="86" />
            <source>环境诊断（P0-2）</source>
            <translation>Environment Diagnosis (P0-2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="92" />
            <source>设置…（P0-2）</source>
            <translation>Settings… (P0-2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="101" />
            <source>解析 Pack（P0-1 实测）</source>
            <translation>Parse Pack (P0-1)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="108" />
            <source>工具链下载中心…</source>
            <translation>Toolchain Download Center…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="118" />
            <source>检查 Pack 更新…</source>
            <translation>Check Pack Updates…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="125" />
            <source>OTA：更新备用槽…</source>
            <translation>OTA: Update Backup Slot…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="140" />
            <source>调整分区…</source>
            <translation>Adjust Partitions…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="146" />
            <source>调整分区</source>
            <translation>Adjust Partitions</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="147" />
            <source>先打开一个 McuPack 工程（生成过的工程目录里有 mcupack/mcu_project.json）。</source>
            <translation>Open an McuPack project first (a generated project directory contains mcupack/mcu_project.json).</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="158" />
            <source>升级为 Boot + 双 App…</source>
            <translation>Upgrade to Boot + Dual App…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="164" />
            <source>结构升级</source>
            <translation>Structure Upgrade</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="165" />
            <source>先打开一个 McuPack 生成的单 App 工程（工程目录里有 mcupack/mcu_project.json）。</source>
            <translation>Open an McuPack-generated single-App project first (the directory contains mcupack/mcu_project.json).</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="176" />
            <source>导出诊断包…</source>
            <translation>Export Diagnostic Bundle…</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="188" />
            <source>导出诊断包</source>
            <translation>Export Diagnostic Bundle</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="190" />
            <source>Zip 压缩包 (*.zip)</source>
            <translation>Zip archive (*.zip)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="245" />
            <source>写入失败：%1</source>
            <translation>Write failed: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="250" />
            <source>已导出 %1 个文件到：
%2

请确认内容后发送（设置里的敏感项已脱敏）。</source>
            <translation>Exported %1 files to:
%2

Please review before sending (sensitive settings are redacted).</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="260" />
            <source>MCU Pack</source>
            <translation>MCU Pack</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="261" />
            <source>上一次环境诊断还在进行，请稍等。</source>
            <translation>Previous environment diagnosis is still running, please wait.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="277" />
            <source>MCU Pack 环境诊断</source>
            <translation>MCU Pack Environment Diagnosis</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="296" />
            <source>上一次 Pack 解析还在进行，请稍等。</source>
            <translation>Previous pack parsing is still running, please wait.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="301" />
            <source>选择 CMSIS-Pack</source>
            <translation>Select CMSIS-Pack</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="302" />
            <source>CMSIS-Pack (*.pack);;所有文件 (*)</source>
            <translation>CMSIS-Pack (*.pack);;All Files (*)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="339" />
            <source>检查 Pack 更新</source>
            <translation>Check Pack Updates</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="344" />
            <source>尚未安装任何 pack。可在向导的 Pack 页或 Pack 商店里安装。</source>
            <translation>No packs installed yet. Install from the wizard's Pack page or the Pack Store.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/menu_actions.cpp" line="345" />
            <source>已安装 %1 个 pack，商店索引里没有更新的版本。</source>
            <translation>%1 packs installed; the store index has no newer versions.</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="174" />
            <source>十六进制</source>
            <translation>Hexadecimal</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="175" />
            <source>切换：局部变量 / 观察窗口的值按十六进制或十进制显示（十六进制=勾选，外设寄存器不受影响）</source>
            <translation>Toggle: variables / watch values in hex or decimal (checked = hex; peripheral registers are unaffected)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="201" />
            <source>%1 — 外设寄存器（%2）</source>
            <translation>%1 — Peripheral Registers (%2)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="283" />
            <source>查看窗口还原 %1：geo=%2 结果=%3 pos=%4,%5</source>
            <translation>View window restore %1: geo=%2 result=%3 pos=%4,%5</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="288" />
            <source>查看窗口 %1：无保存数据，用级联位置</source>
            <translation>View window %1: no saved geometry; using cascade position</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="634" />
            <source>（外设）</source>
            <translation>(peripheral)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="911" />
            <source>外设寄存器</source>
            <translation>Peripheral Registers</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="914" />
            <source>F5 启动调试后自动载入外设列表</source>
            <translation>Load the peripheral list automatically when F5 debugging starts</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="929" />
            <source>外设</source>
            <translation>Peripherals</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="930" />
            <source>显示/隐藏外设寄存器面板（展开外设即把它的寄存器挂进观察，收起自动移除）</source>
            <translation>Show/hide the peripheral register panel (expanding a peripheral attaches its registers to the watch view; collapsing removes them)</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/wizard_factory/wizard_factory_adapter.cpp" line="168" />
            <source>[generate] 渲染失败：%1</source>
            <translation>[generate] rendering failed: %1</translation>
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
            <location filename="../ide/wizard_factory/wizard_factory_adapter.cpp" line="210" />
            <source>[postGenerate] ensureArmKit 返回空 kit</source>
            <translation>[postGenerate] ensureArmKit returned an empty kit</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../ide/wizard_factory/wizard_factory_adapter.cpp" line="212" />
            <source>[postGenerate] 已挂接工程打开后的 target 接管回调</source>
            <translation>[postGenerate] registered the post-open target takeover callback</translation>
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
            <translation>File entries: %1</translation>
        </message>
    </context>
    <context>
        <name>QtC::McuPack</name>
        <message>
            <location filename="../app/pack_report.cpp" line="20" />
            <source>器件数：%1</source>
            <translation>Devices: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::DebugFloatingToolbar</name>
        <message>
            <location filename="../ide/debug_toolbar.cpp" line="166" />
            <source>MCU 调试工具条</source>
            <translation>MCU Debug Toolbar</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeriphViewer</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="208" />
            <source>名称</source>
            <translation>Name</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeriphViewer</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="208" />
            <source>值</source>
            <translation>Value</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeriphViewer</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="208" />
            <source>地址</source>
            <translation>Address</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeriphViewer</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="217" />
            <source>—</source>
            <translation>—</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeriphViewer</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="222" />
            <source>访问：%1</source>
            <translation>Access: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="351" />
            <source>勾选外设 = 挂进观察取值 + 打开独立寄存器窗口；右侧明细随左侧选中项显示该外设的寄存器与位域</source>
            <translation>Check a peripheral to attach it to the watch view and open its register window; the details pane shows the selected peripheral's registers and bit fields</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="365" />
            <source>外设</source>
            <translation>Peripheral</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="365" />
            <source>地址</source>
            <translation>Address</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="408" />
            <source>名称</source>
            <translation>Name</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="408" />
            <source>值</source>
            <translation>Value</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="408" />
            <source>位域</source>
            <translation>Bit fields</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="543" />
            <source>选择左侧外设查看寄存器明细</source>
            <translation>Select a peripheral on the left to see its register details</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="553" />
            <source>%1 @ %2 — 已打开（停点自动刷新）</source>
            <translation>%1 @ %2 — open (auto-refresh at halts)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="554" />
            <source>%1 @ %2 — 未打开（勾选左侧外设后取值）</source>
            <translation>%1 @ %2 — not open (check it on the left to fetch values)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="562" />
            <source>访问：%1</source>
            <translation>Access: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="615" />
            <source>McuPack：%1 已排队——目标运行中建观察取不到值，下一个停点自动打开</source>
            <translation>McuPack: %1 queued — watch entries cannot be created while the target runs; opens automatically at the next halt</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="655" />
            <source>McuPack：已打开外设 %1（观察窗口出现同名行；可同时勾选多个外设）</source>
            <translation>McuPack: peripheral %1 opened (a row with the same name appears in the watch window; multiple peripherals can be checked)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="705" />
            <source>未打开外设：勾选任意外设即打开（可多选）</source>
            <translation>No peripherals open: check any peripheral to open one (multi-select supported)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::PeripheralsPanel</name>
        <message>
            <location filename="../ide/peripherals_panel.cpp" line="707" />
            <source>已打开：%1（取消勾选即移除）</source>
            <translation>Open: %1 (uncheck to remove)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::RegistersViewWidget</name>
        <message>
            <location filename="../ide/debug_views.cpp" line="225" />
            <source>寄存器</source>
            <translation>Register</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::RegistersViewWidget</name>
        <message>
            <location filename="../ide/debug_views.cpp" line="225" />
            <source>值</source>
            <translation>Value</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::RegistersViewWidget</name>
        <message>
            <location filename="../ide/debug_views.cpp" line="275" />
            <source>CPU（寄存器）</source>
            <translation>CPU (registers)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPane</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="293" />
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
            <location filename="../ide/serial_pane/serial_pane.cpp" line="110" />
            <source>[连接失败：%1]</source>
            <translation>[connect failed: %1]</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="126" />
            <source>[已连接 %1 @%2]</source>
            <translation>[connected %1 @%2]</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="132" />
            <source>[串口错误] %1 · [已断开]</source>
            <translation>[serial error] %1 · [disconnected]</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="135" />
            <source>[已断开]</source>
            <translation>[disconnected]</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="140" />
            <source>[串口错误] %1</source>
            <translation>[serial error] %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="143" />
            <source>[串口] %1</source>
            <translation>[serial] %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ide::SerialPaneWidget</name>
        <message>
            <location filename="../ide/serial_pane/serial_pane.cpp" line="204" />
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
            <location filename="../ide/mcurunconfiguration.cpp" line="76" />
            <source>MCU Pack 调试</source>
            <translation>MCU Pack Debug</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="92" />
            <source>调试后端</source>
            <translation>Debug backend</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="94" />
            <source>pyOCD</source>
            <translation>pyOCD</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="95" />
            <source>J-Link</source>
            <translation>J-Link</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="96" />
            <source>OpenOCD</source>
            <translation>OpenOCD</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="100" />
            <source>探针序列号</source>
            <translation>Probe serial number</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="102" />
            <source>留空 = 烧录时自动扫描</source>
            <translation>Empty = auto-scan when flashing</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="106" />
            <source>连接模式</source>
            <translation>Connect mode</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="108" />
            <source>自动</source>
            <translation>Auto</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="109" />
            <source>复位下连接</source>
            <translation>Connect under reset</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="110" />
            <source>预复位</source>
            <translation>Pre-reset</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="114" />
            <source>擦除方式</source>
            <translation>Erase mode</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="116" />
            <source>区域擦除</source>
            <translation>Sector erase</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="117" />
            <source>全片擦除</source>
            <translation>Chip erase</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="121" />
            <source>烧录校验</source>
            <translation>Flash verify</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="122" />
            <source>下载后 compare-sections 校验</source>
            <translation>compare-sections verify after download</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="127" />
            <source>下载后</source>
            <translation>After download</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="129" />
            <source>停在 main 断点（调试）</source>
            <translation>Halt at main breakpoint (debug)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="130" />
            <source>复位运行（纯烧录）</source>
            <translation>Run after reset (flash only)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="133" />
            <source>仅命令行 / 菜单烧录（mcupack_debug --run）生效；F5 调试会话始终停在 main 断点，两者冲突时 F5 会给出明确提示。</source>
            <translation>Only applies to command-line / menu flashing (mcupack_debug --run); the F5 debug session always halts at the main breakpoint, and F5 reports clearly when the two conflict.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="140" />
            <source>复位类型</source>
            <translation>Reset type</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="142" />
            <source>默认</source>
            <translation>Default</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="143" />
            <source>硬件复位（复位引脚）</source>
            <translation>Hardware reset (reset pin)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="144" />
            <source>SYSRESETREQ</source>
            <translation>SYSRESETREQ</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="145" />
            <source>内核复位</source>
            <translation>Core reset</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="146" />
            <source>矢量复位</source>
            <translation>Vector reset</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="147" />
            <source>仅 J-Link / OpenOCD 生效；pyOCD 无等价参数，自动忽略。</source>
            <translation>Only J-Link / OpenOCD support this; pyOCD has no equivalent and it is ignored.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="306" />
            <source>读不到 mcupack/mcu_project.json：%1</source>
            <translation>Cannot read mcupack/mcu_project.json: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="312" />
            <source>没有构建配置</source>
            <translation>No build configuration</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfiguration</name>
        <message>
            <location filename="../ide/mcurunconfiguration.cpp" line="327" />
            <source>找不到 mcupack_debug.exe：把它放进 IDE 的 bin 目录或 PATH，或设环境变量 MCUPACK_DEBUG_TOOL</source>
            <translation>mcupack_debug.exe not found: put it in the IDE's bin directory or PATH, or set the MCUPACK_DEBUG_TOOL environment variable</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfigurationFactory</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="326" />
            <source>MCU Pack 调试（主应用）</source>
            <translation>MCU Pack Debug (main app)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfigurationFactory</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="327" />
            <source>MCU Pack 调试（boot）</source>
            <translation>MCU Pack Debug (boot)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfigurationFactory</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="328" />
            <source>MCU Pack 调试（app_b）</source>
            <translation>MCU Pack Debug (app_b)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::McuRunConfigurationFactory</name>
        <message>
            <location filename="../ide/mcurunconfigurationfactory.cpp" line="330" />
            <source>MCU Pack 调试</source>
            <translation>MCU Pack Debug</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="35" />
            <source>OTA：更新备用槽</source>
            <translation>OTA: Update Backup Slot</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="38" />
            <source>把新镜像烧进备用 App 槽，并把运行期表切到它——复位后生效，旧槽仍在，异常可回切（回滚 = 槽互换再执行一次）。</source>
            <translation>Flash the new image into the backup App slot and switch the runtime table to it — effective after reset; the old slot remains and can be switched back (rollback = swap slots and run once more).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="45" />
            <source>McuPack 生成的工程目录（含 mcupack/mcu_project.json）</source>
            <translation>McuPack-generated project directory (contains mcupack/mcu_project.json)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="46" />
            <source>浏览…</source>
            <translation>Browse…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="47" />
            <source>工程目录：</source>
            <translation>Project directory:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="53" />
            <source>新固件 .bin（按槽基址落位，不含地址信息）</source>
            <translation>New firmware .bin (placed at the slot base address, no address info)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="55" />
            <source>镜像文件：</source>
            <translation>Image file:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="59" />
            <source>先点「检测槽」——读取参数区运行期表，确定活动/备用槽。</source>
            <translation>Click "Detect Slots" first — it reads the runtime table from the param partition to determine active/backup slots.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="62" />
            <source>检测槽</source>
            <translation>Detect Slots</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="63" />
            <source>开始更新</source>
            <translation>Start Update</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="65" />
            <source>关闭</source>
            <translation>Close</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="103" />
            <source>选择工程目录</source>
            <translation>Select Project Directory</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="111" />
            <source>选择固件镜像</source>
            <translation>Select Firmware Image</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="113" />
            <source>二进制镜像 (*.bin);;所有文件 (*)</source>
            <translation>Binary image (*.bin);;All Files (*)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="133" />
            <source>先选工程目录（McuPack 生成的那个，里面有 mcupack/mcu_project.json）</source>
            <translation>Select the project directory first (the McuPack-generated one, containing mcupack/mcu_project.json)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="136" />
            <source>%1 不存在——这里要选 McuPack 生成的工程目录</source>
            <translation>%1 does not exist — select the McuPack-generated project directory here</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="143" />
            <source>%1 不存在——该工程不是带分区的 McuPack 工程</source>
            <translation>%1 does not exist — this is not an McuPack project with partitions</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="146" />
            <source>读不开 %1：%2</source>
            <translation>Cannot read %1: %2</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="158" />
            <source>该工程没有参数分区（PARAM），无处保存运行期表——请在向导分区页加一个 PARAM 分区后重新生成</source>
            <translation>This project has no param partition (PARAM) to store the runtime table — add a PARAM partition on the wizard's partition page and regenerate</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="165" />
            <source>该工程未启用双分区，无备用槽可更新（分区表里 App 分区不足两个）</source>
            <translation>This project does not have dual App partitions; no backup slot to update (fewer than two App partitions)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="168" />
            <source>先选固件镜像 .bin</source>
            <translation>Select a firmware .bin image first</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="170" />
            <source>镜像不存在：%1</source>
            <translation>Image does not exist: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="174" />
            <source>没找到 mcupack_debug（装插件时它会挨着 IDE，或用环境变量 MCUPACK_DEBUG_TOOL 指定）</source>
            <translation>mcupack_debug not found (installed next to the IDE with the plugin, or set MCUPACK_DEBUG_TOOL)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="178" />
            <source>没找到 arm-none-eabi-gdb（%1）——在设置里选好 GCC 工具链目录</source>
            <translation>arm-none-eabi-gdb not found (%1) — select the GCC toolchain directory in Settings</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="232" />
            <source>读参数区运行期表（%1 字节）…</source>
            <translation>Reading the runtime table from the param partition (%1 bytes)…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="249" />
            <source>检测槽失败——探针没连上？看下面的输出。</source>
            <translation>Slot detection failed — probe not connected? See the output below.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="251" />
            <source>读运行期表失败（退出码 %1）。确认探针已接、器件已上电，或先用「烧录调试」验证链路。</source>
            <translation>Failed to read the runtime table (exit code %1). Check the probe is connected and the board powered, or verify the link with "Debug &amp; Flash" first.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="267" />
            <source>读回的数据不完整，重试一次。</source>
            <translation>Read-back data incomplete; retrying once.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="311" />
            <source>运行期表有效（seq=%1）</source>
            <translation>Runtime table valid (seq=%1)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="312" />
            <source>无有效运行期表（首次更新，boot 回落第一个 App）</source>
            <translation>No valid runtime table (first update; boot falls back to the first App)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="313" />
            <source>活动：%1 @ 0x%2　→　备用：%3 @ 0x%4　（%5；表记录将写入 0x%6）</source>
            <translation>Active: %1 @ 0x%2  -&gt;  Backup: %3 @ 0x%4 (%5; table record will be written to 0x%6)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="327" />
            <source>烧备用槽失败（退出码 %1）——运行期表没有动，当前固件不受影响。</source>
            <translation>Failed to flash the backup slot (exit code %1) — the runtime table was not touched; current firmware is unaffected.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="339" />
            <source>落临时记录文件失败：%1</source>
            <translation>Failed to write the temporary record file: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="348" />
            <source>写运行期表（seq=%1，active=%2，槽 0x%3）…</source>
            <translation>Writing the runtime table (seq=%1, active=%2, slot 0x%3)…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="360" />
            <source>镜像已烧进备用槽，但运行期表写入失败（退出码 %1）——复位后仍启动旧槽，可重试写表。</source>
            <translation>The image was flashed into the backup slot, but writing the runtime table failed (exit code %1) — the old slot boots after reset; retry writing the table.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="364" />
            <source>完成：%1 已就绪，复位后生效。旧槽（%2）仍在，异常可回切（回滚 = 槽互换再执行一次）。</source>
            <translation>Done: %1 is ready and takes effect after reset. The old slot (%2) remains; switch back if anything goes wrong (rollback = swap slots and run once more).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="368" />
            <source>更新完成：新镜像已在备用槽、运行期表已切换。复位（重新上电或按复位键）后生效，旧槽仍在，异常可回切。</source>
            <translation>Update complete: the new image is in the backup slot and the runtime table switched. Effective after reset (power cycle or reset button); the old slot remains and can be switched back.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="379" />
            <source>先点「检测槽」。</source>
            <translation>Click "Detect Slots" first.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::OtaUpdateDialog</name>
        <message>
            <location filename="../ui/ota_update_dialog.cpp" line="388" />
            <source>烧备用槽 %1 @ 0x%2 …</source>
            <translation>Flashing backup slot %1 @ 0x%2 …</translation>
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
            <location filename="../ui/tool_center_dialog.cpp" line="41" />
            <source>工具链下载中心</source>
            <translation>Toolchain Download Center</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="48" />
            <source>工具</source>
            <translation>Tool</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="48" />
            <source>本地</source>
            <translation>Local</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="48" />
            <source>官方最新</source>
            <translation>Official latest</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="48" />
            <source>资产大小</source>
            <translation>Asset size</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="62" />
            <source>查询最新版本</source>
            <translation>Query Latest Versions</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="63" />
            <source>下载安装</source>
            <translation>Download &amp;&amp; Install</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="64" />
            <source>从本地文件安装…</source>
            <translation>Install from Local File…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="65" />
            <source>打开官网</source>
            <translation>Open Website</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="94" />
            <source>未装</source>
            <translation>Not installed</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="96" />
            <source>已装</source>
            <translation>Installed</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="109" />
            <source>正在查询 GitHub Releases…</source>
            <translation>Querying GitHub Releases…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="119" />
            <source>仅官网链接</source>
            <translation>Website link only</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="121" />
            <source>离线模式</source>
            <translation>Offline mode</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="145" />
            <source>—（%1）</source>
            <translation>— (%1)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="159" />
            <source>无法访问 GitHub（离线/限流/防火墙）：已切换手动安装模式，仍可用「从本地文件安装…」与「打开官网」。</source>
            <translation>GitHub unreachable (offline/rate-limited/firewall): switched to manual install mode; "Install from Local File…" and "Open Website" still work.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="163" />
            <source>查询完成：%1/%2 个工具有最新版本信息。</source>
            <translation>Query done: %1/%2 tools have latest-version info.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="174" />
            <source>先「查询最新版本」并选中一行。</source>
            <translation>Run "Query Latest Versions" and select a row first.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="179" />
            <source>该行没有可下载资产（%1）。</source>
            <translation>The row has no downloadable asset (%1).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="180" />
            <source>未查询</source>
            <translation>Not queried</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="195" />
            <source>正在下载 %1…</source>
            <translation>Downloading %1…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="204" />
            <source>下载失败：%1。可「打开官网」手动下载后「从本地文件安装…」。</source>
            <translation>Download failed: %1. Use "Open Website" to download manually, then "Install from Local File…".</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="213" />
            <source>安装完成（解压到 %1）。路径可在「设置 → 环境与路径」里指定。</source>
            <translation>Install complete (extracted to %1). Set paths in "Settings -&gt; Environment and Paths".</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="216" />
            <source>解压失败：%1</source>
            <translation>Extraction failed: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="229" />
            <source>离线模式不联网下载</source>
            <translation>Offline mode does not download</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="312" />
            <source>从本地文件安装</source>
            <translation>Install from Local File</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="313" />
            <source>压缩包 (*.zip)</source>
            <translation>Archive (*.zip)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Internal::ToolCenterDialog</name>
        <message>
            <location filename="../ui/tool_center_dialog.cpp" line="325" />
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
            <location filename="../ui/wizard/debug_page.cpp" line="33" />
            <source>P5 · 调试与烧录</source>
            <translation>P5 · Debug and Flashing</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="34" />
            <source>这些值会写进 mcupack/mcu_project.json 的 debug 段；真正启动调试在 P0-3。</source>
            <translation>These values go into the debug section of mcupack/mcu_project.json; debugging actually starts in P0-3.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="51" />
            <source>探针序列号；留空 = 按优先级自动选（D30）</source>
            <translation>Probe serial number; empty = pick automatically by priority (D30)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="57" />
            <source>还没探测——点右边的按钮</source>
            <translation>Not probed yet — click the button on the right</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="59" />
            <source>探测探针</source>
            <translation>Detect Probes</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="64" />
            <source>正常连接</source>
            <translation>Normal connect</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="65" />
            <source>连接期间保持复位（under-reset，老 ST-Link 适用）</source>
            <translation>Connect under reset (under-reset; older ST-Links)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="67" />
            <source>连接前先复位一次（pre-reset，固件改过调试脚时用）</source>
            <translation>Reset once before connecting (pre-reset; for firmware that changed the debug pins)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="73" />
            <source>区域擦除（按扇区，速度快）</source>
            <translation>Sector erase (per sector, fast)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="74" />
            <source>全芯片擦除（整片抹平，慢；换镜像/救砖用）</source>
            <translation>Chip erase (whole chip, slow; for image swap / recovery)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="83" />
            <source> 秒</source>
            <translation> s</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="86" />
            <source>调试时冻结 IWDG（D31 建议③）</source>
            <translation>Freeze IWDG during debug (D31 recommendation ③)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="89" />
            <source>烧录后校验（读回比对）</source>
            <translation>Verify after flashing (read-back compare)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="99" />
            <source>后端：</source>
            <translation>Backend:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="104" />
            <source>探针：</source>
            <translation>Probe:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="106" />
            <source>连接模式：</source>
            <translation>Connect mode:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="107" />
            <source>烧录擦除：</source>
            <translation>Flash erase:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="108" />
            <source>GDB Server 起始端口：</source>
            <translation>GDB server base port:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="109" />
            <source>调试超时：</source>
            <translation>Debug timeout:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="209" />
            <source>🔴 没找到 %1（设置目录、工具根 sdk、PATH 都没有）；生成不受影响，但 P0-3 之前点不了调试。</source>
            <translation>🔴 %1 not found (not in the settings directory, the tools root sdk, or PATH); generation is unaffected, but debug is unavailable before P0-3.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="215" />
            <source>🟢 找到：%1</source>
            <translation>🟢 Found: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="232" />
            <source>正在探测探针（pyOCD / J-Link，几秒钟）…</source>
            <translation>Probing probes (pyOCD / J-Link, a few seconds)…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="251" />
            <source>没有可选的探针</source>
            <translation>No probes available</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="252" />
            <source>🔴 %1</source>
            <translation>🔴 %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::DebugPage</name>
        <message>
            <location filename="../ui/wizard/debug_page.cpp" line="294" />
            <source>🟢 已选 %1 —— %2</source>
            <translation>🟢 Selected %1 — %2</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="30" />
            <source>P2 · 芯片与器件</source>
            <translation>P2 · Chip and Device</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="31" />
            <source>按厂家·系列选芯片，或直接搜索器件名/订购型号；非芯片包自动过滤。</source>
            <translation>Pick chips by vendor · series, or search device names / order codes directly; non-chip packs are filtered out.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="37" />
            <source>搜索器件或订购型号（当前系列内过滤；输入厂家名如 apm32 可跨系列搜索）</source>
            <translation>Search devices or order codes (filtered within the current series; a vendor name like apm32 searches across series)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="45" />
            <source>选中器件后显示 Flash/RAM/算法/SVD 等事实</source>
            <translation>After selecting a device, facts like Flash/RAM/algorithms/SVD are shown</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="57" />
            <source>芯片系列：</source>
            <translation>Chip series:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="59" />
            <source>在线下载…</source>
            <translation>Download online…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="60" />
            <source>打开 Pack 商店：从 Keil 官方索引下载安装 pack，装完自动重扫</source>
            <translation>Open the Pack Store: download and install packs from the Keil official index; rescans automatically when done</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="82" />
            <source>没有 pack 根目录：先到「工具 → 选项 → MCU Pack → 环境与路径」设一个，或设环境变量 MCUPACK_TOOLS_ROOT。</source>
            <translation>No pack root directory: set one in "Tools -&gt; Options -&gt; MCU Pack -&gt; Environment and Paths", or set MCUPACK_TOOLS_ROOT.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="107" />
            <source>正在扫描 %1 个目录…</source>
            <translation>Scanning %1 directories…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="124" />
            <source>扫到 %1 个 .pack，但没有一个能解析出器件。</source>
            <translation>Found %1 .pack files, but none yielded devices.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="135" />
            <source>正在解析 %1 个芯片包…</source>
            <translation>Parsing %1 chip packs…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="149" />
            <source>已过滤非芯片包：%1</source>
            <translation>Filtered out non-chip packs: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="149" />
            <source>、</source>
            <translation>, </translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="151" />
            <source>%1 个包解析失败</source>
            <translation>%1 packs failed to parse</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="152" />
            <source>扫到 %1 个芯片包，聚合为 %2 系列 / %3 款器件。%4</source>
            <translation>Found %1 chip packs, aggregated into %2 series / %3 devices. %4</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="156" />
            <source>；</source>
            <translation>; </translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="171" />
            <source>没有可用的芯片包：见上方过滤/失败说明。</source>
            <translation>No usable chip packs: see the filter/failure notes above.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="206" />
            <source>订购型号：%1</source>
            <translation>Order code: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="240" />
            <source>当前系列无匹配，已跨系列搜索（可输入厂家名如 stm32 / apm32）</source>
            <translation>No match in the current series; searched across series (enter a vendor name like stm32 / apm32)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="246" />
            <source>没有匹配的器件：%1</source>
            <translation>No matching devices: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="278" />
            <source>来源：%1 %2</source>
            <translation>Source: %1 %2</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="284" />
            <source>%1（按系列档案 %2）</source>
            <translation>%1 (per series profile %2)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="286" />
            <source>(pack 未写，默认 cortex-m3)</source>
            <translation>(pack missing; default cortex-m3)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="288" />
            <source>内核：%1</source>
            <translation>Core: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="289" />
            <source>Flash：%1 KB @ 0x%2</source>
            <translation>Flash: %1 KB @ 0x%2</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="291" />
            <source>RAM：%1 KB</source>
            <translation>RAM: %1 KB</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="292" />
            <source>编译宏：%1</source>
            <translation>Compile defines: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="293" />
            <source>core 头：%1</source>
            <translation>Core headers: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="294" />
            <source>SVD：%1</source>
            <translation>SVD: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="294" />
            <source>(无)</source>
            <translation>(none)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackDevicePage</name>
        <message>
            <location filename="../ui/wizard/pack_device_page.cpp" line="295" />
            <source>Flash 算法：%1 个</source>
            <translation>Flash algorithms: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="42" />
            <source>Pack 商店</source>
            <translation>Pack Store</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="45" />
            <source>刷新</source>
            <translation>Refresh</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="47" />
            <source>关键字过滤（厂商 / pack 名）</source>
            <translation>Keyword filter (vendor / pack name)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="53" />
            <source>厂商</source>
            <translation>Vendor</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="53" />
            <source>Pack</source>
            <translation>Pack</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="53" />
            <source>版本</source>
            <translation>Version</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="53" />
            <source>大小</source>
            <translation>Size</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="53" />
            <source>日期</source>
            <translation>Date</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="54" />
            <source>状态</source>
            <translation>Status</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="65" />
            <source>下载安装</source>
            <translation>Download &amp;&amp; Install</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="66" />
            <source>手动 URL…</source>
            <translation>Manual URL…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="67" />
            <source>从本地文件安装…</source>
            <translation>Install from Local File…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="68" />
            <source>关闭</source>
            <translation>Close</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="112" />
            <source>已加载本地缓存索引（%1 个 pack 版本）。</source>
            <translation>Loaded cached local index (%1 pack versions).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="117" />
            <source>当前处于离线模式：缓存索引更新于 %1。仍可「手动 URL…」或「从本地文件安装…」。</source>
            <translation>Offline mode: the cached index was updated %1. "Manual URL…" and "Install from Local File…" still work.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="124" />
            <source>当前处于离线模式：无法获取索引。仍可「手动 URL…」或「从本地文件安装…」。</source>
            <translation>Offline mode: cannot fetch the index. "Manual URL…" and "Install from Local File…" still work.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="130" />
            <source>正在下载索引 %1…</source>
            <translation>Downloading index %1…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="154" />
            <source>索引下载失败：%1。当前显示的是更新于 %2 的缓存索引，仍可「手动 URL…」或「从本地文件安装…」。</source>
            <translation>Index download failed: %1. Showing the cached index updated %2; "Manual URL…" and "Install from Local File…" still work.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="160" />
            <source>索引解析失败：%1</source>
            <translation>Index parsing failed: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="165" />
            <source>索引已更新：%1 个 pack 版本。</source>
            <translation>Index updated: %1 pack versions.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="195" />
            <source>未知</source>
            <translation>Unknown</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="213" />
            <source>已装</source>
            <translation>Installed</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="216" />
            <source>最新</source>
            <translation>Latest</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="216" />
            <source>可更新（已装 %1）</source>
            <translation>Updatable (installed %1)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="225" />
            <source>先在树里选一个具体版本。</source>
            <translation>Select a specific version in the tree first.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="234" />
            <source>手动 URL 安装</source>
            <translation>Manual URL Install</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="235" />
            <source>pack 下载地址（https）：</source>
            <translation>Pack download URL (https):</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="244" />
            <source>从本地文件安装</source>
            <translation>Install from Local File</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="244" />
            <source>CMSIS Pack (*.pack *.zip)</source>
            <translation>CMSIS Pack (*.pack *.zip)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="287" />
            <source>安装失败</source>
            <translation>Install failed</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="294" />
            <source>安装完成：%1（%2）</source>
            <translation>Install complete: %1 (%2)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PackStoreDialog</name>
        <message>
            <location filename="../ui/pack_store_dialog.cpp" line="296" />
            <source>安装完成：%1。向导立即可选。</source>
            <translation>Install complete: %1. Selectable in the wizard immediately.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionBar</name>
        <message>
            <location filename="../ui/wizard/partition_bar.cpp" line="210" />
            <source>选好器件后在这里拖动划分区（当前无代码区信息）</source>
            <translation>After selecting a device, drag here to lay out partitions (no code-region info yet)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionBar</name>
        <message>
            <location filename="../ui/wizard/partition_bar.cpp" line="238" />
            <source>%1
%2 KB</source>
            <translation>%1
%2 KB</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionBar</name>
        <message>
            <location filename="../ui/wizard/partition_bar.cpp" line="261" />
            <source>%1 %2 KB</source>
            <translation>%1 %2 KB</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionBar</name>
        <message>
            <location filename="../ui/wizard/partition_bar.cpp" line="270" />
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
            <location filename="../ui/wizard/partition_page.cpp" line="189" />
            <source>🟡 先点选要移动的分区（点该行的容量框即可选中），再下移。</source>
            <translation>🟡 Select the partition to move first (click its size box to select it), then Move Down.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="221" />
            <source>默认取 pack：0x%1 (%2 KB)</source>
            <translation>Default from pack: 0x%1 (%2 KB)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="350" />
            <source>%1 类型分区已达上限（%2 个）——OTA 双槽/引导双 bank的语义边界，请先删除或重新生成工程。</source>
            <translation>%1 partitions have reached the limit (%2) — the semantic boundary of OTA dual slots / dual-bank boot; delete some or regenerate the project.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="354" />
            <source>🟡 %1</source>
            <translation>🟡 %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="357" />
            <source>无法添加分区</source>
            <translation>Cannot add partition</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="400" />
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
            <location filename="../ui/wizard/partition_page.cpp" line="405" />
            <source>🟡 剩余空间不足 1 KB，无法新增分区（已用到 %1，代码区上限 %2）——请先缩小某个分区。</source>
            <translation>🟡 Less than 1 KB remains, cannot add a partition (%1 used, code region limit %2) — shrink a partition first.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="410" />
            <source>代码区已满，无法添加分区</source>
            <translation>Code region full; cannot add partition</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="450" />
            <source>boot</source>
            <translation>boot</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="451" />
            <source>app</source>
            <translation>app</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="452" />
            <source>param</source>
            <translation>param</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="554" />
            <source>🟡 先选中要删除的分区行（或点进某一行），再点「删除选中行」。</source>
            <translation>🟡 Select the partition row to delete first (or click into a row), then click "Delete Selected Row".</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="576" />
            <source>至少要保留 1 个 BOOT 分区与 1 个 App 分区（多 target 工程的最小形态）——当前选择会删空其中一类。</source>
            <translation>At least 1 BOOT partition and 1 App partition must remain (the minimal multi-target form) — the current selection would empty one of them.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="581" />
            <source>无法删除分区</source>
            <translation>Cannot delete partition</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="622" />
            <source>🟡 代码区 %1 KB 放不下 16K boot + 16K param，请手动划或换器件。</source>
            <translation>🟡 The %1 KB code region cannot fit 16K boot + 16K param; lay it out manually or pick another device.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="637" />
            <source>🟡 代码区 %1 KB 划不出两个 App 区，请手动划或换器件。</source>
            <translation>🟡 The %1 KB code region cannot fit two App regions; lay them out manually or pick another device.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="762" />
            <source>第 %1 行类型控件丢失</source>
            <translation>Row %1: type widget missing</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="774" />
            <source>第 %1 行起始地址不是合法十六进制（形如 0x08004000）</source>
            <translation>Row %1: start address is not valid hex (e.g. 0x08004000)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="781" />
            <source>第 %1 行大小控件丢失</source>
            <translation>Row %1: size widget missing</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="989" />
            <source>🟡 为容纳 %1 的新容量，%2 已自动缩至 %3 KB（代码区 %4 KB，分区仍合法）。</source>
            <translation>🟡 To fit %1's new size, %2 was auto-shrunk to %3 KB (code region %4 KB; layout still valid).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1028" />
            <source>🟡 %1 最大可设 %2 KB：其余分区已占 %3 KB / 代码区 %4 KB，已按上限钳制。</source>
            <translation>🟡 %1 can be at most %2 KB: other partitions occupy %3 KB / code region %4 KB; clamped to the limit.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1070" />
            <source>🔴 RAM 覆写不是合法的 KB 数字（留空 = 默认取 pack）。</source>
            <translation>🔴 RAM override is not a valid KB number (empty = default from pack).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1080" />
            <source>🔴 %1</source>
            <translation>🔴 %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1088" />
            <source>🟢 单镜像（不分区）：与既有行为一致</source>
            <translation>🟢 Single image (no partitions): same as the existing behavior</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1096" />
            <source>🟡 已填分区但还没选器件：回上一页选 pack / 器件后才能按代码区校验。</source>
            <translation>🟡 Partitions filled but no device selected: go back and select a pack / device to validate against the code region.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1139" />
            <source>🟢 %1 个分区共 %2 KB / 代码区 %3 KB；多 target：%4 一次编出（每 BOOT/App 分区一个目标，用户代码放 src/boot/ 与 src/app/，启动镜像不用选）。</source>
            <translation>🟢 %1 partitions totaling %2 KB / code region %3 KB; multi-target: %4 built in one pass (one target per BOOT/App partition; user code goes to src/boot/ and src/app/; no boot-image selection needed).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::PartitionPage</name>
        <message>
            <location filename="../ui/wizard/partition_page.cpp" line="1147" />
            <source>🟢 %1 个分区共 %2 KB / 代码区 %3 KB；启动镜像 %4。生成时链接脚本按分区改写，并额外产出 src/partitions.h。</source>
            <translation>🟢 %1 partitions totaling %2 KB / code region %3 KB; boot image %4. The linker script is rewritten per partition and src/partitions.h is generated.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="84" />
            <source>P1 · 工程</source>
            <translation>P1 · Project</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="85" />
            <source>工程名与目录。留空则用器件名小写；目标目录已有文件时需要显式勾选覆盖。</source>
            <translation>Project name and directory. Empty name uses the lowercase device name; overwriting a non-empty target directory requires an explicit check.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="90" />
            <source>例如 stm32f103ze-blink</source>
            <translation>e.g. stm32f103ze-blink</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="95" />
            <source>浏览…</source>
            <translation>Browse…</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="100" />
            <source>目标目录已有文件时覆盖</source>
            <translation>Overwrite when the target directory has files</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="103" />
            <source>全部用默认</source>
            <translation>Use all defaults</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="104" />
            <source>工程名留空（用器件名）、目录用文档目录、参数取设置页默认值</source>
            <translation>Empty project name (device name), documents directory, and defaults from the settings page</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="111" />
            <source>工程名：</source>
            <translation>Project name:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="112" />
            <source>目录：</source>
            <translation>Directory:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="200" />
            <source>选择工程目录</source>
            <translation>Select Project Directory</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="233" />
            <source>工程名留空 → 生成时用器件名小写。</source>
            <translation>Empty project name -&gt; the lowercase device name is used at generation.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="236" />
            <source>目录不存在或不可写：%1</source>
            <translation>Directory does not exist or is not writable: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="238" />
            <source>目标目录已有文件：%1（勾选“覆盖”才能继续）</source>
            <translation>Target directory has files: %1 (check "Overwrite" to continue)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::ProjectPage</name>
        <message>
            <location filename="../ui/wizard/project_page.cpp" line="240" />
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
            <location filename="../ui/wizard/template_page.cpp" line="36" />
            <source>P3 · 模板与时钟</source>
            <translation>P3 · Template and Clock</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="37" />
            <source>模板决定源码形态；HSE、栈/堆、printf 串口与 LED 引脚都会写进生成的工程。</source>
            <translation>The template decides the source layout; HSE, stack/heap, printf UART and LED pin all go into the generated project.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="44" />
            <source>模板</source>
            <translation>Template</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="68" />
            <source>自定义</source>
            <translation>Custom</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="108" />
            <source>关闭（不用 printf）</source>
            <translation>Off (no printf)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="123" />
            <source>不点灯</source>
            <translation>No LED</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="145" />
            <source>低电平点亮（阳极接 3.3V）</source>
            <translation>Lit at low level (anode to 3.3V)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="151" />
            <source>外设导入（随库一起拷进工程并开好配置）</source>
            <translation>Peripheral import (copied into the project with the library, pre-configured)</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="157" />
            <source>HSE：</source>
            <translation>HSE:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="158" />
            <source>栈：</source>
            <translation>Stack:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="159" />
            <source>堆：</source>
            <translation>Heap:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="160" />
            <source>printf 串口：</source>
            <translation>printf UART:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="163" />
            <source>引脚</source>
            <translation>Pin</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="167" />
            <source>LED：</source>
            <translation>LED:</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="338" />
            <source>模板不存在。</source>
            <translation>Template does not exist.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="340" />
            <source>该模板本期未实现：%1</source>
            <translation>Template not implemented in this release: %1</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="342" />
            <source>HSE 必须在 1~50 MHz（当前 %1 MHz）。</source>
            <translation>HSE must be 1-50 MHz (current %1 MHz).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="344" />
            <source>栈+堆 %1 KB 超过 RAM 的 1/4（%2 KB）。</source>
            <translation>Stack+heap %1 KB exceeds 1/4 of RAM (%2 KB).</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="349" />
            <source>将使用 %1，HSE %2 MHz，栈 %3 KB + 堆 %4 KB%5。</source>
            <translation>Will use %1, HSE %2 MHz, stack %3 KB + heap %4 KB%5.</translation>
        </message>
    </context>
    <context>
        <name>McuPack::Ui::TemplatePage</name>
        <message>
            <location filename="../ui/wizard/template_page.cpp" line="354" />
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
            <location filename="../ui/wizard/toolchain_page.cpp" line="32" />
            <source>例如 E:\work\mcuPlugin\tools\sdk\gcc-12.3</source>
            <translation>e.g. E:\work\mcuPlugin\tools\sdk\gcc-12.3</translation>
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
