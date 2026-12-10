/*
 * Sersif Board
 *
 * Helper which allows to switch between Sersif Board icons and stock icons
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */
#pragma once

#include <string>

class Settings;

class IconNameHelper final {

public:
    IconNameHelper(Settings* settings);

protected:
    const Settings* settings;

public:
    std::string iconName(const char* icon) const;
};
