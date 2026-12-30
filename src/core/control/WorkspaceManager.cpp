/*
 * Sersif Board
 *
 * Workspace startup routing and folder layout helpers
 *
 * Copyright (C) 2026 Rida Sersif
 *
 */

#include "WorkspaceManager.h"

#include <system_error>  // for error_code

#include "control/settings/Settings.h"  // for Settings
#include "util/StringUtils.h"           // for toLowerCase
#include "util/utf8_view.h"             // for utf8

namespace WorkspaceManager {

bool isValidWorkspaceFolder(const fs::path& folder) {
    if (folder.empty()) {
        return false;
    }
    std::error_code ec;
    return fs::exists(folder, ec) && !ec && fs::is_directory(folder, ec) && !ec;
}

bool isWorkspaceFolderEmpty(const fs::path& folder) {
    if (!isValidWorkspaceFolder(folder)) {
        return false;
    }

    std::error_code ec;
    fs::directory_iterator it(folder, fs::directory_options::skip_permission_denied, ec);
    if (ec) {
        return false;
    }

    for (const fs::directory_iterator end; it != end; it.increment(ec)) {
        if (ec) {
            return false;
        }
        const auto u8Name = it->path().filename().u8string();
        const std::string name(reinterpret_cast<const char*>(u8Name.data()), u8Name.size());
        if (name.empty()) {
            continue;
        }
        if (name.front() == '.') {
            continue;
        }
        const std::string lower = StringUtils::toLowerCase(name);
        if (lower == "desktop.ini" || lower == "thumbs.db") {
            continue;
        }
        return false;
    }

    if (ec) {
        return false;
    }

    return true;
}

std::vector<std::string> getStarterFolderNames() { return {"Courses", "Exercises", "Exams", "Quick Notes"}; }

bool createStarterWorkspaceLayout(const fs::path& folder, std::string* errorOut) {
    if (!isValidWorkspaceFolder(folder)) {
        if (errorOut != nullptr) {
            *errorOut = "Selected workspace folder does not exist or is not a directory.";
        }
        return false;
    }

    for (const auto& name: getStarterFolderNames()) {
        std::error_code ec;
        const fs::path target = folder / fs::path(srb::util::utf8(name));
        fs::create_directories(target, ec);
        if (ec || !fs::is_directory(target, ec) || ec) {
            if (errorOut != nullptr) {
                *errorOut = ec ? ec.message() : "Failed to create starter folder: " + name;
            }
            return false;
        }
    }

    return true;
}

StartupRoute resolveStartupRoute(const fs::path& cliFile, Settings& settings) {
    if (!cliFile.empty()) {
        return StartupRoute{StartupDestination::DIRECT_FILE, cliFile, {}, false};
    }

    if (settings.isAutoOpenLastWorkspace() && settings.hasSelectedWorkspace()) {
        const std::string& wsStr = settings.getSersifWorkspaceFolder();
        const fs::path wsPath(srb::util::utf8(wsStr));
        if (isValidWorkspaceFolder(wsPath)) {
            return StartupRoute{StartupDestination::AUTO_OPEN_WORKSPACE, {}, wsPath, false};
        }

        settings.setHasSelectedWorkspace(false);
        settings.removeRecentWorkspace(wsStr);
        return StartupRoute{StartupDestination::WELCOME_SCREEN, {}, {}, true};
    }

    return StartupRoute{StartupDestination::WELCOME_SCREEN, {}, {}, false};
}

}  // namespace WorkspaceManager
