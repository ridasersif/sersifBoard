/*
 * Sersif Board
 *
 * PDF view
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cairo.h>  // for cairo_t

#include "pdf/base/SrbPdfPage.h"  // for SrbPdfPageSPtr

#include "BaseElementView.h"  // for BaseElementView

class PdfPagesDialog;

class PdfElementView: public BaseElementView {
public:
    PdfElementView(size_t id, SrbPdfPageSPtr page, PdfPagesDialog* dlg);
    ~PdfElementView() override;

protected:
    /**
     * Paint the contents (without border / selection)
     */
    void paintContents(cairo_t* cr) override;

    /**
     * Get the width in pixel, without shadow / border
     */
    int getContentWidth() override;

    /**
     * Get the height in pixel, without shadow / border
     */
    int getContentHeight() override;

public:
    bool isUsed() const;
    void setUsed(bool used);
    void setHideIfUsed(bool hideIfUsed);

private:
    SrbPdfPageSPtr page;

    /**
     * This page is already used as background
     */
    bool used = false;
};
