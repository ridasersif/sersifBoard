/*
 * Sersif Board
 *
 * Sersif Board widget which is the "View" widget
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <memory>  // for unique_ptr

#include <glib-object.h>  // for G_TYPE_CHECK_INSTANCE_CAST, G_TYPE_C...
#include <glib.h>         // for G_BEGIN_DECLS, G_END_DECLS
#include <gtk/gtk.h>      // for GtkWidget, GtkWidgetClass

namespace srb::util {
template <class T>
class Rectangle;
}  // namespace srb::util
struct _GtkSersifBoard;
struct _GtkSersifBoardClass;

G_BEGIN_DECLS

#define GTK_SERSIF_BOARD(obj) G_TYPE_CHECK_INSTANCE_CAST(obj, gtk_sersif_board_get_type(), GtkSersifBoard)
#define GTK_SERSIF_BOARD_CLASS(klass) GTK_CHECK_CLASS_CAST(klass, gtk_sersif_board_get_type(), GtkSersifBoardClass)
#define GTK_IS_SERSIF_BOARD(obj) G_TYPE_CHECK_INSTANCE_TYPE(obj, gtk_sersif_board_get_type())

class EditSelection;
class Layout;
class SrbPageView;
class ScrollHandling;
class BoardView;
class InputContext;


typedef struct _GtkSersifBoard GtkSersifBoard;
typedef struct _GtkSersifBoardClass GtkSersifBoardClass;

struct _GtkSersifBoard {
    GtkWidget widget;

    /**
     * The view class
     */
    BoardView* view;

    /**
     * Scrollbars
     */
    ScrollHandling* scrollHandling;


    Layout* layout;


    /**
     * Selected content, if any
     */
    EditSelection* selection;

    /**
     * Input handling
     */
    InputContext* input = nullptr;

    GtkAdjustment* vadjustment;
    GtkAdjustment* hadjustment;
    GtkScrollablePolicy hscroll_policy;
    GtkScrollablePolicy vscroll_policy;
};

struct _GtkSersifBoardClass {
    GtkWidgetClass parent_class;
};

GType gtk_sersif_board_get_type();

GtkWidget* gtk_sersif_board_new(BoardView* view, InputContext* inputContext, GtkAdjustment* vadj, GtkAdjustment* hadj);

Layout* gtk_sersif_board_get_layout(GtkWidget* widget);

void gtk_sersif_board_scroll_relative(GtkWidget* widget, double x, double y);

/// The given area is in Layout pixel-coordinates
void gtk_sersif_board_repaint_area(GtkWidget* widget, int x1, int y1, int x2, int y2);

srb::util::Rectangle<double>* gtk_sersif_board_get_visible_area(GtkWidget* widget, const SrbPageView* p);

G_END_DECLS
