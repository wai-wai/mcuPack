// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 说明：测试类放在头文件里，是因为 moc 处理 .cpp 时会先做预处理，
// 而 .cpp 里嵌着 XML 原文串（R"XML(...)XML"），实测会让 moc 报
// "No relevant classes found" 并生成 0 字节 .moc（已踩过）。

#pragma once

#include <QObject>

class DomainTests : public QObject
{
    Q_OBJECT

private slots:
    void pdscReadsDeviceFacts();
    void pdscInheritsSubFamilyFacts();
    void pdscIsolatesHierarchyScopes();
    void pdscMergesInheritedMemoriesAndAlgorithms();
    void pdscMaterializesVariantFacts();
    void pdscKeepsVariantSnapshotsStable();
    void pdscIgnoresUnrelatedFacts();
    void pdscPatchesLateMetadata();
    void pdscInheritsLateParentDeclarations();
    void deviceIndexMatchesExplicitNamesOnly();
    void descriptorClassifiesGenericCore();
    void pdscRejectsMalformedXml();
    void ldScriptUsesDeviceMemory();
    void ldScriptWithoutMemoryFails();
    void partitionLayoutAcceptsValidLayouts();
    void partitionLayoutRejectsBadLayouts();
    void partitionPageAlignmentFollowsDevice();   // A12
    void ldScriptForLayoutLinksActiveRegion();
    void ldScriptRamOverrideAndRam2();
    void svdInterruptsParsedAndDeduped();
    void svdTruncatedKeepsEntries();
    void svdPeripheralsDecodeBinaryHexAndScaled();   // D22
    void headerIrqsDispatchesDensityBranches();
    void headerIrqsFillsGapsAndStopsAtFirstEnum();
    void headerIrqsEvaluatesConditions();
    void headerIrqsMissingEnumReportsError();
    void pdscRejectsTooDeepNesting();
    void pdscRejectsTooManyElements();
    void pdscRejectsOversizedInput();
    // v2.56 M70-③：运行期表记录拼装/解码与槽选择（OTA 第一期纯函数）
    void rtCrc32MatchesKnownVector();
    void rtRecordLayoutIsLittleEndian();
    void rtRecordDecodeGatesThreeChecks();
    void rtRecordRejectsNonLatin1Name();
    void rtSlotChoiceHandlesEmptyAndWrap();
    void rtSlotSizeFollowsDensityLetter();
    // A8：断点自动武装的纯决策真值表
    void breakpointArmOnlyInterruptsOnAddWhileRunning();
    void breakpointArmAutoResumeIsExplicitDefaultOff();

    // i18n：语言解析与 .ts 完备性门禁
    void i18nResolveUiLanguage();
    void i18nTranslationTsFullyFinished();
    void i18nQmLoadsAndTranslates();

    // D18：vendor 文件拷贝的编码解析
    void vendorTextDecodeHandlesUtf8GbkAndPassthrough();

    // M28：统一错误码表真值表（查表/拼装/文档导出三口径一致）
    void errorCodesTableFormatAndDocument();

    // v2.116（M3）：Fault 解码——位字段真值表 / 组合 / 边界 / SCB 块小端切片
    void faultDecoderDecodesMfsrBfsrUfsr();
    void faultDecoderHandlesHardFaultAndEmpty();
    void faultDecoderScbBlockLittleEndianAndShort();
};
