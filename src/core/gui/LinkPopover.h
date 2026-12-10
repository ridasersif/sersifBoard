/*
 * Sersif Board
 *
 * Link popover gui (displayed above a selected or highlighted link)
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <optional>
#include <string>

#include <gtk/gtk.h>  // for GtkIMContext, GtkTextIter, GtkWidget

#include "model/Link.h"  // for Link

class BoardView;
class SrbPageView;

class LinkPopover {
public:
    LinkPopover(BoardView* view, bool markup);
    ~LinkPopover();
    void hide();
    void show();
    void popup();
    void popdown();
    bool hasLink() const;
    std::optional<srb::util::Rectangle<double>> getRect();

    void linkTo(Link* link);
    inline Link* getLink() const { return this->link; }

private:
    void positionPopover();
    void updateRect();
    void updateLabel();

private:
    BoardView* view;
    bool markup;

    GtkPopover* popover;
    GtkLabel* label = nullptr;
    Link* link = nullptr;
    std::optional<srb::util::Rectangle<double>> rect = std::nullopt;

    static constexpr int POPOVER_PADDING = 2;
};
