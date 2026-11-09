// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// domain 层脱机单测（§5.4）：pdsc 解析、SVD 中断、链接脚本生成。
// 全部用内联样本，不依赖 tools/ 下的 pack —— 这样 CI/新机器 clone 完就能跑。

#include "test_domain.h"

#include "ld_script_builder.h"
#include "pdsc_reader.h"
#include "svd_interrupts.h"

#include <QTest>

using namespace McuPack::Domain;

namespace {

const char *kPdsc = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<package schemaVersion="1.4">
  <vendor>Keil</vendor>
  <name>STM32F1xx_DFP</name>
  <devices>
    <family Dfamily="STM32F1 Series" Dvendor="STMicroelectronics:13">
      <subFamily DsubFamily="STM32F103">
        <device Dname="STM32F103ZE" Dvendor="STMicroelectronics:13">
          <processor Pname="Cortex-M3" Dclock="72000000"/>
          <memory id="IROM1" start="0x08000000" size="0x80000" startup="1" default="1"/>
          <memory id="IRAM1" start="0x20000000" size="0x10000"/>
          <algorithm name="Flash/STM32F10x_512.FLM" start="0x08000000" size="0x80000" default="1"/>
          <compile header="Device/Include/stm32f10x.h" define="STM32F10X_HD"/>
          <debug svd="SVD/STM32F103xx.svd"/>
          <variant Dvariant="STM32F103ZET6"/>
        </device>
      </subFamily>
    </family>
  </devices>
  <release version="2.4.0"/>
</package>)XML";

// 族/子族继承：compile/svd/processor 写在 subFamily 上，F4 就是这种写法
const char *kPdscInherit = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<package>
  <vendor>Keil</vendor>
  <name>STM32F4xx_DFP</name>
  <devices>
    <family Dfamily="STM32F4 Series" Dvendor="STMicroelectronics:13">
      <subFamily DsubFamily="STM32F407">
        <processor Pname="Cortex-M4" Dclock="168000000"/>
        <compile header="Device/Include/stm32f407xx.h" define="STM32F407xx STM32F40_41xxx"/>
        <debug svd="SVD/STM32F407.svd"/>
        <device Dname="STM32F407ZG">
          <memory id="IROM1" start="0x08000000" size="0x100000" startup="1" default="1"/>
          <memory id="IRAM1" start="0x20000000" size="0x20000"/>
          <memory id="IRAM2" start="0x10000000" size="0x10000"/>
        </device>
      </subFamily>
    </family>
  </devices>
  <release version="2.17.1"/>
</package>)XML";

const char *kSvd = R"XML(<?xml version="1.0" encoding="UTF-8"?>
<device schemaVersion="1.1">
  <peripherals>
    <peripheral>
      <name>WWDG</name>
      <interrupt><name>WWDG</name><value>0</value></interrupt>
    </peripheral>
    <peripheral>
      <name>USART1</name>
      <interrupt><name>USART1</name><value>37</value></interrupt>
    </peripheral>
    <peripheral>
      <name>USART1_ALT</name>
      <interrupt><name>USART1_ALT</name><value>37</value></interrupt>
    </peripheral>
  </peripherals>
</device>)XML";

} // namespace

void DomainTests::pdscReadsDeviceFacts()
{
    QString err;
    const DeviceIndex idx = PdscReader::parse(QByteArray(kPdsc), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(idx.count(), 1);
    const DeviceDescriptor &d = idx.devices.first();
    QCOMPARE(d.name, QStringLiteral("STM32F103ZE"));
    QCOMPARE(d.packName, QStringLiteral("Keil.STM32F1xx_DFP"));
    QCOMPARE(d.packVersion, QStringLiteral("2.4.0"));
    QCOMPARE(d.codeSizeBytes(), 0x80000u);
    QCOMPARE(d.dataSizeBytes(), 0x10000u);
    QCOMPARE(d.compileHeader, QStringLiteral("Device/Include/stm32f10x.h"));
    QCOMPARE(d.compileDefines, QStringList{QStringLiteral("STM32F10X_HD")});
    QCOMPARE(d.svdPath, QStringLiteral("SVD/STM32F103xx.svd"));
    QCOMPARE(d.clockHz, 72000000u);
    QVERIFY(d.findMemory(QStringLiteral("IROM1"))->isStartup);
    QVERIFY(idx.find(QStringLiteral("STM32F103ZET6")) == &d);   // 订购型号也能命中
}

void DomainTests::pdscInheritsSubFamilyFacts()
{
    QString err;
    const DeviceIndex idx = PdscReader::parse(QByteArray(kPdscInherit), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(idx.count(), 1);
    const DeviceDescriptor &d = idx.devices.first();
    QCOMPARE(d.compileHeader, QStringLiteral("Device/Include/stm32f407xx.h"));
    QCOMPARE(d.compileDefines.size(), 2);
    QCOMPARE(d.svdPath, QStringLiteral("SVD/STM32F407.svd"));
    QCOMPARE(d.clockHz, 168000000u);
    QCOMPARE(d.processorName, QStringLiteral("Cortex-M4"));
    QVERIFY(d.findMemory(QStringLiteral("IRAM2")) != nullptr);   // 第二块 RAM 要被识别
}

void DomainTests::ldScriptUsesDeviceMemory()
{
    DeviceDescriptor d;
    d.name = QStringLiteral("STM32F103ZE");
    d.packName = QStringLiteral("Keil.STM32F1xx_DFP");
    d.packVersion = QStringLiteral("2.4.0");
    d.memories = {{QStringLiteral("IROM1"), 0x08000000, 0x80000, true, true},
                  {QStringLiteral("IRAM1"), 0x20000000, 0x10000, false, false}};
    QString err;
    const QString ld = LdScriptBuilder::buildFor(d, &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QVERIFY(ld.contains(QStringLiteral("__ROM_BASE = 0x08000000")));
    QVERIFY(ld.contains(QStringLiteral("__ROM_SIZE = 0x00080000")));
    QVERIFY(ld.contains(QStringLiteral("__RAM_BASE = 0x20000000")));
    QVERIFY(ld.contains(QStringLiteral("__RAM_SIZE = 0x00010000")));
    QVERIFY(ld.contains(QStringLiteral("ENTRY(Reset_Handler)")));
    QVERIFY(ld.contains(QStringLiteral("KEEP(*(.isr_vector))")));
    QVERIFY(ld.contains(QStringLiteral("__mcupack_copy_table_start__")));
    QVERIFY(ld.contains(QStringLiteral("__mcupack_zero_table_start__")));
    QVERIFY(ld.contains(QStringLiteral("ASSERT(")));
}

void DomainTests::ldScriptWithoutMemoryFails()
{
    DeviceDescriptor d;
    d.name = QStringLiteral("NoMemory");
    QString err;
    QVERIFY(LdScriptBuilder::buildFor(d, &err).isEmpty());
    QVERIFY(!err.isEmpty());
}

void DomainTests::svdInterruptsParsedAndDeduped()
{
    QString err;
    const auto entries = SvdInterrupts::parse(QByteArray(kSvd), &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(entries.size(), 2);          // 37 重复，保留第一个
    QCOMPARE(entries.at(0).name, QStringLiteral("WWDG"));
    QCOMPARE(entries.at(0).number, 0);
    QCOMPARE(entries.at(1).name, QStringLiteral("USART1"));

    int count = 0;
    const auto vectors = SvdInterrupts::vectorNames(entries, &count);
    QCOMPARE(count, 38);
    QCOMPARE(vectors.at(0), QStringLiteral("WWDG"));
    QCOMPARE(vectors.at(37), QStringLiteral("USART1"));
    QVERIFY(vectors.at(1).isEmpty());
}

void DomainTests::svdTruncatedKeepsEntries()
{
    QString err;
    const auto entries = SvdInterrupts::parse(
        QByteArray("<device><peripheral><interrupt><name>X</name><value>3</value></interrupt>"),
        &err);
    QCOMPARE(entries.size(), 1);
    QVERIFY(!err.isEmpty());   // 只报错，不丢数据
}

void DomainTests::pdscRejectsTooDeepNesting()
{
    // 40 层嵌套的 <package><x><x>…：默认上限 32 层，必须中止并报错，不能栈越界也不能当成功
    QByteArray xml = QByteArrayLiteral("<package><name>Evil</name>");
    for (int i = 0; i < 40; ++i)
        xml += "<x>";
    for (int i = 0; i < 40; ++i)
        xml += "</x>";
    xml += "</package>";
    QString err;
    const DeviceIndex idx = PdscReader::parse(xml, &err);
    QCOMPARE(idx.count(), 0);
    QVERIFY2(err.contains(QStringLiteral("嵌套深度超限")), qPrintable(err));
}

void DomainTests::pdscRejectsTooManyElements()
{
    // 上限降到 50，喂 200 个元素：应在途中中止（不是读完再判断）
    QByteArray xml = QByteArrayLiteral("<package><name>Evil</name>");
    for (int i = 0; i < 200; ++i)
        xml += "<e/>";
    xml += "</package>";
    QString err;
    PdscReader::Limits limits;
    limits.maxElements = 50;
    const DeviceIndex idx = PdscReader::parse(xml, &err, limits);
    QCOMPARE(idx.count(), 0);
    QVERIFY2(err.contains(QStringLiteral("元素数超限")), qPrintable(err));
}

void DomainTests::pdscRejectsOversizedInput()
{
    // 体积闸门：上限设 1 KB，喂 2 MB 的填充
    QByteArray xml = QByteArrayLiteral("<package><name>Evil</name>");
    xml += QByteArray(2 * 1024 * 1024, ' ');
    xml += "</package>";
    QString err;
    PdscReader::Limits limits;
    limits.maxBytes = 1024;
    const DeviceIndex idx = PdscReader::parse(xml, &err, limits);
    QCOMPARE(idx.count(), 0);
    QVERIFY2(err.contains(QStringLiteral("体积超限")), qPrintable(err));
}

QTEST_MAIN(DomainTests)
