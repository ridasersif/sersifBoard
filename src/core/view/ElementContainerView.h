/*
 * Sersif Board
 *
 * Displays the content of a selection
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

class ElementContainer;

namespace srb::view {
class Context;

class ElementContainerView {
public:
    ElementContainerView(const ElementContainer* container);

    /**
     * @brief Draws the container to the given context
     */
    void draw(const Context& ctx) const;

private:
    const ElementContainer* container;
};
};  // namespace srb::view
