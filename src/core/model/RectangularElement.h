/*
 * Sersif Board
 *
 * An element with a somewhat intrinsic rectangular shape
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include "util/Matrix.h"
#include "util/Size.h"

#include "Element.h"

class RectangularElement: public Element {
protected:
    RectangularElement(ElementType type);

public:
    ~RectangularElement() override = default;
    RectangularElement(const RectangularElement&) = default;
    RectangularElement& operator=(const RectangularElement&) = default;
    RectangularElement(RectangularElement&&) = default;
    RectangularElement& operator=(RectangularElement&&) = default;

    inline const srb::util::Point<double>& getOrigin() const override { return transformationMatrix.shift; }

    void move(double dx, double dy) override;
    void scale(double x0, double y0, double fx, double fy, double rotation, bool restoreLineWidth) override;
    void rotate(double x0, double y0, double th) override;

    inline const srb::util::Matrix& getTransformation() const { return transformationMatrix; }
    void setTransformation(const srb::util::Matrix& m);

    /// Returns the distance between the element "as drawn" and the point (x,y)
    double distanceTo(double x, double y) const override;

    bool isInSelection(ShapeContainer* container) const override;

    void serialize(ObjectOutputStream& out) const override;
    void readSerialized(ObjectInputStream& in) override;

    const srb::util::Size<double>& getNaturalSize() const;

protected:
    /**
     * Matrix applied to the canvas before drawing the element - encodes various transformations
     * It always goes from the element's local coordinates to Page coordinates.
     */
    srb::util::Matrix transformationMatrix;

    /**
     * Size of the rectangle of the element in element coordinates (i.e. before transformation)
     *
     * WARNING: In some cases, the element could go beyond or be smaller than its "natural size" (e.g. text overflowing)
     */
    mutable srb::util::Size<double> naturalSize;
};
