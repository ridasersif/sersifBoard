/*
 * Sersif Board
 *
 * Hex encoded serialized stream
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include "ObjectEncoding.h"

class HexObjectEncoding: public ObjectEncoding {
public:
    HexObjectEncoding();
    ~HexObjectEncoding() override;

public:
    void addData(const void* data, size_t len) override;

private:
};
