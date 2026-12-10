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

#include <string>

#include "control/jobs/ExportParameters.h"
#include "util/ElementRange.h"

#include "filesystem.h"

class SrbPdfExport {
public:
    SrbPdfExport();
    virtual ~SrbPdfExport();

public:
    virtual bool createPdf(fs::path const& file, bool progressiveMode) = 0;
    virtual bool createPdf(fs::path const& file, const PageRangeVector& range, bool progressiveMode) = 0;
    virtual std::string getLastError() = 0;

    /**
     * Export without background
     */
    virtual void setExportBackground(ExportBackgroundType exportBackground);

    /**
     * @brief Select layers to export by parsing str
     * @param rangeStr A string parsed to get a list of layers
     */
    virtual void setLayerRange(const char* rangeStr) = 0;

private:
};
