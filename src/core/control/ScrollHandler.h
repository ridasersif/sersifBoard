/*
 * Sersif Board
 *
 * Scroll handler
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstddef>  // for size_t

#include "gui/widgets/SpinPageAdapter.h"  // for SpinPageListener
#include "model/PageRef.h"                // for PageRef
#include "pdf/base/SrbPdfPage.h"          // for SrbPdfRectangle

class Control;
class LinkDestination;

class ScrollHandler: public SpinPageListener {
public:
    ScrollHandler(Control* control);
    ~ScrollHandler() override;

public:
    void goToPreviousPage();
    void goToNextPage();

    void goToLastPage();
    void goToFirstPage();

    void scrollToPage(const PageRef& page, SrbPdfRectangle rect = {0, 0, -1, -1});
    void scrollToPage(size_t page, SrbPdfRectangle rect = {0, 0, -1, -1});

    /**
     * Jump to a page, recording a navigation point first.
     * Use this for user-initiated jumps (search, goto dialog, etc.)
     */
    void jumpToPage(const PageRef& page, SrbPdfRectangle rect = {0, 0, -1, -1});
    void jumpToPage(size_t page, SrbPdfRectangle rect = {0, 0, -1, -1});

    void scrollToAnnotatedPage(bool next);

    /**
     * Scroll to a given link's destination, provided the
     * destination is a local destination and not a URI.
     *
     *  If the destination is a non-existent PDF page,
     * we ask the user whether to add the missing page or not.
     *
     * @param dest is to shown
     */
    void scrollToLinkDest(const LinkDestination& dest);

    bool isPageVisible(size_t page, int* visibleHeight = nullptr);

public:
    void pageChanged(size_t page) override;

private:
    Control* control = nullptr;
};
