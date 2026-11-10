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
    void unimplementedTemplateRejected();
    void generationDefaultsFindToolchain();
    void generatedProjectJsonReadsBack();
};
