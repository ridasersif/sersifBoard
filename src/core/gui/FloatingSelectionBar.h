/*
 * Sersif Board
 *
 * Floating selection context bar overlay for quick object actions
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <string>

#include <gtk/gtk.h>

#include "util/Color.h"
#include "util/Point.h"
#include "util/Rectangle.h"

class BoardView;
class EditSelection;
class MainWindow;

/**
 * Computes floating context bar position within viewport bounds:
 * horizontally centered on selectionViewportRect, placed 12 px above selection,
 * flipping below if barY < 8, and clamped within [8, viewport - bar - 8].
 */
srb::util::Point<int> computeFloatingBarPosition(const srb::util::Rectangle<double>& selectionViewportRect,
                                                 int barWidth, int barHeight, int viewportWidth, int viewportHeight);

class FloatingSelectionBar {
public:
    FloatingSelectionBar(MainWindow* mainWindow, GtkOverlay* overlay, BoardView* boardView);
    ~FloatingSelectionBar();

    FloatingSelectionBar(const FloatingSelectionBar&) = delete;
    FloatingSelectionBar& operator=(const FloatingSelectionBar&) = delete;

    void onSelectionChanged(EditSelection* selection);
    void updateTheme(bool isLight);
    void hide();
    void reposition();

private:
    void buildUi();
    void buildColorPopover();
    void refreshButtonStates(EditSelection* selection);
    void rebuildExtensionActions(EditSelection* selection);
    void applyColorToSelection(Color color);
    void openCustomColorChooser();
    void handleEditIn3D();
    [[nodiscard]] bool tryExtractEdit3DMetadata(EditSelection* selection, std::string& outMetaJson,
                                               std::string& outExtId, std::string& outModelId) const;

    static gboolean getChildPosition(GtkOverlay* overlay, GtkWidget* child, GdkRectangle* alloc, gpointer userData);

    MainWindow* mainWindow = nullptr;
    GtkOverlay* overlay = nullptr;
    BoardView* boardView = nullptr;

    GtkWidget* barWidget = nullptr;
    GtkWidget* btnEdit3D = nullptr;
    GtkWidget* btnColor = nullptr;
    GtkWidget* colorDotArea = nullptr;
    GtkWidget* colorPopover = nullptr;
    GtkWidget* btnDuplicate = nullptr;
    GtkWidget* btnRotate = nullptr;
    GtkWidget* btnFlipH = nullptr;
    GtkWidget* btnFlipV = nullptr;
    GtkWidget* btnLock = nullptr;
    GtkWidget* lockIconArea = nullptr;
    GtkWidget* btnDelete = nullptr;
    GtkWidget* extSep = nullptr;
    GtkWidget* extActionsBox = nullptr;
    GtkWidget* activeColorDialog = nullptr;

    GtkCssProvider* cssProvider = nullptr;
    gulong overlaySignalId = 0;
    gulong hAdjSignalId = 0;
    gulong vAdjSignalId = 0;
    gulong colorDialogSignalId = 0;
    GtkAdjustment* hAdj = nullptr;
    GtkAdjustment* vAdj = nullptr;
    EditSelection* colorDialogTargetSel = nullptr;

    Color activePreviewColor{0x0284c7U};
    bool isLightTheme = false;
    bool isLockedVisual = false;
    bool syncingLockBtn = false;
};
