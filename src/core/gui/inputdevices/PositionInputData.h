/*
 * Sersif Board
 *
 * Base class for device input handling
 * Data to do an input
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <gdk/gdk.h>  // for GdkModifierType
#include <glib.h>     // for guint32

#include "DeviceId.h"

class PositionInputData {
public:
    bool isShiftDown() const;
    bool isControlDown() const;
    bool isAltDown() const;

public:
    double x;  ///< in pixel coordinates, relative to the page's upper-left corner
    double y;  ///< in pixel coordinates, relative to the page's upper-left corner
    double pressure;
    double tiltX{0.0};
    double tiltY{0.0};
    bool hasTilt{false};
    guint32 timestamp;
    DeviceId deviceId;

    /**
     * State flags from GDKevent (Shift down etc.)
     */
    GdkModifierType state;
};
