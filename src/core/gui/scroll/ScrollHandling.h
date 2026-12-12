/*
 * Sersif Board
 *
 * Scroll handling for different scroll implementations
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */
#pragma once

#include <gtk/gtk.h>

namespace srb::util {
template <typename T>
struct Point;
}

class ScrollHandling final {
public:
    ScrollHandling(GtkAdjustment* adjHorizontal, GtkAdjustment* adjVertical);
    ScrollHandling(GtkScrolledWindow* scrollable);
    ~ScrollHandling();

public:
    GtkAdjustment* getHorizontal();
    GtkAdjustment* getVertical();
    srb::util::Point<double> getPosition() const;

private:
    GtkAdjustment* adjHorizontal = nullptr;
    GtkAdjustment* adjVertical = nullptr;
};
