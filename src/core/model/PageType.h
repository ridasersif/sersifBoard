/*
 * Sersif Board
 *
 * Paper background type
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <string>  // for string


enum class PageTypeFormat { Plain, Ruled, Lined, Staves, Graph, Dotted, IsoDotted, IsoGraph, Pdf, Image };

class PageType {
public:
    PageType();
    explicit PageType(PageTypeFormat format);
    PageType(const PageType& other);
    ~PageType();

private:
public:
    /**
     * Compare Operator
     */
    bool operator==(const PageType& other) const;
    bool operator!=(const PageType& other) const;

    /**
     * PDF background
     */
    bool isPdfPage() const;

    /**
     * Image Background
     */
    bool isImagePage() const;

    /**
     * Special background
     */
    bool isSpecial() const;

public:
    /**
     * Base format
     */
    PageTypeFormat format;

    /**
     * Arguments for the format
     */
    std::string config;
};
