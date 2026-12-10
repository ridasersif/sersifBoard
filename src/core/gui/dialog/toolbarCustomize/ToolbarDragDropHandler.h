/*
 * Sersif Board
 *
 * Toolbar drag & drop controller
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <memory>
#include <vector>

class Control;
class ToolbarAdapter;
class ToolbarCustomizeDialog;

class ToolbarDragDropHandler {
public:
    ToolbarDragDropHandler(Control* control);
    virtual ~ToolbarDragDropHandler();

public:
    void configure();

    void toolbarConfigDialogClosed();

public:
    void prepareToolbarsForDragAndDrop();
    void clearToolbarsFromDragAndDrop();

    inline Control* getControl() const { return control; }

private:
    Control* control;

    std::vector<std::unique_ptr<ToolbarAdapter>> toolbars;
    std::unique_ptr<ToolbarCustomizeDialog> customizeDialog;
};
