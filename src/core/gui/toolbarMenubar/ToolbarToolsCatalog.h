/*
 * Sersif Board
 *
 * Complete catalog of toolbar tools (visible and hidden/excluded)
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <string_view>
#include <vector>

class Settings;
class ToolbarData;

struct ToolbarToolMeta {
    const char* id;
    const char* categoryId;
    const char* categoryLabel;
    const char* displayName;
    const char* description;
    const char* iconName;
    const char* defaultToolbar;
    bool defaultExcluded;
    bool requiresAudio;
};

namespace ToolbarToolsCatalog {

const std::vector<ToolbarToolMeta>& getAllTools();

const ToolbarToolMeta* findTool(std::string_view id);

bool isDefaultExcludedTool(std::string_view toolId);

bool isToolVisibleOnToolbar(std::string_view toolId, const ToolbarData* activeToolbarData, const Settings* settings);

}  // namespace ToolbarToolsCatalog
