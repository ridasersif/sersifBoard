/*
 * Sersif Board
 *
 * XML Writer helper class
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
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
