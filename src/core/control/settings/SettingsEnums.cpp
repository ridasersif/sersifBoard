#include "SettingsEnums.h"

#include <glib.h>  // for g_warning

#include "util/i18n.h"

auto stylusCursorTypeFromString(const std::string& stylusCursorTypeStr) -> StylusCursorType {
    if (stylusCursorTypeStr == "none") {
        return STYLUS_CURSOR_NONE;
    }
    if (stylusCursorTypeStr == "dot") {
        return STYLUS_CURSOR_DOT;
    }
    if (stylusCursorTypeStr == "big") {
        return STYLUS_CURSOR_BIG;
    }
    if (stylusCursorTypeStr == "arrow") {
        return STYLUS_CURSOR_ARROW;
    }
    g_warning("Settings::Unknown stylus cursor type: %s\n", stylusCursorTypeStr.c_str());
    return STYLUS_CURSOR_DOT;
}

auto eraserVisibilityFromString(const std::string& eraserVisibility) -> EraserVisibility {
    if (eraserVisibility == "never") {
        return ERASER_VISIBILITY_NEVER;
    }
    if (eraserVisibility == "always") {
        return ERASER_VISIBILITY_ALWAYS;
    }
    if (eraserVisibility == "hover") {
        return ERASER_VISIBILITY_HOVER;
    }
    if (eraserVisibility == "touch") {
        return ERASER_VISIBILITY_TOUCH;
    }
    g_warning("Settings::Unknown eraser visibility: %s\n", eraserVisibility.c_str());
    return ERASER_VISIBILITY_ALWAYS;
}

auto iconThemeFromString(const std::string& iconThemeStr) -> IconTheme {
    if (iconThemeStr == "iconsColor") {
        return ICON_THEME_COLOR;
    }
    if (iconThemeStr == "iconsLucide") {
        return ICON_THEME_LUCIDE;
    }
    if (iconThemeStr == "iconsEmoji") {
        return ICON_THEME_EMOJI;
    }
    g_warning("Settings::Unknown icon theme: %s\n", iconThemeStr.c_str());
    return ICON_THEME_EMOJI;
}

auto themeVariantFromString(const std::string& themeVariantStr) -> ThemeVariant {
    if (themeVariantStr == "useSystem") {
        return THEME_VARIANT_USE_SYSTEM;
    }
    if (themeVariantStr == "forceLight") {
        return THEME_VARIANT_FORCE_LIGHT;
    }
    if (themeVariantStr == "forceDark") {
        return THEME_VARIANT_FORCE_DARK;
    }
    g_warning("Settings::Unknown theme variant: %s\n", themeVariantStr.c_str());
    return THEME_VARIANT_USE_SYSTEM;
}

auto emptyLastPageAppendFromString(const std::string& str) -> EmptyLastPageAppendType {
    if (str == "disabled") {
        return EmptyLastPageAppendType::Disabled;
    }
    if (str == "onDrawOfLastPage") {
        return EmptyLastPageAppendType::OnDrawOfLastPage;
    }
    if (str == "onScrollOfLastPage") {
        return EmptyLastPageAppendType::OnScrollToEndOfLastPage;
    }

    g_warning("Settings::Unknown empty last page append type: %s\n", str.c_str());
    return EmptyLastPageAppendType::Disabled;
}

auto getSersifIconPacks() -> const std::vector<SersifIconPackMeta>& {
    static const std::vector<SersifIconPackMeta> packs = {
            {"emoji", N_("Fluent Emoji"), N_("Default"),
             N_("Vibrant glossy full-color emoji and studio icons")},
            {"apple", N_("Apple SF Pro"), N_("SF Style"),
             N_("Clean Apple SF Symbols-inspired geometric icons")},
            {"studio-color", N_("Studio Color"), N_("Duotone"),
             N_("Bold flat modern geometric vector icons with duotone fills")},
            {"monoline", N_("Minimal Line"), N_("Outline"),
             N_("Ultra-clean 2px technical blueprint outline icons")},
            {"playful-emoji", N_("Playful Emoji"), N_("Classroom"),
             N_("Warm classroom-friendly sticker and badge emoji icons")},
    };
    return packs;
}
