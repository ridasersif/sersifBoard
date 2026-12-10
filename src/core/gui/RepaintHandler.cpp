#include "RepaintHandler.h"

#include <gtk/gtk.h>  // for gtk_widget_queue_draw

#include "gui/widgets/BoardWidget.h"  // for gtk_sersif_board_repaint_area
#include "gui/Shadow.h"               // for Shadow

#include "PageView.h"     // for SrbPageView
#include "BoardView.h"    // for BoardView

RepaintHandler::RepaintHandler(BoardView* boardView): boardView(boardView) {}

RepaintHandler::~RepaintHandler() { this->boardView = nullptr; }

void RepaintHandler::repaintPage(const SrbPageView* view) {
    auto p = view->getPixelPosition();
    int x2 = p.x + view->getDisplayWidth();
    int y2 = p.y + view->getDisplayHeight();
    gtk_sersif_board_repaint_area(this->boardView->getWidget(), p.x, p.y, x2, y2);
}

void RepaintHandler::repaintPageArea(const SrbPageView* view, int x1, int y1, int x2, int y2) {
    auto p = view->getPixelPosition();
    gtk_sersif_board_repaint_area(this->boardView->getWidget(), p.x + x1, p.y + y1, p.x + x2, p.y + y2);
}

void RepaintHandler::repaintPageBorder(const SrbPageView* view) {
    if (!view) {
        gtk_widget_queue_draw(this->boardView->getWidget());
        return;
    }

    auto p = view->getPixelPosition();
    const int w = view->getDisplayWidth();
    const int h = view->getDisplayHeight();
    const int padTL = Shadow::getShadowTopLeftSize() + 4;
    const int padBR = Shadow::getShadowBottomRightSize() + 4;
    GtkWidget* widget = this->boardView->getWidget();

    gtk_sersif_board_repaint_area(widget, p.x - padTL, p.y - padTL, p.x + 2, p.y + h + padBR);
    gtk_sersif_board_repaint_area(widget, p.x + w - 2, p.y - padTL, p.x + w + padBR, p.y + h + padBR);
    gtk_sersif_board_repaint_area(widget, p.x - padTL, p.y - padTL, p.x + w + padBR, p.y + 2);
    gtk_sersif_board_repaint_area(widget, p.x - padTL, p.y + h - 2, p.x + w + padBR, p.y + h + padBR);
}
