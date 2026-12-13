/*
 * Sersif Board
 *
 * Copyright (C) 2026 Rida Sersif
 */
#pragma once

#include <gio/gio.h>

#include "util/raii/GObjectSPtr.h"

using ActionRef = srb::util::GObjectSPtr<GSimpleAction>;
