/*
 * Sersif Board
 *
 * Handles the SersifCursor
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstdint>
#include <optional>

#include <gdk/gdk.h>  // for GdkCursor
#include <glib.h>     // for guint

#include "control/ToolEnums.h"                  // for ToolType
#include "control/settings/SettingsEnums.h"     // for StylusCursorType, EraserVisibility
#include "control/tools/CursorSelectionType.h"  // for CursorSelectionType
#include "gui/inputdevices/InputEvents.h"       // for InputDeviceClass, INP...
#include "util/Color.h"                         // for Color

class Control;

class SersifCursor {
public:
    SersifCursor(Control* control);
    virtual ~SersifCursor();

    void setCursorBusy(bool busy);
    void updateCursor();

    void setMouseSelectionType(CursorSelectionType selectionType);

    void setMouseDown(bool mouseDown);
    inline bool isMouseDown() const { return this->mouseDown; }
    void setInvisible(bool invisible);
    void setInsidePage(bool insidePage);
    void setIsLinkHighlighted(bool higlighted);
    void activateDrawDirCursor(bool enable, bool shift = false, bool ctrl = false);
    void setInputDeviceClass(InputDeviceClass inputDevice);
    void setRotationAngle(double angle);
    void setMirror(bool mirror);

private:
    void setCursor(guint id);

    GdkCursor* getPenCursor();

    GdkCursor* getEraserCursor();
    GdkCursor* getHighlighterCursor();
    GdkCursor* getResizeCursor(double deltaAngle);

    GdkCursor* createHighlighterOrPenCursor(double alpha);
    GdkCursor* createCustomDrawDirCursor(int size, bool shift, bool ctrl);

private:
    InputDeviceClass inputDevice = INPUT_DEVICE_MOUSE;

    Control* control = nullptr;
    bool busy = false;
    bool insidePage = false;
    CursorSelectionType selectionType = CURSOR_SELECTION_NONE;

    bool mouseDown = false;
    bool invisible = false;
    bool linkHighlighted = false;

    // One shot drawDir custom cursor -drawn instead of pen/stylus then cleared.
    bool drawDirActive = false;
    bool drawDirShift = false;
    bool drawDirCtrl = false;

    // avoid re-assigning same cursor
    guint currentCursor = 0;         // enum AVAILABLECURSORS
    uint64_t currentCursorFlavour{};  // for different flavours of a cursor (i.e. drawdir, pen and highlighter custom
                                     // cursors)

    bool dirty = true;
    std::optional<bool> lastBusy;

    struct CachedCursorState {
        ToolType toolType = TOOL_NONE;
        Color color{0U};
        double thickness = -1.0;
        double zoom = -1.0;
        StylusCursorType stylusCursorType = STYLUS_CURSOR_DOT;
        bool highlightPosition = false;
        EraserVisibility eraserVisibility = ERASER_VISIBILITY_ALWAYS;
        bool recolorizeMainView = false;
        Color highlightColor{0U};
        double highlightRadius = 0.0;
        Color highlightBorderColor{0U};
        double highlightBorderWidth = 0.0;
        bool initialized = false;
    } cachedState;

    // for resizing rotated/mirrored selections
    double angle = 0;
    bool mirror = false;
};
