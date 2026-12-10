#include "FloatingSelectionBar.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

#include "control/Control.h"
#include "control/tools/EditSelection.h"
#include "gui/BoardView.h"
#include "gui/MainWindow.h"
#include "gui/scroll/ScrollHandling.h"
#include "model/Element.h"
#include "model/SrbPage.h"
#include "model/Stroke.h"
#include "undo/UndoRedoHandler.h"
#include "util/Range.h"
#include "util/i18n.h"

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif
#ifndef M_PI_2
#define M_PI_2 1.57079632679489661923
#endif

auto computeFloatingBarPosition(const srb::util::Rectangle<double>& selectionViewportRect, int barWidth, int barHeight,
                                int viewportWidth, int viewportHeight) -> srb::util::Point<int> {
    constexpr int MARGIN = 8;
    constexpr int GAP = 12;

    const int safeBarW = std::max(0, barWidth);
    const int safeBarH = std::max(0, barHeight);

    const int rawX = static_cast<int>(
            std::lround(selectionViewportRect.x + (selectionViewportRect.width - static_cast<double>(safeBarW)) * 0.5));
    const int maxX = std::max(MARGIN, viewportWidth - safeBarW - MARGIN);
    const int barX = std::clamp(rawX, MARGIN, maxX);

    int barY = static_cast<int>(std::lround(selectionViewportRect.y - static_cast<double>(safeBarH) - GAP));
    if (barY < MARGIN) {
        barY = static_cast<int>(
                std::lround(selectionViewportRect.y + selectionViewportRect.height + static_cast<double>(GAP)));
    }
    const int maxY = std::max(MARGIN, viewportHeight - safeBarH - MARGIN);
    barY = std::clamp(barY, MARGIN, maxY);

    return {barX, barY};
}

FloatingSelectionBar::FloatingSelectionBar(MainWindow* mainWindow, GtkOverlay* overlay, BoardView* boardView):
        mainWindow(mainWindow), overlay(overlay), boardView(boardView) {
    if (!this->overlay || !this->boardView) {
        return;
    }

    buildUi();
    updateTheme(this->mainWindow && !this->mainWindow->isDarkTheme());

    gtk_overlay_add_overlay(this->overlay, this->barWidget);
    this->overlaySignalId = g_signal_connect(this->overlay, "get-child-position",
                                             G_CALLBACK(&FloatingSelectionBar::getChildPosition), this);

    this->boardView->setSelectionChangedListener([this](EditSelection* sel) { this->onSelectionChanged(sel); });

    if (auto* scroll = this->boardView->getScrollHandling()) {
        this->hAdj = scroll->getHorizontal();
        this->vAdj = scroll->getVertical();
        if (this->hAdj) {
            this->hAdjSignalId = g_signal_connect(this->hAdj, "value-changed",
                                                  G_CALLBACK(+[](GtkAdjustment*, gpointer data) {
                                                      static_cast<FloatingSelectionBar*>(data)->reposition();
                                                  }),
                                                  this);
        }
        if (this->vAdj) {
            this->vAdjSignalId = g_signal_connect(this->vAdj, "value-changed",
                                                  G_CALLBACK(+[](GtkAdjustment*, gpointer data) {
                                                      static_cast<FloatingSelectionBar*>(data)->reposition();
                                                  }),
                                                  this);
        }
    }
}

FloatingSelectionBar::~FloatingSelectionBar() {
    if (this->boardView) {
        this->boardView->setSelectionChangedListener(nullptr);
    }
    if (this->hAdj && this->hAdjSignalId != 0) {
        g_signal_handler_disconnect(this->hAdj, this->hAdjSignalId);
        this->hAdjSignalId = 0;
    }
    if (this->vAdj && this->vAdjSignalId != 0) {
        g_signal_handler_disconnect(this->vAdj, this->vAdjSignalId);
        this->vAdjSignalId = 0;
    }
    if (this->overlay && this->overlaySignalId != 0) {
        g_signal_handler_disconnect(this->overlay, this->overlaySignalId);
        this->overlaySignalId = 0;
    }
    if (this->cssProvider) {
        if (GdkScreen* screen = gdk_screen_get_default()) {
            gtk_style_context_remove_provider_for_screen(screen, GTK_STYLE_PROVIDER(this->cssProvider));
        }
        g_object_unref(this->cssProvider);
        this->cssProvider = nullptr;
    }
    if (this->activeColorDialog) {
        if (this->colorDialogSignalId != 0) {
            g_signal_handler_disconnect(this->activeColorDialog, this->colorDialogSignalId);
            this->colorDialogSignalId = 0;
        }
        GtkWidget* dlg = this->activeColorDialog;
        g_object_remove_weak_pointer(G_OBJECT(dlg), reinterpret_cast<gpointer*>(&this->activeColorDialog));
        this->activeColorDialog = nullptr;
        this->colorDialogTargetSel = nullptr;
        gtk_widget_destroy(dlg);
    }
    if (this->colorPopover) {
        gtk_widget_destroy(this->colorPopover);
        this->colorPopover = nullptr;
    }
    if (this->barWidget) {
        gtk_widget_destroy(this->barWidget);
        this->barWidget = nullptr;
    }
}

namespace {

void drawRoundedRectPath(cairo_t* cr, double x, double y, double w, double h, double r) {
    cairo_new_sub_path(cr);
    cairo_arc(cr, x + w - r, y + r, r, -M_PI_2, 0.0);
    cairo_arc(cr, x + w - r, y + h - r, r, 0.0, M_PI_2);
    cairo_arc(cr, x + r, y + h - r, r, M_PI_2, M_PI);
    cairo_arc(cr, x + r, y + r, r, M_PI, 1.5 * M_PI);
    cairo_close_path(cr);
}

void setIconInk(cairo_t* cr, bool isLight) {
    if (isLight) {
        cairo_set_source_rgba(cr, 0.12, 0.16, 0.24, 0.94);
    } else {
        cairo_set_source_rgba(cr, 0.94, 0.96, 0.99, 0.95);
    }
    cairo_set_line_width(cr, 1.65);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
}

GtkWidget* createVectorIconArea(int w, int h, gboolean (*drawCb)(GtkWidget*, cairo_t*, gpointer), gpointer userData) {
    GtkWidget* area = gtk_drawing_area_new();
    gtk_widget_set_size_request(area, w, h);
    g_signal_connect(area, "draw", G_CALLBACK(drawCb), userData);
    gtk_widget_show(area);
    return area;
}

}  // namespace

void FloatingSelectionBar::buildUi() {
    this->barWidget = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_set_name(this->barWidget, "sersifFloatingSelectionBar");
    gtk_widget_set_no_show_all(this->barWidget, TRUE);
    gtk_widget_set_halign(this->barWidget, GTK_ALIGN_START);
    gtk_widget_set_valign(this->barWidget, GTK_ALIGN_START);
    gtk_widget_set_can_focus(this->barWidget, FALSE);

    auto configureBtn = [](GtkWidget* btn, const char* tooltip) {
        gtk_widget_set_can_focus(btn, FALSE);
        gtk_style_context_add_class(gtk_widget_get_style_context(btn), "sersif-fsb-btn");
        gtk_widget_set_tooltip_text(btn, tooltip);
        gtk_widget_show(btn);
    };

    // 1. Color button + crisp swatch circle + vector chevron
    this->btnColor = gtk_button_new();
    this->colorDotArea = createVectorIconArea(
            26, 18,
            +[](GtkWidget*, cairo_t* cr, gpointer data) -> gboolean {
                auto* self = static_cast<FloatingSelectionBar*>(data);
                const Color c = self->activePreviewColor;
                cairo_arc(cr, 8.5, 9.0, 6.0, 0.0, 2.0 * M_PI);
                cairo_set_source_rgb(cr, c.red / 255.0, c.green / 255.0, c.blue / 255.0);
                cairo_fill_preserve(cr);
                cairo_set_source_rgba(cr, 0.55, 0.62, 0.72, 0.85);
                cairo_set_line_width(cr, 1.1);
                cairo_stroke(cr);

                setIconInk(cr, self->isLightTheme);
                cairo_set_line_width(cr, 1.5);
                cairo_move_to(cr, 18.0, 7.5);
                cairo_line_to(cr, 21.0, 10.7);
                cairo_line_to(cr, 24.0, 7.5);
                cairo_stroke(cr);
                return TRUE;
            },
            this);
    gtk_container_add(GTK_CONTAINER(this->btnColor), this->colorDotArea);
    configureBtn(this->btnColor, _("Change Color"));
    buildColorPopover();
    g_signal_connect(this->btnColor, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
                         auto* self = static_cast<FloatingSelectionBar*>(data);
                         if (self && self->colorPopover) {
                             gtk_popover_popup(GTK_POPOVER(self->colorPopover));
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(this->barWidget), this->btnColor, FALSE, FALSE, 0);

    // 2. Duplicate (crisp overlapping rounded sheets)
    this->btnDuplicate = gtk_button_new();
    GtkWidget* dupIcon = createVectorIconArea(
            18, 18,
            +[](GtkWidget*, cairo_t* cr, gpointer data) -> gboolean {
                auto* self = static_cast<FloatingSelectionBar*>(data);
                setIconInk(cr, self->isLightTheme);
                // Front rounded sheet
                drawRoundedRectPath(cr, 6.5, 6.5, 9.0, 9.5, 2.0);
                cairo_stroke(cr);
                // Back offset sheet (top-left L-shape)
                cairo_move_to(cr, 4.5, 11.5);
                cairo_line_to(cr, 3.8, 11.5);
                cairo_arc(cr, 4.5, 9.5, 2.0, M_PI_2, M_PI);
                cairo_line_to(cr, 2.5, 4.5);
                cairo_arc(cr, 4.5, 4.5, 2.0, M_PI, 1.5 * M_PI);
                cairo_line_to(cr, 10.5, 2.5);
                cairo_arc(cr, 10.5, 4.5, 2.0, -M_PI_2, 0.0);
                cairo_stroke(cr);
                return TRUE;
            },
            this);
    gtk_container_add(GTK_CONTAINER(this->btnDuplicate), dupIcon);
    configureBtn(this->btnDuplicate, _("Duplicate"));
    g_signal_connect(this->btnDuplicate, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
                         auto* self = static_cast<FloatingSelectionBar*>(data);
                         if (auto* sel = self && self->boardView ? self->boardView->getSelection() : nullptr) {
                             sel->duplicateSelection(18.0, 18.0);
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(this->barWidget), this->btnDuplicate, FALSE, FALSE, 0);

    // 3. Rotate +90° (crisp clockwise circular arrow)
    this->btnRotate = gtk_button_new();
    GtkWidget* rotIcon = createVectorIconArea(
            18, 18,
            +[](GtkWidget*, cairo_t* cr, gpointer data) -> gboolean {
                auto* self = static_cast<FloatingSelectionBar*>(data);
                setIconInk(cr, self->isLightTheme);
                cairo_arc(cr, 9.0, 9.5, 5.8, -0.35 * M_PI, 1.32 * M_PI);
                cairo_stroke(cr);
                // Arrowhead at top-right
                cairo_move_to(cr, 12.0, 2.8);
                cairo_line_to(cr, 14.5, 5.4);
                cairo_line_to(cr, 11.0, 6.4);
                cairo_stroke(cr);
                return TRUE;
            },
            this);
    gtk_container_add(GTK_CONTAINER(this->btnRotate), rotIcon);
    configureBtn(this->btnRotate, _("Rotate +90°"));
    g_signal_connect(this->btnRotate, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
                         auto* self = static_cast<FloatingSelectionBar*>(data);
                         if (auto* sel = self && self->boardView ? self->boardView->getSelection() : nullptr) {
                             sel->rotateSelectionBy(M_PI_2);
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(this->barWidget), this->btnRotate, FALSE, FALSE, 0);

    // 4. Flip Horizontal (mirrored triangles across vertical center line)
    this->btnFlipH = gtk_button_new();
    GtkWidget* flipHIcon = createVectorIconArea(
            18, 18,
            +[](GtkWidget*, cairo_t* cr, gpointer data) -> gboolean {
                auto* self = static_cast<FloatingSelectionBar*>(data);
                setIconInk(cr, self->isLightTheme);
                // Center dashed mirror axis
                const double dash = 2.0;
                cairo_save(cr);
                cairo_set_dash(cr, &dash, 1, 0.0);
                cairo_set_line_width(cr, 1.3);
                cairo_move_to(cr, 9.0, 2.2);
                cairo_line_to(cr, 9.0, 15.8);
                cairo_stroke(cr);
                cairo_restore(cr);
                // Left filled triangle
                cairo_move_to(cr, 6.2, 4.2);
                cairo_line_to(cr, 2.2, 13.8);
                cairo_line_to(cr, 6.2, 13.8);
                cairo_close_path(cr);
                cairo_fill_preserve(cr);
                cairo_stroke(cr);
                // Right outlined triangle
                cairo_move_to(cr, 11.8, 4.2);
                cairo_line_to(cr, 15.8, 13.8);
                cairo_line_to(cr, 11.8, 13.8);
                cairo_close_path(cr);
                cairo_stroke(cr);
                return TRUE;
            },
            this);
    gtk_container_add(GTK_CONTAINER(this->btnFlipH), flipHIcon);
    configureBtn(this->btnFlipH, _("Flip Horizontal"));
    g_signal_connect(this->btnFlipH, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
                         auto* self = static_cast<FloatingSelectionBar*>(data);
                         if (auto* sel = self && self->boardView ? self->boardView->getSelection() : nullptr) {
                             sel->flipSelection(true);
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(this->barWidget), this->btnFlipH, FALSE, FALSE, 0);

    // 5. Flip Vertical (mirrored triangles across horizontal center line)
    this->btnFlipV = gtk_button_new();
    GtkWidget* flipVIcon = createVectorIconArea(
            18, 18,
            +[](GtkWidget*, cairo_t* cr, gpointer data) -> gboolean {
                auto* self = static_cast<FloatingSelectionBar*>(data);
                setIconInk(cr, self->isLightTheme);
                // Center dashed mirror axis
                const double dash = 2.0;
                cairo_save(cr);
                cairo_set_dash(cr, &dash, 1, 0.0);
                cairo_set_line_width(cr, 1.3);
                cairo_move_to(cr, 2.2, 9.0);
                cairo_line_to(cr, 15.8, 9.0);
                cairo_stroke(cr);
                cairo_restore(cr);
                // Top filled triangle
                cairo_move_to(cr, 4.2, 6.2);
                cairo_line_to(cr, 13.8, 2.2);
                cairo_line_to(cr, 13.8, 6.2);
                cairo_close_path(cr);
                cairo_fill_preserve(cr);
                cairo_stroke(cr);
                // Bottom outlined triangle
                cairo_move_to(cr, 4.2, 11.8);
                cairo_line_to(cr, 13.8, 15.8);
                cairo_line_to(cr, 13.8, 11.8);
                cairo_close_path(cr);
                cairo_stroke(cr);
                return TRUE;
            },
            this);
    gtk_container_add(GTK_CONTAINER(this->btnFlipV), flipVIcon);
    configureBtn(this->btnFlipV, _("Flip Vertical"));
    g_signal_connect(this->btnFlipV, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
                         auto* self = static_cast<FloatingSelectionBar*>(data);
                         if (auto* sel = self && self->boardView ? self->boardView->getSelection() : nullptr) {
                             sel->flipSelection(false);
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(this->barWidget), this->btnFlipV, FALSE, FALSE, 0);

    GtkWidget* sep = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    gtk_style_context_add_class(gtk_widget_get_style_context(sep), "sersif-fsb-sep");
    gtk_widget_show(sep);
    gtk_box_pack_start(GTK_BOX(this->barWidget), sep, FALSE, FALSE, 2);

    // 6. Lock / Unlock (crisp vector padlock)
    this->btnLock = gtk_toggle_button_new();
    this->lockIconArea = createVectorIconArea(
            18, 18,
            +[](GtkWidget*, cairo_t* cr, gpointer data) -> gboolean {
                auto* self = static_cast<FloatingSelectionBar*>(data);
                if (self->isLockedVisual) {
                    cairo_set_source_rgba(cr, 0.96, 0.62, 0.04, 1.0);
                    cairo_set_line_width(cr, 1.7);
                    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
                    cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
                } else {
                    setIconInk(cr, self->isLightTheme);
                }
                // Padlock body
                drawRoundedRectPath(cr, 4.0, 8.2, 10.0, 7.6, 2.0);
                if (self->isLockedVisual) {
                    cairo_fill_preserve(cr);
                }
                cairo_stroke(cr);
                // Shackle
                if (self->isLockedVisual) {
                    cairo_move_to(cr, 6.2, 8.2);
                    cairo_line_to(cr, 6.2, 5.8);
                    cairo_arc(cr, 9.0, 5.8, 2.8, M_PI, 0.0);
                    cairo_line_to(cr, 11.8, 8.2);
                    cairo_stroke(cr);
                    // Keyhole dot
                    cairo_set_source_rgba(cr, 0.1, 0.14, 0.2, 0.9);
                    cairo_arc(cr, 9.0, 12.0, 1.3, 0.0, 2.0 * M_PI);
                    cairo_fill(cr);
                } else {
                    cairo_move_to(cr, 6.2, 8.2);
                    cairo_line_to(cr, 6.2, 5.5);
                    cairo_arc(cr, 9.0, 5.5, 2.8, M_PI, -0.15 * M_PI);
                    cairo_stroke(cr);
                }
                return TRUE;
            },
            this);
    gtk_container_add(GTK_CONTAINER(this->btnLock), this->lockIconArea);
    configureBtn(this->btnLock, _("Lock selection"));
    g_signal_connect(this->btnLock, "toggled", G_CALLBACK(+[](GtkToggleButton* btn, gpointer data) {
                         auto* self = static_cast<FloatingSelectionBar*>(data);
                         if (!self || self->syncingLockBtn || !self->boardView) {
                             return;
                         }
                         if (auto* sel = self->boardView->getSelection()) {
                             sel->setElementsLocked(gtk_toggle_button_get_active(btn) != FALSE);
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(this->barWidget), this->btnLock, FALSE, FALSE, 0);

    // 7. Delete (crisp unmistakable red Trash Can vector icon)
    this->btnDelete = gtk_button_new();
    GtkWidget* trashIcon = createVectorIconArea(
            18, 18,
            +[](GtkWidget*, cairo_t* cr, gpointer) -> gboolean {
                cairo_set_source_rgba(cr, 0.94, 0.27, 0.34, 0.98);
                cairo_set_line_width(cr, 1.7);
                cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
                cairo_set_line_join(cr, CAIRO_LINE_JOIN_ROUND);
                // Top lid bar
                cairo_move_to(cr, 3.0, 5.2);
                cairo_line_to(cr, 15.0, 5.2);
                cairo_stroke(cr);
                // Lid handle
                cairo_move_to(cr, 6.8, 5.2);
                cairo_line_to(cr, 6.8, 3.4);
                cairo_line_to(cr, 11.2, 3.4);
                cairo_line_to(cr, 11.2, 5.2);
                cairo_stroke(cr);
                // Tapered bin body
                cairo_move_to(cr, 4.6, 5.2);
                cairo_line_to(cr, 5.4, 14.8);
                cairo_curve_to(cr, 5.5, 15.6, 6.0, 16.0, 6.8, 16.0);
                cairo_line_to(cr, 11.2, 16.0);
                cairo_curve_to(cr, 12.0, 16.0, 12.5, 15.6, 12.6, 14.8);
                cairo_line_to(cr, 13.4, 5.2);
                cairo_stroke(cr);
                // Two inner ribs
                cairo_move_to(cr, 7.6, 8.2);
                cairo_line_to(cr, 7.8, 13.2);
                cairo_move_to(cr, 10.4, 8.2);
                cairo_line_to(cr, 10.2, 13.2);
                cairo_stroke(cr);
                return TRUE;
            },
            this);
    gtk_container_add(GTK_CONTAINER(this->btnDelete), trashIcon);
    configureBtn(this->btnDelete, _("Delete"));
    gtk_style_context_add_class(gtk_widget_get_style_context(this->btnDelete), "sersif-fsb-delete-btn");
    g_signal_connect(this->btnDelete, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
                         auto* self = static_cast<FloatingSelectionBar*>(data);
                         if (self && self->boardView) {
                             self->boardView->deleteSelection();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(this->barWidget), this->btnDelete, FALSE, FALSE, 0);

    gtk_widget_hide(this->barWidget);
}

void FloatingSelectionBar::buildColorPopover() {
    this->colorPopover = gtk_popover_new(this->btnColor);
    gtk_widget_set_name(this->colorPopover, "sersifFloatingColorPopover");
    gtk_popover_set_position(GTK_POPOVER(this->colorPopover), GTK_POS_TOP);
    gtk_popover_set_modal(GTK_POPOVER(this->colorPopover), TRUE);

    GtkWidget* rootBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(rootBox), 8);

    constexpr std::array<std::pair<uint32_t, const char*>, 6> STUDIO_SWATCHES{{
            {0xffffffU, "White"},
            {0x0f172aU, "Ink Black"},
            {0x0284c7U, "Blue"},
            {0xe11d48U, "Red"},
            {0x059669U, "Green"},
            {0xd97706U, "Amber"},
    }};

    for (const auto& [hex, name]: STUDIO_SWATCHES) {
        GtkWidget* swBtn = gtk_button_new();
        gtk_widget_set_can_focus(swBtn, FALSE);
        gtk_widget_set_tooltip_text(swBtn, _(name));
        gtk_style_context_add_class(gtk_widget_get_style_context(swBtn), "sersif-fsb-swatch");

        GtkWidget* dot = gtk_drawing_area_new();
        gtk_widget_set_size_request(dot, 18, 18);
        using SwatchDraw = std::pair<FloatingSelectionBar*, Color>;
        g_signal_connect_data(
                dot, "draw",
                G_CALLBACK(+[](GtkWidget*, cairo_t* cr, gpointer d) -> gboolean {
                    const auto* info = static_cast<SwatchDraw*>(d);
                    const Color c = info->second;
                    cairo_arc(cr, 9.0, 9.0, 7.5, 0.0, 2.0 * M_PI);
                    cairo_set_source_rgb(cr, c.red / 255.0, c.green / 255.0, c.blue / 255.0);
                    cairo_fill_preserve(cr);
                    cairo_set_source_rgba(cr, 0.5, 0.55, 0.65, 0.65);
                    cairo_set_line_width(cr, 1.0);
                    cairo_stroke(cr);
                    return TRUE;
                }),
                new SwatchDraw(this, Color{hex}),
                +[](gpointer d, GClosure*) { delete static_cast<SwatchDraw*>(d); }, GConnectFlags(0));

        gtk_container_add(GTK_CONTAINER(swBtn), dot);
        g_signal_connect_data(
                swBtn, "clicked",
                G_CALLBACK(+[](GtkButton*, gpointer d) {
                    auto* info = static_cast<SwatchDraw*>(d);
                    if (info->first) {
                        if (info->first->colorPopover) {
                            gtk_popover_popdown(GTK_POPOVER(info->first->colorPopover));
                        }
                        info->first->applyColorToSelection(info->second);
                    }
                }),
                new SwatchDraw(this, Color{hex}),
                +[](gpointer d, GClosure*) { delete static_cast<SwatchDraw*>(d); }, GConnectFlags(0));

        gtk_box_pack_start(GTK_BOX(rootBox), swBtn, FALSE, FALSE, 0);
    }

    GtkWidget* customBtn = gtk_button_new_with_label(_("Custom…"));
    gtk_widget_set_can_focus(customBtn, FALSE);
    gtk_style_context_add_class(gtk_widget_get_style_context(customBtn), "sersif-fsb-custom-btn");
    g_signal_connect(customBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer data) {
                         auto* self = static_cast<FloatingSelectionBar*>(data);
                         if (self) {
                             if (self->colorPopover) {
                                 gtk_popover_popdown(GTK_POPOVER(self->colorPopover));
                             }
                             self->openCustomColorChooser();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(rootBox), customBtn, FALSE, FALSE, 0);

    gtk_widget_show_all(rootBox);
    gtk_container_add(GTK_CONTAINER(this->colorPopover), rootBox);
}

void FloatingSelectionBar::applyColorToSelection(Color color) {
    if (!this->boardView) {
        return;
    }
    EditSelection* sel = this->boardView->getSelection();
    if (!sel || sel->hasLockedElements()) {
        return;
    }
    if (auto undoAction = sel->setColor(color)) {
        if (Control* ctrl = this->boardView->getControl()) {
            if (UndoRedoHandler* undo = ctrl->getUndoRedoHandler()) {
                undo->addUndoAction(std::move(undoAction));
            }
        }
        if (auto page = sel->getSourcePage()) {
            Range dirtyRange(sel->getSnappedBounds());
            page->fireRangeChanged(dirtyRange);
        }
        this->activePreviewColor = color;
        if (this->colorDotArea) {
            gtk_widget_queue_draw(this->colorDotArea);
        }
    }
}

void FloatingSelectionBar::openCustomColorChooser() {
    if (!this->boardView || !this->mainWindow) {
        return;
    }
    EditSelection* sel = this->boardView->getSelection();
    if (!sel || sel->hasLockedElements()) {
        return;
    }
    if (this->activeColorDialog) {
        if (this->colorDialogSignalId != 0) {
            g_signal_handler_disconnect(this->activeColorDialog, this->colorDialogSignalId);
            this->colorDialogSignalId = 0;
        }
        GtkWidget* oldDlg = this->activeColorDialog;
        g_object_remove_weak_pointer(G_OBJECT(oldDlg), reinterpret_cast<gpointer*>(&this->activeColorDialog));
        this->activeColorDialog = nullptr;
        this->colorDialogTargetSel = nullptr;
        gtk_widget_destroy(oldDlg);
    }

    GtkWidget* dlg = gtk_color_chooser_dialog_new(_("Select color"), GTK_WINDOW(this->mainWindow->getWindow()));
    gtk_window_set_modal(GTK_WINDOW(dlg), TRUE);
    gtk_window_set_destroy_with_parent(GTK_WINDOW(dlg), TRUE);
    GdkRGBA initial = Util::argb_to_GdkRGBA(this->activePreviewColor);
    gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(dlg), &initial);
    gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(dlg), FALSE);

    this->colorDialogTargetSel = sel;
    this->activeColorDialog = dlg;
    g_object_add_weak_pointer(G_OBJECT(dlg), reinterpret_cast<gpointer*>(&this->activeColorDialog));

    this->colorDialogSignalId = g_signal_connect(
            dlg, "response",
            G_CALLBACK(+[](GtkDialog* dialog, gint response, gpointer data) {
                auto* self = static_cast<FloatingSelectionBar*>(data);
                if (self) {
                    if (response == GTK_RESPONSE_OK && self->boardView && self->colorDialogTargetSel != nullptr &&
                        self->boardView->getSelection() == self->colorDialogTargetSel) {
                        GdkRGBA chosen{};
                        gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(dialog), &chosen);
                        self->applyColorToSelection(Util::GdkRGBA_to_rgb(chosen));
                    }
                    if (self->activeColorDialog == GTK_WIDGET(dialog)) {
                        g_object_remove_weak_pointer(G_OBJECT(dialog),
                                                     reinterpret_cast<gpointer*>(&self->activeColorDialog));
                        self->activeColorDialog = nullptr;
                    }
                    self->colorDialogSignalId = 0;
                    self->colorDialogTargetSel = nullptr;
                }
                gtk_widget_destroy(GTK_WIDGET(dialog));
            }),
            this);
    gtk_widget_show(dlg);
}

void FloatingSelectionBar::updateTheme(bool isLight) {
    this->isLightTheme = isLight;
    if (!this->cssProvider) {
        this->cssProvider = gtk_css_provider_new();
        if (GdkScreen* screen = gdk_screen_get_default()) {
            gtk_style_context_add_provider_for_screen(screen, GTK_STYLE_PROVIDER(this->cssProvider),
                                                      GTK_STYLE_PROVIDER_PRIORITY_USER);
        }
    }

    const std::string bg = isLight ? "rgba(255, 255, 255, 0.97)" : "rgba(18, 26, 39, 0.96)";
    const std::string border = isLight ? "rgba(15, 23, 42, 0.16)" : "rgba(148, 163, 184, 0.30)";
    const std::string text = isLight ? "#0f172a" : "#f1f5f9";
    const std::string hover = isLight ? "rgba(15, 23, 42, 0.08)" : "rgba(255, 255, 255, 0.13)";
    const std::string sep = isLight ? "rgba(15, 23, 42, 0.14)" : "rgba(148, 163, 184, 0.24)";

    const std::string css =
            "#sersifFloatingSelectionBar { background-color: " + bg + "; border: 1px solid " + border +
            "; border-radius: 999px; padding: 5px 10px; box-shadow: 0 8px 24px rgba(0, 0, 0, 0.32); color: " + text +
            "; }\n"
            "#sersifFloatingSelectionBar .sersif-fsb-btn { background: transparent; border: 1px solid transparent; "
            "border-radius: 999px; padding: 4px 6px; min-height: 28px; min-width: 28px; color: " +
            text +
            "; box-shadow: none; }\n"
            "#sersifFloatingSelectionBar .sersif-fsb-btn:hover:not(:disabled) { background-color: " +
            hover + "; border-color: " + border +
            "; }\n"
            "#sersifFloatingSelectionBar .sersif-fsb-btn:checked { background-color: rgba(245, 158, 11, 0.22); "
            "border-color: rgba(245, 158, 11, 0.65); }\n"
            "#sersifFloatingSelectionBar .sersif-fsb-btn:disabled { opacity: 0.38; }\n"
            "#sersifFloatingSelectionBar .sersif-fsb-delete-btn:hover:not(:disabled) { "
            "background-color: rgba(239, 68, 68, 0.18); border-color: rgba(239, 68, 68, 0.50); }\n"
            "#sersifFloatingSelectionBar .sersif-fsb-sep { background-color: " +
            sep +
            "; min-width: 1px; margin: 4px 2px; }\n"
            "#sersifFloatingColorPopover .sersif-fsb-swatch { padding: 3px; border-radius: 999px; "
            "border: 1px solid transparent; background: transparent; }\n"
            "#sersifFloatingColorPopover .sersif-fsb-swatch:hover { background-color: " +
            hover +
            "; }\n"
            "#sersifFloatingColorPopover .sersif-fsb-custom-btn { padding: 3px 9px; border-radius: 6px; }\n";

    gtk_css_provider_load_from_data(this->cssProvider, css.c_str(), static_cast<gssize>(css.size()), nullptr);
    if (this->barWidget) {
        gtk_widget_queue_draw(this->barWidget);
    }
}

void FloatingSelectionBar::refreshButtonStates(EditSelection* selection) {
    if (!selection) {
        return;
    }

    bool canColor = false;
    bool colorFound = false;
    for (const Element* e: selection->getElementsView()) {
        if (!e) {
            continue;
        }
        if (e->getType() == ELEMENT_TEXT) {
            canColor = true;
            if (!colorFound) {
                this->activePreviewColor = e->getColor();
                colorFound = true;
            }
        } else if (e->getType() == ELEMENT_STROKE) {
            const auto* s = dynamic_cast<const Stroke*>(e);
            if (s && (s->getToolType() == StrokeTool::PEN || s->getToolType() == StrokeTool::HIGHLIGHTER)) {
                canColor = true;
                if (!colorFound) {
                    this->activePreviewColor = e->getColor();
                    colorFound = true;
                }
            }
        }
    }

    const bool hasLocked = selection->hasLockedElements();
    const bool allLocked = selection->areAllLocked();

    gtk_widget_set_sensitive(this->btnColor, !hasLocked && canColor);
    gtk_widget_set_sensitive(this->btnDuplicate, !hasLocked);
    gtk_widget_set_sensitive(this->btnRotate, !hasLocked);
    gtk_widget_set_sensitive(this->btnFlipH, !hasLocked);
    gtk_widget_set_sensitive(this->btnFlipV, !hasLocked);
    gtk_widget_set_sensitive(this->btnDelete, !hasLocked);
    gtk_widget_set_sensitive(this->btnLock, TRUE);

    this->syncingLockBtn = true;
    this->isLockedVisual = allLocked;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->btnLock), allLocked ? TRUE : FALSE);
    gtk_widget_set_tooltip_text(this->btnLock, allLocked ? _("Unlock selection") : _("Lock selection"));
    if (this->lockIconArea) {
        gtk_widget_queue_draw(this->lockIconArea);
    }
    this->syncingLockBtn = false;

    if (this->colorDotArea) {
        gtk_widget_queue_draw(this->colorDotArea);
    }
}

void FloatingSelectionBar::onSelectionChanged(EditSelection* selection) {
    if (!this->barWidget) {
        return;
    }
    if (!selection || selection->isMoving()) {
        hide();
        return;
    }

    refreshButtonStates(selection);
    gtk_widget_show(this->barWidget);
    reposition();
}

void FloatingSelectionBar::hide() {
    if (this->colorPopover && gtk_widget_get_visible(this->colorPopover)) {
        gtk_popover_popdown(GTK_POPOVER(this->colorPopover));
    }
    if (this->barWidget) {
        gtk_widget_hide(this->barWidget);
    }
}

void FloatingSelectionBar::reposition() {
    if (!this->overlay || !this->barWidget || !gtk_widget_get_visible(this->barWidget)) {
        return;
    }
    gtk_widget_queue_resize(GTK_WIDGET(this->overlay));
}

auto FloatingSelectionBar::getChildPosition(GtkOverlay* overlay, GtkWidget* child, GdkRectangle* alloc,
                                            gpointer userData) -> gboolean {
    auto* self = static_cast<FloatingSelectionBar*>(userData);
    if (!self || child != self->barWidget) {
        return FALSE;
    }
    if (!self->boardView || !gtk_widget_get_visible(self->barWidget)) {
        return FALSE;
    }
    EditSelection* sel = self->boardView->getSelection();
    if (!sel || sel->isMoving()) {
        return FALSE;
    }
    GtkWidget* boardWidget = self->boardView->getWidget();
    if (!boardWidget) {
        return FALSE;
    }

    const auto selLayoutRect = sel->getBoundingBoxInView();
    const auto scrollPos = self->boardView->getScrollHandling()->getPosition();
    const double wx = selLayoutRect.x - scrollPos.x;
    const double wy = selLayoutRect.y - scrollPos.y;

    gint ox = static_cast<gint>(std::lround(wx));
    gint oy = static_cast<gint>(std::lround(wy));
    if (gtk_widget_get_realized(boardWidget) && gtk_widget_get_realized(GTK_WIDGET(overlay))) {
        gtk_widget_translate_coordinates(boardWidget, GTK_WIDGET(overlay), ox, oy, &ox, &oy);
    }

    GtkRequisition nat{};
    gtk_widget_get_preferred_size(self->barWidget, nullptr, &nat);
    const int barW = std::max(nat.width, 1);
    const int barH = std::max(nat.height, 1);

    const int vpW = gtk_widget_get_allocated_width(GTK_WIDGET(overlay));
    const int vpH = gtk_widget_get_allocated_height(GTK_WIDGET(overlay));
    if (vpW <= 0 || vpH <= 0) {
        return FALSE;
    }

    const srb::util::Rectangle<double> selRect{static_cast<double>(ox), static_cast<double>(oy), selLayoutRect.width,
                                             selLayoutRect.height};
    const auto pos = computeFloatingBarPosition(selRect, barW, barH, vpW, vpH);
    alloc->x = pos.x;
    alloc->y = pos.y;
    alloc->width = barW;
    alloc->height = barH;
    return TRUE;
}
