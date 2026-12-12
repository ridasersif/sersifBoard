/*
 * Sersif Board
 *
 * XML Writer helper class
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <vector>  // for vector

#include "Attribute.h"  // for XMLAttribute

class OutputStream;


class DoubleArrayAttribute: public XMLAttribute {
public:
    DoubleArrayAttribute(const char8_t* name, std::vector<double>&& values);
    ~DoubleArrayAttribute() override;

public:
    void writeOut(OutputStream* out) override;

private:
    std::vector<double> values;
};
