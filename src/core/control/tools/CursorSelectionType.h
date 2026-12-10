/*
 * Sersif Board
 *
 * The cursor types for selections
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

enum CursorSelectionType {
    CURSOR_SELECTION_NONE = 0,
    // Inside the selection
    CURSOR_SELECTION_MOVE = 1,

    // Edges
    CURSOR_SELECTION_TOP_LEFT,
    CURSOR_SELECTION_TOP_RIGHT,
    CURSOR_SELECTION_BOTTOM_LEFT,
    CURSOR_SELECTION_BOTTOM_RIGHT,

    // Sides
    CURSOR_SELECTION_LEFT,
    CURSOR_SELECTION_RIGHT,
    CURSOR_SELECTION_TOP,
    CURSOR_SELECTION_BOTTOM,
    CURSOR_SELECTION_ROTATE,
    CURSOR_SELECTION_DELETE
};
