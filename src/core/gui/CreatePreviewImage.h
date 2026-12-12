/*
 * Sersif Board
 *
 * Helper function
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <gtk/gtk.h>  // for GtkWidget

class PageType;

namespace srb::helper {
constexpr auto PREVIEW_WIDTH = 100;
constexpr auto PREVIEW_HEIGHT = 141;
/**
 * @brief Create a GtkImage containing a miniature of the given (standard) page type
 *      The returned widget is a floating ref.
 */
auto createPreviewImage(const PageType& pt) -> GtkWidget*;
};  // namespace srb::helper
