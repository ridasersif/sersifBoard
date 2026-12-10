/*
 * Sersif Board
 *
 * The configuration for a language in the Settings Dialog
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <string>
#include <vector>

#include <gtk/gtk.h>

#include "util/raii/GObjectSPtr.h"

class Settings;

class LanguageConfigGui {
public:
    LanguageConfigGui(GtkBox* parent, Settings* settings);
    ~LanguageConfigGui();

    void saveSettings();
    bool isPopoverVisible() const;
    void popdownPopover();

private:
    struct LocaleEntry {
        std::string locale;
        std::string nativeName;
        std::string englishName;
        std::string searchBlob;
        GtkWidget* row = nullptr;
        GtkWidget* checkLabel = nullptr;
    };

    void selectLocale(const std::string& locale, bool persistNow, bool closePopover);
    void filterRows(const char* rawQuery);
    void refreshTriggerButton();

    Settings* settings = nullptr;
    std::string selectedLocale;
    std::vector<LocaleEntry> entries;

    srb::util::WidgetSPtr menuButton;
    GtkWidget* triggerFlagImg = nullptr;
    GtkWidget* triggerNameLbl = nullptr;
    GtkWidget* triggerCodeLbl = nullptr;
    GtkWidget* popover = nullptr;
    GtkWidget* searchEntry = nullptr;
    GtkWidget* scrollWidget = nullptr;
    GtkWidget* listBox = nullptr;
    GtkWidget* noMatchLbl = nullptr;
    bool syncGuard = false;
};
