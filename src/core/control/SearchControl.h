/*
 * Sersif Board
 *
 * Handles text search on a PDF page and in Sersif Board Texts
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <string>  // for string
#include <vector>  // for vector

#include "model/OverlayBase.h"
#include "model/PageRef.h"        // for PageRef
#include "model/Point.h"          // for Point
#include "pdf/base/SrbPdfPage.h"  // for SrbPdfPageSPtr, SrbPdfRectangle
#include "util/DispatchPool.h"

namespace srb::view {
class OverlayView;
class Repaintable;
class SearchResultView;
};  // namespace srb::view

class SearchControl: public OverlayBase {
public:
    SearchControl(const PageRef& page, SrbPdfPageSPtr pdf);
    virtual ~SearchControl();

    bool search(const std::string& text, size_t index, size_t* occurrences, SrbPdfRectangle* UpperMostMatch);

    const std::vector<SrbPdfRectangle>& getResults() const { return results; }

    const SrbPdfRectangle* getHighlightRect() const { return highlightRect; }

    const std::shared_ptr<srb::util::DispatchPool<srb::view::SearchResultView>>& getViewPool() const {
        return viewPool;
    }

private:
    PageRef page;
    SrbPdfPageSPtr pdf;
    std::string currentText;
    SrbPdfRectangle* highlightRect = nullptr;

    std::vector<SrbPdfRectangle> results;
    std::shared_ptr<srb::util::DispatchPool<srb::view::SearchResultView>> viewPool;
};
