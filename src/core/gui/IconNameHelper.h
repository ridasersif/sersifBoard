/*
 * Sersif Board
 *
 * Helper which allows to switch between Sersif Board icons and stock icons
 *
 * Copyright (C) 2026 Rida Sersif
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
