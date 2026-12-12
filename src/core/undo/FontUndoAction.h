/*
 * Sersif Board
 *
 * Undo action for font changes
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <string>  // for string
#include <vector>  // for vector

#include "model/PageRef.h"  // for PageRef

#include "UndoAction.h"  // for UndoAction

class FontUndoActionEntry;
class Layer;
class Text;
class SrbFont;
class Control;

class FontUndoAction: public UndoAction {
public:
    FontUndoAction(const PageRef& page, Layer* layer);
    ~FontUndoAction() override;

public:
    bool undo(Control* control) override;
    bool redo(Control* control) override;
    std::string getText() override;

    void addStroke(Text* e, const SrbFont& oldFont, const SrbFont& newFont);

private:
    std::vector<FontUndoActionEntry*> data;

    Layer* layer;
};
