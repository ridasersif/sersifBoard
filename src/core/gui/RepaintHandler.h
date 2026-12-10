/*
 * Sersif Board
 *
 * Class for render and repaint pages
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

class SrbPageView;
class BoardView;

class RepaintHandler {
public:
    RepaintHandler(BoardView* boardView);
    virtual ~RepaintHandler();

public:
    /**
     * Repaint a page
     */
    void repaintPage(const SrbPageView* view);

    /// Repaint a page area, coordinates are in pixel-coordinates, relative to the page's upper-left corner
    void repaintPageArea(const SrbPageView* view, int x1, int y1, int x2, int y2);

    /**
     * Repaints the page border (at least)
     */
    void repaintPageBorder(const SrbPageView* view);

private:
    BoardView* boardView;
};
