/*
 * Sersif Board
 *
 * [Header description]
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <ostream>

#include <gdk/gdk.h>

#include "InputEvents.h"

namespace srb::input {
void printEvent(std::ostream& str, const InputEvent& e, guint32 timeRef);
void printGdkEvent(std::ostream& str, GdkEvent* e, guint32 timeRef);
};  // namespace srb::input
