/*
 * Sersif Board
 *
 * Declarative UI Renderer: builds native theme-aware GTK3 widgets from
 * JSON UI trees emitted by language-agnostic extensions, with strict XML
 * escaping (g_markup_escape_text) and safe non-Turing-complete when-guards.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <functional>
#include <map>
#include <string>
#include <string_view>

#include <gtk/gtk.h>

#include "util/JsonValue.h"

namespace srb::ext {

using DeclarativeEventCallback =
        std::function<void(const std::string& componentId, const std::string& eventName, const srb::json::JsonValue& val)>;

class DeclarativeUiRenderer {
public:
    /**
     * Build a GTK3 widget hierarchy from a Declarative UI JSON document (`{ version, state, root }`)
     * or a direct node object (`{ type, ... }`).
     * Returns nullptr if the JSON schema is invalid.
     */
    static GtkWidget* buildWidgetTree(const srb::json::JsonValue& docOrNode, DeclarativeEventCallback onEvent);

    /**
     * Escape plain/markdown text safely for Pango markup using g_markup_escape_text().
     */
    [[nodiscard]] static std::string markdownToSafePangoMarkup(std::string_view markdown);
};

}  // namespace srb::ext
