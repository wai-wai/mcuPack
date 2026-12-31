// Copyright (C) 2026 mcuPlugin project
// SPDX-License-Identifier: GPL-3.0-or-later
//
// v2.112：render 分相的跨 TU 共享声明。RenderCtx 从 project_generator.cpp 的
// 匿名 namespace 提升到这里，供主文件 + assets/plan 两个新 TU 共用；21 个
// 分相函数从 static 去化后在此声明。函数体逐字，行为零改动。

#pragma once

// "把字节写到磁盘"在 `infra/fs/file_writer`。
//
// 拆分前这个文件 1001 行、生成与渲染混在一起；现在编排 ~280 行。

#include "project_generator.h"

#include "device_resolver.h"
#include "core_profile.h"
#include "error_codes.h"
#include "header_irqs.h"
#include "ld_script_builder.h"
#include "mcu_project_file.h"
#include "mcupacktr.h"
#include "partitions.h"
#include "pdsc_reader.h"
#include "project_renderer.h"
#include "svd_interrupts.h"
#include "vendor_text_codec.h"   // D18：vendor 拷贝编码解析

#include "fs/file_writer.h"
#include "pack/pack_archive.h"
#include "toolchain_probe.h"
#include "toolchain_profile.h"
#include "compiler_dialect.h"   // 阶段五 T5.1：dialect 字段
#include "scatter_script_builder.h"  // 阶段五 T5.1：AC6 scatter + armasm 符号
#include "icf_script_builder.h"      // 阶段五 T5.2：IAR ILINK icf 链接配置
#include "arm_toolchain_file.h"      // 阶段五 T5.1/T5.2：AC6/IAR 工具链文件渲染

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>
#include <memory>


namespace McuPack::App {

// 跨相共享状态走 RenderCtx；render() 只剩编排。约定：返回 bool 的分相 false =
// 已写 res.message，编排立即返回；void 分相只产出不失败。分相正文逐字保持原实现。

QString patchCw32VendorSource(const QString &fileName, QString src);   // v2.196：CW32 生成副本补丁
QString patchN32VendorSource(const QString &fileName, QString src);    // v2.196：N32 SPL 厂商源码告警清理

struct RenderCtx
{
    explicit RenderCtx(const GenerationRequest &r, ProjectGenerator::RenderedProject &rr)
        : req(r), res(rr) {}

    const GenerationRequest &req;
    ProjectGenerator::RenderedProject &res;
    std::unique_ptr<Infra::PackArchive> pack;
    Domain::DeviceIndex deviceIndex;
    QString packPath;
    TemplateSpec spec;
    const Domain::DeviceDescriptor *dev = nullptr;
    FamilyTraits family;
    QString headerName;
    QString regDeviceHeader;
    const Domain::ICoreProfile *coreProfile = nullptr;
    QString coreCpu;
    QString projectName;
    QVector<QString> vectors;
    int peripheralCount = 0;
    bool vectorsFromHeader = false;
    quint32 ramSizeOverride = 0;
    bool useRam2 = false;
    QString ld;
    QString ldName;
    // 阶段五 T5.1：工具链方言（从 toolchainProfileId 推导）。Gcc 走既有 .ld 路径，
    // 非 Gcc 走 scatter/.sct + armasm 符号 + armlib retarget。
    Domain::CompilerDialect dialect = Domain::CompilerDialect::Gcc;
    QString toolchainProfileId;   // 归一化后的 profile id（空 = gcc-arm）
    Domain::ToolchainProfile tcProfile;
    const Infra::ToolchainReport *tcReport = nullptr;
    bool useNano = true;
    bool useNosys = true;
    QStringList defines;
    QStringList safeUserDefines;
    QStringList safeUserIncludeDirs;
    QString warnLevel;
    bool useCubeHeader = false;
    QString runtimeHeader;
    QStringList extraSources;
    QStringList extraIncludeDirs;
    // M51（v2.165）：第三方头目录（include/vendor）——渲染层进 SYSTEM PRIVATE 块，
    // 与用户目录（PRIVATE）分类承接，分区调整/存量升级往返按类回读。
    QStringList vendorIncludeDirs;
    QVector<Infra::TextFile> vendorFiles;
    bool bootActive = false;
    bool multiTarget = false;
    QStringList bootExtraSources;
    QVector<Infra::TextFile> files;
};

// ---------------------------------------------------------------- 分相 0/1：请求预检 + 读 pack + 器件事实（M2 render 拆分）

// ---- 分相函数声明（render 编排调用；函数体在 assets/plan 两个 TU）----
void buildVectors(RenderCtx &c);
bool buildLinkPlan(RenderCtx &c);
void probeToolchainCaps(RenderCtx &c);
void mergeDefinesAndWarnLevel(RenderCtx &c);
bool collectSplAssets(RenderCtx &c);
bool collectCubeIncludeAssets(RenderCtx &c, const CubeDirs &cube, const QString &cubeDefine);
bool copyCubeSource(RenderCtx &c, const CubeDirs &cube, const QString &dir,
                           const QString &name, const QString &relPrefix);
bool collectLlSources(RenderCtx &c, const CubeDirs &cube);
bool collectHalSources(RenderCtx &c, const CubeDirs &cube);
bool collectCubeAssets(RenderCtx &c);
bool collectVendorAssets(RenderCtx &c);
bool collectFreeRtosAssets(RenderCtx &c);   // FreeRTOS 集成阶段三：启用时拷受控资产+配置头
bool collectLvglAssets(RenderCtx &c);       // LVGL 全链路：启用时拷全量资产+精简配置+桩驱动
QJsonObject buildLvglJson(const GenerationRequest &req);  // LVGL 全链路：lvgl 段 JSON 构造
void classifyTargets(RenderCtx &c);
void planPartitionExtras(RenderCtx &c);
void appendPartitionRuntimeFiles(RenderCtx &c, QVector<Infra::TextFile> &files);
// A44：已内置分区 Flash 驱动的家族键判定（partitions_plan.cpp 定义；plan.cpp
// rtSources 与分派共用唯一集合，替代双侧手工同步）。
bool hasPartitionFlashDriverKey(const QString &key);
// A48：家族内置 Flash 驱动的最小擦除单元（页/扇区字节数；0 = f1 编译期宏或无驱动）。
quint32 partitionFlashEraseUnit(const QString &key);
// A49：参数区双槽真实扇区几何校验（扇区图模型；安全时 *slotSize = 槽所在扇区大小，
// f1/无驱动返回 true 且 *slotSize = 0）。
bool partitionParamSlotGeometry(const QString &key, quint32 paramStart,
                                quint32 paramSize, quint32 *slotSize);
bool emitProjectFiles(RenderCtx &c, const QString &mainSrc);
QStringList collectPackHeaderEntries(RenderCtx &c);
bool copyPackDeviceHeaders(RenderCtx &c);
bool copyCmsisCore(RenderCtx &c);
bool copyToolchainFile(RenderCtx &c);
McuProjectDebug metadataDebugFromRequest(const GenerationRequest &req);
void buildMetadata(RenderCtx &c);

} // namespace McuPack::App
