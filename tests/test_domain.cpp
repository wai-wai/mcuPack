// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// domain 层脱机单测（§5.4）：pdsc 解析、SVD 中断、链接脚本生成。
// 全部用内联样本，不依赖 tools/ 下的 pack —— 这样 CI/新机器 clone 完就能跑。

#include "test_domain.h"

#include "breakpoint_arm.h"
#include "error_codes.h"
#include "fault_decoder.h"
#include "header_irqs.h"
#include "i18n_util.h"
#include "ld_script_builder.h"
#include "numeric_decode.h"
#include "partitions.h"
#include "pdsc_reader.h"
#include "rt_table.h"
#include "svd_interrupts.h"
#include "vendor_text_codec.h"

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QTranslator>
#include <QXmlStreamReader>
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
    QCOMPARE(idx.count(), 2);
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
    QVERIFY(d.variantOf.isEmpty());
    QCOMPARE(d.variants, QStringList{QStringLiteral("STM32F103ZET6")});
    const DeviceDescriptor *variant = idx.find(QStringLiteral(" stm32f103zet6 "));
    QVERIFY(variant != nullptr);
    QVERIFY(variant != &d);
    QCOMPARE(variant->name, QStringLiteral("STM32F103ZET6"));
    QCOMPARE(variant->variantOf, d.name);
    QVERIFY(variant->variants.isEmpty());
    QCOMPARE(variant->compileHeader, d.compileHeader);
    QCOMPARE(variant->codeSizeBytes(), d.codeSizeBytes());
    QCOMPARE(variant->dataSizeBytes(), d.dataSizeBytes());
    QCOMPARE(variant->algorithms.size(), d.algorithms.size());
    QCOMPARE(variant->packName, d.packName);
    QCOMPARE(variant->packVersion, d.packVersion);
    QCOMPARE(variant->vendor, d.vendor);
    QCOMPARE(variant->family, d.family);
    QCOMPARE(variant->subFamily, d.subFamily);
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

void DomainTests::pdscIsolatesHierarchyScopes()
{
    const QByteArray xml = R"XML(<package vendor="PackVendor" name="ScopePack"><devices>
      <family Dfamily="First" Dvendor="FamilyVendor">
        <processor Pname="FamilyCore" Dclock="100"/>
        <compile header="family.h" define="FAMILY"/>
        <debug svd="family.svd"/>
        <memory id="IROM1" start="0x08000000" size="0x1000" startup="1"/>
        <algorithm name="family.FLM" start="0x08000000" size="0x1000" default="1"/>
        <subFamily DsubFamily="Outer" Dvendor="SubVendor">
          <processor Dclock="200"/>
          <compile header="outer.h"/>
          <subFamily DsubFamily="Inner">
            <processor Pname="InnerCore"/>
            <compile define="INNER"/>
            <debug svd="inner.svd"/>
            <memory id="IROM1" size="0x2000"/>
            <algorithm name="inner.FLM" size="0x2000"/>
            <device Dname="InnerDevice"/>
          </subFamily>
          <device Dname="OuterDevice">
            <processor Dclock="300"/>
            <compile define="DEVICE"/>
          </device>
          <device Dname="OuterSibling"/>
          <subFamily><device Dname="UnnamedSubFamilyDevice"/></subFamily>
        </subFamily>
        <subFamily DsubFamily="Sibling"><device Dname="SubSibling"/></subFamily>
        <device Dname="FamilyDevice"/>
      </family>
      <family Dfamily="Second"><device Dname="NextFamilyDevice"/></family>
    </devices></package>)XML";
    QString err;
    const DeviceIndex idx = PdscReader::parse(xml, &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(idx.count(), 7);
    const auto *inner = idx.find(QStringLiteral("InnerDevice"));
    const auto *outer = idx.find(QStringLiteral("OuterDevice"));
    const auto *sibling = idx.find(QStringLiteral("OuterSibling"));
    const auto *unnamed = idx.find(QStringLiteral("UnnamedSubFamilyDevice"));
    const auto *subSibling = idx.find(QStringLiteral("SubSibling"));
    const auto *family = idx.find(QStringLiteral("FamilyDevice"));
    const auto *next = idx.find(QStringLiteral("NextFamilyDevice"));
    QVERIFY(inner && outer && sibling && unnamed && subSibling && family && next);
    QCOMPARE(inner->subFamily, QStringLiteral("Inner"));
    QCOMPARE(inner->vendor, QStringLiteral("SubVendor"));
    QCOMPARE(inner->processorName, QStringLiteral("InnerCore"));
    QCOMPARE(inner->clockHz, 200u);
    QCOMPARE(inner->compileHeader, QStringLiteral("outer.h"));
    QCOMPARE(inner->compileDefines, QStringList{QStringLiteral("INNER")});
    QCOMPARE(inner->svdPath, QStringLiteral("inner.svd"));
    QCOMPARE(inner->codeSizeBytes(), 0x2000u);
    QCOMPARE(inner->algorithms.size(), 2);
    QCOMPARE(outer->subFamily, QStringLiteral("Outer"));
    QCOMPARE(outer->clockHz, 300u);
    QCOMPARE(outer->compileDefines, QStringList{QStringLiteral("DEVICE")});
    for (const auto *d : {outer, sibling, unnamed}) {
        QCOMPARE(d->family, QStringLiteral("First"));
        QCOMPARE(d->subFamily, QStringLiteral("Outer"));
        QCOMPARE(d->vendor, QStringLiteral("SubVendor"));
        QCOMPARE(d->processorName, QStringLiteral("FamilyCore"));
        QCOMPARE(d->compileHeader, QStringLiteral("outer.h"));
        QCOMPARE(d->svdPath, QStringLiteral("family.svd"));
        QCOMPARE(d->codeSizeBytes(), 0x1000u);
        QCOMPARE(d->algorithms.size(), 1);
    }
    QCOMPARE(sibling->clockHz, 200u);
    QCOMPARE(sibling->compileDefines, QStringList{QStringLiteral("FAMILY")});
    QCOMPARE(unnamed->clockHz, 200u);
    QCOMPARE(unnamed->compileDefines, sibling->compileDefines);
    for (const auto *d : {subSibling, family}) {
        QCOMPARE(d->vendor, QStringLiteral("FamilyVendor"));
        QCOMPARE(d->processorName, QStringLiteral("FamilyCore"));
        QCOMPARE(d->clockHz, 100u);
        QCOMPARE(d->compileHeader, QStringLiteral("family.h"));
        QCOMPARE(d->compileDefines, QStringList{QStringLiteral("FAMILY")});
        QCOMPARE(d->svdPath, QStringLiteral("family.svd"));
        QCOMPARE(d->codeSizeBytes(), 0x1000u);
        QCOMPARE(d->algorithms.size(), 1);
    }
    QCOMPARE(subSibling->subFamily, QStringLiteral("Sibling"));
    QVERIFY(family->subFamily.isEmpty());
    QCOMPARE(next->family, QStringLiteral("Second"));
    QCOMPARE(next->vendor, QStringLiteral("PackVendor"));
    QVERIFY(next->subFamily.isEmpty());
    QVERIFY(next->processorName.isEmpty());
    QCOMPARE(next->clockHz, 0u);
    QVERIFY(next->compileHeader.isEmpty());
    QVERIFY(next->compileDefines.isEmpty());
    QVERIFY(next->svdPath.isEmpty());
    QVERIFY(next->memories.isEmpty());
    QVERIFY(next->algorithms.isEmpty());
}

void DomainTests::pdscMergesInheritedMemoriesAndAlgorithms()
{
    const QByteArray xml = R"XML(<package><devices><family Dfamily="F">
      <processor Pname="Core" Dclock="100"/>
      <compile header="family.h" define="FAMILY"/>
      <debug svd="family.svd"/>
      <memory id="IROM1" name="NotTheKey" start="0x08000000" size="0x1000" startup="true" default="1"/>
      <memory name="IRAM1" start="0x20000000" size="0x400" default="1"/>
      <algorithm name="Flash/shared.FLM" start="0x08000000" size="0x8000" default="true"/>
      <subFamily DsubFamily="S">
        <memory id="IROM1" size="0x2000"/>
        <memory name="IRAM1" size="0x800"/>
        <algorithm name="Flash/shared.FLM" size="0x4000"/>
        <device Dname="Override">
          <processor Pname="DeviceCore"/>
          <processor/>
          <compile define="DEVICE"/>
          <compile/>
          <debug/>
          <memory id="IROM1" start="0x08100000" default="false"/>
          <memory id="IROM1" size="0x3000"/>
          <memory id="IRAM1" default="0"/>
          <memory name="IRAM2" start="0x10000000" size="0x100"/>
          <algorithm name="Flash/shared.FLM" start="0x08100000" default="0"/>
          <algorithm name="Flash/shared.FLM"/>
          <algorithm name="Flash/extra.FLM" size="0x2000"/>
        </device>
        <device Dname="Sibling"/>
      </subFamily>
    </family></devices></package>)XML";
    QString err;
    const DeviceIndex idx = PdscReader::parse(xml, &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(idx.count(), 2);
    const auto *d = idx.find(QStringLiteral("Override"));
    const auto *sibling = idx.find(QStringLiteral("Sibling"));
    QVERIFY(d && sibling);
    QCOMPARE(d->clockHz, 100u);
    QCOMPARE(d->processorName, QStringLiteral("DeviceCore"));
    QCOMPARE(d->compileHeader, QStringLiteral("family.h"));
    QCOMPARE(d->compileDefines, QStringList{QStringLiteral("DEVICE")});
    QCOMPARE(d->svdPath, QStringLiteral("family.svd"));
    QCOMPARE(d->memories.size(), 3);
    QVERIFY(!d->findMemory(QStringLiteral("NotTheKey")));
    const auto *rom = d->findMemory(QStringLiteral("IROM1"));
    const auto *ram = d->findMemory(QStringLiteral("IRAM1"));
    QVERIFY(rom && ram && d->findMemory(QStringLiteral("IRAM2")));
    QCOMPARE(rom->start, 0x08100000u);
    QCOMPARE(rom->size, 0x3000u);
    QVERIFY(rom->isStartup);
    QVERIFY(!rom->isDefault);
    QCOMPARE(ram->start, 0x20000000u);
    QCOMPARE(ram->size, 0x800u);
    QVERIFY(!ram->isStartup);
    QVERIFY(!ram->isDefault);
    QCOMPARE(d->algorithms.size(), 2);
    QCOMPARE(d->algorithms.first().name, QStringLiteral("Flash/shared.FLM"));
    QCOMPARE(d->algorithms.first().start, 0x08100000u);
    QCOMPARE(d->algorithms.first().size, 0x4000u);
    QVERIFY(!d->algorithms.first().isDefault);
    QCOMPARE(d->algorithms.last().name, QStringLiteral("Flash/extra.FLM"));
    QCOMPARE(sibling->memories.size(), 2);
    QCOMPARE(sibling->codeSizeBytes(), 0x2000u);
    QVERIFY(sibling->codeMemory());
    QCOMPARE(sibling->codeMemory()->start, 0x08000000u);
    QVERIFY(sibling->codeMemory()->isDefault);
    QCOMPARE(sibling->algorithms.size(), 1);
    QCOMPARE(sibling->algorithms.first().start, 0x08000000u);
    QCOMPARE(sibling->algorithms.first().size, 0x4000u);
    QVERIFY(sibling->algorithms.first().isDefault);
}

void DomainTests::pdscMaterializesVariantFacts()
{
    const QByteArray xml = R"XML(<package vendor="PackVendor" name="Variants"><devices>
      <family Dfamily="F" Dvendor="FamilyVendor"><subFamily DsubFamily="S">
        <processor Pname="Core" Dclock="100"/>
        <compile header="family.h" define="FAMILY"/>
        <debug svd="family.svd"/>
        <memory id="IROM1" start="0x08000000" size="0x1000" startup="1" default="1"/>
        <memory id="IRAM1" start="0x20000000" size="0x400"/>
        <algorithm name="shared.FLM" start="0x08000000" size="0x8000" default="1"/>
        <device Dname="BaseDevice">
          <processor Dclock="200"/>
          <compile header="base.h" define="BASE"/>
          <debug svd="base.svd"/>
          <memory id="IROM1" size="0x2000"/>
          <variant Dvariant="VariantA" Dvendor="VariantVendor">
            <processor Pname="VariantCore" Dclock="300"/>
            <compile header="a.h" define="A EXTRA"/>
            <debug svd="a.svd"/>
            <memory id="IROM1" size="0x4000"/>
            <memory id="IRAM1" size="0x800"/>
            <algorithm name="shared.FLM" size="0x4000" default="false"/>
          </variant>
          <variant Dvariant="VariantB">
            <processor Dclock="400"/>
            <compile header="b.h" define="B"/>
            <debug svd="b.svd"/>
            <memory id="IROM1" size="0x8000"/>
          </variant>
          <variant Dvariant="InheritedVariant">
            <processor/><compile/><debug/>
            <memory id="IROM1"/><algorithm name="shared.FLM"/>
          </variant>
          <variant Dvariant="ClearedVariant" Dvendor="">
            <processor Pname="" Dclock="0"/>
            <compile header="" define=""/><debug svd=""/>
            <memory id="IROM1" start="0" size="0" startup="0" default="false"/>
            <algorithm name="shared.FLM" start="0" size="0" default="0"/>
          </variant>
        </device>
      </subFamily></family>
    </devices><release version="3.2.1"/></package>)XML";
    QString err;
    const DeviceIndex idx = PdscReader::parse(xml, &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(idx.count(), 5);
    const auto *base = idx.find(QStringLiteral("BaseDevice"));
    const auto *a = idx.find(QStringLiteral("VariantA"));
    const auto *b = idx.find(QStringLiteral("VariantB"));
    const auto *inherited = idx.find(QStringLiteral("InheritedVariant"));
    const auto *cleared = idx.find(QStringLiteral("ClearedVariant"));
    QVERIFY(base && a && b && inherited && cleared);
    QCOMPARE(base->variants, (QStringList{QStringLiteral("VariantA"), QStringLiteral("VariantB"),
                                         QStringLiteral("InheritedVariant"), QStringLiteral("ClearedVariant")}));
    QVERIFY(base->variantOf.isEmpty());
    QCOMPARE(base->compileHeader, QStringLiteral("base.h"));
    QCOMPARE(base->compileDefines, QStringList{QStringLiteral("BASE")});
    QCOMPARE(base->svdPath, QStringLiteral("base.svd"));
    QCOMPARE(base->processorName, QStringLiteral("Core"));
    QCOMPARE(base->clockHz, 200u);
    QCOMPARE(base->codeSizeBytes(), 0x2000u);
    QCOMPARE(base->dataSizeBytes(), 0x400u);
    QCOMPARE(base->algorithms.size(), 1);
    QCOMPARE(base->algorithms.first().size, 0x8000u);
    QVERIFY(base->algorithms.first().isDefault);
    QCOMPARE(base->vendor, QStringLiteral("FamilyVendor"));
    for (const auto *d : {base, a, b, inherited, cleared}) {
        QCOMPARE(d->packName, QStringLiteral("PackVendor.Variants"));
        QCOMPARE(d->packVersion, QStringLiteral("3.2.1"));
        QCOMPARE(d->family, QStringLiteral("F"));
        QCOMPARE(d->subFamily, QStringLiteral("S"));
        QCOMPARE(d->memories.size(), 2);
        QCOMPARE(d->algorithms.size(), 1);
        QVERIFY(d->findMemory(QStringLiteral("IROM1")));
        if (d != base) {
            QCOMPARE(d->variantOf, base->name);
            QVERIFY(d->variants.isEmpty());
        }
    }
    QCOMPARE(a->name, QStringLiteral("VariantA"));
    QCOMPARE(a->vendor, QStringLiteral("VariantVendor"));
    QCOMPARE(a->compileHeader, QStringLiteral("a.h"));
    QCOMPARE(a->compileDefines, (QStringList{QStringLiteral("A"), QStringLiteral("EXTRA")}));
    QCOMPARE(a->svdPath, QStringLiteral("a.svd"));
    QCOMPARE(a->processorName, QStringLiteral("VariantCore"));
    QCOMPARE(a->clockHz, 300u);
    QCOMPARE(a->codeSizeBytes(), 0x4000u);
    QCOMPARE(a->dataSizeBytes(), 0x800u);
    QCOMPARE(a->findMemory(QStringLiteral("IROM1"))->start, 0x08000000u);
    QVERIFY(a->findMemory(QStringLiteral("IROM1"))->isStartup);
    QVERIFY(a->findMemory(QStringLiteral("IROM1"))->isDefault);
    QCOMPARE(a->algorithms.first().start, 0x08000000u);
    QCOMPARE(a->algorithms.first().size, 0x4000u);
    QVERIFY(!a->algorithms.first().isDefault);
    QCOMPARE(b->name, QStringLiteral("VariantB"));
    QCOMPARE(b->vendor, base->vendor);
    QCOMPARE(b->compileHeader, QStringLiteral("b.h"));
    QCOMPARE(b->compileDefines, QStringList{QStringLiteral("B")});
    QCOMPARE(b->svdPath, QStringLiteral("b.svd"));
    QCOMPARE(b->processorName, base->processorName);
    QCOMPARE(b->clockHz, 400u);
    QCOMPARE(b->codeSizeBytes(), 0x8000u);
    QCOMPARE(b->dataSizeBytes(), base->dataSizeBytes());
    QCOMPARE(b->algorithms.first().size, base->algorithms.first().size);
    QVERIFY(b->algorithms.first().isDefault);
    QCOMPARE(inherited->vendor, base->vendor);
    QCOMPARE(inherited->compileHeader, base->compileHeader);
    QCOMPARE(inherited->compileDefines, base->compileDefines);
    QCOMPARE(inherited->svdPath, base->svdPath);
    QCOMPARE(inherited->processorName, base->processorName);
    QCOMPARE(inherited->clockHz, base->clockHz);
    QCOMPARE(inherited->codeSizeBytes(), base->codeSizeBytes());
    QCOMPARE(inherited->dataSizeBytes(), base->dataSizeBytes());
    QCOMPARE(inherited->algorithms.first().size, base->algorithms.first().size);
    QVERIFY(inherited->algorithms.first().isDefault);
    QVERIFY(cleared->vendor.isEmpty());
    QVERIFY(cleared->compileHeader.isEmpty());
    QVERIFY(cleared->compileDefines.isEmpty());
    QVERIFY(cleared->svdPath.isEmpty());
    QVERIFY(cleared->processorName.isEmpty());
    QCOMPARE(cleared->clockHz, 0u);
    const auto *rom = cleared->findMemory(QStringLiteral("IROM1"));
    QCOMPARE(rom->start, 0u);
    QCOMPARE(rom->size, 0u);
    QVERIFY(!rom->isStartup);
    QVERIFY(!rom->isDefault);
    QCOMPARE(cleared->algorithms.first().start, 0u);
    QCOMPARE(cleared->algorithms.first().size, 0u);
    QVERIFY(!cleared->algorithms.first().isDefault);
}

void DomainTests::pdscKeepsVariantSnapshotsStable()
{
    QByteArray xml = R"XML(<package><devices><family Dfamily="F">
      <compile header="family.h"/>
      <memory id="IROM1" start="0x08000000" size="4096" startup="1"/>
      <algorithm name="shared.FLM" size="8192"/>
      <device Dname="BaseDevice">)XML";
    constexpr int variantCount = 128;
    for (int i = 0; i < variantCount; ++i) {
        xml += "<variant Dvariant=\"Variant" + QByteArray::number(i) + "\">";
        xml += "<memory id=\"IROM1\" size=\"" + QByteArray::number(i + 1) + "\"/>";
        xml += "<algorithm name=\"shared.FLM\" size=\"" + QByteArray::number(i + 2) + "\"/>";
        xml += "</variant>";
    }
    xml += "</device><device Dname=\"Sibling\"/></family></devices></package>";
    QString err;
    const DeviceIndex idx = PdscReader::parse(xml, &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(idx.count(), variantCount + 2);
    const auto *base = idx.find(QStringLiteral("BaseDevice"));
    const auto *sibling = idx.find(QStringLiteral("Sibling"));
    QVERIFY(base && sibling);
    QCOMPARE(base->variants.size(), variantCount);
    QCOMPARE(base->codeSizeBytes(), 4096u);
    QCOMPARE(base->algorithms.first().size, 8192u);
    QCOMPARE(sibling->codeSizeBytes(), 4096u);
    QCOMPARE(sibling->algorithms.first().size, 8192u);
    QVERIFY(sibling->variants.isEmpty());
    for (int i = 0; i < variantCount; ++i) {
        const auto *d = idx.find(QStringLiteral("Variant%1").arg(i));
        QVERIFY(d);
        QCOMPARE(d->variantOf, base->name);
        QCOMPARE(d->compileHeader, base->compileHeader);
        QCOMPARE(d->memories.size(), 1);
        QCOMPARE(d->codeSizeBytes(), quint32(i + 1));
        QCOMPARE(d->algorithms.size(), 1);
        QCOMPARE(d->algorithms.first().size, quint32(i + 2));
    }
}

void DomainTests::pdscIgnoresUnrelatedFacts()
{
    const QByteArray xml = R"XML(<package vendor="Vendor" name="Pack">
      <compile header="outside.h" define="OUTSIDE"/><processor Dclock="999"/>
      <debug svd="outside.svd"/><memory id="IROM1" size="999"/>
      <algorithm name="outside.FLM"/>
      <components><family Dfamily="NotDevices"><device Dname="OutsideDevice"/></family></components>
      <devices>
        <compile header="devices.h"/><memory id="IROM1" size="999"/>
        <device Dname="MissingFamily"/>
        <family Dfamily="F">
          <compile header="valid.h" define="VALID"/>
          <processor Pname="Core" Dclock="100"/>
          <debug svd="valid.svd"/>
          <memory id="IROM1" start="0x08000000" size="4096" startup="1"/>
          <algorithm name="valid.FLM" size="4096"/>
          <extension>
            <compile header="wrapped.h"/><memory id="IROM1" size="999"/>
            <device Dname="WrappedDevice"/>
          </extension>
          <variant Dvariant="OrphanVariant"><compile header="orphan.h"/></variant>
          <device Dname="ValidDevice">
            <extension>
              <compile header="wrapped-device.h" define="BAD"/>
              <processor Pname="BadCore" Dclock="999"/><debug svd="bad.svd"/>
              <memory id="IROM1" size="999"/><algorithm name="bad.FLM"/>
              <variant Dvariant="WrappedVariant"/>
              <subFamily DsubFamily="Bad"><device Dname="NestedDevice"/></subFamily>
            </extension>
          </device>
        </family>
      </devices>
    </package>)XML";
    QString err;
    const DeviceIndex idx = PdscReader::parse(xml, &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(idx.count(), 1);
    const auto &d = idx.devices.first();
    QCOMPARE(d.name, QStringLiteral("ValidDevice"));
    QCOMPARE(d.family, QStringLiteral("F"));
    QVERIFY(d.subFamily.isEmpty());
    QCOMPARE(d.compileHeader, QStringLiteral("valid.h"));
    QCOMPARE(d.compileDefines, QStringList{QStringLiteral("VALID")});
    QCOMPARE(d.processorName, QStringLiteral("Core"));
    QCOMPARE(d.clockHz, 100u);
    QCOMPARE(d.svdPath, QStringLiteral("valid.svd"));
    QCOMPARE(d.memories.size(), 1);
    QCOMPARE(d.codeSizeBytes(), 4096u);
    QCOMPARE(d.algorithms.size(), 1);
    QCOMPARE(d.algorithms.first().name, QStringLiteral("valid.FLM"));
    QVERIFY(d.variants.isEmpty());
}

void DomainTests::pdscPatchesLateMetadata()
{
    const QByteArray xml = R"XML(<package><devices>
      <family Dfamily="F">
        <device Dname="Base"><variant Dvariant="Variant"/></device>
      </family>
      <family Dfamily="G" Dvendor="DeviceVendor">
        <device Dname="Other"><variant Dvariant="OtherVariant"/></device>
      </family>
    </devices><vendor>LateVendor</vendor><name>LatePack</name>
    <releases><release version="2.0"/><release version="1.0"/></releases></package>)XML";
    QString err;
    const DeviceIndex idx = PdscReader::parse(xml, &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(idx.count(), 4);
    QCOMPARE(idx.vendor, QStringLiteral("LateVendor"));
    QCOMPARE(idx.packName, QStringLiteral("LateVendor.LatePack"));
    QCOMPARE(idx.packVersion, QStringLiteral("2.0"));
    for (const auto &d : idx.devices) {
        QCOMPARE(d.packName, idx.packName);
        QCOMPARE(d.packVersion, idx.packVersion);
        QCOMPARE(d.vendor, d.family == QStringLiteral("F") ? idx.vendor : QStringLiteral("DeviceVendor"));
    }
}

void DomainTests::pdscInheritsLateParentDeclarations()
{
    // CMSIS-Pack 继承与声明顺序无关：写在设备之后的 family 事实仍要继承；
    // 设备自己的同名声明优先于后写的父级声明。
    const QByteArray xml = R"XML(<package vendor="V" name="P"><devices>
      <family Dfamily="F">
        <device Dname="Early">
          <memory id="IROM1" size="0x1000"/>
        </device>
        <processor Pname="LateCore" Dclock="72"/>
        <compile header="late.h" define="LATE"/>
        <debug svd="late.svd"/>
        <memory id="IROM1" start="0x08000000" size="0x8000" startup="1"/>
        <memory id="IRAM1" start="0x20000000" size="0x2000"/>
        <algorithm name="late.FLM" start="0x08000000" size="0x8000" default="1"/>
        <device Dname="Late">
          <variant Dvariant="LateVariant"/>
        </device>
      </family>
    </devices></package>)XML";
    QString err;
    const DeviceIndex idx = PdscReader::parse(xml, &err);
    QVERIFY2(err.isEmpty(), qPrintable(err));
    QCOMPARE(idx.count(), 3);
    const auto *early = idx.find(QStringLiteral("Early"));
    const auto *late = idx.find(QStringLiteral("Late"));
    const auto *variant = idx.find(QStringLiteral("LateVariant"));
    QVERIFY(early && late && variant);
    for (const auto *d : {early, late, variant}) {
        QCOMPARE(d->processorName, QStringLiteral("LateCore"));
        QCOMPARE(d->clockHz, 72u);
        QCOMPARE(d->compileHeader, QStringLiteral("late.h"));
        QCOMPARE(d->compileDefines, QStringList{QStringLiteral("LATE")});
        QCOMPARE(d->svdPath, QStringLiteral("late.svd"));
        QCOMPARE(d->memories.size(), 2);
        QCOMPARE(d->dataSizeBytes(), 0x2000u);
        QCOMPARE(d->algorithms.size(), 1);
        QVERIFY(d->algorithms.first().isDefault);
    }
    QCOMPARE(early->codeSizeBytes(), 0x1000u);
    QVERIFY(early->findMemory(QStringLiteral("IROM1"))->isStartup);
    QCOMPARE(early->findMemory(QStringLiteral("IROM1"))->start, 0x08000000u);
    QCOMPARE(late->codeSizeBytes(), 0x8000u);
    QCOMPARE(late->variants, QStringList{QStringLiteral("LateVariant")});
    QCOMPARE(variant->variantOf, QStringLiteral("Late"));
    QCOMPARE(variant->codeSizeBytes(), 0x8000u);
}

void DomainTests::deviceIndexMatchesExplicitNamesOnly()
{
    DeviceDescriptor base;
    base.name = QStringLiteral("Base");
    base.variants = {QStringLiteral("Variant"), QStringLiteral("MissingAlias")};
    DeviceDescriptor variant;
    variant.name = QStringLiteral("Variant");
    variant.variantOf = base.name;
    DeviceIndex idx;
    idx.devices = {base, variant};
    QCOMPARE(idx.find(QStringLiteral("base")), &idx.devices.at(0));
    QCOMPARE(idx.find(QStringLiteral(" variant ")), &idx.devices.at(1));
    QVERIFY(!idx.find(QStringLiteral("MissingAlias")));
    QVERIFY(!idx.find(QStringLiteral("VariantSuffix")));
    QVERIFY(!idx.find(QStringLiteral(" ")));
    // R-P2 批3 护栏：find 返回 devices 内元素地址（见 devicedescriptor.h 契约），
    // index 只读期间指针稳定——先取指针，中间穿插别的 find，地址不变。
    const DeviceDescriptor *held = idx.find(QStringLiteral("base"));
    (void)idx.find(QStringLiteral("Variant"));
    (void)idx.find(QStringLiteral("nope"));
    QCOMPARE(held, &idx.devices.at(0));
    QCOMPARE(held->name, QStringLiteral("Base"));
}

void DomainTests::descriptorClassifiesGenericCore()
{
    // CMSIS 包的模板核：family 是 "ARM Cortex Mx ..."，不是具体芯片
    DeviceDescriptor core;
    core.name = QStringLiteral("ARMCM3");
    core.vendor = QStringLiteral("ARM:82");
    core.family = QStringLiteral("ARM Cortex M3");
    QVERIFY(core.isGenericCore());
    QCOMPARE(core.vendorDisplay(), QStringLiteral("ARM"));

    // 同包的其余模板核：SC000/ARMv8-M 不是 "ARM Cortex" 前缀，但 vendor 是 ARM:82
    DeviceDescriptor sc000;
    sc000.name = QStringLiteral("SC000");
    sc000.vendor = QStringLiteral("ARM:82");
    sc000.family = QStringLiteral("ARM SC000");
    QVERIFY(sc000.isGenericCore());
    DeviceDescriptor v8m;
    v8m.name = QStringLiteral("ARMCM33");
    v8m.vendor = QStringLiteral("ARM:82");
    v8m.family = QStringLiteral("ARMv8-M Mainline");
    QVERIFY(v8m.isGenericCore());

    // DFP 的器件：vendor 带:Dvendor id 后缀，family 是真实系列
    DeviceDescriptor chip;
    chip.name = QStringLiteral("STM32F103ZE");
    chip.vendor = QStringLiteral("STMicroelectronics:13");
    chip.family = QStringLiteral("STM32F1 Series");
    QVERIFY(!chip.isGenericCore());
    QCOMPARE(chip.vendorDisplay(), QStringLiteral("STMicroelectronics"));

    DeviceDescriptor odd;
    odd.name = QStringLiteral("Weird");
    QVERIFY(!odd.isGenericCore());          // family 空 = 不是模板核（宁可不误杀）
    QCOMPARE(odd.vendorDisplay(), QString());  // 空 vendor 原样返回
}

void DomainTests::pdscRejectsMalformedXml()
{
    const QList<QByteArray> inputs = {
        QByteArray(kPdsc).chopped(10),
        QByteArrayLiteral("<package><devices><family><device Dname=\"D\"><variant Dvariant=\"V\"/>"
                          "</device></family></devices><broken></package>"),
        QByteArrayLiteral("<package><devices><family><device Dname=\"&undefined;\"/>"
                          "</family></devices></package>")
    };
    for (const QByteArray &xml : inputs) {
        QString err;
        const DeviceIndex idx = PdscReader::parse(xml, &err);
        QCOMPARE(idx.count(), 0);
        QVERIFY2(err.contains(QStringLiteral("解析失败")), qPrintable(err));
    }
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
    // M65：单镜像的 VTOR 锚点 = Flash 起始
    QVERIFY(ld.contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __ROM_BASE;")));
    QVERIFY(ld.contains(QStringLiteral("__RAM_BASE = 0x20000000")));
    QVERIFY(ld.contains(QStringLiteral("__RAM_SIZE = 0x00010000")));
    QVERIFY(ld.contains(QStringLiteral("ENTRY(Reset_Handler)")));
    QVERIFY(ld.contains(QStringLiteral("KEEP(*(.isr_vector))")));
    QVERIFY(ld.contains(QStringLiteral("__mcupack_copy_table_start__")));
    QVERIFY(ld.contains(QStringLiteral("__mcupack_zero_table_start__")));
    QVERIFY(ld.contains(QStringLiteral("ASSERT(")));
    // v2.183：显式 PHDRS 消 binutils ≥2.39 的 RWX 段警告——三个段声明 +
    // Flash 节 :text / .data :data / RAM 占位节 :ram 的分配都在
    QVERIFY(ld.contains(QStringLiteral("PHDRS")));
    QVERIFY(ld.contains(QStringLiteral("text PT_LOAD FLAGS(5);")));
    QVERIFY(ld.contains(QStringLiteral("data PT_LOAD FLAGS(6);")));
    QVERIFY(ld.contains(QStringLiteral("ram  PT_LOAD FLAGS(6);")));
    QVERIFY(ld.contains(QStringLiteral("} > FLASH :text")));
    QVERIFY(ld.contains(QStringLiteral("} > RAM :data")));
    QVERIFY(ld.contains(QStringLiteral("} > RAM AT > RAM :ram")));
    // (COPY) 非装载节（heap/stack）不进任何段
    QVERIFY(ld.contains(QStringLiteral("  .heap (COPY) :")));
}

void DomainTests::ldScriptWithoutMemoryFails()
{
    DeviceDescriptor d;
    d.name = QStringLiteral("NoMemory");
    QString err;
    QVERIFY(LdScriptBuilder::buildFor(d, &err).isEmpty());
    QVERIFY(!err.isEmpty());
}

void DomainTests::partitionLayoutAcceptsValidLayouts()
{
    DeviceDescriptor d;
    d.name = QStringLiteral("STM32F103ZE");
    d.memories = {{QStringLiteral("IROM1"), 0x08000000, 0x80000, true, true},
                  {QStringLiteral("IRAM1"), 0x20000000, 0x10000, false, false}};

    PartitionLayout layout;
    layout.partitions = {{QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000, 0x4000},
                         {QStringLiteral("APP"), PartitionKind::App, 0x08004000, 0x78000},
                         {QStringLiteral("PARAM"), PartitionKind::Param, 0x0807C000, 0x4000}};
    layout.activeImage = QStringLiteral("APP");
    QString err;
    QVERIFY2(PartitionLayoutValidator::validate(layout, d, &err), qPrintable(err));

    // 双 App OTA：双 Boot + AppA/AppB + 参数区，恰好铺满 512K
    PartitionLayout ota;
    ota.partitions = {{QStringLiteral("BL1"), PartitionKind::Boot, 0x08000000, 0x2000},
                      {QStringLiteral("OTA_A"), PartitionKind::App, 0x08002000, 0x3E000},
                      {QStringLiteral("OTA_B"), PartitionKind::App, 0x08040000, 0x3E000},
                      {QStringLiteral("CAL"), PartitionKind::Param, 0x0807E000, 0x2000}};
    ota.activeImage = QStringLiteral("OTA_A");
    QVERIFY2(PartitionLayoutValidator::validate(ota, d, &err), qPrintable(err));

    // 单 App：无 Boot 无 Param
    PartitionLayout single;
    single.partitions = {{QStringLiteral("APP"), PartitionKind::App, 0x08000000, 0x80000}};
    single.activeImage = QStringLiteral("APP");
    QVERIFY2(PartitionLayoutValidator::validate(single, d, &err), qPrintable(err));

    // 空布局合法（生成器按无分区处理）
    QVERIFY(PartitionLayoutValidator::validate(PartitionLayout{}, d, &err));

    // 名称归一为符号/区名形式
    QCOMPARE(PartitionLayoutValidator::regionName(QStringLiteral("ota_a")),
             QStringLiteral("OTA_A"));
}

void DomainTests::partitionLayoutRejectsBadLayouts()
{
    DeviceDescriptor d;
    d.name = QStringLiteral("STM32F103ZE");
    d.memories = {{QStringLiteral("IROM1"), 0x08000000, 0x80000, true, true},
                  {QStringLiteral("IRAM1"), 0x20000000, 0x10000, false, false}};
    DeviceDescriptor noCode;
    noCode.name = QStringLiteral("NoCode");

    const auto expectFail = [](const char *what, const PartitionLayout &layout,
                               const DeviceDescriptor &dev, const QString &needle) {
        QString err;
        const bool ok = PartitionLayoutValidator::validate(layout, dev, &err);
        QVERIFY2(!ok, qPrintable(QStringLiteral("%1：校验意外通过").arg(QLatin1String(what))));
        QVERIFY2(err.contains(needle), qPrintable(err));
    };

    expectFail("名称以数字开头",
               PartitionLayout{{{QStringLiteral("9BAD"), PartitionKind::Boot, 0x08000000, 0x4000},
                                {QStringLiteral("APP"), PartitionKind::App, 0x08004000, 0x78000}},
                               QStringLiteral("APP")},
               d, QStringLiteral("不是合法标识符"));

    expectFail("名称含连字符",
               PartitionLayout{{{QStringLiteral("A-B"), PartitionKind::Boot, 0x08000000, 0x4000},
                                {QStringLiteral("APP"), PartitionKind::App, 0x08004000, 0x78000}},
                               QStringLiteral("APP")},
               d, QStringLiteral("不是合法标识符"));

    expectFail("名称过长",
               PartitionLayout{{{QStringLiteral("ABCDEFGHIJKLMNOPQ"), PartitionKind::App,
                                 0x08000000, 0x80000}},
                               QStringLiteral("ABCDEFGHIJKLMNOPQ")},
               d, QStringLiteral("不是合法标识符"));

    expectFail("大小写重复",
               PartitionLayout{{{QStringLiteral("app"), PartitionKind::Boot, 0x08000000, 0x4000},
                                {QStringLiteral("APP"), PartitionKind::App, 0x08004000, 0x78000}},
                               QStringLiteral("APP")},
               d, QStringLiteral("重复"));

    // D42：RAM/RAM2 是 ld 脚本保留 MEMORY 区名，分区名撞上生成重名 region 的必失败 ld
    expectFail("保留区名 RAM",
               PartitionLayout{{{QStringLiteral("RAM"), PartitionKind::Boot, 0x08000000, 0x4000},
                                {QStringLiteral("APP"), PartitionKind::App, 0x08004000, 0x78000}},
                               QStringLiteral("APP")},
               d, QStringLiteral("保留区名"));

    expectFail("保留区名 ram2（不区分大小写）",
               PartitionLayout{{{QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000, 0x4000},
                                {QStringLiteral("ram2"), PartitionKind::App, 0x08004000, 0x78000}},
                               QStringLiteral("ram2")},
               d, QStringLiteral("保留区名"));

    // A35：分区名撞上 ld 全局符号基名会静默改写 __STACK_SIZE/__HEAP_SIZE/
    // __ROM_BASE 或 __MCUPACK_ACTIVE_BASE（GNU ld 不报重定义，实测 AIR001
    // 上 STACK 分区导致 "region RAM overflowed with stack"）。
    const char *const a35Reserved[] = {"ROM", "STACK", "heap", "MCUPACK_ACTIVE"};
    for (const char *name : a35Reserved) {
        const QString qn = QString::fromLatin1(name);
        expectFail(name,
                   PartitionLayout{{{qn, PartitionKind::Boot, 0x08000000, 0x4000},
                                    {QStringLiteral("APP"), PartitionKind::App, 0x08004000, 0x78000}},
                                   QStringLiteral("APP")},
                   d, QStringLiteral("保留区名"));
    }

    expectFail("无 App",
               PartitionLayout{{{QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000, 0x4000},
                                {QStringLiteral("PARAM"), PartitionKind::Param, 0x08004000, 0x4000}},
                               QStringLiteral("BOOT")},
               d, QStringLiteral("至少需要一个 App"));

    expectFail("地址重叠",
               PartitionLayout{{{QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000, 0x4000},
                                {QStringLiteral("APP"), PartitionKind::App, 0x08002000, 0x78000}},
                               QStringLiteral("APP")},
               d, QStringLiteral("重叠"));

    expectFail("起始未对齐",
               PartitionLayout{{{QStringLiteral("APP"), PartitionKind::App, 0x08000100, 0x78000}},
                               QStringLiteral("APP")},
               d, QStringLiteral("512 字节对齐"));

    expectFail("长度未对齐",
               PartitionLayout{{{QStringLiteral("APP"), PartitionKind::App, 0x08000000, 0x300}},
                               QStringLiteral("APP")},
               d, QStringLiteral("512 字节对齐"));

    expectFail("零长度",
               PartitionLayout{{{QStringLiteral("APP"), PartitionKind::App, 0x08000000, 0}},
                               QStringLiteral("APP")},
               d, QStringLiteral("512 字节对齐"));

    expectFail("超出代码区",
               PartitionLayout{{{QStringLiteral("APP"), PartitionKind::App, 0x0807C000, 0x8000}},
                               QStringLiteral("APP")},
               d, QStringLiteral("超出器件代码区"));

    expectFail("activeImage 为空",
               PartitionLayout{{{QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000, 0x4000},
                                {QStringLiteral("APP"), PartitionKind::App, 0x08004000, 0x78000}},
                               QString()},
               d, QStringLiteral("activeImage"));

    expectFail("activeImage 未命中",
               PartitionLayout{{{QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000, 0x4000},
                                {QStringLiteral("APP"), PartitionKind::App, 0x08004000, 0x78000}},
                               QStringLiteral("NOPE")},
               d, QStringLiteral("activeImage"));

    expectFail("activeImage 指向参数区",
               PartitionLayout{{{QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000, 0x4000},
                                {QStringLiteral("APP"), PartitionKind::App, 0x08004000, 0x78000},
                                {QStringLiteral("PARAM"), PartitionKind::Param, 0x0807C000, 0x4000}},
                               QStringLiteral("PARAM")},
               d, QStringLiteral("activeImage"));

    expectFail("器件无代码区",
               PartitionLayout{{{QStringLiteral("APP"), PartitionKind::App, 0x08000000, 0x80000}},
                               QStringLiteral("APP")},
               noCode, QStringLiteral("没有可用的代码区"));
}

void DomainTests::ldScriptForLayoutLinksActiveRegion()
{
    DeviceDescriptor d;
    d.name = QStringLiteral("STM32F103ZE");
    d.packName = QStringLiteral("Keil.STM32F1xx_DFP");
    d.packVersion = QStringLiteral("2.4.0");
    d.memories = {{QStringLiteral("IROM1"), 0x08000000, 0x80000, true, true},
                  {QStringLiteral("IRAM1"), 0x20000000, 0x10000, false, false}};

    PartitionLayout layout;
    layout.partitions = {{QStringLiteral("BOOT"), PartitionKind::Boot, 0x08000000, 0x4000},
                         {QStringLiteral("APP"), PartitionKind::App, 0x08004000, 0x78000},
                         {QStringLiteral("PARAM"), PartitionKind::Param, 0x0807C000, 0x4000}};
    layout.activeImage = QStringLiteral("APP");

    QString err;
    const QString ld = LdScriptBuilder::buildForLayout(d, layout, &err);
    QVERIFY2(!ld.isEmpty(), qPrintable(err));

    // 每个分区一个 MEMORY 区：Boot/App 可执行，Param 只读
    QVERIFY(ld.contains(QStringLiteral("  BOOT (rx)  : ORIGIN = 0x08000000, LENGTH = 0x00004000")));
    QVERIFY(ld.contains(QStringLiteral("  APP  (rx)  : ORIGIN = 0x08004000, LENGTH = 0x00078000")));
    QVERIFY(ld.contains(QStringLiteral("  PARAM (r)   : ORIGIN = 0x0807C000, LENGTH = 0x00004000")));
    QVERIFY(ld.contains(QStringLiteral("  RAM   (rwx) : ORIGIN = __RAM_BASE, LENGTH = __RAM_SIZE")));

    // 代码段落在活动镜像区，脚本里不再出现 FLASH
    QVERIFY(ld.contains(QStringLiteral("  } > APP")));
    QVERIFY(!ld.contains(QStringLiteral("> FLASH")));

    // 分区符号全量给出（Param 区没有段，只有符号）
    QVERIFY(ld.contains(QStringLiteral("__BOOT_BASE = 0x08000000;")));
    QVERIFY(ld.contains(QStringLiteral("__BOOT_SIZE = 0x00004000;")));
    QVERIFY(ld.contains(QStringLiteral("__APP_BASE = 0x08004000;")));
    QVERIFY(ld.contains(QStringLiteral("__APP_SIZE = 0x00078000;")));
    QVERIFY(ld.contains(QStringLiteral("__PARAM_BASE = 0x0807C000;")));
    // M65：VTOR 锚点 = 启动镜像基址（system_clock.c 只认这一个符号）
    QVERIFY(ld.contains(QStringLiteral("__MCUPACK_ACTIVE_BASE = __APP_BASE;")));
    QVERIFY(ld.contains(QStringLiteral("__PARAM_SIZE = 0x00004000;")));
    // M68-②：分区表常量段（KEEP 收进 ROM，防「没被引用」被优化掉）
    QVERIFY(ld.contains(QStringLiteral(".partition_table :")));
    QVERIFY(ld.contains(QStringLiteral("KEEP(*(.partition_table))")));

    // RAM 常量与运行时结构不受分区影响
    QVERIFY(ld.contains(QStringLiteral("__RAM_BASE = 0x20000000;")));
    QVERIFY(ld.contains(QStringLiteral(".data : AT (__etext)")));
    QVERIFY(ld.contains(QStringLiteral("ASSERT(")));
    QVERIFY(ld.contains(QStringLiteral("启动镜像 = APP")));

    // 空布局与 buildFor 字节级一致
    const QString plain = LdScriptBuilder::buildFor(d, &err);
    QVERIFY2(!plain.isEmpty(), qPrintable(err));
    QCOMPARE(LdScriptBuilder::buildForLayout(d, PartitionLayout{}, &err), plain);

    // 非法布局：返回空串并置 error
    PartitionLayout bad = layout;
    bad.partitions[0].start = 0x08002000;    // 与 APP 重叠
    QString badErr;
    QVERIFY(LdScriptBuilder::buildForLayout(d, bad, &badErr).isEmpty());
    QVERIFY2(badErr.contains(QStringLiteral("重叠")), qPrintable(badErr));
}

// v2.48 M64-④⑤：RAM 覆写（只允许缩）与 IRAM2 勾选（RAM2 区 + .data2/.bss2 + 表项）
void DomainTests::ldScriptRamOverrideAndRam2()
{
    DeviceDescriptor d;
    d.name = QStringLiteral("STM32F407VE");
    d.packName = QStringLiteral("Keil.STM32F4xx_DFP");
    d.packVersion = QStringLiteral("2.17.1");
    // F407VE：主 RAM 128 KB @ 0x20000000 + CCM 64 KB @ 0x10000000
    d.memories = {{QStringLiteral("IROM1"), 0x08000000, 0x80000, true, true},
                  {QStringLiteral("IRAM1"), 0x20000000, 0x20000, false, false},
                  {QStringLiteral("IRAM2"), 0x10000000, 0x10000, false, false}};

    QString err;
    // M64-④：缩小生效；放大/等值忽略（只允许缩，放大等于撒谎）
    const QString shrunk = LdScriptBuilder::buildFor(d, &err, 0x400, 0xC00, 0x10000);
    QVERIFY2(!shrunk.isEmpty(), qPrintable(err));
    QVERIFY(shrunk.contains(QStringLiteral("__RAM_SIZE = 0x00010000;")));
    const QString grown = LdScriptBuilder::buildFor(d, &err, 0x400, 0xC00, 0x40000);
    QVERIFY(!grown.contains(QStringLiteral("__RAM_SIZE = 0x00040000;")));
    QVERIFY(grown.contains(QStringLiteral("__RAM_SIZE = 0x00020000;")));

    // 默认：.noinit 段恒出（M64-⑥ 的落点），RAM2 不落
    const QString plain = LdScriptBuilder::buildFor(d, &err);
    QVERIFY(plain.contains(QStringLiteral(".noinit (NOLOAD) :")));
    QVERIFY(plain.contains(QStringLiteral("__noinit_start__ = .;")));
    QVERIFY(!plain.contains(QStringLiteral("RAM2  (rwx)")));
    QVERIFY(plain.contains(QStringLiteral("未勾选 IRAM2")));

    // M64-⑤：勾选 IRAM2 → RAM2 区 + data2/bss2 段 + 拷贝/清零表项 + .stack2 样板注释
    const QString ram2 = LdScriptBuilder::buildFor(d, &err, 0x400, 0xC00, 0, true);
    QVERIFY2(!ram2.isEmpty(), qPrintable(err));
    QVERIFY(ram2.contains(QStringLiteral("__RAM2_BASE = 0x10000000;")));
    QVERIFY(ram2.contains(QStringLiteral("__RAM2_SIZE = 0x00010000;")));
    QVERIFY(ram2.contains(QStringLiteral("  RAM2  (rwx) : ORIGIN = __RAM2_BASE, LENGTH = __RAM2_SIZE")));
    QVERIFY(ram2.contains(QStringLiteral(".data2 : AT (__etext2)")));
    QVERIFY(ram2.contains(QStringLiteral(".bss2 :")));
    QVERIFY(ram2.contains(QStringLiteral("  } > RAM2")));
    QVERIFY(ram2.contains(QStringLiteral("LONG (__etext2)")));
    QVERIFY(ram2.contains(QStringLiteral("LONG (__bss2_start__)")));
    QVERIFY(ram2.contains(QStringLiteral("CCM 不宜放栈")));   // 注释必须写明
    QVERIFY(ram2.contains(QStringLiteral(".stack2 (ORIGIN(RAM2)")));

    // 没有 IRAM2 的器件：勾选被无视（F103 只有 IRAM1）
    DeviceDescriptor f1 = d;
    f1.name = QStringLiteral("STM32F103ZE");
    f1.memories = {{QStringLiteral("IROM1"), 0x08000000, 0x80000, true, true},
                   {QStringLiteral("IRAM1"), 0x20000000, 0x10000, false, false}};
    const QString noRam2 = LdScriptBuilder::buildFor(f1, &err, 0x400, 0xC00, 0, true);
    QVERIFY(!noRam2.contains(QStringLiteral("RAM2  (rwx)")));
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

    // F10-1：截断补收分支必须与正常闭合分支同口径去重——末尾同号条目不得覆盖已收条目
    const auto dup = SvdInterrupts::parse(
        QByteArray("<device><peripheral><interrupt><name>FIRST</name><value>7</value></interrupt>"
                   "<interrupt><name>SECOND</name><value>7</value>"),
        &err);
    QCOMPARE(dup.size(), 1);
    QCOMPARE(dup.at(0).name, QStringLiteral("FIRST"));
}

// D22：SVD 数值除十/十六进制外还有二进制（0b/#）与 k/m 缩放——旧实现静默返 0，
// 寄存器地址/bitOffset 全错且无提示。解码器已下沉 domain（numeric_decode.h）直测。
void DomainTests::svdPeripheralsDecodeBinaryHexAndScaled()
{
    using McuPack::Domain::decodeSvdNumber;
    QCOMPARE(decodeSvdNumber(QStringLiteral("16")), quint64(16));          // 十进制
    QCOMPARE(decodeSvdNumber(QStringLiteral("0x10")), quint64(16));        // 十六进制
    QCOMPARE(decodeSvdNumber(QStringLiteral("#1010")), quint64(10));       // 二进制 # 形
    QCOMPARE(decodeSvdNumber(QStringLiteral("0b110")), quint64(6));        // 二进制 0b 形
    QCOMPARE(decodeSvdNumber(QStringLiteral("1k")), quint64(1024));        // k 缩放
    QCOMPARE(decodeSvdNumber(QStringLiteral("2K")), quint64(2048));        // 大写 K 同效
    QCOMPARE(decodeSvdNumber(QStringLiteral("1M")), quint64(1024 * 1024)); // m 缩放
    QCOMPARE(decodeSvdNumber(QStringLiteral(" 0x100 ")), quint64(256));    // 前后空白容忍
    QCOMPARE(decodeSvdNumber(QStringLiteral("junk")), quint64(0));         // 解不出按 0（旧口径）
}

// ---- 设备头 IRQn_Type 解析（审核问题 11）----

namespace {

// 仿 stm32f10x.h 的密度分派骨架：同一 IRQ 号在不同密度下名字不同（F1 实情：
// HD 的 25 号叫 TIM1_UP，XL 叫 TIM1_UP_TIM9）
QByteArray f1StyleHeader()
{
    return QByteArrayLiteral(
        "#ifndef __STM32F10x_H\n"
        "#define __STM32F10x_H\n"
        "\n"
        "#ifdef USE_STDPERIPH_DRIVER\n"
        "#include \"stm32f10x_conf.h\"\n"
        "#endif\n"
        "\n"
        "#if !defined (STM32F10X_LD) && !defined (STM32F10X_HD) && !defined (STM32F10X_XL)\n"
        " #error \"Please select first the target STM32F10x device\"\n"
        "#endif\n"
        "\n"
        "#ifdef STM32F10X_XL\n"
        "typedef enum IRQn_Type\n"
        "{\n"
        "  WWDG_IRQn = 0,\n"
        "  TIM1_BRK_TIM9_IRQn = 24,\n"
        "  TIM1_UP_TIM9_IRQn = 25,\n"
        "} IRQn_Type;\n"
        "#else\n"
        "typedef enum IRQn_Type\n"
        "{\n"
        "  WWDG_IRQn = 0,\n"
        "  TIM1_UP_IRQn = 25,\n"
        "  DMA2_Channel4_5_IRQn = 59,\n"
        "} IRQn_Type;\n"
        "#endif\n"
        "\n"
        "#endif /* __STM32F10x_H */\n");
}

} // namespace

void DomainTests::headerIrqsDispatchesDensityBranches()
{
    // 密度 define 吃进来才分派对分支：HD 走 #else，XL 走 #ifdef —— 名字对不上的
    // 正是 SVD 的痛处（TIM1_UP vs TIM1_UP_TIM10/TIM9）
    const QStringList hd{QStringLiteral("STM32F10X_HD")};
    const QStringList xl{QStringLiteral("STM32F10X_XL")};

    const QStringList hdNames = HeaderIrqs::externalNames(f1StyleHeader(), hd);
    QCOMPARE(hdNames.size(), 60);
    QCOMPARE(hdNames.at(0), QStringLiteral("WWDG"));
    QCOMPARE(hdNames.at(25), QStringLiteral("TIM1_UP"));
    QCOMPARE(hdNames.at(59), QStringLiteral("DMA2_Channel4_5"));

    const QStringList xlNames = HeaderIrqs::externalNames(f1StyleHeader(), xl);
    QCOMPARE(xlNames.size(), 26);   // 向量长度 = 头里最大 IRQn 号 + 1（XL 段最大 25）
    QCOMPARE(xlNames.at(24), QStringLiteral("TIM1_BRK_TIM9"));
    QCOMPARE(xlNames.at(25), QStringLiteral("TIM1_UP_TIM9"));
    QVERIFY(!xlNames.contains(QStringLiteral("TIM1_UP")));   // 名字去掉 _IRQn 后缀
}

void DomainTests::headerIrqsFillsGapsAndStopsAtFirstEnum()
{
    // 枚举号不连续（0 → 25）：中间的号用空串占位，保证向量表下标 = 真实 IRQn
    const QStringList hd{QStringLiteral("STM32F10X_HD")};
    const QStringList names = HeaderIrqs::externalNames(f1StyleHeader(), hd);
    QCOMPARE(names.at(1).isEmpty(), true);
    QCOMPARE(names.at(24).isEmpty(), true);
    QCOMPARE(names.size(), 60);   // 最大号 59 → 尺寸 60

    // 头里如果还有第二个枚举（如非 IRQn 的枚举），只认第一段 typedef enum
    QByteArray dup = QByteArrayLiteral(
        "#define D\n"
        "#ifdef D\n"
        "typedef enum IRQn_Type { A_IRQn = 0, B_IRQn = 1 } IRQn_Type;\n"
        "#endif\n"
        "typedef enum { OTHER_A = 0, OTHER_B = 1 } Other;\n");
    const QStringList two = HeaderIrqs::externalNames(dup, {QStringLiteral("D")});
    QCOMPARE(two.size(), 2);
    QCOMPARE(two.at(0), QStringLiteral("A"));
    QCOMPARE(two.at(1), QStringLiteral("B"));
}

void DomainTests::headerIrqsEvaluatesConditions()
{
    const QByteArray header = QByteArrayLiteral(
        "#define HAS_HD 1\n"
        "#ifdef HAS_HD\n"
        "typedef enum IRQn_Type { X_IRQn = 0, Y_IRQn = 3 } IRQn_Type;\n"
        "#else\n"
        "typedef enum IRQn_Type { ONLY_HSI_IRQn = 0 } IRQn_Type;\n"
        "#endif\n");
    const QStringList names = HeaderIrqs::externalNames(header, {});
    QCOMPARE(names.size(), 4);
    QCOMPARE(names.at(0), QStringLiteral("X"));
    QCOMPARE(names.at(3), QStringLiteral("Y"));

    // #if defined(A) && !defined(B)：B 未定义 → 走该分支
    const QByteArray cond = QByteArrayLiteral(
        "#if defined(STM32F10X_HD) && !defined(STM32F10X_XL)\n"
        "typedef enum IRQn_Type { H_D_IRQn = 2 } IRQn_Type;\n"
        "#elif defined(STM32F10X_XL)\n"
        "typedef enum IRQn_Type { XL_ONLY_IRQn = 4 } IRQn_Type;\n"
        "#endif\n");
    const QStringList a = HeaderIrqs::externalNames(
        cond, {QStringLiteral("STM32F10X_HD")});
    QCOMPARE(a.size(), 3);
    QCOMPARE(a.at(2), QStringLiteral("H_D"));
    const QStringList b = HeaderIrqs::externalNames(
        cond, {QStringLiteral("STM32F10X_XL")});
    QCOMPARE(b.size(), 5);
    QCOMPARE(b.at(4), QStringLiteral("XL_ONLY"));

    // 不支持的表达式（算术比较）按 false 处理：宁可落 SVD 兜底也不抽错集合
    const QByteArray unsupported = QByteArrayLiteral(
        "#if (FOO == 1)\n"
        "typedef enum IRQn_Type { BAD_IRQn = 0 } IRQn_Type;\n"
        "#else\n"
        "typedef enum IRQn_Type { GOOD_IRQn = 1 } IRQn_Type;\n"
        "#endif\n");
    const QStringList safe = HeaderIrqs::externalNames(unsupported, {});
    QCOMPARE(safe.size(), 2);
    QVERIFY(safe.at(0).isEmpty());
    QCOMPARE(safe.at(1), QStringLiteral("GOOD"));

    // #ifndef 反向分支
    const QByteArray inverted = QByteArrayLiteral(
        "#ifndef NOT_SET\n"
        "typedef enum IRQn_Type { INVERTED_IRQn = 0 } IRQn_Type;\n"
        "#endif\n");
    const QStringList inv = HeaderIrqs::externalNames(inverted, {});
    QCOMPARE(inv.size(), 1);
    QCOMPARE(inv.at(0), QStringLiteral("INVERTED"));
}

void DomainTests::headerIrqsMissingEnumReportsError()
{
    QString err;
    const QStringList none = HeaderIrqs::externalNames(
        QByteArrayLiteral("#include <stdint.h>\n"), {}, &err);
    QVERIFY(none.isEmpty());
    QVERIFY(!err.isEmpty());

    // define 不齐时 ST 头的 #error 保护块生效 → 同样抽不出枚举（生成器退回 SVD）
    err.clear();
    const QStringList guarded = HeaderIrqs::externalNames(f1StyleHeader(), {}, &err);
    QVERIFY(guarded.isEmpty());
    QVERIFY(!err.isEmpty());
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

// ── v2.56 M70-③：运行期表记录（OTA 第一期纯函数）────────────────────────────────

void DomainTests::rtCrc32MatchesKnownVector()
{
    // 标准校验向量："123456789" 的 CRC-32（poly 0xEDB88320 反射）= 0xCBF43926
    const QByteArray data("123456789");
    QCOMPARE(rtCrc32(reinterpret_cast<const quint8 *>(data.constData()),
                     quint32(data.size())),
             0xCBF43926u);
    // 与拼记录用的覆盖段自洽：空串 = 0
    QCOMPARE(rtCrc32(reinterpret_cast<const quint8 *>(""), 0u), 0u);
}

void DomainTests::rtRecordLayoutIsLittleEndian()
{
    const QByteArray rec = assembleRtRecord(7u, QStringLiteral("OTA_B"));
    QCOMPARE(rec.size(), 48);
    // magic 0x4D505452（"MPTR" 的 u32 常量）小端落内存：52 54 50 4D
    QCOMPARE(quint8(rec[0]), quint8(0x52));
    QCOMPARE(quint8(rec[1]), quint8(0x54));
    QCOMPARE(quint8(rec[2]), quint8(0x50));
    QCOMPARE(quint8(rec[3]), quint8(0x4D));
    // seq=7 小端在偏移 8
    QCOMPARE(quint8(rec[8]), quint8(7));
    QCOMPARE(quint8(rec[9]), quint8(0));
    // active 名在偏移 12，NUL 结尾、其余补 0
    QVERIFY(rec.mid(12, 6) == QByteArray("OTA_B\0", 6));
    QCOMPARE(quint8(rec[18]), quint8(0));
    QCOMPARE(quint8(rec[35]), quint8(0));
    // attempts 默认 0，小端在偏移 36（探针切表写 0 = 切换即确认，M70-⑤）
    QCOMPARE(quint8(rec[36]), quint8(0));
    const QByteArray recAttempt = assembleRtRecord(7u, QStringLiteral("OTA_B"), 2u);
    QCOMPARE(quint8(recAttempt[36]), quint8(2));
    // crc 在偏移 40，等于前 40 字节的 rtCrc32
    const quint32 expect = rtCrc32(reinterpret_cast<const quint8 *>(rec.constData()), 40);
    const quint32 got = quint32(quint8(rec[40])) | (quint32(quint8(rec[41])) << 8)
                        | (quint32(quint8(rec[42])) << 16) | (quint32(quint8(rec[43])) << 24);
    QCOMPARE(got, expect);
    // 超长名截到 23 字符（active[24] 留 NUL）
    const QByteArray longRec = assembleRtRecord(1u, QStringLiteral("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789"));
    QCOMPARE(longRec.size(), 48);
    QCOMPARE(longRec.mid(12, 24).indexOf(char(0)), 23);
}

void DomainTests::rtRecordDecodeGatesThreeChecks()
{
    const QByteArray good = assembleRtRecord(3u, QStringLiteral("OTA_A"), 2u);
    const auto view = decodeRtRecord(good);
    QVERIFY(view.has_value());
    QCOMPARE(view->seq, 3u);
    QCOMPARE(view->active, QStringLiteral("OTA_A"));
    QCOMPARE(view->attempts, 2u);

    // 短数据：直接拒
    QVERIFY(!decodeRtRecord(good.left(30)).has_value());
    // 空槽（全 0xFF）：magic 不过
    QByteArray empty(48, char(0xFF));
    QVERIFY(!decodeRtRecord(empty).has_value());
    // v1 旧记录（版本位=1，无 attempts 字段）：拒——视为无效槽回落兜底
    QByteArray v1 = good;
    v1[4] = char(1);
    QVERIFY(!decodeRtRecord(v1).has_value());
    // 版本位篡改：拒
    QByteArray badVersion = good;
    badVersion[4] = char(3);
    QVERIFY(!decodeRtRecord(badVersion).has_value());
    // 数据位篡改（CRC 不过）：拒——写一半断电/位翻转的槽不可信
    QByteArray badCrc = good;
    badCrc[13] = 'X';
    QVERIFY(!decodeRtRecord(badCrc).has_value());
    // attempts 位篡改（CRC 不过）：拒
    QByteArray badAttempts = good;
    badAttempts[37] = char(9);
    QVERIFY(!decodeRtRecord(badAttempts).has_value());
}

void DomainTests::rtRecordRejectsNonLatin1Name()
{
    // 非 Latin1 名：toLatin1 会把每个非 Latin1 字符静默变 '?'，落表即脏数据——编码必须拒收
    QVERIFY(assembleRtRecord(1u, QStringLiteral("APP_\u4e2d\u6587")).isEmpty());
    // Latin1 名：编码→解码往返一致（含 attempts 字段）
    const auto view = decodeRtRecord(assembleRtRecord(9u, QStringLiteral("OTA_A"), 1u));
    QVERIFY(view.has_value());
    QCOMPARE(view->seq, 9u);
    QCOMPARE(view->active, QStringLiteral("OTA_A"));
    QCOMPARE(view->attempts, 1u);
}

void DomainTests::rtSlotChoiceHandlesEmptyAndWrap()
{
    // 全无效：写槽 0、seq=1（首次更新，boot 回落第一个 App）
    RtSlotChoice none = chooseRtSlots(false, 0, false, 0);
    QCOMPARE(none.bestSlot, -1);
    QCOMPARE(none.writeSlot, 0);
    QCOMPARE(none.nextSeq, 1u);

    // 只有槽 0 有效：写槽 1，seq+1
    RtSlotChoice only0 = chooseRtSlots(true, 5u, false, 0);
    QCOMPARE(only0.bestSlot, 0);
    QCOMPARE(only0.writeSlot, 1);
    QCOMPARE(only0.nextSeq, 6u);

    // 双槽取最新（带符号差）
    RtSlotChoice both = chooseRtSlots(true, 5u, true, 6u);
    QCOMPARE(both.bestSlot, 1);
    QCOMPARE(both.writeSlot, 0);
    QCOMPARE(both.nextSeq, 7u);

    // seq 回绕（带符号差）：0xFFFFFFFE 与 5 —— 5 在 8 步之后（FFFE→FF→0…5），槽 1 更新
    RtSlotChoice wrap = chooseRtSlots(true, 0xFFFFFFFEu, true, 5u);
    QCOMPARE(wrap.bestSlot, 1);
    QCOMPARE(wrap.writeSlot, 0);
    QCOMPARE(wrap.nextSeq, 6u);
    // 回绕边界：0xFFFFFFFF 与 0 —— 0 是新写的那个（差值 +1）
    RtSlotChoice edge = chooseRtSlots(true, 0xFFFFFFFFu, true, 0u);
    QCOMPARE(edge.bestSlot, 1);
    QCOMPARE(edge.writeSlot, 0);
    QCOMPARE(edge.nextSeq, 1u);
}

void DomainTests::rtSlotSizeFollowsDensityLetter()
{
    // F1 高密度（HD，尺寸位 E）→ 2KB 页
    QCOMPARE(rtSlotSize(QStringLiteral("STM32F103ZET6")), 2048u);
    QCOMPARE(rtSlotSize(QStringLiteral("stm32f103vet6")), 2048u);
    // 互联型（CL，子家族 05/07）→ 2KB
    QCOMPARE(rtSlotSize(QStringLiteral("STM32F107VCT6")), 2048u);
    QCOMPARE(rtSlotSize(QStringLiteral("STM32F105RCT6")), 2048u);
    // 超大密度（XL，尺寸位 G）→ 2KB
    QCOMPARE(rtSlotSize(QStringLiteral("STM32F103ZGT6")), 2048u);
    // 中/低密度 F1 → 1KB
    QCOMPARE(rtSlotSize(QStringLiteral("STM32F103C8T6")), 1024u);
    QCOMPARE(rtSlotSize(QStringLiteral("STM32F103RBT6")), 1024u);
    // 非 F1 家族一律 1KB
    QCOMPARE(rtSlotSize(QStringLiteral("STM32F407ZGT6")), 1024u);
    QCOMPARE(rtSlotSize(QString()), 1024u);
}

void DomainTests::partitionPageAlignmentFollowsDevice()
{
    DeviceDescriptor d;
    d.name = QStringLiteral("STM32F103ZET6");        // E = 高密度 → 2 KB 页
    d.compileDefines = {QStringLiteral("STM32F10X_HD")};
    d.memories = {{QStringLiteral("IROM1"), 0x08000000, 0x80000, true, true},
                  {QStringLiteral("IRAM1"), 0x20000000, 0x10000, false, false}};

    // 页大小派生：F1 高密度 2 KB、中密度 1 KB、非 F1 与未知 = 0（不强制）
    QCOMPARE(d.flashPageSize(), 2048u);
    DeviceDescriptor md = d;
    md.name = QStringLiteral("STM32F103C8T6");
    md.compileDefines = {QStringLiteral("STM32F10X_MD")};
    QCOMPARE(md.flashPageSize(), 1024u);
    DeviceDescriptor f4 = d;
    f4.name = QStringLiteral("STM32F407ZGT6");
    f4.compileDefines = {QStringLiteral("STM32F407xx")};
    QCOMPARE(f4.flashPageSize(), 0u);
    DeviceDescriptor unknown;
    unknown.name = QStringLiteral("STM32F103ZE");   // 有 F1 名但无 compileDefines
    unknown.memories = {{QStringLiteral("IROM1"), 0x08000000, 0x80000, true, true},
                        {QStringLiteral("IRAM1"), 0x20000000, 0x10000, false, false}};
    QCOMPARE(unknown.flashPageSize(), 0u);

    // A12 核心：高密度 F1 上 1 KB 参数区未按 2 KB 页对齐 → 必须被拒
    // （否则运行期擦除向下取整，会擦掉紧邻 App 的首页）
    PartitionLayout bad;
    bad.partitions = {{QStringLiteral("APP"), PartitionKind::App, 0x08000000, 0x7F000},
                      {QStringLiteral("PARAM"), PartitionKind::Param, 0x0807F000, 0x400}};
    bad.activeImage = QStringLiteral("APP");
    QString err;
    QVERIFY(!PartitionLayoutValidator::validate(bad, d, &err));
    QVERIFY2(err.contains(QStringLiteral("2048")), qPrintable(err));

    // 改成 2 KB 倍数后通过
    PartitionLayout good;
    good.partitions = {{QStringLiteral("APP"), PartitionKind::App, 0x08000000, 0x7E000},
                       {QStringLiteral("PARAM"), PartitionKind::Param, 0x0807E000, 0x2000}};
    good.activeImage = QStringLiteral("APP");
    QVERIFY2(PartitionLayoutValidator::validate(good, d, &err), qPrintable(err));

    // 无 compileDefines 的器件仍按 512：0x100 起点对齐但长度 0x300 非 512 倍数 → 拒
    PartitionLayout legacy;
    legacy.partitions = {{QStringLiteral("APP"), PartitionKind::App, 0x08000000, 0x300}};
    legacy.activeImage = QStringLiteral("APP");
    QVERIFY(!PartitionLayoutValidator::validate(legacy, unknown, &err));
    QVERIFY2(err.contains(QStringLiteral("512")), qPrintable(err));

    // 非 F1（无按页擦驱动）不被强加 2 KB：1 KB 参数区合法，仍只查 512
    PartitionLayout f4Layout;
    f4Layout.partitions = {{QStringLiteral("APP"), PartitionKind::App, 0x08000000, 0x7F000},
                           {QStringLiteral("PARAM"), PartitionKind::Param, 0x0807F000, 0x400}};
    f4Layout.activeImage = QStringLiteral("APP");
    QVERIFY2(PartitionLayoutValidator::validate(f4Layout, f4, &err), qPrintable(err));
}

void DomainTests::breakpointArmOnlyInterruptsOnAddWhileRunning()
{
    // 完整的触发四元组才主动停；缺任一条件都不碰运行中的目标
    const ArmInput full{true, true, true, true, false};
    const ArmDecision yes = decideArm(full);
    QVERIFY(yes.interruptTarget);
    QVERIFY(!yes.resumeAfterArm);   // 默认关：不自动续跑

    // 目标没在跑（本来停着）→ 不动
    QVERIFY(!decideArm(ArmInput{true, false, true, true, false}).interruptTarget);
    // 会话未起 → 不动
    QVERIFY(!decideArm(ArmInput{false, true, true, true, false}).interruptTarget);
    // 删除/禁用/更新（非新增）→ 不动
    QVERIFY(!decideArm(ArmInput{true, true, false, true, false}).interruptTarget);
    // 非 C++ 断点（watchpoint/汇编地址断点等）→ 不动
    QVERIFY(!decideArm(ArmInput{true, true, true, false, false}).interruptTarget);
}

void DomainTests::breakpointArmAutoResumeIsExplicitDefaultOff()
{
    // 即使触发了 interrupt，autoResume 关 → 永不自动续跑（用户手动暂停不被顶掉）
    const ArmDecision off = decideArm(ArmInput{true, true, true, true, false});
    QVERIFY(off.interruptTarget);
    QVERIFY(!off.resumeAfterArm);

    // 显式开 → 只在确实 interrupt 的前提下才续跑
    const ArmDecision on = decideArm(ArmInput{true, true, true, true, true});
    QVERIFY(on.interruptTarget);
    QVERIFY(on.resumeAfterArm);

    // 没触发 interrupt 时，即便 autoResume 开也不续跑（不能凭空把停着的目标跑起来）
    const ArmDecision noStop = decideArm(ArmInput{true, false, true, true, true});
    QVERIFY(!noStop.interruptTarget);
    QVERIFY(!noStop.resumeAfterArm);
}

void DomainTests::i18nResolveUiLanguage()
{
    // 显式设置优先；system 按系统 locale 分流（zh 免翻译，其余给英文）
    QCOMPARE(resolveUiLanguage(QStringLiteral("en"), QStringLiteral("zh_CN")),
             QStringLiteral("en"));
    QCOMPARE(resolveUiLanguage(QStringLiteral("zh_CN"), QStringLiteral("en_US")),
             QStringLiteral("zh_CN"));
    QCOMPARE(resolveUiLanguage(QStringLiteral("system"), QStringLiteral("zh_CN")),
             QStringLiteral("zh_CN"));
    QCOMPARE(resolveUiLanguage(QStringLiteral("system"), QStringLiteral("en_US")),
             QStringLiteral("en"));
    QCOMPARE(resolveUiLanguage(QStringLiteral("system"), QStringLiteral("ja_JP")),
             QStringLiteral("en"));
    // 未知设置值按 system 处理（settings_groups.cpp 读取侧也已归一到 system）
    QCOMPARE(resolveUiLanguage(QStringLiteral("fr"), QStringLiteral("zh_CN")),
             QStringLiteral("zh_CN"));
}

void DomainTests::i18nTranslationTsFullyFinished()
{
    // i18n 门禁：.ts 里不允许残留 unfinished —— lupdate 新增源串后必须补译才能过。
    // 防止"翻译悄悄掉了"：占位符（%1..%9）一致性在此由 tools/i18n_apply.py 把关，
    // 这里把"完备性"钉进常规 ctest。
    // C4（2026-11-20）：MCUPACK_REPO 未设（裸跑 ctest，绕过 build.ps1）时改
    // QSKIP 而非 FAIL——门禁本体依赖仓库源文件，没有仓库根就没法查；消息里
    // 保留指引，CI 由 build.ps1 兜底必设。
    const QString repo = qEnvironmentVariable("MCUPACK_REPO");
    if (repo.isEmpty())
        QSKIP("MCUPACK_REPO 没设（裸跑 ctest）；i18n 门禁需要仓库根，"
              "build.ps1 会设置它。");
    const QString tsPath = repo + QStringLiteral("/src/i18n/mcupack_en.ts");
    QFile ts(tsPath);
    QVERIFY2(ts.open(QIODevice::ReadOnly | QIODevice::Text),
             qPrintable(QStringLiteral("打不开 %1").arg(tsPath)));
    QXmlStreamReader xml(&ts);    int total = 0;
    while (!xml.atEnd()) {
        if (xml.readNext() != QXmlStreamReader::StartElement
            || xml.name() != QLatin1String("translation"))
            continue;
        ++total;
        const bool unfinished =
            xml.attributes().hasAttribute("type")
            && xml.attributes().value("type") == QLatin1String("unfinished");
        const QString text = xml.readElementText();
        QVERIFY2(!unfinished && !text.trimmed().isEmpty(),
                 qPrintable(QStringLiteral("第 %1 条翻译缺失（%2）")
                                .arg(total).arg(tsPath)));
    }
    QVERIFY2(!xml.hasError(), qPrintable(xml.errorString()));
    QVERIFY2(total >= 600, qPrintable(QStringLiteral("翻译条数异常少: %1").arg(total)));
}

void DomainTests::i18nQmLoadsAndTranslates()
{
    // 端到端：构建产出的 .qm 能被 QTranslator 加载，且 QtC::McuPack context 下的
    // 串能取到英文——这正是 mcupackplugin.cpp 运行时的加载路径（资源里同一份 .qm）。
    // C3（2026-11-20）：不再死绑 build/tests/../src/i18n 布局——候选顺序
    //   1) MCUPACK_QM 环境变量（异地/打包跑测试的显式出口）
    //   2) build/tests/../src/i18n（标准构建树，CMake CURRENT_BINARY_DIR/src）
    //   3) exe 同级 i18n/（部署布局）
    // 都找不到才 FAIL，并把试过的路径全部列出来。
    QStringList candidates;
    const QString envQm = qEnvironmentVariable("MCUPACK_QM");
    if (!envQm.isEmpty())
        candidates << envQm;
    candidates << QCoreApplication::applicationDirPath()
                        + QStringLiteral("/../src/i18n/mcupack_en.qm")
               << QCoreApplication::applicationDirPath()
                        + QStringLiteral("/i18n/mcupack_en.qm");
    QString qm;
    for (const QString &c : candidates) {
        if (QFileInfo::exists(c)) {
            qm = c;
            break;
        }
    }
    QVERIFY2(!qm.isEmpty(),
             qPrintable(QStringLiteral("找不到 mcupack_en.qm（试过：%1）——"
                                      "可用 MCUPACK_QM 显式指定")
                            .arg(candidates.join(QLatin1String("; ")))));
    QTranslator tr;
    QVERIFY2(tr.load(qm), qPrintable(QStringLiteral("加载失败: %1").arg(qm)));
    // 菜单入口（Tr::tr，context=QtC::McuPack）
    QCOMPARE(tr.translate("QtC::McuPack", "\xe6\x96\xb0\xe5\xbb\xba MCU Pack \xe5\xb7\xa5\xe7\xa8\x8b\xe2\x80\xa6"),
             QStringLiteral("New MCU Pack Project…"));
    // 设置页 tab（Tr::tr）
    QCOMPARE(tr.translate("QtC::McuPack", "\xe7\x8e\xaf\xe5\xa2\x83\xe4\xb8\x8e\xe8\xb7\xaf\xe5\xbe\x84"),
             QStringLiteral("Environment and Paths"));
    // C9（2026-11-20）：Q_OBJECT 类 context 的端到端锚——这些对话框用自带 tr()，
    // context 是类名而非 QtC::McuPack；lrelease 对 finished 条目全 context 输出，
    // 但历史上曾因 context 错位整批失效，钉一条防回归。
    // '上移' 来自 PartitionPage 的 Q_OBJECT tr()，英文译文已入库（非 unfinished）。
    QCOMPARE(tr.translate("McuPack::Ui::PartitionPage", "\xe4\xb8\x8a\xe7\xa7\xbb"),
             QStringLiteral("Move Up"));
}

// D18（2026-11-18）：vendor 拷贝的编码解析——UTF-8 字节级保真、GBK 中文正确
// 解出、0x92 式撇号不再落 U+FFFD。
void DomainTests::vendorTextDecodeHandlesUtf8GbkAndPassthrough()
{
    // ① UTF-8 往返保真：含中文的 UTF-8 字节解出原文本
    const QByteArray utf8 = QString::fromUtf8("// \xe4\xb8\xad\xe6\x96\x87 comment\nint x;\n").toUtf8();
    QCOMPARE(McuPack::Domain::decodeVendorText(utf8),
             QString::fromUtf8("// \xe4\xb8\xad\xe6\x96\x87 comment\nint x;\n"));

    // ② GBK 中文注释（国内 pack 常见）："/* \xd6\xd0\xce\xc4\xd7\xa2\xca\xcd */"
    //    = "/* 中文注释 */" 的 GBK 编码
    const QByteArray gbk("// \xd6\xd0\xce\xc4\xd7\xa2\xca\xcd\r\n");
    const QString gbkDecoded = McuPack::Domain::decodeVendorText(gbk);
    QVERIFY2(!gbkDecoded.contains(QChar(QChar::ReplacementCharacter)),
             "D18：GBK 中文不得落 U+FFFD");
    QCOMPARE(gbkDecoded.contains(QString::fromUtf8("\xe4\xb8\xad\xe6\x96\x87")), true);

    // ③ ST 源里的 CP1252 撇号字节（0x92）：旧实现落 U+FFFD，新实现至少不再
    //    产生替换符（GB18030 解出「抯」，与 GBK 编辑器所见一致）
    const QByteArray st("Bank\x92s pending flags");
    QVERIFY2(!McuPack::Domain::decodeVendorText(st).contains(QChar(QChar::ReplacementCharacter)),
             "D18：0x92 字节不得落 U+FFFD");

    // ④ 纯 ASCII：最常见路径，逐字节保真
    const QByteArray ascii("static void foo(void) { }\r\n");
    QCOMPARE(McuPack::Domain::decodeVendorText(ascii), QString::fromUtf8(ascii));
}

// M28（2026-11-20）：统一错误码表真值表。钉三件事：①表内 22 条码字段
// 全非空且 ID 段合法（v2.88 二期 E010/E011/E030-E033/E040-E042；v2.90 三期
// E050-E053；v2.91 四期 E060-E063 烧写与 Flash）；②formatError 对登记 ID
// 出「[ID] 原因 → 修复」拼装、对码表外 ID 出空串（不编造）；③
// errorCodesDocument 与表同源逐条对得上。
void DomainTests::errorCodesTableFormatAndDocument()
{
    using McuPack::Domain::allErrorEntries;
    using McuPack::Domain::errorById;
    using McuPack::Domain::formatError;
    using McuPack::Domain::errorCodesDocument;

    // ① 码表字段完备性：5 条核心码（v2.86/87）+ 二期 9（v2.88）+ 三期 4
    //    （v2.90）+ 四期 4（v2.91），ID 唯一且字段全非空
    const QVector<McuPack::Domain::ErrorEntry> table = allErrorEntries();
    QCOMPARE(table.size(), 22);
    QSet<QString> seen;
    for (const McuPack::Domain::ErrorEntry &e : table) {
        QVERIFY2(e.id.startsWith(QStringLiteral("MCU-E")),
                 qPrintable(QStringLiteral("ID 口径: %1").arg(e.id)));
        QVERIFY(!e.cause.trimmed().isEmpty());
        QVERIFY(!e.fix.trimmed().isEmpty());
        QVERIFY(!e.scene.trimmed().isEmpty());
        QVERIFY2(!seen.contains(e.id), qPrintable(QStringLiteral("ID 重复: %1").arg(e.id)));
        seen.insert(e.id);
    }
    // 五条核心码钉住（后续扩表只能追加，不能改已有 ID——报障引用要稳定）
    QVERIFY(seen.contains(QStringLiteral("MCU-E001")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E002")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E003")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E004")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E005")));
    // v2.88 二期扩段 9 条钉住：E010-E019 环境自检细节 / E030-E039 调试服务器 /
    // E040-E049 串口
    QVERIFY(seen.contains(QStringLiteral("MCU-E010")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E011")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E030")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E031")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E032")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E033")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E040")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E041")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E042")));
    // v2.90 三期扩段 4 条钉住：E050-E059 下载与资产获取
    QVERIFY(seen.contains(QStringLiteral("MCU-E050")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E051")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E052")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E053")));
    // v2.91 四期扩段 4 条钉住：E060-E069 烧写与 Flash
    QVERIFY(seen.contains(QStringLiteral("MCU-E060")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E061")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E062")));
    QVERIFY(seen.contains(QStringLiteral("MCU-E063")));

    // ② 查表与拼装：命中出完整口径；带 detail 追加在原因后；未登记 ID 出空
    const McuPack::Domain::ErrorEntry *e1 = errorById(QStringLiteral("MCU-E001"));
    QVERIFY(e1 != nullptr);
    const QString plain = formatError(QStringLiteral("MCU-E001"));
    QVERIFY(plain.startsWith(QStringLiteral("[MCU-E001] ")));
    QVERIFY(plain.contains(e1->cause));
    QVERIFY(plain.contains(QStringLiteral(" → ") + e1->fix));
    const QString detailed = formatError(QStringLiteral("MCU-E001"), QStringLiteral(" SN 0668FF"));
    QVERIFY(detailed.contains(QStringLiteral("（SN 0668FF）")));
    QVERIFY(!errorById(QStringLiteral("MCU-E999")));
    QVERIFY(formatError(QStringLiteral("MCU-E999")).isEmpty());
    QVERIFY(formatError(QString()).isEmpty());

    // ②b errorTag（v2.87 报错现场前缀化用）：登记 ID 出「[ID] 」前缀，
    //    未登记 ID 返空串——现场挂码绝不编造码表外的 ID
    QCOMPARE(McuPack::Domain::errorTag(QStringLiteral("MCU-E005")),
             QStringLiteral("[MCU-E005] "));
    QVERIFY(McuPack::Domain::errorTag(QStringLiteral("MCU-E001")).startsWith(QStringLiteral("[MCU-E001]")));
    QVERIFY(McuPack::Domain::errorTag(QStringLiteral("MCU-E999")).isEmpty());
    QVERIFY(McuPack::Domain::errorTag(QString()).isEmpty());

    // ③ 文档导出同源：表头 + 每条一行，行内含 ID/场景/原因/修复四段
    const QString doc = errorCodesDocument();
    QVERIFY(doc.startsWith(QStringLiteral("mcuPlugin 统一错误码表")));
    const QStringList lines = doc.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    QCOMPARE(lines.size(), 2 + table.size());   // 两行表头（标题 + 列头）+ 每码一行
    for (const McuPack::Domain::ErrorEntry &e : table) {
        const QString row = QStringLiteral("%1 | %2 | %3 | %4")
                                .arg(e.id, e.scene, e.cause, e.fix);
        QVERIFY2(doc.contains(row), qPrintable(QStringLiteral("文档缺行: %1").arg(e.id)));
    }
}

// v2.116（M3 Fault 解码）：MFSR/BFSR/UFSR 各位置位 → 对应 finding，
// 地址有效位控制 hasAddress；不置位的字段不得误报。
void DomainTests::faultDecoderDecodesMfsrBfsrUfsr()
{
    using namespace McuPack::Domain;
    using namespace McuPack::Domain::FaultDetail;

    FaultRegisters r;
    r.cfsr = kMfsrDaccViol | kMfsrMmarValid | kBfsrPrecisErr | kBfsrBfarValid
           | kUfsrUndefInstr;
    r.mmfar = 0x20005000u;
    r.bfar = 0x4001080Cu;
    const FaultReport rep = decodeFaultRegisters(r);
    const auto codeOf = [&rep](const QString &code) -> const FaultFinding * {
        for (const FaultFinding &x : rep.findings)
            if (x.code == code)
                return &x;
        return nullptr;
    };
    const FaultFinding *dacc = codeOf(QStringLiteral("MFSR.DACCVIOL"));
    QVERIFY2(dacc && dacc->title == QStringLiteral("数据访问违规"), "MFSR.DACCVIOL 未解出");
    const FaultFinding *mmar = codeOf(QStringLiteral("MFSR.MMARINFO"));
    QVERIFY2(mmar && mmar->hasAddress && mmar->address == 0x20005000u, "MMFAR 地址未带出");
    QVERIFY(mmar->detail.contains(QStringLiteral("有效")));
    const FaultFinding *prec = codeOf(QStringLiteral("BFSR.PRECISERR"));
    QVERIFY(prec && prec->title == QStringLiteral("精确总线错误"));
    const FaultFinding *bfar = codeOf(QStringLiteral("BFSR.BFARINFO"));
    QVERIFY2(bfar && bfar->hasAddress && bfar->address == 0x4001080Cu, "BFAR 地址未带出");
    const FaultFinding *undef = codeOf(QStringLiteral("UFSR.UNDEFINSTR"));
    QVERIFY(undef && undef->title == QStringLiteral("未定义指令"));
    // 未置位的字段不得出现
    QVERIFY(!codeOf(QStringLiteral("MFSR.IACCVIOL")));
    QVERIFY(!codeOf(QStringLiteral("UFSR.DIVBYZERO")));
    QVERIFY(rep.summary.contains(QStringLiteral("检出")));
    QVERIFY(rep.summary.contains(QStringLiteral("数据访问违规")));

    // 地址有效位清零：finding 仍在但明确标"无效"，不能让用户误当真地址
    r.cfsr = kMfsrDaccViol | kBfsrPrecisErr;   // 去掉 MMARVALID/BFARVALID
    const FaultReport noAddr = decodeFaultRegisters(r);
    // address finding 依赖违规位（DACCVIOL 仍在），VALID 清零只改提示文案
    bool foundInvalidHint = false;
    for (const FaultFinding &x : noAddr.findings)
        if (x.code == QStringLiteral("MFSR.MMARINFO") && x.detail.contains(QStringLiteral("无效")))
            foundInvalidHint = true;
    QVERIFY2(foundInvalidHint, "MMARVALID=0 时应提示地址无效");
}

// HardFault 强制升级 + 向量表故障 + 全零空报告 + PC/LR/xPSR 汇总
void DomainTests::faultDecoderHandlesHardFaultAndEmpty()
{
    using namespace McuPack::Domain;
    using namespace McuPack::Domain::FaultDetail;

    FaultRegisters r;
    r.hfsr = kHfsrForced | kHfsrVectTbl;
    r.pc = 0x08001234u;
    r.lr = 0x08001111u;
    r.xpsr = 0x21000000u;
    const FaultReport rep = decodeFaultRegisters(r);
    QVERIFY(rep.hardFaultForced);
    QVERIFY(rep.vectorTableFault);
    bool hasForced = false, hasVec = false;
    for (const FaultFinding &x : rep.findings) {
        hasForced |= x.code == QStringLiteral("HFSR.FORCED");
        hasVec |= x.code == QStringLiteral("HFSR.VECTTBL");
    }
    QVERIFY(hasForced && hasVec);
    QVERIFY(rep.summary.contains(QStringLiteral("08001234")));   // PC 进汇总
    QVERIFY(rep.summary.contains(QStringLiteral("LR=0x08001111")));

    // 全零：明确说"未检出"，不能假装没问题
    const FaultReport empty = decodeFaultRegisters(FaultRegisters{});
    QVERIFY(empty.isEmpty());
    QVERIFY(empty.summary.contains(QStringLiteral("未检出")));
}

// SCB 20 字节块小端切片：长度不足/空指针拒绝；字节序逐字段核对
void DomainTests::faultDecoderScbBlockLittleEndianAndShort()
{
    using namespace McuPack::Domain;

    QByteArray block(kScbFaultBlockBytes, '\0');
    const auto put32 = [&block](int off, quint32 v) {
        for (int i = 0; i < 4; ++i)
            block[off + i] = char((v >> (8 * i)) & 0xFFu);
    };
    // BFSR 占 CFSR[15:8]，PRECISERR 是 BFSR.bit1 → CFSR.bit9 = 0x200
    put32(0, 0x00000200u);
    put32(4, 0x40000000u);   // HFSR: FORCED
    put32(8, 0x00000000u);   // DFSR
    put32(12, 0x00000000u);  // MMFAR
    put32(16, 0x20001000u);  // BFAR

    FaultRegisters r;
    QVERIFY(decodeScbFaultBlock(block, &r));
    QCOMPARE(r.cfsr, 0x00000200u);
    QCOMPARE(r.hfsr, 0x40000000u);
    QCOMPARE(r.bfar, 0x20001000u);
    QVERIFY(r.cfsr & FaultDetail::kBfsrPrecisErr);

    const FaultReport rep = decodeFaultRegisters(r);
    QVERIFY(rep.hardFaultForced);
    bool hasBfar = false;
    for (const FaultFinding &x : rep.findings)
        hasBfar |= x.code == QStringLiteral("BFSR.BFARINFO") && x.address == 0x20001000u;
    QVERIFY2(hasBfar, "BFAR 地址未随块解码带出");

    // 长度不足 / 空输出：少于 12 字节拒绝；12 字节（M0/M0+ 无 MMFAR/BFAR）
    // 按部分解码，后两寄存器留 0；空指针拒绝。
    FaultRegisters shortOut;
    QVERIFY(!decodeScbFaultBlock(QByteArray(11, '\0'), &shortOut));
    QVERIFY(!decodeScbFaultBlock(block, nullptr));
    QVERIFY(decodeScbFaultBlock(QByteArray(kScbFaultBlockBytes + 4, '\0'), &shortOut));
    QByteArray m0Block = block.left(12);
    FaultRegisters m0;
    QVERIFY(decodeScbFaultBlock(m0Block, &m0));
    QCOMPARE(m0.cfsr, 0x00000200u);
    QCOMPARE(m0.mmfar, 0u);
    QCOMPARE(m0.bfar, 0u);
}

QTEST_MAIN(DomainTests)
