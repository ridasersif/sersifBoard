/*
 * Sersif Board
 *
 * Undo action for replacing a missing PDF file
 *
 * @author Original open-source contributors (see AUTHORS)
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include "UndoAction.h"  // for UndoAction
#include "filesystem.h"  // for path

class Control;

class MissingPdfUndoAction: public UndoAction {
public:
    MissingPdfUndoAction(const fs::path& oldFilepath, bool oldAttachPdf);
    ~MissingPdfUndoAction() override;

public:
    bool undo(Control* control) override;
    bool redo(Control* control) override;

    std::string getText() override;

private:
    fs::path filepath;
    bool attachPdf;
};
