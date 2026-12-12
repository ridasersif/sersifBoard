/*
 * Sersif Board
 *
 * XML Writer helper class
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include "Attribute.h"  // for XMLAttribute

class OutputStream;


class DoubleAttribute: public XMLAttribute {
public:
    DoubleAttribute(const char8_t* name, double value);
    ~DoubleAttribute() override;

public:
    void writeOut(OutputStream* out) override;

private:
    double value;
};
