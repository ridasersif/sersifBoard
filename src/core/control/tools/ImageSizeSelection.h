/*
 * Sersif Board
 *
 * Select a size before inserting an image
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include "model/OverlayBase.h"                     // for OverlayBase
#include "util/DispatchPool.h"                     // for Listener
#include "util/Rectangle.h"                        // for Rectangle
#include "view/overlays/ImageSizeSelectionView.h"  // for ImageSizeSelectionView

using namespace srb::view;

class ImageSizeSelection: public OverlayBase {
public:
    ImageSizeSelection(double x, double y);

    void updatePosition(double x, double y);

    void finalize();

    auto getSelectedSpace() const -> srb::util::Rectangle<double>;

    inline auto getViewPool() const -> const std::shared_ptr<srb::util::DispatchPool<ImageSizeSelectionView>>& {
        return viewPool;
    }

private:
    double startX;
    double startY;
    double endX;
    double endY;

    std::shared_ptr<srb::util::DispatchPool<ImageSizeSelectionView>> viewPool;
};
