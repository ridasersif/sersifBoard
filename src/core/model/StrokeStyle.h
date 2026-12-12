/*
 * Sersif Board
 *
 * Definition for StrokeStyles
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <string>  // for string

#include "LineStyle.h"  // for LineStyle

namespace StrokeStyle {
/** Parse LineStyle from string.
 *
 * @return LineStyle deserialized from string
 */
LineStyle parseStyle(const std::string& style);
/** Convert a LineStyle to a string.
 *
 * @param style to be serialized
 * @return string containing serialized version of LineStyle
 */
std::string formatStyle(const LineStyle& style);
}  // namespace StrokeStyle
