/*
 * Sersif Board
 *
 * Compat. layer for mapping old plugin action triggers to new actions
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include "config-features.h"  // for ENABLE_PLUGINS

#ifdef ENABLE_PLUGINS

#include <string_view>

class Control;

namespace ActionBackwardCompatibilityLayer {
/**
 * @brief Translates the old ActionType type to a new Action and fires it.
 * @param enabled Used for boolean actions only
 */
void actionPerformed(Control* ctrl, std::string_view type, bool enabled);
};  // namespace ActionBackwardCompatibilityLayer
#endif
