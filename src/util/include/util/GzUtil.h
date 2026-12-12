/*
 * Sersif Board
 *
 * Gzip Helper
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <string>  // for string

#include <zlib.h>  // for gzFile

#include "filesystem.h"  // for path

class GzUtil {
private:
    GzUtil();
    virtual ~GzUtil();

public:
    static gzFile openPath(const fs::path& path, const std::string& flags);
};
