/*
 * Sersif Board
 *
 * XML Writer helper class
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <string>  // for string

#include "Attribute.h"  // for XMLAttribute

class OutputStream;

class TextAttribute: public XMLAttribute {
public:
    TextAttribute(std::u8string name, std::u8string value);
    ~TextAttribute() override;

public:
    void writeOut(OutputStream* out) override;

private:
    std::u8string value;
};
