/*
 * Sersif Board
 *
 * A job to export PDF
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include "BaseExportJob.h"  // for BaseExportJob
#include "filesystem.h"     // for path

class Control;

class PdfExportJob: public BaseExportJob {
public:
    PdfExportJob(Control* control, fs::path filepath);

protected:
    ~PdfExportJob() override;

public:
    void run() override;
};
