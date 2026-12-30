/*
 * Sersif Board
 *
 * Welcome & Workspace Start Screen overlay mounted inside MainWindow's canvas overlay
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <string>

#include <gtk/gtk.h>

class Control;
class MainWindow;

class WelcomeScreen {
public:
    WelcomeScreen(MainWindow* mainWindow, GtkOverlay* overlay, Control* control);
    ~WelcomeScreen();

    WelcomeScreen(const WelcomeScreen&) = delete;
    WelcomeScreen& operator=(const WelcomeScreen&) = delete;

    void show();
    void hide();
    bool isVisible() const;
    bool isDismissible() const;
    void refresh();
    void showStatusNotice(const std::string& message);

    GtkWidget* getWidget() const { return rootBox; }

private:
    void buildUi();
    void refreshWorkspaceCards();

    MainWindow* mainWindow = nullptr;
    GtkOverlay* overlay = nullptr;
    Control* control = nullptr;

    GtkWidget* rootBox = nullptr;
    GtkWidget* backBtn = nullptr;
    GtkWidget* primaryBtn = nullptr;
    GtkWidget* noticeBox = nullptr;
    GtkWidget* noticeLbl = nullptr;
    GtkWidget* workspacesListBox = nullptr;
    GtkWidget* showMoreBtn = nullptr;
    GtkWidget* autoOpenCheck = nullptr;

    bool showAllWorkspaces = false;
    bool updatingUi = false;
    std::string statusNoticeText;
};
