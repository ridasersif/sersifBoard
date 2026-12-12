/*
 * Sersif Board
 *
 * Input stream for a gzipped file
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <zlib.h>

#include "util/InputStream.h"  // for InputStream

#include "filesystem.h"  // for path


namespace srb::util {

class GzInputStream final: public InputStream {
public:
    GzInputStream();
    GzInputStream(const fs::path& filepath);
    ~GzInputStream() override;

    int read(char* buffer, unsigned int len) noexcept override;
    void open(const fs::path& filepath);
    void close() override;

private:
    gzFile file;
};

}  // namespace srb::util
