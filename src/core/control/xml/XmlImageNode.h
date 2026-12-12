/*
 * Sersif Board
 *
 * XML Writer helper class
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <string>  // for string

#include <cairo.h>  // for cairo_surface_t

#include "XmlNode.h"  // for XmlNode

class OutputStream;

class XmlImageNode: public XmlNode {
public:
    XmlImageNode(StringUtils::StaticStringView tag);
    virtual ~XmlImageNode();

public:
    void setImage(cairo_surface_t* img);

    void setImageData(std::string data);

    void writeOut(OutputStream* out) override;

private:
    cairo_surface_t* img = nullptr;

    std::string imageData;
};
