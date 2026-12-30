/*
 * Sersif Board
 *
 * GTK3 integration tests for WelcomeScreen lifecycle, Light/Dark theme CSS,
 * Recent Workspaces cards / Show More / missing path removal / auto-open checkbox,
 * Control::openWorkspaceFolder / closeWorkspace / startQuickBoard, and
 * Floating3DOverlayController airspace occlusion while WelcomeScreen is visible.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#include <algorithm>
#include <cstring>
#include <fstream>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <system_error>
#include <vector>

#include <config-dev.h>
#include <config-test.h>
#include <glib.h>
#include <gtk/gtk.h>

#include "control/Control.h"
#include "control/jobs/SersifScheduler.h"
#include "control/settings/Settings.h"
#include "extensions/SersifExtensionService.h"
#include "gui/BoardView.h"
#include "gui/Floating3DOverlayController.h"
#include "gui/GladeSearchpath.h"
#include "gui/MainWindow.h"
#include "gui/WelcomeScreen.h"
#include "model/Document.h"
#include "model/DocumentChangeType.h"
#include "model/SrbPage.h"
#include "util/PathUtil.h"
#include "util/StringUtils.h"
#include "util/utf8_view.h"

#include "../dialog/GtkTest.h"

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <gdk/gdkwin32.h>
#include <windows.h>
#endif

namespace {

std::string pathToUtf8(const fs::path& p) {
    auto u8 = p.u8string();
    auto sv = char_cast(u8);
    return std::string(sv.data(), sv.size());
}

class IsolatedSettingsGuard {
public:
    IsolatedSettingsGuard(const fs::path& unchosenWsDir, const std::string& initialTheme):
            settingsPath(Util::getConfigFile(SETTINGS_XML_FILE)) {
        std::error_code ec;
        if (fs::is_regular_file(this->settingsPath, ec)) {
            std::ifstream in(this->settingsPath, std::ios::in | std::ios::binary);
            if (in) {
                this->originalBytes.emplace((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
            }
        }
        writeCleanSettings(unchosenWsDir, initialTheme);
    }

    void writeCleanSettings(const fs::path& unchosenWsDir, const std::string& theme) const {
        Util::ensureFolderExists(this->settingsPath.parent_path());
        std::ofstream out(this->settingsPath, std::ios::out | std::ios::binary | std::ios::trunc);
        if (out) {
            out << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                   "<settings>\n"
                   "  <property name=\"sersifTheme\" value=\""
                << theme
                << "\"/>\n"
                   "  <property name=\"sersifWorkspaceFolder\" value=\""
                << pathToUtf8(unchosenWsDir)
                << "\"/>\n"
                   "  <property name=\"hasSelectedWorkspace\" value=\"false\"/>\n"
                   "  <property name=\"autoOpenLastWorkspace\" value=\"false\"/>\n"
                   "  <property name=\"recentWorkspaces\" value=\"\"/>\n"
                   "  <property name=\"sersifVscodeAutoSave\" value=\"true\"/>\n"
                   "</settings>\n";
        }
    }

    ~IsolatedSettingsGuard() {
        std::error_code ec;
        if (this->originalBytes.has_value()) {
            Util::ensureFolderExists(this->settingsPath.parent_path());
            std::ofstream out(this->settingsPath, std::ios::out | std::ios::binary | std::ios::trunc);
            if (out) {
                out.write(this->originalBytes->data(), static_cast<std::streamsize>(this->originalBytes->size()));
            }
        } else {
            fs::remove(this->settingsPath, ec);
        }
    }

private:
    fs::path settingsPath;
    std::optional<std::string> originalBytes;
};

class SessionsDirGuard {
public:
    SessionsDirGuard(): sessionsDir(Control::getSersifSessionsDir()) {
        std::error_code ec;
        if (fs::is_directory(this->sessionsDir, ec)) {
            for (const auto& entry: fs::directory_iterator(this->sessionsDir, ec)) {
                this->preExisting.insert(entry.path());
            }
        } else {
            this->dirExistedBefore = false;
        }
    }

    ~SessionsDirGuard() {
        std::error_code ec;
        if (!fs::is_directory(this->sessionsDir, ec)) {
            return;
        }
        std::vector<fs::path> toRemove;
        for (const auto& entry: fs::directory_iterator(this->sessionsDir, ec)) {
            if (this->preExisting.find(entry.path()) == this->preExisting.end()) {
                toRemove.push_back(entry.path());
            }
        }
        for (const auto& p: toRemove) {
            fs::remove_all(p, ec);
        }
        if (!this->dirExistedBefore && fs::is_empty(this->sessionsDir, ec)) {
            fs::remove(this->sessionsDir, ec);
        }
    }

    bool hasNewDraftFile() const {
        std::error_code ec;
        if (!fs::is_directory(this->sessionsDir, ec)) {
            return false;
        }
        for (const auto& entry: fs::directory_iterator(this->sessionsDir, ec)) {
            if (this->preExisting.find(entry.path()) != this->preExisting.end()) {
                continue;
            }
            const std::string name = pathToUtf8(entry.path().filename());
            if (name.rfind("Draft-", 0) == 0) {
                return true;
            }
        }
        return false;
    }

private:
    fs::path sessionsDir;
    std::set<fs::path> preExisting;
    bool dirExistedBefore = true;
};

struct TempDirGuard {
    fs::path path;
    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

GladeSearchpath createGuiTestGladeSearchpath() {
    GladeSearchpath gladePath;
    gladePath.addSearchDirectory(GET_UI_FOLDER);

    const fs::path tmpUiDir = Util::getTmpDirSubfolder("gtk_welcome_screen_ui");
    if (gladePath.findFile("", "pagetemplates.ini").empty()) {
        const fs::path src = fs::path(PROJECT_SOURCE_DIR) / "resources-templates" / "pagetemplates.ini.in";
        const fs::path dst = tmpUiDir / "pagetemplates.ini";
        if (fs::exists(src) && !fs::exists(dst)) {
            std::error_code ec;
            fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
        }
    }
    if (gladePath.findFile("", "toolbar.ini").empty()) {
        const fs::path src = fs::path(PROJECT_SOURCE_DIR) / "resources-templates" / "toolbar.ini.in";
        const fs::path dst = tmpUiDir / "toolbar.ini";
        if (fs::exists(src) && !fs::exists(dst)) {
            std::error_code ec;
            fs::copy_file(src, dst, fs::copy_options::overwrite_existing, ec);
        }
    }
    gladePath.addSearchDirectory(tmpUiDir);
    return gladePath;
}

void pumpMainLoopMs(int ms) {
    const gint64 deadlineUs = g_get_monotonic_time() + static_cast<gint64>(ms) * 1000;
    while (g_get_monotonic_time() < deadlineUs) {
        while (g_main_context_iteration(nullptr, FALSE)) {
        }
        g_usleep(2000);
    }
    while (g_main_context_iteration(nullptr, FALSE)) {
    }
}

void collectWidgetsWithClass(GtkWidget* root, const char* cssClass, std::vector<GtkWidget*>& out) {
    if (!root || !GTK_IS_WIDGET(root)) {
        return;
    }
    GtkStyleContext* ctx = gtk_widget_get_style_context(root);
    if (gtk_style_context_has_class(ctx, cssClass)) {
        out.push_back(root);
    }
    if (GTK_IS_CONTAINER(root)) {
        GList* children = gtk_container_get_children(GTK_CONTAINER(root));
        for (GList* it = children; it != nullptr; it = it->next) {
            collectWidgetsWithClass(static_cast<GtkWidget*>(it->data), cssClass, out);
        }
        g_list_free(children);
    }
}

GtkWidget* findFirstWidgetWithClass(GtkWidget* root, const char* cssClass) {
    std::vector<GtkWidget*> matches;
    collectWidgetsWithClass(root, cssClass, matches);
    return matches.empty() ? nullptr : matches.front();
}

GdkRGBA getWidgetBackgroundColor(GtkWidget* widget) {
    GdkRGBA color{0.0, 0.0, 0.0, 0.0};
    if (!widget) {
        return color;
    }
    GtkStyleContext* ctx = gtk_widget_get_style_context(widget);
    GdkRGBA* bgPtr = nullptr;
    gtk_style_context_get(ctx, gtk_style_context_get_state(ctx), "background-color", &bgPtr, nullptr);
    if (bgPtr) {
        color = *bgPtr;
        gdk_rgba_free(bgPtr);
    }
    return color;
}

#ifdef _WIN32
HWND findOwnedOverlayHwnd(HWND ownerHwnd) {
    struct SearchCtx {
        HWND owner;
        HWND found = nullptr;
    } ctx{ownerHwnd, nullptr};

    EnumWindows(
            [](HWND hwnd, LPARAM lparam) -> BOOL {
                auto* sc = reinterpret_cast<SearchCtx*>(lparam);
                if (GetWindow(hwnd, GW_OWNER) == sc->owner) {
                    wchar_t title[128]{};
                    GetWindowTextW(hwnd, title, 128);
                    if (std::wcscmp(title, L"Sersif3DOverlay") == 0) {
                        sc->found = hwnd;
                        return FALSE;
                    }
                }
                return TRUE;
            },
            reinterpret_cast<LPARAM>(&ctx));
    return ctx.found;
}
#endif

}  // namespace

class WelcomeScreenTest: public GtkTest {
protected:
    void runTest(GtkApplication* app) override {
        const fs::path tempRoot = Util::getTmpDirSubfolder("gtk_welcome_screen_test");
        TempDirGuard dirGuard{tempRoot};
        std::error_code ec;
        fs::create_directories(tempRoot, ec);

        const fs::path unchosenWsDir = tempRoot / "UnchosenDefaultWorkspace";
        fs::create_directories(unchosenWsDir, ec);

        IsolatedSettingsGuard settingsGuard(unchosenWsDir, "eclipse");
        SessionsDirGuard sessionsGuard;
        GladeSearchpath gladePath = createGuiTestGladeSearchpath();

        // ---------------------------------------------------------------------
        // Part 1: Dark ("eclipse") theme + Lifecycle + Workspaces UI + Control
        // ---------------------------------------------------------------------
        {
            auto control = std::make_unique<Control>(G_APPLICATION(app), &gladePath);
            auto win = std::make_unique<MainWindow>(&gladePath, control.get(), app);
            control->initWindow(win.get(), true);
            win->populate(&gladePath);
            control->fireDocumentChanged(DOCUMENT_CHANGE_COMPLETE);
            control->getScheduler()->start();
            win->show(nullptr);
            pumpMainLoopMs(60);

            WelcomeScreen* welcome = win->getWelcomeScreen();
            ASSERT_NE(welcome, nullptr);
            ASSERT_NE(welcome->getWidget(), nullptr);

            // 1. Initial hidden state for headless test compatibility
            EXPECT_FALSE(win->isWelcomeScreenVisible());
            EXPECT_FALSE(welcome->isVisible());

            // Dark theme CSS verification
            EXPECT_TRUE(win->isDarkTheme());
            GtkStyleContext* winCtx = gtk_widget_get_style_context(win->getWindow());
            EXPECT_TRUE(gtk_style_context_has_class(winCtx, "sersif-is-dark"));
            EXPECT_TRUE(gtk_style_context_has_class(winCtx, "sersif-theme-eclipse"));
            EXPECT_FALSE(gtk_style_context_has_class(winCtx, "sersif-is-light"));

            // 2. show() / hide() / isVisible() / isDismissible() lifecycle
            win->showWelcomeScreen();
            pumpMainLoopMs(30);
            EXPECT_TRUE(win->isWelcomeScreenVisible());
            EXPECT_TRUE(welcome->isVisible());
            EXPECT_FALSE(welcome->isDismissible());

            GtkWidget* backBtn = findFirstWidgetWithClass(welcome->getWidget(), "sersif-welcome-back-btn");
            ASSERT_NE(backBtn, nullptr);
            EXPECT_FALSE(gtk_widget_get_visible(backBtn));

            const GdkRGBA darkBg = getWidgetBackgroundColor(welcome->getWidget());
            EXPECT_LT(darkBg.red, 0.25);
            EXPECT_LT(darkBg.green, 0.25);
            EXPECT_LT(darkBg.blue, 0.25);

            win->hideWelcomeScreen();
            EXPECT_FALSE(win->isWelcomeScreenVisible());
            EXPECT_FALSE(welcome->isVisible());

            control->showWelcomeScreen();
            EXPECT_TRUE(win->isWelcomeScreenVisible());

            // 3. Recent Workspaces card rendering, "Show More..." toggle (>5 up to 8),
            //    missing path click removal & notice, and auto-open checkbox binding
            std::vector<fs::path> realWorkspaces;
            std::vector<std::string> recentEntries;

            const fs::path missingWs = tempRoot / "MissingClickedWorkspace";
            recentEntries.push_back(pathToUtf8(missingWs));  // index 0: missing

            for (int i = 1; i <= 7; ++i) {
                const fs::path wsDir = tempRoot / ("Workspace_" + std::to_string(i));
                fs::create_directories(wsDir, ec);
                // Keep non-empty so openWorkspaceFolder doesn't pop an async starter modal
                std::ofstream marker(wsDir / "marker.txt", std::ios::binary);
                marker << "ws" << i;
                marker.close();
                realWorkspaces.push_back(wsDir);
                recentEntries.push_back(pathToUtf8(wsDir));
            }
            ASSERT_EQ(recentEntries.size(), 8U);

            control->getSettings()->setRecentWorkspaces(recentEntries);
            win->refreshWelcomeScreen();
            pumpMainLoopMs(30);

            GtkWidget* wsListBox = findFirstWidgetWithClass(welcome->getWidget(), "sersif-welcome-ws-list");
            GtkWidget* showMoreBtn = findFirstWidgetWithClass(welcome->getWidget(), "sersif-welcome-more-btn");
            GtkWidget* noticeBox = findFirstWidgetWithClass(welcome->getWidget(), "sersif-welcome-notice");
            GtkWidget* autoOpenCheck = findFirstWidgetWithClass(welcome->getWidget(), "sersif-welcome-check");
            ASSERT_NE(wsListBox, nullptr);
            ASSERT_NE(showMoreBtn, nullptr);
            ASSERT_NE(noticeBox, nullptr);
            ASSERT_NE(autoOpenCheck, nullptr);

            // Initially capped at 5 visible cards, with "Show More..." visible
            {
                std::vector<GtkWidget*> cards;
                collectWidgetsWithClass(wsListBox, "sersif-welcome-ws-card", cards);
                EXPECT_EQ(cards.size(), 5U);
                EXPECT_TRUE(gtk_widget_get_visible(showMoreBtn));
            }

            // Clicking "Show More..." expands to all 8 cards
            gtk_button_clicked(GTK_BUTTON(showMoreBtn));
            pumpMainLoopMs(20);
            {
                std::vector<GtkWidget*> cards;
                collectWidgetsWithClass(wsListBox, "sersif-welcome-ws-card", cards);
                EXPECT_EQ(cards.size(), 8U);
            }

            // Clicking "Show Less" collapses back to 5 cards
            gtk_button_clicked(GTK_BUTTON(showMoreBtn));
            pumpMainLoopMs(20);
            {
                std::vector<GtkWidget*> cards;
                collectWidgetsWithClass(wsListBox, "sersif-welcome-ws-card", cards);
                EXPECT_EQ(cards.size(), 5U);
            }

            // Clicking missing workspace card (index 0) removes it from Settings & shows notice
            GtkWidget* firstOpenBtn = findFirstWidgetWithClass(wsListBox, "sersif-welcome-ws-open");
            ASSERT_NE(firstOpenBtn, nullptr);
            gtk_button_clicked(GTK_BUTTON(firstOpenBtn));
            pumpMainLoopMs(20);
            EXPECT_EQ(control->getSettings()->getRecentWorkspaces().size(), 7U);
            EXPECT_TRUE(gtk_widget_get_visible(noticeBox));
            EXPECT_TRUE(win->isWelcomeScreenVisible());

            // Toggling startup auto-open checkbox updates Settings
            EXPECT_FALSE(control->getSettings()->isAutoOpenLastWorkspace());
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(autoOpenCheck), TRUE);
            pumpMainLoopMs(15);
            EXPECT_TRUE(control->getSettings()->isAutoOpenLastWorkspace());
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(autoOpenCheck), FALSE);
            pumpMainLoopMs(15);
            EXPECT_FALSE(control->getSettings()->isAutoOpenLastWorkspace());

            // 4. Control::openWorkspaceFolder updates Settings, hides WelcomeScreen, enables dismissibility
            const fs::path targetWs = realWorkspaces.front();
            control->openWorkspaceFolder(targetWs);
            pumpMainLoopMs(40);

            EXPECT_TRUE(control->getSettings()->hasSelectedWorkspace());
            EXPECT_EQ(fs::path(srb::util::utf8(control->getSettings()->getSersifWorkspaceFolder())), targetWs);
            ASSERT_FALSE(control->getSettings()->getRecentWorkspaces().empty());
            EXPECT_EQ(fs::path(srb::util::utf8(control->getSettings()->getRecentWorkspaces().front())), targetWs);
            EXPECT_FALSE(win->isWelcomeScreenVisible());

            control->showWelcomeScreen();
            pumpMainLoopMs(20);
            EXPECT_TRUE(win->isWelcomeScreenVisible());
            EXPECT_TRUE(welcome->isDismissible());
            EXPECT_TRUE(gtk_widget_get_visible(backBtn));

            // 5. Control::closeWorkspace clears selection and returns to WelcomeScreen
            control->closeWorkspace();
            pumpMainLoopMs(40);
            EXPECT_FALSE(control->getSettings()->hasSelectedWorkspace());
            EXPECT_TRUE(win->isWelcomeScreenVisible());
            EXPECT_FALSE(welcome->isDismissible());

            // 6. Control::startQuickBoard hides WelcomeScreen without creating orphan Draft-*.srb
            //    or polluting unchosen sersifWorkspaceFolder
            control->getSettings()->setSersifWorkspaceFolder(pathToUtf8(unchosenWsDir));
            control->startQuickBoard();
            pumpMainLoopMs(40);
            EXPECT_FALSE(win->isWelcomeScreenVisible());
            EXPECT_FALSE(sessionsGuard.hasNewDraftFile());
            EXPECT_TRUE(fs::is_empty(unchosenWsDir, ec));

            // 7. Floating3DOverlayController::isObscured() hides overlay airspace while WelcomeScreen is visible
            if (Floating3DOverlayController* overlayCtrl = win->getFloating3DOverlay()) {
                const fs::path extDir = tempRoot / "test_overlay_ext";
                fs::create_directories(extDir / "web", ec);
                std::ofstream htmlOut(extDir / "web" / "index.html", std::ios::binary);
                htmlOut << "<!DOCTYPE html><html><body>ok</body></html>";
                htmlOut.close();

                srb::ext::WebviewLaunchRequest req;
                req.extensionId = "sersif.welcome-test-overlay";
                req.installDir = extDir;
                req.title = "Overlay Occlusion Test";
                req.entry = "web/index.html";
                req.inspectorMode = "none";
                req.defaultWidth = 420.0;
                req.defaultHeight = 320.0;

                std::string openErr;
                if (overlayCtrl->open(req, &openErr)) {
                    pumpMainLoopMs(150);
#ifdef _WIN32
                    GdkWindow* gdkWin = gtk_widget_get_window(win->getWindow());
                    HWND mainHwnd = gdkWin ? reinterpret_cast<HWND>(gdk_win32_window_get_handle(gdkWin)) : nullptr;
                    HWND overlayHwnd = mainHwnd ? findOwnedOverlayHwnd(mainHwnd) : nullptr;
                    if (overlayHwnd) {
                        EXPECT_TRUE(IsWindowVisible(overlayHwnd))
                                << "Overlay HWND should be visible while WelcomeScreen is hidden";

                        win->showWelcomeScreen();
                        pumpMainLoopMs(60);
                        EXPECT_FALSE(IsWindowVisible(overlayHwnd))
                                << "Floating3DOverlayController::isObscured() must hide overlay while WelcomeScreen is visible";

                        win->hideWelcomeScreen();
                        pumpMainLoopMs(60);
                        EXPECT_TRUE(IsWindowVisible(overlayHwnd))
                                << "Overlay HWND should become visible again after WelcomeScreen hides";
                    }
#endif
                    overlayCtrl->close();
                    pumpMainLoopMs(30);
                }
            }

            // 8. Live Dark ("eclipse") -> Light ("light") -> Dark ("eclipse") theme switching
            //    via SersifSettingsModal updating WelcomeScreen CSS & palette cleanly
            win->showWelcomeScreen();
            pumpMainLoopMs(30);
            win->showSersifSettingsModal();
            pumpMainLoopMs(40);

            GtkWidget* settingsModal = nullptr;
            {
                GList* toplevels = gtk_window_list_toplevels();
                for (GList* it = toplevels; it != nullptr; it = it->next) {
                    GtkWidget* w = static_cast<GtkWidget*>(it->data);
                    if (w && GTK_IS_WIDGET(w) &&
                        std::strcmp(gtk_widget_get_name(w), "sersifSettingsModal") == 0) {
                        settingsModal = w;
                        break;
                    }
                }
                g_list_free(toplevels);
            }
            ASSERT_NE(settingsModal, nullptr);

            std::vector<GtkWidget*> themeCards;
            collectWidgetsWithClass(settingsModal, "sersif-theme-card", themeCards);
            ASSERT_EQ(themeCards.size(), 6U);

            auto findThemeCardByTitleSubstr = [&](const char* sub1, const char* sub2) -> GtkWidget* {
                for (GtkWidget* card: themeCards) {
                    GtkWidget* titleLbl = findFirstWidgetWithClass(card, "sersif-theme-title");
                    if (!titleLbl || !GTK_IS_LABEL(titleLbl)) {
                        continue;
                    }
                    const char* txt = gtk_label_get_text(GTK_LABEL(titleLbl));
                    if (txt && (std::strstr(txt, sub1) != nullptr || std::strstr(txt, sub2) != nullptr)) {
                        return card;
                    }
                }
                return nullptr;
            };

            GtkWidget* lightCard = findThemeCardByTitleSubstr("Clair", "Light");
            GtkWidget* eclipseCard = findThemeCardByTitleSubstr("Éclipse", "Eclipse");
            ASSERT_NE(lightCard, nullptr);
            ASSERT_NE(eclipseCard, nullptr);

            // Switch live to "light"
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(lightCard), TRUE);
            pumpMainLoopMs(40);

            EXPECT_FALSE(win->isDarkTheme());
            EXPECT_EQ(control->getSettings()->getSersifTheme(), "light");
            EXPECT_TRUE(gtk_style_context_has_class(winCtx, "sersif-is-light"));
            EXPECT_TRUE(gtk_style_context_has_class(winCtx, "sersif-theme-light"));
            EXPECT_FALSE(gtk_style_context_has_class(winCtx, "sersif-is-dark"));

            const GdkRGBA lightBg = getWidgetBackgroundColor(welcome->getWidget());
            EXPECT_GT(lightBg.red, 0.85);
            EXPECT_GT(lightBg.green, 0.85);
            EXPECT_GT(lightBg.blue, 0.85);

            // Switch back live to "eclipse" so GtkSettings matches default before teardown
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(eclipseCard), TRUE);
            pumpMainLoopMs(40);

            EXPECT_TRUE(win->isDarkTheme());
            EXPECT_EQ(control->getSettings()->getSersifTheme(), "eclipse");
            EXPECT_TRUE(gtk_style_context_has_class(winCtx, "sersif-is-dark"));
            EXPECT_TRUE(gtk_style_context_has_class(winCtx, "sersif-theme-eclipse"));

            gtk_widget_destroy(settingsModal);
            pumpMainLoopMs(20);

            if (control->getScheduler()) {
                control->getScheduler()->stop();
            }
            if (BoardView* mainBoard = win->getMainBoard()) {
                mainBoard->clearSelection();
            }
            if (GtkSettings* gtkSettings = gtk_widget_get_settings(win->getWindow())) {
                g_signal_handlers_disconnect_matched(gtkSettings, G_SIGNAL_MATCH_DATA, 0, 0, nullptr, nullptr,
                                                     win.get());
            }
            gtk_widget_hide(win->getWindow());
            win.reset();
            control.reset();
            pumpMainLoopMs(20);
        }
    }
};

TEST_F(WelcomeScreenTest, lifecycleThemeCardsAndWorkspaceFlow) {}
