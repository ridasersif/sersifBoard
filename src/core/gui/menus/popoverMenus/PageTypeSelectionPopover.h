/*
 * Sersif Board
 *
 * Handles page selection menu
 *
 * @author Original open-source contributors (see AUTHORS)
 * https://github.com/xournalpp/xournalpp
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <memory>
#include <vector>  // for vector

#include <gtk/gtk.h>  // for GtkWidget

#include "control/Control.h"
#include "control/settings/PageTemplateSettings.h"
#include "gui/PaperFormatUtils.h"
#include "gui/PopoverFactory.h"
#include "gui/menus/PageTypeSelectionMenuBase.h"
#include "model/PaperSize.h"
#include "util/raii/GObjectSPtr.h"

class PageBackgroundChangeController;
class PageTypeHandler;
class PageTypeInfo;
class Settings;

class PageTypeSelectionPopover final: public PageTypeSelectionMenuBase, public PopoverFactory {
public:
    PageTypeSelectionPopover(Control* control, Settings* settings, GtkApplicationWindow* win);
    ~PageTypeSelectionPopover() override = default;

public:
    GtkWidget* createPopover() const override;
    bool opensModal() const override { return true; }
    void showModal(GtkWidget* anchor) const override;

    /**
     * @brief Sets the selected paper size of the menu.
     * @tparam changeComboBoxSelection Whether the combo box selection will be changed to a fitting option
     */
    template <bool changeComboBoxSelection = true>
    void setSelectedPaperSize(const std::optional<PaperSize>& newPageSize);

private:
    void entrySelected(const PageTypeInfo* info) override;

    static void changedOrientationSelectionCallback(GSimpleAction* ga, GVariant* parameter,
                                                    PageTypeSelectionPopover* self);
    static void changedPaperFormatTemplateCb(GtkComboBox* widget, PageTypeSelectionPopover* dlg);
    static void changedBoardColorCallback(GSimpleAction* ga, GVariant* parameter, PageTypeSelectionPopover* self);
    static void changedHeaderStyleCallback(GSimpleAction* ga, GVariant* parameter, PageTypeSelectionPopover* self);
    static void changedWmStyleCallback(GSimpleAction* ga, GVariant* parameter, PageTypeSelectionPopover* self);
    static gboolean onLivePreviewDraw(GtkWidget* widget, cairo_t* cr, gpointer userData);
    void refreshLivePreview() const;

    [[nodiscard]] unsigned int getComboBoxIndexForPaperSize(const std::optional<PaperSize>& paperSize) const;

private:
    Control* control;
    PageBackgroundChangeController* controller;
    Settings* settings;

    std::optional<PaperSize> selectedPageSize;

    PaperOrientation selectedOrientation;
    xoj::util::GObjectSPtr<GSimpleAction> orientationAction;

    // By activating the comboBoxChangeSelectionAction the option selected by the page size comboBox is changed to the
    // specified index
    xoj::util::GObjectSPtr<GSimpleAction> comboBoxChangeSelectionAction;

    // The pageSizeChangedAction is activated when the pageSize changed
    xoj::util::GObjectSPtr<GSimpleAction> pageSizeChangedAction;

    PaperFormatUtils::PaperFormatMenuOptionVector paperSizeMenuOptions;

    bool ignoreComboBoxSelectionChange = false;

    uint32_t customPaperSizeIndex;  // this - 1 is the last index of an actual PaperSize option
    uint32_t copyCurrentPaperSizeIndex;

    // Sersif Board: Couleurs / Tableaux (0..8 presets + 9 custom) + En-tête (0..4) + Watermark (0..4)
    int selectedBoardIndex = 0;
    Color customBoardColor{0xffffffU};
    int selectedHeaderStyle = 0;  // 0 = Aucun, 1..8 = Modèles
    int selectedWmStyle = 0;      // 0 = Aucun, 1..8 = Modèles
    mutable GtkWidget* activeModalWindow = nullptr;
    mutable GtkWidget* livePreviewArea = nullptr;
    mutable GtkWidget* livePreviewSizeBadge = nullptr;
    mutable GtkWidget* livePreviewBoardLbl = nullptr;
    mutable GtkWidget* livePreviewRuleLbl = nullptr;
    mutable GtkWidget* livePreviewBrandLbl = nullptr;
    xoj::util::GObjectSPtr<GSimpleAction> boardColorAction;
    xoj::util::GObjectSPtr<GSimpleAction> headerStyleAction;
    xoj::util::GObjectSPtr<GSimpleAction> wmStyleAction;
};
