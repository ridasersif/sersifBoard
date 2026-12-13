/*
 * Sersif Board
 *
 * Binary encoded serialized stream
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include "ObjectEncoding.h"

class BinObjectEncoding: public ObjectEncoding {
public:
    BinObjectEncoding();
    ~BinObjectEncoding() override;

public:
    void addData(const void* data, size_t len) override;

private:
};
