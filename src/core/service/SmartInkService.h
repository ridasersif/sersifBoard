/*
 * Sersif Board
 *
 * SmartInkService: Asynchronous handwriting & math recognition (AI Vision + Windows Ink),
 * spellcheck & grammar correction, open-source geometric shape beautification,
 * harmonious colors, and custom font loading.
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "filesystem.h"

class Control;

namespace sersif::service {

enum class SmartInkScope { Selection, CurrentPage, AllPages };

struct SmartInkConfig {
    std::string fontName = "Caveat";     // Bundled realistic handwriting font
    double fontSize = 0.0;               // 0 = Auto-fit from uniform page median height
    std::string language = "fr-FR";      // "fr-FR", "en-US", "auto"
    std::string colorMode = "preserve";  // "preserve", "harmonize", "fixed"
    uint32_t fixedColor = 0x38bdf8U;
    bool fixSpelling = true;
    bool beautifyShapes = true;
    bool alignLines = true;

    // AI Vision engine settings for high-accuracy math, numbers, symbols & French grammar
    std::string engineMode = "gemini";   // "gemini", "ollama", "openai", "offline"
    std::string apiKey = "";
    std::string apiEndpoint = "";
    std::string modelName = "gemini-2.5-flash";
};

struct SmartInkResult {
    bool ok = false;
    size_t pagesProcessed = 0;
    size_t textLinesConverted = 0;
    size_t shapesBeautified = 0;
    size_t spellingFixes = 0;
    bool usedAiVision = false;
    std::string summaryMessage;
    std::string errorMessage;
};

class SmartInkService {
public:
    static SmartInkConfig loadConfig();
    static bool saveConfig(const SmartInkConfig& cfg);
    static fs::path getConfigFilePath();

    /**
     * Registers bundled .ttf / .otf fonts inside dir into both Win32 GDI & Fontconfig
     * so Pango/Cairo/Xournal++ Text elements can render handwriting fonts immediately.
     */
    static size_t registerFontDirectory(const fs::path& dir);

    /**
     * Lists bundled + notable handwriting fonts registered from plugins.
     */
    static std::vector<std::string> getRecommendedHandwritingFonts();

    /**
     * Captures strokes cleanly on the GTK main thread, runs recognition + spellcheck +
     * shape beautification in a background worker thread, then applies undoable updates
     * on the GTK main thread without ever freezing the whiteboard.
     */
    static void beautifyAsync(Control* control, SmartInkScope scope, const SmartInkConfig& cfg,
                              std::function<void(SmartInkResult)> callback);
};

}  // namespace sersif::service
