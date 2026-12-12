/*
 * Sersif Board
 *
 * get version info on various components and libraries
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */
#pragma once

#include <string>

namespace srb::util {
/// Get the running GDK backend (or nullptr if none)
const char* getGdkBackend();

/// Get a string "Sersif Board a.b.c + commit info"
std::string getSersifBoardVersion();

/// Get a string describing the OS
std::string getOsInfo();

/// Get a paragraph with all version info
std::string getVersionInfo();
};  // namespace srb::util
