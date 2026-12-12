/*
 * Sersif Board
 *
 * Cross-platform native WebView interface for interactive extension overlays.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "filesystem.h"

namespace srb::webview {

struct WebViewThemeVars {
    std::string bg = "#141C29";
    std::string surface = "#182231";
    std::string text = "#F1F5F9";
    std::string accent = "#0189F9";
    std::string border = "#2A374B";
    std::string locale = "en";
    bool isLight = false;
    bool rtl = false;
};

struct WebViewHostCallbacks {
    std::function<void(std::string_view jsonMsg)> onWebMessage;
    std::function<void(int dx, int dy)> onMoveBy;
    std::function<void(int dw, int dh)> onResizeBy;
    std::function<void()> onCloseRequested;
    std::function<void(std::string_view kind, std::string_view data, double width, double height,
                       std::string_view metadata)>
            onInsertToBoard;
    std::function<void(uint32_t vkKey, bool ctrl, bool shift, bool alt)> onAcceleratorKey;
    std::function<void(std::string_view errorMsg)> onRuntimeUnavailable;
};

class INativeWebView {
public:
    virtual ~INativeWebView() = default;

    virtual bool initialize(uintptr_t ownerWindowHandle, const fs::path& userDataDir, const std::string& extensionId,
                            const fs::path& extensionRoot, const std::vector<fs::path>& localResourceRoots,
                            bool networkAllowed, const WebViewThemeVars& theme, WebViewHostCallbacks callbacks,
                            std::string* errorOut) = 0;

    virtual void navigate(const std::string& sersifExtUri) = 0;
    virtual void setBoundsScreen(int x, int y, int width, int height) = 0;
    virtual void setClipRegion(int localX, int localY, int width, int height) {
        (void)localX;
        (void)localY;
        (void)width;
        (void)height;
    }
    virtual void clearClipRegion() {}
    virtual void setVisible(bool visible) = 0;
    [[nodiscard]] virtual bool isVisible() const = 0;
    virtual void postMessageToWeb(std::string_view jsonOrText) = 0;
    virtual void updateThemeVars(const WebViewThemeVars& theme) = 0;
    virtual void destroy() = 0;
};

[[nodiscard]] std::unique_ptr<INativeWebView> createNativeWebView();

}  // namespace srb::webview
