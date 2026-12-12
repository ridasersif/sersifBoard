/*
 * Sersif Board
 *
 * Element used to mark the document as changed, so it is changed after restore.
 * Without this, it's unchanged and does not ask for save
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <string>  // for string

#include "UndoAction.h"  // for UndoAction

class Control;


class EmergencySaveRestore: public UndoAction {
public:
    EmergencySaveRestore();
    ~EmergencySaveRestore() override;

public:
    bool undo(Control* control) override;
    bool redo(Control* control) override;

    std::string getText() override;

private:
};
