/*
 * Sersif Board
 *
 * A submenu
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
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
