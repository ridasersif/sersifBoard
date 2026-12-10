#include "RepaintHandler.h"

#include <gtk/gtk.h>  // for gtk_widget_queue_draw

#include "gui/widgets/BoardWidget.h"  // for gtk_sersif_board_repaint_area

#include "PageView.h"     // for SrbPageView
#include "BoardView.h"  // for BoardView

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

void RepaintHandler::repaintPageBorder(const SrbPageView* view) { gtk_widget_queue_draw(this->boardView->getWidget()); }
