/*
 * Sersif Board
 *
 * header for missing gdk4 functions (part of the gtk4 port)
 * will be removed later
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <gdk/gdk.h>

/*** GdkEvent ***/
GdkModifierType gdk_event_get_modifier_state(GdkEvent* event);

/*** GdkKeyEvent ***/
GdkModifierType gdk_key_event_get_consumed_modifiers(GdkEvent* event);
guint gdk_key_event_get_keyval(GdkEvent* event);
