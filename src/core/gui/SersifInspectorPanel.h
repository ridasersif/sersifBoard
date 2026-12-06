/*
 * Sersif Board
 *
 * Right-hand Page & Studio Inspector Panel
 *
 * @author Sersif Académie
 * @license GNU GPLv2 or later
 */

#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

#include <gtk/gtk.h>

#include "gui/PaperFormatUtils.h"
#include "model/PageType.h"
#include "model/PaperSize.h"
#include "util/Color.h"
#include "util/raii/GObjectSPtr.h"

class Control;

class SersifInspectorPanel {
public:
    explicit SersifInspectorPanel(Control* control);
    ~SersifInspectorPanel();

    GtkWidget* getWidget() const;
    void setVisible(bool visible);
    bool isVisible() const;

    /** Sync active page size, orientation, background pattern, and color into UI controls */
    void syncFromCurrentPage();

private:
    void buildUi();
    GtkWidget* buildPageTab();
    GtkWidget* buildBrandTab();

    void switchTab(const char* tabName);
    void updateTabButtonStyles(const char* activeName);
    void updateOrientationButtonStyles(bool portrait);
    void updatePatternSelectionStyles(const std::optional<PageType>& activePt);
    void updateColorSelectionStyles(Color activeColor);
    void updateHeaderSelectionStyles(int activeIdx);
    void updateWmSelectionStyles(int activeIdx);

    void onPaperSizeChanged();
    void onOrientationClicked(bool portrait);
    void onPatternClicked(size_t index);
    void onColorSwatchClicked(Color color);
    void onCustomColorClicked();
    void onHeaderStyleClicked(int styleId);
    void onWmStyleClicked(int styleId);
    void onApplyToAllClicked();

private:
    Control* control = nullptr;
    xoj::util::WidgetSPtr rootWidget;

    GtkWidget* stack = nullptr;
    GtkWidget* tabBtnPage = nullptr;
    GtkWidget* tabBtnBrand = nullptr;

    GtkWidget* formatCombo = nullptr;
    GtkWidget* btnPortrait = nullptr;
    GtkWidget* btnLandscape = nullptr;
    std::vector<std::pair<GtkWidget*, PageType>> patternButtons;
    std::vector<std::pair<GtkWidget*, Color>> colorButtons;
    std::array<GtkWidget*, 5> headerButtons{};
    std::array<GtkWidget*, 5> wmButtons{};

    PaperFormatUtils::PaperFormatMenuOptionVector paperSizes;
    size_t customFormatIdx = 0;

    bool syncing = false;
    int selectedHeader = 0;
    int selectedWm = 0;
};
