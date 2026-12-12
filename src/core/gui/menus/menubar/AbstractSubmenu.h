/*
 * Sersif Board
 *
 * A submenu
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include "util/raii/GObjectSPtr.h"

class Menubar;

class Submenu {
protected:
    Submenu() = default;
    ~Submenu() noexcept = default;

public:
    virtual void setDisabled(bool disabled) = 0;
    virtual void addToMenubar(Menubar& menubar) = 0;
};
