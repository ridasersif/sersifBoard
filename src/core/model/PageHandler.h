/*
 * Sersif Board
 *
 * Page handler
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <list>  // for list
#include <vector>

#include "util/Range.h"  // for Range

class Element;
class PageListener;
class Range;
namespace srb::util {
template <class T>
class Rectangle;
}  // namespace srb::util

class PageHandler {
public:
    PageHandler();
    virtual ~PageHandler();

public:
    void fireRectChanged(srb::util::Rectangle<double>& rect);
    void fireRangeChanged(Range& range);
    void fireElementChanged(const Element* elem);
    /**
     * @brief The listed elements have been changed
     * @param range (optional) if provided, the Range must contain the bounding boxes of the changed elements, both
     * before and after they were changed
     */
    void fireElementsChanged(const std::vector<const Element*>& elements, Range range = Range());
    void firePageChanged();

private:
    void addListener(PageListener* l);
    void removeListener(PageListener* l);

private:
    std::list<PageListener*> listeners;

    friend class PageListener;
};
