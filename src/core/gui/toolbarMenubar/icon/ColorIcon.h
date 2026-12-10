/*
 * Sersif Board
 *
 * Icon for color buttons
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <optional>

#include <gdk-pixbuf/gdk-pixbuf.h>  // for GdkPixbuf
#include <gtk/gtk.h>                // for GtkWidget

#include "util/Color.h"  // for Color
#include "util/raii/GObjectSPtr.h"

namespace ColorIcon {
/**
 * @brief Create a new GtkImage with preview color
 * @return The pointer is a floating ref
 */
GtkWidget* newGtkImage(Color color, int size = 22, bool circle = true,
                       std::optional<Color> secondaryColor = std::nullopt);

/**
 * @brief Create a modern HiDPI chromatic color-wheel icon for custom color selection
 * @return The pointer is a floating ref
 */
GtkWidget* newColorWheelGtkImage(Color activeColor, int size = 20);

/**
 * @brief Create a new GdkPixbuf* with preview color
 */
srb::util::GObjectSPtr<GdkPixbuf> newGdkPixbuf(Color color, int size = 22, bool circle = true,
                                               std::optional<Color> secondaryColor = std::nullopt);
};  // namespace ColorIcon
