/*
 * Sersif Board
 *
 * XML Writer helper class
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <vector>  // for vector

#include "model/Point.h"  // for Point

#include "XmlNode.h"

class OutputStream;

class XmlPointNode: public XmlNode {
public:
    XmlPointNode(StringUtils::StaticStringView tag);

public:
    void setPoints(std::vector<Point> points);
    void writeOut(OutputStream* out) override;

private:
    std::vector<Point> points{};
};
