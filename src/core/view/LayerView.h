/*
 * Sersif Board
 *
 * Displays a Layer
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

class Layer;
namespace srb::view {
class Context;

class LayerView {
public:
    LayerView(const Layer* layer);

    /**
     * @brief Draws the entire Layer
     */
    void draw(const Context& ctx) const;

    const Layer* getLayer() const;

private:
    const Layer* layer;
};
};  // namespace srb::view
