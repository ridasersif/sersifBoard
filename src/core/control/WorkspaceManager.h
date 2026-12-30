/*
 * Sersif Board
 *
 * Workspace startup routing and folder layout helpers
 *
 * Copyright (C) 2026 Rida Sersif
 *
 */

#pragma once

#include <string>  // for string
#include <vector>  // for vector

#include "filesystem.h"  // for path

class Settings;

enum class StartupDestination {
    DIRECT_FILE,          // CLI file (.srb, .pdf, .srbt, .png) passed -> bypass Welcome Screen
    AUTO_OPEN_WORKSPACE,  // autoOpenLastWorkspace && hasSelectedWorkspace && valid folder -> bypass Welcome Screen
    WELCOME_SCREEN        // Cold start / no explicit workspace / auto-open off / stale folder -> show Welcome Screen
};

struct StartupRoute {
    StartupDestination destination{StartupDestination::WELCOME_SCREEN};
    fs::path filePath;
    fs::path workspacePath;
    bool staleWorkspaceCleared{false};
};

namespace WorkspaceManager {
bool isValidWorkspaceFolder(const fs::path& folder);
bool isWorkspaceFolderEmpty(const fs::path& folder);
bool createStarterWorkspaceLayout(const fs::path& folder, std::string* errorOut = nullptr);
std::vector<std::string> getStarterFolderNames();
StartupRoute resolveStartupRoute(const fs::path& cliFile, Settings& settings);
}  // namespace WorkspaceManager
