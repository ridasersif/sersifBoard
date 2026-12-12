/*
 * Sersif Board
 *
 * Interface for element containers like selection
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <functional>

class Element;

class ElementContainer {
public:
    virtual void forEachElement(std::function<void(const Element*)> f) const = 0;

protected:
    // interface -> protected, non virtual
    ~ElementContainer() = default;
};
