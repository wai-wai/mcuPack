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
    void generateVct6UsesSmallerMemory();
    void generateWithPartitionsEmitsHeaderAndLayoutLd();
    void generateRejectsInvalidPartitions();
    void unimplementedTemplateRejected();
    void deviceSupportGateRejectsNonF1();
    void rejectsInvalidLedPortAndPin();
    void missingCmsisRequiredHeaderFails();
    void missingDeviceHeaderFails();
    void generationDefaultsFindToolchain();
    void generationDefaultsResolveNinja();
    void generatedProjectJsonReadsBack();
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
};
