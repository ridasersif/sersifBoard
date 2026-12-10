/*
 * Sersif Board
 *
 * This file is part of the Sersif Board UnitTests
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#include <array>
#include <fstream>
#include <string>

#include <gtest/gtest.h>

#include "control/settings/Settings.h"

namespace {
struct TempFileGuard {
    fs::path path;
    ~TempFileGuard() {
        std::error_code ec;
        fs::remove(path, ec);
    }
};
}  // namespace

TEST(SettingsTest, testLoadDoesNotThrowForNonExistingFilePath) {
    Settings settings{"non-existing-file-path"};
    EXPECT_NO_THROW(settings.load());
}

// Rudimentary test for Settings save/load - very crude
TEST(SettingsTest, testReadWrite) {
    auto saveReloadTest = [&](const fs::path& dir) {
        std::cout << "Test saving in " << dir << std::endl;
        const fs::path outPath = dir / "sersif-board-test-units_Settings_testReadWrite.xml";
        if (fs::exists(outPath)) {
            std::cout << "Removing file (already exist): " << dir << std::endl;
            fs::remove(outPath);
        };

        Settings settings(outPath);
        settings.transactionStart();
        settings.setAudioDisabled(true);               // bool
        settings.setDefaultSaveName(u8"foo/bar€_%H");  // u8string
        settings.setPreferredLocale("es");             // string
        PageTemplateSettings tp;
        tp.parse("xoj/"
                 "template\ncopyLastPageSettings=false\ncopyLastPageSize=true\nsize=5.123x8.764\nbackgroundType="
                 "cµßtom\nbackgroundTypeConfig=m1=3,®ændomString=↓↓↓\nbackgroundColor=#abcdef\n");
        settings.setPageTemplateSettings(tp);                          // string
        settings.setDisplayDpi(123);                                   // int
        settings.setStabilizerDrag(3.1415);                            // double
        settings.setBackgroundColor(Color(123, 45, 67));               // Color
        settings.setColorPaletteSetting("foo/bar€_palette");           // path
        settings.setEraserVisibility(ERASER_VISIBILITY_HOVER);         // enum
        settings.setFont(SrbFont{"myfontname italic 34"});             // Font
        settings.latexSettings.editorFont = SrbFont{"myfonttest 52"};  // Font
        settings.setPreloadPagesAfter(145);                            // unsigned int
        settings.transactionEnd();                                     // calls save()

        Settings loaded(outPath);
        loaded.load();

        // For each type, we test one that has been changed and one that should be default
        EXPECT_EQ(settings.isAudioDisabled(), loaded.isAudioDisabled());                                    // bool
        EXPECT_EQ(settings.isAutoloadPdfXoj(), loaded.isAutoloadPdfXoj());                                  // bool
        EXPECT_EQ(settings.getDefaultSaveName(), loaded.getDefaultSaveName());                              // u8string
        EXPECT_EQ(settings.getDefaultPdfExportName(), loaded.getDefaultPdfExportName());                    // u8string
        EXPECT_EQ(settings.getPreferredLocale(), loaded.getPreferredLocale());                              // string
        EXPECT_EQ(settings.getPageTemplateSettings(), loaded.getPageTemplateSettings());                    // string
        EXPECT_EQ(settings.getDisplayDpi(), loaded.getDisplayDpi());                                        // int
        EXPECT_EQ(settings.getAddHorizontalSpaceAmountLeft(), loaded.getAddHorizontalSpaceAmountLeft());    // int
        EXPECT_EQ(settings.getStabilizerDrag(), loaded.getStabilizerDrag());                                // double
        EXPECT_EQ(settings.getCursorHighlightBorderWidth(), loaded.getCursorHighlightBorderWidth());        // double
        EXPECT_EQ(settings.getBackgroundColor(), loaded.getBackgroundColor());                              // Color
        EXPECT_EQ(settings.getActiveSelectionColor(), loaded.getActiveSelectionColor());                    // Color
        EXPECT_EQ(settings.getColorPaletteSetting(), loaded.getColorPaletteSetting());                      // path
        EXPECT_EQ(settings.getLastOpenPath(), loaded.getLastOpenPath());                                    // path
        EXPECT_EQ(settings.getEraserVisibility(), loaded.getEraserVisibility());                            // enum
        EXPECT_EQ(settings.getActiveViewMode(), loaded.getActiveViewMode());                                // enum
        EXPECT_EQ(settings.getFont().getName(), loaded.getFont().getName());                                // Font
        EXPECT_EQ(settings.getFont().getSize(), loaded.getFont().getSize());                                // Font
        EXPECT_EQ(settings.latexSettings.editorFont.getName(), loaded.latexSettings.editorFont.getName());  // Font
        EXPECT_EQ(settings.latexSettings.editorFont.getSize(), loaded.latexSettings.editorFont.getSize());  // Font
        EXPECT_EQ(settings.getPreloadPagesAfter(), loaded.getPreloadPagesAfter());    // unsigned int
        EXPECT_EQ(settings.getPreloadPagesBefore(), loaded.getPreloadPagesBefore());  // unsigned int

        fs::remove(outPath);
    };
    saveReloadTest(fs::temp_directory_path());
}

TEST(SettingsTest, defaultSersifThemeAndSnapping) {
    const fs::path missingPath = fs::temp_directory_path() / "sersifboard-nonexistent-settings.xml";
    TempFileGuard guard{missingPath};

    Settings settings(missingPath);
    EXPECT_EQ(settings.getSersifTheme(), "eclipse");
    EXPECT_TRUE(settings.isSnapGrid());
    EXPECT_TRUE(settings.isSnapRotation());

    settings.load();
    EXPECT_EQ(settings.getSersifTheme(), "eclipse");
    EXPECT_TRUE(settings.isSnapGrid());
    EXPECT_TRUE(settings.isSnapRotation());
}

TEST(SettingsTest, sersifThemeRoundTripAllSixThemes) {
    const std::array<std::string, 6> themes = {
            "eclipse", "light", "ocean", "forest", "sand", "lavender",
    };

    for (const auto& theme: themes) {
        const fs::path outPath =
                fs::temp_directory_path() / ("sersifboard-theme-roundtrip-" + theme + ".xml");
        TempFileGuard guard{outPath};
        if (fs::exists(outPath)) {
            fs::remove(outPath);
        }

        Settings settings(outPath);
        settings.setSersifTheme(theme);
        settings.save();
        EXPECT_EQ(settings.getSersifTheme(), theme);

        Settings loaded(outPath);
        ASSERT_TRUE(loaded.load()) << "Failed to load saved settings for theme: " << theme;
        EXPECT_EQ(loaded.getSersifTheme(), theme);
    }
}

TEST(SettingsTest, legacyDarkAndUnknownThemeNormalizeToEclipse) {
    const fs::path outPath = fs::temp_directory_path() / "sersifboard-theme-legacy-dark.xml";
    TempFileGuard guard{outPath};

    // Setter normalization
    {
        Settings settings(outPath);
        settings.setSersifTheme("light");
        ASSERT_EQ(settings.getSersifTheme(), "light");

        settings.setSersifTheme("dark");
        EXPECT_EQ(settings.getSersifTheme(), "eclipse");

        settings.setSersifTheme("light");
        settings.setSersifTheme("unknown-legacy-theme");
        EXPECT_EQ(settings.getSersifTheme(), "eclipse");
    }

    // Load normalization from legacy "dark" XML
    {
        std::ofstream ofs(outPath, std::ios::binary | std::ios::trunc);
        ASSERT_TRUE(ofs.is_open());
        ofs << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<settings>\n"
               "  <property name=\"sersifTheme\" value=\"dark\"/>\n"
               "</settings>\n";
        ofs.close();

        Settings loaded(outPath);
        ASSERT_TRUE(loaded.load());
        EXPECT_EQ(loaded.getSersifTheme(), "eclipse");
    }

    // Load normalization from unknown XML value
    {
        std::ofstream ofs(outPath, std::ios::binary | std::ios::trunc);
        ASSERT_TRUE(ofs.is_open());
        ofs << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
               "<settings>\n"
               "  <property name=\"sersifTheme\" value=\"solarized\"/>\n"
               "</settings>\n";
        ofs.close();

        Settings loaded(outPath);
        ASSERT_TRUE(loaded.load());
        EXPECT_EQ(loaded.getSersifTheme(), "eclipse");
    }
}

TEST(SettingsTest, checkForUpdatesOnStartupRoundTrip) {
    const fs::path outPath = fs::temp_directory_path() / "sersifboard-update-check-setting.xml";
    TempFileGuard guard{outPath};
    if (fs::exists(outPath)) {
        fs::remove(outPath);
    }

    {
        Settings settings(outPath);
        EXPECT_TRUE(settings.isCheckForUpdatesOnStartup());
        settings.setCheckForUpdatesOnStartup(false);
        EXPECT_FALSE(settings.isCheckForUpdatesOnStartup());
        settings.save();
    }

    {
        Settings loaded(outPath);
        ASSERT_TRUE(loaded.load());
        EXPECT_FALSE(loaded.isCheckForUpdatesOnStartup());
        loaded.setCheckForUpdatesOnStartup(true);
        loaded.save();
    }

    {
        Settings reloaded(outPath);
        ASSERT_TRUE(reloaded.load());
        EXPECT_TRUE(reloaded.isCheckForUpdatesOnStartup());
    }
}
