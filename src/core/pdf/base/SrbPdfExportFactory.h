/*
 * Sersif Board
 *
 * PDF Document Export Abstraction Interface
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <memory>  // for unique_ptr

#include "PdfExportBackend.h"

class Document;
class ProgressListener;
class SrbPdfExport;

class SrbPdfExportFactory {
private:
    SrbPdfExportFactory();
    ~SrbPdfExportFactory();

public:
    static std::unique_ptr<SrbPdfExport> createExport(const Document* doc, ProgressListener* listener,
                                                      PdfExportBackend backend = PdfExportBackend::DEFAULT);
};
