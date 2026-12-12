/*
 * Sersif Board
 *
 * VS Code-style Quick Command Palette (Ctrl+Shift+P): unified fuzzy search
 * across built-in Sersif Board commands and all installed extension commands.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <functional>
#include <string>
#include <vector>

#include <gtk/gtk.h>

class Control;

namespace srb::ext {

struct PaletteCommandEntry {
    std::string id;
    std::string category;
    std::string title;
    std::string shortcut;
    std::function<void()> execute;
};

class CommandPaletteDialog {
public:
    /**
     * Collect all available commands (core actions + enabled extension commands & shapes).
     */
    [[nodiscard]] static std::vector<PaletteCommandEntry> collectCommands(Control* control);

    /**
     * Open the modal Command Palette centered near the top of the parent window (VS Code style).
     */
    static void show(GtkWindow* parent, Control* control);
};

}  // namespace srb::ext
