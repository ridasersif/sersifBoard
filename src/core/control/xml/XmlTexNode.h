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

#include <string>  // for string

#include "XmlNode.h"  // for XmlNode

class OutputStream;

class XmlTexNode: public XmlNode {
public:
    XmlTexNode(StringUtils::StaticStringView tag, std::string&& binaryData);
    virtual ~XmlTexNode();

public:
    void writeOut(OutputStream* out) override;

private:
    /**
     * Binary .PNG or .PDF
     */
    std::string binaryData;
};
