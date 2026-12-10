/*
 * Sersif Board
 *
 * New Board & Templates Hub overlay mounted inside MainWindow's canvas overlay
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <gtk/gtk.h>

class Control;
class MainWindow;

class NewBoardHub {
public:
    NewBoardHub(MainWindow* mainWindow, GtkOverlay* overlay, Control* control);
    ~NewBoardHub();

    NewBoardHub(const NewBoardHub&) = delete;
    NewBoardHub& operator=(const NewBoardHub&) = delete;

    void show();
    void hide();
    bool isVisible() const;

    GtkWidget* getWidget() const { return backdropWidget; }

private:
    void buildUi();
    void refreshRecentFiles();

    MainWindow* mainWindow = nullptr;
    GtkOverlay* overlay = nullptr;
    Control* control = nullptr;

    GtkWidget* backdropWidget = nullptr;
    GtkWidget* hubCard = nullptr;
    GtkWidget* recentListBox = nullptr;
    gulong keyPressHandlerId = 0;
};
