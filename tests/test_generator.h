// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// 生成器端到端用例（类声明放头文件，原因见 test_domain.h 的说明）。

#pragma once

#include <QObject>

class GeneratorTests : public QObject
{
    Q_OBJECT

private slots:
    void templateCatalogIsConsistent();
    void deviceResolverPrefersLongestPrefix();
    void generateF103Ze();
    void generateF103ZeCpp();   // M49：C++ 工程变体端到端
    void m64TargetOptions();
    void generateVct6UsesSmallerMemory();
    void generateWithPartitionsEmitsHeaderAndLayoutLd();
    void bootActiveProjectReplacesMainWithJump();
    void runtimePartitionTableStoreF1Flash();   // M68-③：运行期表 + 双槽 + F1 驱动
    void generateRejectsInvalidPartitions();
    void unimplementedTemplateRejected();
    void generateSplLlHalProjects();
    void generateLlHalPartitionUsesCubeHeader();   // D1：LL/HAL+分区不引 pack 设备头
    void generateF407Ve();          // v2.47：F4 家族（M67）——LL/HAL/家族化路径端到端
    void splRejectedOnF4();         // v2.47：SPL 对 F4 拒绝并报人话
    void generateSelectedPeripherals();
    void deviceSupportGateRejectsNonF1();
    void rejectsInvalidLedPortAndPin();
    void missingCmsisRequiredHeaderFails();
    void missingDeviceHeaderFails();
    void generationDefaultsFindToolchain();
    void toolchainReportIsConsumedFromRequest();   // A9
    void generationDefaultsResolveNinja();
    void generatedProjectJsonReadsBack();
    void v2124BackfillRoundTrip();  // v2.124：M4-1 生成→解析→回填→再生成逐字节等价
    void freertosConfigRoundTrips();  // FreeRTOS 集成：freertos 段落档/读回/回填
    void freertosIarPortAndHooks();   // IAR 方言：官方 IAR port + portasm.s + #pragma weak 钩子
    void halFreeRtosTickBridge();     // HAL+FreeRTOS：SysTick 让位 port，HAL_IncTick 走弱 tick hook
    void freertosStartSchedulerTemplate(); // 可选调度器启动：动态/静态任务 + JSON 往返 + 默认零回归
    void bootAppParamMultiTargetAcrossDialects(); // 2026-12-24：Boot+App+Param 跨方言 boot/app_a 双目标
    void lvglConfigRoundTrips();      // LVGL 集成：lvgl 段落档/读回/回填 + 资产收集
    void lvglV95RoundTrips();         // LVGL 9.5.0：V9 资产/配置/桩驱动 + 数据层闭环
    void lvglV840RoundTrips();        // LVGL 8.4.0：V8 档新增版本只加表项 + 数据层闭环
    void lvglWithRtCoexist();         // 组合：LVGL+FreeRTOS 双组件资产/JSON/main 共存
    void v2125RegeneratePreservesUserCodeAndProtectedRegion();
    void v2134RegenerateSkipsUpToDateWrites();   // v2.134：内容一致不进 writes（不 touch mtime）
    void v2127BoardPresets();       // v2.127：M4-3 板级预设数据表（key/家族过滤/取值口径） // v2.125：再生成三段式——保护区/用户代码保留
    void updateDebugRewritesOnlyDebugSection();
    void rejectsUnsafeProjectNames_data();
    void rejectsUnsafeProjectNames();
    void acceptsPortableProjectName();
    void failedAssetReadPreservesExistingProject();
    void outputConflictPreservesExistingProject();
    void rejectsUnsafeOutputPaths_data();
    void rejectsUnsafeOutputPaths();
    void rejectsDuplicateOutputPaths();
    void rejectsLinkedOutputPaths_data();
    void rejectsLinkedOutputPaths();
    void rollsBackCommittedFiles();
    void rollsBackCreatedDirectories();
    void preservesUnrelatedFilesOnSuccess();
    void hiddenFilesRequireOverwrite();
#ifdef Q_OS_WIN
    void rollsBackWhenExistingFileIsLocked();
    void rejectsUnavailableOutputRoot();
    void rollbackReportsLockedCreatedDirectory();
#else
    void stagesInsideOutputWhenParentReadOnly();
#endif
    void resolvesVariantFacts();
    // P1 外设寄存器视图：SVD 缓存路径约定 + 从 mini pack 真解压
    void svdCachePathMirrorsPackEntry();
    void extractsSvdFromPackIntoCache();
    void svdCacheFallsBackToStaleCopyWhenPackUnavailable();
    // 浮动外设面板的原料：SVD 只读解析（derivedFrom 整表继承 + 换基址）
    void svdParserResolvesPeripheralsAndDerivedGroups();
    void svdParserRejectsMissingFile();
    // v2.70（评审 A19 / P2）：工程 JSON 非法数值不再静默变 0
    void mcuProjectRejectsInvalidNumericFields();
    void v2135PeripheralForConcurrentValueSemantics();   // v2.135 / F5-1：worker 与主线程并发查目录
    void v2135RegenerateKeepsNinjaPath();   // v2.135 / F5-2：再生成保真 CMAKE_MAKE_PROGRAM
    void v2136RegenerateKeepsNewlibSwitches();  // v2.136 / F6-1：再生成保持 useNano=OFF、保真 version/capabilities
    void v2137RegenerateBacksUpDroppedRegions();  // v2.137 / F6-2：丢弃区用户代码抢救备份 + 幂等
};
