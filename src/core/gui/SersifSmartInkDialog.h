/*
 * Sersif Board
 *
 * Configuration dialog for Plume Intelligente (handwriting fonts, spellcheck, shape cleanup, colors)
 * + lightweight Selection Action Bar overlay when strokes are selected.
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <functional>
#include <string>
#include <vector>

#include <gtk/gtk.h>

#include "service/SmartInkService.h"

class Control;
class MainWindow;
class Plugin;

struct SersifSelectionActionSpec {
    std::string id;
    std::string label;
    std::string callback;
    std::string secondaryLabel;
    std::string secondaryCallback;
    Plugin* plugin = nullptr;
};

/**
 * Manages:
 * 1) A compact, unobtrusive floating pill on #sersifCanvasOverlay when strokes are selected
 *    (letting plugins offer one-click actions like "Embellir la sélection" / "⚙ Police").
 * 2) Brief auto-hiding toast banner on #sersifCanvasOverlay for async conversion feedback.
 * 3) Rich Configuration modal for selecting handwriting fonts with live preview.
 */
class SersifSelectionBarManager {
public:
    SersifSelectionBarManager(MainWindow* mainWindow, Control* control);
    ~SersifSelectionBarManager();

    void registerAction(const SersifSelectionActionSpec& spec);
    void unregisterActionsForPlugin(Plugin* plugin);
    void clearActions();

    void setSelectionActive(bool hasStrokesSelected);
    void showToast(const std::string& message, bool isError = false);

private:
    void rebuildBar();
    static gboolean onOverlayGetChildPosition(GtkOverlay* overlay, GtkWidget* child, GdkRectangle* alloc,
                                              gpointer userData);

private:
    MainWindow* mainWindow = nullptr;
    Control* control = nullptr;
    GtkWidget* canvasOverlay = nullptr;
    GtkWidget* barWidget = nullptr;
    GtkWidget* toastWidget = nullptr;
    GtkWidget* toastLabel = nullptr;
    gulong overlayPosHandlerId = 0;
    guint toastTimerId = 0;
    bool selectionActive = false;
    std::vector<SersifSelectionActionSpec> actions;
};

void showSersifSmartInkConfigDialog(MainWindow* mainWindow, Control* control);
