/*
 * Sersif Board
 *
 * Docked Right-Hand Sersif AI Assistant Preview Panel
 *
 * @author Sersif Académie
 * @license GNU GPLv2 or later
 */

#pragma once

#include <functional>
#include <string>

#include <gtk/gtk.h>

#include "util/raii/GObjectSPtr.h"

class Control;

class SersifAiPanel {
public:
    SersifAiPanel(Control* control, std::function<void()> onCloseRequested);
    ~SersifAiPanel();

    GtkWidget* getWidget() const;
    void focusInput();

private:
    void buildUi();
    GtkWidget* buildWelcomeSection();
    GtkWidget* buildToolPreviewPage(const char* badge, const char* title, const char* desc,
                                    const char* const* chipLabels, const char* const* chipPrompts, int count);
    void switchTab(int idx);
    void sendUserPrompt(const std::string& promptText);
    void appendBubble(bool fromUser, const std::string& header, const std::string& body);
    void resetConversation();
    std::string buildMockReply(const std::string& prompt) const;

private:
    Control* control = nullptr;
    std::function<void()> onCloseRequested;

    xoj::util::WidgetSPtr rootWidget;
    GtkWidget* modeStack = nullptr;
    GtkWidget* tabBtns[4]{};
    GtkWidget* welcomeBox = nullptr;
    GtkWidget* chatHistoryBox = nullptr;
    GtkWidget* resetChatBtn = nullptr;
    GtkWidget* chatScroll = nullptr;
    GtkWidget* promptEntry = nullptr;
};
