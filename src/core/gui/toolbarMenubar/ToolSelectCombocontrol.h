/*
 * Sersif Board
 *
 * Part of the customizable toolbars
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */
#pragma once

#include <string>

#include "ComboToolButton.h"

class IconNameHelper;
class ActionDatabase;

class ToolSelectCombocontrol: public ComboToolButton {
public:
    ToolSelectCombocontrol(std::string id, IconNameHelper& icons, const ActionDatabase& db, bool hideAudio);
    ~ToolSelectCombocontrol() override = default;
};
