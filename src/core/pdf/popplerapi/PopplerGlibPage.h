/*
 * Sersif Board
 *
 * PDF Page GLib Implementation
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <memory>
#include <mutex>
#include <string>  // for string
#include <vector>  // for vector

#include <cairo.h>    // for cairo_t, cairo_region_t
#include <poppler.h>  // for PopplerPage

#include "pdf/base/SrbPdfPage.h"  // for SrbPdfRectangle (ptr only), SrbPdfP...


class PopplerGlibPage: public SrbPdfPage {
public:
    PopplerGlibPage(PopplerPage* page, PopplerDocument* doc, std::shared_ptr<std::mutex> mutex);
    PopplerGlibPage(const PopplerGlibPage& other);
    ~PopplerGlibPage() override;
    PopplerGlibPage& operator=(const PopplerGlibPage& other);

public:
    double getWidth() const override;
    double getHeight() const override;

    void render(cairo_t* cr) const override;
    void renderForPrinting(cairo_t* cr) const override;

    std::vector<SrbPdfRectangle> findText(const std::string& text) override;

    std::string selectText(const SrbPdfRectangle& rect, SrbPdfPageSelectionStyle style) override;

    cairo_region_t* selectTextRegion(const SrbPdfRectangle& rect, SrbPdfPageSelectionStyle style) override;

    TextSelection selectTextLines(const SrbPdfRectangle& rect, SrbPdfPageSelectionStyle style) override;

    auto getLinks() -> std::vector<Link> override;

    int getPageId() const override;

    std::string getPageLabel() const override;

private:
    PopplerPage* page;
    PopplerDocument* document;
    std::shared_ptr<std::mutex> mutex;  ///< Poppler doesn't support parallel renderings. Lock this mutex when rendering
};
