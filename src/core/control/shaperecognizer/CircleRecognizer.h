/*
 * Sersif Board
 *
 * Part of the Sersif Board shape recognizer
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <memory>
class Stroke;
class Inertia;

class CircleRecognizer {
private:
    CircleRecognizer();
    virtual ~CircleRecognizer();

public:
    static auto recognize(Stroke* s) -> std::unique_ptr<Stroke>;

private:
    static auto makeCircleShape(Stroke* originalStroke, Inertia& inertia) -> std::unique_ptr<Stroke>;
    static auto scoreCircle(Stroke* s, Inertia& inertia) -> double;
};
