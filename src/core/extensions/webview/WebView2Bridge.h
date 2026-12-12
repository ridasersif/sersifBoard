/*
 * Sersif Board
 *
 * Windows transparent WebView2 + DirectComposition bridge on an owned
 * WS_EX_NOREDIRECTIONBITMAP borderless popup HWND.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include "INativeWebView.h"

#ifdef _WIN32

#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "LocalAssetResolver.h"
#include "WebView2Compat.h"

struct IDCompositionDevice;
struct IDCompositionTarget;
struct IDCompositionVisual;

namespace srb::webview {

class WebView2Bridge final : public INativeWebView {
public:
    WebView2Bridge();
    ~WebView2Bridge() override;

    WebView2Bridge(const WebView2Bridge&) = delete;
    WebView2Bridge& operator=(const WebView2Bridge&) = delete;

    bool initialize(uintptr_t ownerWindowHandle, const fs::path& userDataDir, const std::string& extensionId,
                    const fs::path& extensionRoot, const std::vector<fs::path>& localResourceRoots,
                    bool networkAllowed, const WebViewThemeVars& theme, WebViewHostCallbacks callbacks,
                    std::string* errorOut) override;

    void navigate(const std::string& sersifExtUri) override;
    void setBoundsScreen(int x, int y, int width, int height) override;
    void setClipRegion(int localX, int localY, int width, int height) override;
    void clearClipRegion() override;
    void setVisible(bool visible) override;
    [[nodiscard]] bool isVisible() const override;
    void postMessageToWeb(std::string_view jsonOrText) override;
    void updateThemeVars(const WebViewThemeVars& theme) override;
    void destroy() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};

}  // namespace srb::webview

#endif  // _WIN32
