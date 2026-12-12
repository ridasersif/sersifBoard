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

class IntAttribute: public XMLAttribute {
public:
    IntAttribute(const char8_t* name, int value);
    ~IntAttribute() override;

public:
    void writeOut(OutputStream* out) override;

private:
    int value;
};
