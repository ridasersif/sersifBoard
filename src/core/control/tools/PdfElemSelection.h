/*
 * Sersif Board
 *
 * Tool for selecting PDF content
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */
#pragma once

#include <cstddef>  // for size_t
#include <string>   // for string
#include <vector>   // for vector

#include <cairo.h>  // for cairo_region_t, cairo_t

#include "control/ToolEnums.h"  // for ToolType
#include "model/OverlayBase.h"
#include "pdf/base/SrbPdfPage.h"  // for SrbPdfPageSelectionStyle, SrbPdfRec...
#include "util/DispatchPool.h"
#include "util/Util.h"                // for npos
#include "util/raii/CairoWrappers.h"  // for CairoRegionSPtr

class Range;
class Control;

namespace srb::view {
class PdfElementSelectionView;
};

/// Represents elements selected from a PDF page, such as text.
class PdfElemSelection: public OverlayBase {
public:
    PdfElemSelection(double x, double y, Control* control);
    PdfElemSelection& operator=(const PdfElemSelection&) = delete;
    PdfElemSelection(const PdfElemSelection&) = delete;
    PdfElemSelection& operator=(PdfElemSelection&&) = default;
    PdfElemSelection(PdfElemSelection&&) = default;
    virtual ~PdfElemSelection();

public:
    /// Calls finalizeSelection() and then repaints the page.
    bool finalizeSelectionAndRepaint(SrbPdfPageSelectionStyle style);

    /// Sets the final selection bounds using the provided selection style.
    /// Returns true iff there is text contained within the selection bounds.
    bool finalizeSelection(SrbPdfPageSelectionStyle style);

    /// Update the (unfinalized) selection bounds with the given
    /// style.
    void currentPos(double x, double y, SrbPdfPageSelectionStyle style);

    /// If the selection is a rectangle, returns true iff the given point is
    /// contained in the selection. Returns false on text selection.
    bool contains(double x, double y);

    const std::vector<SrbPdfRectangle>& getSelectedTextRects() const;

    /// Returns the text contained in the selection region.
    const std::string& getSelectedText() const;

    /// Returns true iff the final selections bounds are known.
    bool isFinalized() const;

    size_t getSelectionPageNr() const;
    void setToolType(ToolType toolType);

    const cairo_region_t* getSelectedRegion() const { return selectedTextRegion.get(); }

    /// Returns the selection style corresponding to the given tool type.
    static SrbPdfPageSelectionStyle selectionStyleForToolType(ToolType type);

    inline const std::shared_ptr<srb::util::DispatchPool<srb::view::PdfElementSelectionView>>& getViewPool() const {
        return viewPool;
    }

private:
    /// Assigns the selected text region to the current selection bounds.
    void selectTextRegion(SrbPdfPageSelectionStyle style);

    Range getRegionBbox() const;

    SrbPdfPageSPtr pdf;

    /// The rectangles corresponding to the lines of selected text.
    std::vector<SrbPdfRectangle> selectedTextRects;

    /// The text content of the selection.
    std::string selectedText;

    /// The area containing the selected text. Used for rendering.
    srb::util::CairoRegionSPtr selectedTextRegion;

    /// The PDF selection tool used for the selection.
    ToolType toolType;

    size_t selectionPageNr = npos;

    /// The selection bounds. Note that this does not necessarily correspond to
    /// a rectangle--it may also indicate start and end positions of a linear
    /// text selection.
    SrbPdfRectangle bounds;

    bool finalized;

    std::shared_ptr<srb::util::DispatchPool<srb::view::PdfElementSelectionView>> viewPool;
};
