/*
 * Sersif Board
 *
 * This file is part of the Sersif Board UnitTests
 *
 * Copyright (C) 2026 Rida Sersif
 */

#include <algorithm>
#include <fstream>
#include <string>
#include <system_error>
#include <vector>

#include <gtest/gtest.h>

#include "control/WorkspaceManager.h"
#include "control/settings/Settings.h"
#include "util/PathUtil.h"
#include "util/StringUtils.h"

#include "filesystem.h"

namespace {

struct TempDirGuard {
    fs::path path;
    ~TempDirGuard() {
        std::error_code ec;
        fs::remove_all(path, ec);
    }
};

std::string pathToUtf8(const fs::path& p) {
    auto u8 = p.u8string();
    auto sv = char_cast(u8);
    return std::string(sv.data(), sv.size());
}

void touchFile(const fs::path& filePath, const std::string& content = "") {
    std::ofstream ofs(filePath, std::ios::binary | std::ios::trunc);
    ASSERT_TRUE(ofs.is_open()) << "Failed to create test file: " << filePath;
    if (!content.empty()) {
        ofs << content;
    }
}

}  // namespace

TEST(WorkspaceManagerTest, resolveStartupRouteDirectFileBypass) {
    const fs::path tempRoot = Util::getTmpDirSubfolder("ws_mgr_direct_file");
    TempDirGuard dirGuard{tempRoot};
    std::error_code ec;
    fs::create_directories(tempRoot, ec);

    const fs::path settingsPath = tempRoot / "settings.xml";
    const fs::path srbFile = tempRoot / "lesson.srb";
    const fs::path pdfFile = tempRoot / "exam.pdf";

    // Cold settings + .srb file -> DIRECT_FILE
    {
        Settings settings(settingsPath);
        const StartupRoute route = WorkspaceManager::resolveStartupRoute(srbFile, settings);
        EXPECT_EQ(route.destination, StartupDestination::DIRECT_FILE);
        EXPECT_EQ(route.filePath, srbFile);
        EXPECT_TRUE(route.workspacePath.empty());
        EXPECT_FALSE(route.staleWorkspaceCleared);
    }

    // Auto-open enabled with stale workspace + .pdf file -> CLI file still wins without clearing workspace
    {
        const fs::path missingWs = tempRoot / "MissingWorkspace";
        Settings settings(settingsPath);
        settings.transactionStart();
        settings.setSersifWorkspaceFolder(pathToUtf8(missingWs));
        settings.setHasSelectedWorkspace(true);
        settings.setAutoOpenLastWorkspace(true);
        settings.transactionEnd();

        const StartupRoute route = WorkspaceManager::resolveStartupRoute(pdfFile, settings);
        EXPECT_EQ(route.destination, StartupDestination::DIRECT_FILE);
        EXPECT_EQ(route.filePath, pdfFile);
        EXPECT_TRUE(route.workspacePath.empty());
        EXPECT_FALSE(route.staleWorkspaceCleared);
        EXPECT_TRUE(settings.hasSelectedWorkspace());
    }
}

TEST(WorkspaceManagerTest, resolveStartupRouteValidAutoOpenWorkspace) {
    const fs::path tempRoot = Util::getTmpDirSubfolder("ws_mgr_auto_open");
    TempDirGuard dirGuard{tempRoot};
    std::error_code ec;
    fs::create_directories(tempRoot, ec);

    const fs::path wsDir = tempRoot / "MathStudio";
    fs::create_directories(wsDir, ec);
    ASSERT_TRUE(fs::is_directory(wsDir));

    Settings settings(tempRoot / "settings.xml");
    settings.transactionStart();
    settings.setSersifWorkspaceFolder(pathToUtf8(wsDir));
    settings.setHasSelectedWorkspace(true);
    settings.setAutoOpenLastWorkspace(true);
    settings.transactionEnd();

    const StartupRoute route = WorkspaceManager::resolveStartupRoute(fs::path{}, settings);
    EXPECT_EQ(route.destination, StartupDestination::AUTO_OPEN_WORKSPACE);
    EXPECT_TRUE(route.filePath.empty());
    EXPECT_EQ(route.workspacePath, wsDir);
    EXPECT_FALSE(route.staleWorkspaceCleared);
    EXPECT_TRUE(settings.hasSelectedWorkspace());
}

TEST(WorkspaceManagerTest, resolveStartupRouteMissingAutoOpenFallbackAndCleanup) {
    const fs::path tempRoot = Util::getTmpDirSubfolder("ws_mgr_missing_auto_open");
    TempDirGuard dirGuard{tempRoot};
    std::error_code ec;
    fs::create_directories(tempRoot, ec);

    const fs::path validOtherWs = tempRoot / "ValidOther";
    const fs::path missingWs = tempRoot / "DeletedWorkspace";
    fs::create_directories(validOtherWs, ec);
    ASSERT_TRUE(fs::is_directory(validOtherWs));
    ASSERT_FALSE(fs::exists(missingWs));

    const std::string validOtherUtf8 = pathToUtf8(validOtherWs);
    const std::string missingUtf8 = pathToUtf8(missingWs);

    // 1. Missing directory
    {
        Settings settings(tempRoot / "settings_missing_dir.xml");
        settings.transactionStart();
        settings.addRecentWorkspace(validOtherUtf8);
        settings.addRecentWorkspace(missingUtf8);
        settings.setSersifWorkspaceFolder(missingUtf8);
        settings.setHasSelectedWorkspace(true);
        settings.setAutoOpenLastWorkspace(true);
        settings.transactionEnd();

        const StartupRoute route = WorkspaceManager::resolveStartupRoute(fs::path{}, settings);
        EXPECT_EQ(route.destination, StartupDestination::WELCOME_SCREEN);
        EXPECT_TRUE(route.filePath.empty());
        EXPECT_TRUE(route.workspacePath.empty());
        EXPECT_TRUE(route.staleWorkspaceCleared);
        EXPECT_FALSE(settings.hasSelectedWorkspace());

        const auto recent = settings.getRecentWorkspaces();
        ASSERT_EQ(recent.size(), 1U);
        EXPECT_EQ(recent[0], validOtherUtf8);
    }

    // 2. Path pointing to a regular file instead of a directory
    {
        const fs::path fileNotDir = tempRoot / "not_a_directory.txt";
        touchFile(fileNotDir, "hello");
        const std::string fileNotDirUtf8 = pathToUtf8(fileNotDir);

        Settings settings(tempRoot / "settings_file_ws.xml");
        settings.transactionStart();
        settings.addRecentWorkspace(validOtherUtf8);
        settings.addRecentWorkspace(fileNotDirUtf8);
        settings.setSersifWorkspaceFolder(fileNotDirUtf8);
        settings.setHasSelectedWorkspace(true);
        settings.setAutoOpenLastWorkspace(true);
        settings.transactionEnd();

        const StartupRoute route = WorkspaceManager::resolveStartupRoute(fs::path{}, settings);
        EXPECT_EQ(route.destination, StartupDestination::WELCOME_SCREEN);
        EXPECT_TRUE(route.filePath.empty());
        EXPECT_TRUE(route.workspacePath.empty());
        EXPECT_TRUE(route.staleWorkspaceCleared);
        EXPECT_FALSE(settings.hasSelectedWorkspace());

        const auto recent = settings.getRecentWorkspaces();
        ASSERT_EQ(recent.size(), 1U);
        EXPECT_EQ(recent[0], validOtherUtf8);
    }
}

TEST(WorkspaceManagerTest, resolveStartupRouteColdStartAndAutoOpenDisabled) {
    const fs::path tempRoot = Util::getTmpDirSubfolder("ws_mgr_cold_start");
    TempDirGuard dirGuard{tempRoot};
    std::error_code ec;
    fs::create_directories(tempRoot, ec);

    const fs::path wsDir = tempRoot / "Physics";
    fs::create_directories(wsDir, ec);

    // 1. Fresh default settings -> WELCOME_SCREEN, staleWorkspaceCleared == false
    {
        Settings settings(tempRoot / "settings_cold.xml");
        const StartupRoute route = WorkspaceManager::resolveStartupRoute(fs::path{}, settings);
        EXPECT_EQ(route.destination, StartupDestination::WELCOME_SCREEN);
        EXPECT_TRUE(route.filePath.empty());
        EXPECT_TRUE(route.workspacePath.empty());
        EXPECT_FALSE(route.staleWorkspaceCleared);
    }

    // 2. Selected workspace exists, but auto-open is off -> WELCOME_SCREEN, preserves selection
    {
        Settings settings(tempRoot / "settings_no_auto.xml");
        settings.transactionStart();
        settings.setSersifWorkspaceFolder(pathToUtf8(wsDir));
        settings.setHasSelectedWorkspace(true);
        settings.setAutoOpenLastWorkspace(false);
        settings.transactionEnd();

        const StartupRoute route = WorkspaceManager::resolveStartupRoute(fs::path{}, settings);
        EXPECT_EQ(route.destination, StartupDestination::WELCOME_SCREEN);
        EXPECT_FALSE(route.staleWorkspaceCleared);
        EXPECT_TRUE(settings.hasSelectedWorkspace());
    }

    // 3. Auto-open enabled, but no workspace explicitly selected -> WELCOME_SCREEN, no stale clear
    {
        Settings settings(tempRoot / "settings_unselected.xml");
        settings.transactionStart();
        settings.setSersifWorkspaceFolder(pathToUtf8(tempRoot / "NonExistent"));
        settings.setHasSelectedWorkspace(false);
        settings.setAutoOpenLastWorkspace(true);
        settings.transactionEnd();

        const StartupRoute route = WorkspaceManager::resolveStartupRoute(fs::path{}, settings);
        EXPECT_EQ(route.destination, StartupDestination::WELCOME_SCREEN);
        EXPECT_FALSE(route.staleWorkspaceCleared);
    }
}

TEST(WorkspaceManagerTest, isWorkspaceFolderEmptyHandlesMissingFilesMetadataAndContent) {
    const fs::path tempRoot = Util::getTmpDirSubfolder("ws_mgr_empty_check");
    TempDirGuard dirGuard{tempRoot};
    std::error_code ec;
    fs::create_directories(tempRoot, ec);

    // Missing path -> false
    const fs::path missingPath = tempRoot / "DoesNotExist";
    EXPECT_FALSE(WorkspaceManager::isValidWorkspaceFolder(missingPath));
    EXPECT_FALSE(WorkspaceManager::isWorkspaceFolderEmpty(missingPath));

    // Regular file -> false
    const fs::path regularFile = tempRoot / "plain_file.srb";
    touchFile(regularFile, "data");
    EXPECT_FALSE(WorkspaceManager::isValidWorkspaceFolder(regularFile));
    EXPECT_FALSE(WorkspaceManager::isWorkspaceFolderEmpty(regularFile));

    // Truly empty directory -> true
    const fs::path emptyDir = tempRoot / "TrulyEmpty";
    fs::create_directories(emptyDir, ec);
    EXPECT_TRUE(WorkspaceManager::isValidWorkspaceFolder(emptyDir));
    EXPECT_TRUE(WorkspaceManager::isWorkspaceFolderEmpty(emptyDir));

    // Directory containing only dotfiles / OS metadata files -> true
    const fs::path metaOnlyDir = tempRoot / "MetadataOnly";
    fs::create_directories(metaOnlyDir, ec);
    touchFile(metaOnlyDir / ".gitkeep");
    touchFile(metaOnlyDir / ".DS_Store");
    touchFile(metaOnlyDir / "desktop.ini");
    touchFile(metaOnlyDir / "Thumbs.db");
    EXPECT_TRUE(WorkspaceManager::isWorkspaceFolderEmpty(metaOnlyDir));

    // Directory with a normal file -> false
    const fs::path withFileDir = tempRoot / "WithNormalFile";
    fs::create_directories(withFileDir, ec);
    touchFile(withFileDir / ".gitkeep");
    touchFile(withFileDir / "Board_1.srb", "content");
    EXPECT_FALSE(WorkspaceManager::isWorkspaceFolderEmpty(withFileDir));

    // Directory with a normal subfolder -> false
    const fs::path withSubdir = tempRoot / "WithSubdir";
    fs::create_directories(withSubdir / "Courses", ec);
    EXPECT_FALSE(WorkspaceManager::isWorkspaceFolderEmpty(withSubdir));
}

TEST(WorkspaceManagerTest, createStarterWorkspaceLayoutCreatesFoldersIdempotentlyAndValidates) {
    const std::vector<std::string> expectedFolders = {"Courses", "Exercises", "Exams", "Quick Notes"};
    EXPECT_EQ(WorkspaceManager::getStarterFolderNames(), expectedFolders);

    const fs::path tempRoot = Util::getTmpDirSubfolder("ws_mgr_starter_layout");
    TempDirGuard dirGuard{tempRoot};
    std::error_code ec;
    fs::create_directories(tempRoot, ec);

    // Invalid missing folder -> false with error
    {
        std::string err;
        EXPECT_FALSE(WorkspaceManager::createStarterWorkspaceLayout(tempRoot / "MissingDir", &err));
        EXPECT_FALSE(err.empty());
    }

    // Invalid regular file path -> false with error
    {
        const fs::path regularFile = tempRoot / "not_a_dir.txt";
        touchFile(regularFile, "abc");
        std::string err;
        EXPECT_FALSE(WorkspaceManager::createStarterWorkspaceLayout(regularFile, &err));
        EXPECT_FALSE(err.empty());
    }

    // Valid empty directory -> creates all 4 starter folders
    const fs::path workspace = tempRoot / "TeacherWorkspace";
    fs::create_directories(workspace, ec);
    ASSERT_TRUE(fs::is_directory(workspace));

    {
        std::string err = "should-be-cleared-or-unused";
        EXPECT_TRUE(WorkspaceManager::createStarterWorkspaceLayout(workspace, &err));
        for (const auto& name: expectedFolders) {
            EXPECT_TRUE(fs::is_directory(workspace / name)) << "Missing starter folder: " << name;
        }
        EXPECT_FALSE(WorkspaceManager::isWorkspaceFolderEmpty(workspace));
    }

    // Add a user file in Courses and re-run -> idempotent & preserves existing content
    const fs::path existingNote = workspace / "Courses" / "Chapter1.srb";
    touchFile(existingNote, "preserved-content");

    EXPECT_TRUE(WorkspaceManager::createStarterWorkspaceLayout(workspace));
    for (const auto& name: expectedFolders) {
        EXPECT_TRUE(fs::is_directory(workspace / name));
    }
    EXPECT_TRUE(fs::is_regular_file(existingNote));
}
