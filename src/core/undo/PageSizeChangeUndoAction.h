/*
 * Sersif Board
 *
 * Undo action for page size change
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <string>  // for string

#include "model/PageRef.h"  // for PageRef

#include "UndoAction.h"  // for UndoAction

class Control;


class PageSizeChangeUndoAction: public UndoAction {
public:
    PageSizeChangeUndoAction(const PageRef& page, double origW, double origH);
    ~PageSizeChangeUndoAction() override;

public:
    bool undo(Control* control) override;
    bool redo(Control* control) override;

    std::string getText() override;

private:
    bool swapSizes(Control* ctrl);
    double otherWidth;
    double otherHeight;
};
