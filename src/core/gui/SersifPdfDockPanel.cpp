/*
 * Sersif Board - Native Side-by-Side PDF Workspace Dock & Direct Cross-Canvas Drag-and-Drop Capture
 */

#include "SersifPdfDockPanel.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <system_error>
#include <vector>

#include <cairo.h>
#include <gdk/gdkkeysyms.h>
#include <glib.h>

#include "control/Control.h"
#include "control/ScrollHandler.h"
#include "control/settings/Settings.h"
#include "control/zoom/ZoomControl.h"
#include "gui/MainWindow.h"
#include "gui/PageView.h"
#include "gui/XournalView.h"
#include "gui/scroll/ScrollHandling.h"
#include "model/Document.h"
#include "model/PageRef.h"
#include "model/XojPage.h"
#include "util/PathUtil.h"
#include "util/StringUtils.h"
#include "util/Util.h"
#include "util/gtk4_helper.h"
#include "view/DocumentView.h"

SersifPdfDockPanel::SersifPdfDockPanel(MainWindow* mainWindow, Control* boardControl, Control* pdfControl,
                                       GtkWidget* pdfScrolledWin, XournalView* pdfXournalView,
                                       std::function<void()> onRequestClose):
        mainWindow(mainWindow),
        boardControl(boardControl),
        pdfControl(pdfControl),
        pdfScrolledWin(pdfScrolledWin),
        pdfXournalView(pdfXournalView),
        onRequestClose(std::move(onRequestClose)) {
    if (this->pdfScrolledWin && GTK_IS_WIDGET(this->pdfScrolledWin)) {
        g_signal_connect(
                this->pdfScrolledWin, "destroy",
                G_CALLBACK(+[](GtkWidget*, gpointer data) {
                    static_cast<SersifPdfDockPanel*>(data)->pdfScrolledWin = nullptr;
                }),
                this);
    }
    buildUi();
}

SersifPdfDockPanel::~SersifPdfDockPanel() {
    if (this->aliveToken) {
        *this->aliveToken = false;
    }
    cancelActiveCrop();
    if (this->pdfScrolledWin && GTK_IS_WIDGET(this->pdfScrolledWin)) {
        g_signal_handlers_disconnect_by_data(this->pdfScrolledWin, this);
        if (this->pdfOverlay && GTK_IS_WIDGET(this->pdfOverlay) &&
            gtk_widget_get_parent(this->pdfScrolledWin) == this->pdfOverlay) {
            g_object_ref(this->pdfScrolledWin);
            gtk_container_remove(GTK_CONTAINER(this->pdfOverlay), this->pdfScrolledWin);
            g_object_unref(this->pdfScrolledWin);
        }
        this->pdfScrolledWin = nullptr;
    }
    if (this->rootBox) {
        if (GTK_IS_WIDGET(this->rootBox)) {
            g_object_unref(this->rootBox);
        }
        this->rootBox = nullptr;
    }
}

void SersifPdfDockPanel::buildUi() {
    this->rootBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    // Keep a strong non-floating reference so toggling the dock open/closed never destroys rootBox
    g_object_ref_sink(this->rootBox);
    gtk_widget_set_name(this->rootBox, "sersifPdfDock");
    gtk_widget_set_size_request(this->rootBox, 280, -1);

    // Drag & drop PDF files straight onto the split panel
    gtk_drag_dest_set(this->rootBox, GTK_DEST_DEFAULT_ALL, nullptr, 0, GDK_ACTION_COPY);
    gtk_drag_dest_add_uri_targets(this->rootBox);
    g_signal_connect(
            this->rootBox, "drag-data-received",
            G_CALLBACK(+[](GtkWidget*, GdkDragContext* ctx, gint, gint, GtkSelectionData* data, guint, guint time,
                           gpointer selfPtr) {
                auto* self = static_cast<SersifPdfDockPanel*>(selfPtr);
                bool accepted = false;
                if (self && data) {
                    if (gchar** uris = gtk_selection_data_get_uris(data)) {
                        for (int i = 0; uris[i] != nullptr; ++i) {
                            if (gchar* pathCStr = g_filename_from_uri(uris[i], nullptr, nullptr)) {
                                fs::path p = Util::fromGFilename(pathCStr);
                                g_free(pathCStr);
                                std::string ext =
                                        StringUtils::toLowerCase(std::string(char_cast(p.extension().u8string())));
                                if (ext == ".pdf") {
                                    accepted = self->loadPdf(p, 0);
                                    break;
                                }
                            }
                        }
                        g_strfreev(uris);
                    }
                }
                gtk_drag_finish(ctx, accepted ? TRUE : FALSE, FALSE, time);
            }),
            this);

    // Compact native PDF header bar
    GtkWidget* header = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(header, "sersif-pdf-header");
    gtk_box_pack_start(GTK_BOX(this->rootBox), header, FALSE, TRUE, 0);

    GtkWidget* openBtn = gtk_button_new_from_icon_name("document-open-symbolic", GTK_ICON_SIZE_MENU);
    gtk_widget_add_css_class(openBtn, "sersif-pdf-icon-btn");
    gtk_widget_set_can_focus(openBtn, FALSE);
    gtk_widget_set_tooltip_text(openBtn, "Changer de fichier PDF");
    g_signal_connect(openBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer selfPtr) {
                         if (auto* self = static_cast<SersifPdfDockPanel*>(selfPtr)) {
                             self->showOpenFileDialog();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(header), openBtn, FALSE, FALSE, 0);

    this->fileLabel = gtk_label_new("PDF");
    gtk_widget_add_css_class(this->fileLabel, "sersif-pdf-filename");
    gtk_label_set_ellipsize(GTK_LABEL(this->fileLabel), PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_max_width_chars(GTK_LABEL(this->fileLabel), 22);
    gtk_widget_set_halign(this->fileLabel, GTK_ALIGN_START);
    gtk_box_pack_start(GTK_BOX(header), this->fileLabel, FALSE, FALSE, 2);

    this->pageBtn = gtk_menu_button_new();
    gtk_widget_add_css_class(this->pageBtn, "sersif-pdf-page-badge");
    gtk_widget_set_can_focus(this->pageBtn, FALSE);
    gtk_widget_set_tooltip_text(this->pageBtn, "Aller directement à une page du PDF");
    this->pageLabel = gtk_label_new("—");
    gtk_container_add(GTK_CONTAINER(this->pageBtn), this->pageLabel);

    this->pagePopover = gtk_popover_new(this->pageBtn);
    GtkWidget* popBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(popBox, 8);
    gtk_widget_set_margin_end(popBox, 8);
    gtk_widget_set_margin_top(popBox, 8);
    gtk_widget_set_margin_bottom(popBox, 8);
    gtk_box_pack_start(GTK_BOX(popBox), gtk_label_new("Page :"), FALSE, FALSE, 0);
    this->pageSpin = gtk_spin_button_new_with_range(1, 1, 1);
    gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(this->pageSpin), TRUE);
    gtk_box_pack_start(GTK_BOX(popBox), this->pageSpin, FALSE, FALSE, 0);
    GtkWidget* goBtn = gtk_button_new_with_label("Aller");
    gtk_widget_add_css_class(goBtn, "sersif-pdf-action-btn");
    g_signal_connect(goBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer selfPtr) {
                         auto* self = static_cast<SersifPdfDockPanel*>(selfPtr);
                         if (self && self->pdfControl && self->pdfControl->getScrollHandler() && self->pageSpin &&
                             self->currentPageCount > 0) {
                             int p = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(self->pageSpin));
                             size_t target =
                                     static_cast<size_t>(std::clamp(p, 1, static_cast<int>(self->currentPageCount)) - 1);
                             self->pdfControl->getScrollHandler()->scrollToPage(target);
                             gtk_popover_popdown(GTK_POPOVER(self->pagePopover));
                         }
                     }),
                     this);
    g_signal_connect(this->pageSpin, "activate",
                     G_CALLBACK(+[](GtkEntry*, gpointer goPtr) { gtk_button_clicked(GTK_BUTTON(goPtr)); }), goBtn);
    gtk_box_pack_start(GTK_BOX(popBox), goBtn, FALSE, FALSE, 0);
    gtk_widget_show_all(popBox);
    gtk_container_add(GTK_CONTAINER(this->pagePopover), popBox);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(this->pageBtn), this->pagePopover);
    gtk_widget_set_sensitive(this->pageBtn, FALSE);
    gtk_box_pack_start(GTK_BOX(header), this->pageBtn, FALSE, FALSE, 2);

    GtkWidget* spacer = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    gtk_widget_set_hexpand(spacer, TRUE);
    gtk_box_pack_start(GTK_BOX(header), spacer, TRUE, TRUE, 0);

    // Save / Export annotated PDF
    this->exportBtn = gtk_button_new_from_icon_name("document-save-symbolic", GTK_ICON_SIZE_MENU);
    gtk_widget_add_css_class(this->exportBtn, "sersif-pdf-icon-btn");
    gtk_widget_set_can_focus(this->exportBtn, FALSE);
    gtk_widget_set_tooltip_text(this->exportBtn, "Exporter / enregistrer ce PDF annoté");
    g_signal_connect(this->exportBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer selfPtr) {
                         auto* self = static_cast<SersifPdfDockPanel*>(selfPtr);
                         if (self && self->pdfControl && self->hasDocument()) {
                             self->pdfControl->exportAsPdf();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(header), this->exportBtn, FALSE, FALSE, 0);

    // Hide split dock (keeps PDF & annotations preserved)
    GtkWidget* closeBtn = gtk_button_new_from_icon_name("window-close-symbolic", GTK_ICON_SIZE_MENU);
    gtk_widget_add_css_class(closeBtn, "sersif-pdf-icon-btn");
    gtk_widget_set_can_focus(closeBtn, FALSE);
    gtk_widget_set_tooltip_text(closeBtn, "Masquer l'espace PDF (conserve le PDF et vos annotations)");
    g_signal_connect(closeBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer selfPtr) {
                         if (auto* self = static_cast<SersifPdfDockPanel*>(selfPtr)) {
                             self->cancelActiveCrop();
                             if (self->onRequestClose) {
                                 self->onRequestClose();
                             }
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(header), closeBtn, FALSE, FALSE, 0);

    // Content stack: empty prompt vs native XournalView PDF workspace inside GtkOverlay
    this->contentStack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(this->contentStack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(this->contentStack), 140);
    gtk_box_pack_start(GTK_BOX(this->rootBox), this->contentStack, TRUE, TRUE, 0);

    GtkWidget* emptyBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_halign(emptyBox, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(emptyBox, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_start(emptyBox, 24);
    gtk_widget_set_margin_end(emptyBox, 24);

    GtkWidget* bigIcon = gtk_image_new_from_icon_name("application-pdf-symbolic", GTK_ICON_SIZE_DIALOG);
    gtk_image_set_pixel_size(GTK_IMAGE(bigIcon), 48);
    gtk_box_pack_start(GTK_BOX(emptyBox), bigIcon, FALSE, FALSE, 0);

    GtkWidget* emptyTitle = gtk_label_new("Aucun PDF ouvert");
    gtk_box_pack_start(GTK_BOX(emptyBox), emptyTitle, FALSE, FALSE, 0);

    GtkWidget* pickBtn = gtk_button_new_with_label("Choisir un fichier PDF");
    gtk_widget_add_css_class(pickBtn, "sersif-pdf-action-btn");
    g_signal_connect(pickBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer selfPtr) {
                         if (auto* self = static_cast<SersifPdfDockPanel*>(selfPtr)) {
                             self->showOpenFileDialog();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(emptyBox), pickBtn, FALSE, FALSE, 0);
    gtk_stack_add_named(GTK_STACK(this->contentStack), emptyBox, "empty");

    this->pdfOverlay = gtk_overlay_new();
    gtk_widget_set_name(this->pdfOverlay, "sersifPdfOverlay");
    gtk_widget_set_hexpand(this->pdfOverlay, TRUE);
    gtk_widget_set_vexpand(this->pdfOverlay, TRUE);
    if (this->pdfScrolledWin) {
        gtk_widget_set_hexpand(this->pdfScrolledWin, TRUE);
        gtk_widget_set_vexpand(this->pdfScrolledWin, TRUE);
        gtk_container_add(GTK_CONTAINER(this->pdfOverlay), this->pdfScrolledWin);
    }
    gtk_stack_add_named(GTK_STACK(this->contentStack), this->pdfOverlay, "viewer");
    gtk_stack_set_visible_child_name(GTK_STACK(this->contentStack), "empty");

    gtk_widget_set_sensitive(this->exportBtn, FALSE);

    gtk_widget_show_all(this->rootBox);
}

GtkWidget* SersifPdfDockPanel::getWidget() const { return this->rootBox; }

bool SersifPdfDockPanel::hasDocument() const { return this->documentLoaded && !this->currentPdfPath.empty(); }

fs::path SersifPdfDockPanel::getCurrentFilePath() const { return this->currentPdfPath; }

bool SersifPdfDockPanel::tryRestoreLastPdf() {
    if (hasDocument()) {
        return true;
    }
    if (!this->boardControl || !this->boardControl->getSettings()) {
        return false;
    }
    const std::string& saved = this->boardControl->getSettings()->getLastPdfDockPath();
    if (saved.empty()) {
        return false;
    }
    fs::path p(std::u8string_view(reinterpret_cast<const char8_t*>(saved.data()), saved.size()));
    std::error_code ec;
    if (!fs::exists(p, ec)) {
        return false;
    }
    int savedPage = std::max(0, this->boardControl->getSettings()->getLastPdfDockPage());
    return loadPdf(p, savedPage);
}

bool SersifPdfDockPanel::showOpenFileDialog() {
    GtkWindow* parent = this->mainWindow ? GTK_WINDOW(this->mainWindow->getWindow()) : nullptr;
    GtkFileChooserNative* native = gtk_file_chooser_native_new(
            "Ouvrir un document PDF", parent, GTK_FILE_CHOOSER_ACTION_OPEN, "Ouvrir", "Annuler");

    GtkFileFilter* pdfFilter = gtk_file_filter_new();
    gtk_file_filter_set_name(pdfFilter, "Documents PDF (*.pdf)");
    gtk_file_filter_add_pattern(pdfFilter, "*.pdf");
    gtk_file_filter_add_pattern(pdfFilter, "*.PDF");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(native), pdfFilter);

    if (this->boardControl && this->boardControl->getSettings()) {
        fs::path lastDir = this->boardControl->getSettings()->getLastOpenPath();
        std::error_code ec;
        if (!lastDir.empty() && fs::exists(lastDir, ec)) {
            gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(native), char_cast(lastDir.u8string().c_str()));
        }
    }

    bool opened = false;
    if (gtk_native_dialog_run(GTK_NATIVE_DIALOG(native)) == GTK_RESPONSE_ACCEPT) {
        if (char* fname = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(native))) {
            fs::path path = Util::fromGFilename(fname);
            g_free(fname);
            if (this->boardControl && this->boardControl->getSettings() && path.has_parent_path()) {
                this->boardControl->getSettings()->setLastOpenPath(path.parent_path());
            }
            opened = loadPdf(path, 0);
        }
    }
    g_object_unref(native);
    return opened;
}

bool SersifPdfDockPanel::loadPdf(const fs::path& filepath, int scrollToPage) {
    if (!this->pdfControl || filepath.empty()) {
        return false;
    }
    cancelActiveCrop();

    bool ok = this->pdfControl->openSecondaryPdf(filepath);
    if (!ok) {
        return false;
    }

    this->currentPdfPath = filepath;
    this->documentLoaded = true;

    std::string fname(char_cast(filepath.filename().u8string()));
    gtk_label_set_text(GTK_LABEL(this->fileLabel), fname.c_str());
    gtk_widget_set_tooltip_text(this->fileLabel, char_cast(filepath.u8string().c_str()));

    gtk_widget_set_sensitive(this->pageBtn, TRUE);
    gtk_widget_set_sensitive(this->exportBtn, TRUE);

    gtk_stack_set_visible_child_name(GTK_STACK(this->contentStack), "viewer");

    size_t totalPages = this->pdfControl->getDocument()->getPageCount();
    size_t targetPage = (scrollToPage > 0 && static_cast<size_t>(scrollToPage) < totalPages) ?
                                static_cast<size_t>(scrollToPage) :
                                this->pdfControl->getCurrentPageNo();
    updatePageInfo(targetPage, totalPages);

    if (this->boardControl && this->boardControl->getSettings()) {
        this->boardControl->getSettings()->setLastPdfDockPath(std::string(char_cast(filepath.u8string())));
        this->boardControl->getSettings()->setLastPdfDockPage(static_cast<int>(targetPage));
        try {
            this->boardControl->getSettings()->save();
        } catch (const std::exception& e) {
            g_warning("SersifPdfDockPanel: failed saving last PDF path: %s", e.what());
        }
    }

    Util::execInUiThread([alive = this->aliveToken, ctrl = this->pdfControl, targetPage]() {
        if (!alive || !*alive || !ctrl) {
            return;
        }
        if (ctrl->getZoomControl()) {
            if (ctrl->getZoomControl()->updateZoomFitValue()) {
                ctrl->getZoomControl()->setZoomFitMode(true);
            }
        }
        if (ctrl->getScrollHandler() && targetPage > 0) {
            ctrl->getScrollHandler()->scrollToPage(targetPage);
        }
    });

    if (this->mainWindow) {
        this->mainWindow->setFocusedCanvas(true);
    }
    return true;
}

void SersifPdfDockPanel::updatePageInfo(size_t currentPageZeroBased, size_t pageCount) {
    this->currentPageCount = pageCount;
    if (!this->pageLabel) {
        return;
    }
    if (!this->documentLoaded || pageCount == 0) {
        gtk_label_set_text(GTK_LABEL(this->pageLabel), "—");
        return;
    }
    size_t displayPage = std::min(currentPageZeroBased + 1, pageCount);
    std::string text = std::to_string(displayPage) + " / " + std::to_string(pageCount);
    gtk_label_set_text(GTK_LABEL(this->pageLabel), text.c_str());
    if (this->pageSpin) {
        gtk_spin_button_set_range(GTK_SPIN_BUTTON(this->pageSpin), 1.0, static_cast<double>(pageCount));
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(this->pageSpin), static_cast<double>(displayPage));
    }
    if (this->boardControl && this->boardControl->getSettings()) {
        this->boardControl->getSettings()->setLastPdfDockPage(static_cast<int>(currentPageZeroBased));
    }
}

void SersifPdfDockPanel::startUnifiedCapture() {
    cancelActiveCrop();
    startDualOverlays();
}

void SersifPdfDockPanel::startDualOverlays() {
    removeCropOverlays();
    removeFloatingCutout();

    this->cropModeActive = true;
    this->activeDragSource = CropSource::None;
    this->isDraggingCrop = false;
    this->dragStartX = this->dragStartY = this->dragCurX = this->dragCurY = 0.0;

    auto createOverlayArea = [&](GtkWidget* parentOverlay, CropSource srcTag) -> GtkWidget* {
        if (!parentOverlay || !GTK_IS_OVERLAY(parentOverlay)) {
            return nullptr;
        }
        GtkWidget* area = gtk_drawing_area_new();
        gtk_widget_set_hexpand(area, TRUE);
        gtk_widget_set_vexpand(area, TRUE);
        gtk_widget_add_events(area, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);
        g_object_set_data(G_OBJECT(area), "sersif-crop-source", GINT_TO_POINTER(static_cast<int>(srcTag)));
        g_signal_connect(area, "draw", G_CALLBACK(onCropDraw), this);
        g_signal_connect(area, "button-press-event", G_CALLBACK(onCropButtonPress), this);
        g_signal_connect(area, "motion-notify-event", G_CALLBACK(onCropMotion), this);
        g_signal_connect(area, "button-release-event", G_CALLBACK(onCropButtonRelease), this);
        gtk_overlay_add_overlay(GTK_OVERLAY(parentOverlay), area);
        gtk_widget_show(area);

        auto applyCrosshair = +[](GtkWidget* w, gpointer) {
            if (GdkWindow* gw = gtk_widget_get_window(w)) {
                if (GdkCursor* cross = gdk_cursor_new_from_name(gtk_widget_get_display(w), "crosshair")) {
                    gdk_window_set_cursor(gw, cross);
                    g_object_unref(cross);
                }
            }
        };
        if (gtk_widget_get_window(area)) {
            applyCrosshair(area, nullptr);
        } else {
            g_signal_connect(area, "realize", G_CALLBACK(applyCrosshair), nullptr);
        }
        return area;
    };

    if (this->mainWindow && this->mainWindow->isPdfPanelVisible() && hasDocument() && this->pdfOverlay) {
        this->pdfCropArea = createOverlayArea(this->pdfOverlay, CropSource::FromPdf);
    }
    if (this->mainWindow && this->mainWindow->getWinXournal()) {
        GtkWidget* boardOverlay = gtk_widget_get_parent(this->mainWindow->getWinXournal());
        this->boardCropArea = createOverlayArea(boardOverlay, CropSource::FromBoard);
    }

    if (this->mainWindow && this->mainWindow->getWindow() && !this->keyPressHandlerId) {
        this->keyPressHandlerId = g_signal_connect(this->mainWindow->getWindow(), "key-press-event",
                                                   G_CALLBACK(onWindowKeyPress), this);
    }
    if (this->mainWindow) {
        this->mainWindow->syncCaptureButtonState(true);
    }
}

void SersifPdfDockPanel::removeCropOverlays() {
    auto removeOne = [](GtkWidget*& area) {
        if (!area) {
            return;
        }
        if (GTK_IS_WIDGET(area)) {
            if (GtkWidget* parent = gtk_widget_get_parent(area)) {
                gtk_container_remove(GTK_CONTAINER(parent), area);
            } else {
                gtk_widget_destroy(area);
            }
        }
        area = nullptr;
    };
    removeOne(this->pdfCropArea);
    removeOne(this->boardCropArea);
    this->cropModeActive = false;
    this->activeDragSource = CropSource::None;
    this->isDraggingCrop = false;
}

void SersifPdfDockPanel::removeFloatingCutout() {
    if (this->overlayPosHandlerId && this->mainOverlayWidget && GTK_IS_WIDGET(this->mainOverlayWidget)) {
        g_signal_handler_disconnect(this->mainOverlayWidget, this->overlayPosHandlerId);
    }
    this->overlayPosHandlerId = 0;

    if (this->floatingCutWidget) {
        if (GTK_IS_WIDGET(this->floatingCutWidget)) {
            if (GtkWidget* parent = gtk_widget_get_parent(this->floatingCutWidget)) {
                gtk_container_remove(GTK_CONTAINER(parent), this->floatingCutWidget);
            } else {
                gtk_widget_destroy(this->floatingCutWidget);
            }
        }
        this->floatingCutWidget = nullptr;
    }
    this->mainOverlayWidget = nullptr;
    this->heldPixbuf.reset();
    this->isDraggingFloat = false;
}

void SersifPdfDockPanel::cancelActiveCrop() {
    if (this->keyPressHandlerId && this->mainWindow && this->mainWindow->getWindow() &&
        GTK_IS_WIDGET(this->mainWindow->getWindow())) {
        g_signal_handler_disconnect(this->mainWindow->getWindow(), this->keyPressHandlerId);
    }
    this->keyPressHandlerId = 0;
    removeCropOverlays();
    removeFloatingCutout();

    if (this->mainWindow) {
        this->mainWindow->syncCaptureButtonState(false);
    }
}

gboolean SersifPdfDockPanel::onWindowKeyPress(GtkWidget*, GdkEventKey* ev, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (self && ev && ev->keyval == GDK_KEY_Escape && (self->cropModeActive || self->floatingCutWidget)) {
        self->cancelActiveCrop();
        return TRUE;
    }
    return FALSE;
}

gboolean SersifPdfDockPanel::onCropButtonPress(GtkWidget* widget, GdkEventButton* ev, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !ev) {
        return FALSE;
    }
    if (ev->button == 3) {
        self->cancelActiveCrop();
        return TRUE;
    }
    if (ev->button == 1) {
        auto src = static_cast<CropSource>(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(widget), "sersif-crop-source")));
        self->activeDragSource = src;
        if (src == CropSource::FromPdf && self->boardCropArea && GTK_IS_WIDGET(self->boardCropArea)) {
            gtk_widget_hide(self->boardCropArea);
        } else if (src == CropSource::FromBoard && self->pdfCropArea && GTK_IS_WIDGET(self->pdfCropArea)) {
            gtk_widget_hide(self->pdfCropArea);
        }
        self->isDraggingCrop = true;
        self->dragStartX = ev->x;
        self->dragStartY = ev->y;
        self->dragCurX = ev->x;
        self->dragCurY = ev->y;
        gtk_widget_queue_draw(widget);
        return TRUE;
    }
    return FALSE;
}

gboolean SersifPdfDockPanel::onCropMotion(GtkWidget* widget, GdkEventMotion* ev, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (self && ev && self->isDraggingCrop) {
        self->dragCurX = ev->x;
        self->dragCurY = ev->y;
        gtk_widget_queue_draw(widget);
        return TRUE;
    }
    return FALSE;
}

gboolean SersifPdfDockPanel::onCropButtonRelease(GtkWidget* widget, GdkEventButton* ev, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !ev || !self->isDraggingCrop || ev->button != 1) {
        return FALSE;
    }
    CropSource src = self->activeDragSource;
    self->isDraggingCrop = false;
    double x1 = std::min(self->dragStartX, ev->x);
    double y1 = std::min(self->dragStartY, ev->y);
    double x2 = std::max(self->dragStartX, ev->x);
    double y2 = std::max(self->dragStartY, ev->y);
    self->finishCrop(src, widget, x1, y1, x2, y2);
    return TRUE;
}

gboolean SersifPdfDockPanel::onCropDraw(GtkWidget* widget, cairo_t* cr, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self) {
        return FALSE;
    }
    int allocW = gtk_widget_get_allocated_width(widget);
    int allocH = gtk_widget_get_allocated_height(widget);

    if (!self->isDraggingCrop) {
        // Pure clean dim veil + crosshair cursor without text banners
        cairo_set_source_rgba(cr, 0.03, 0.06, 0.12, 0.10);
        cairo_rectangle(cr, 0, 0, allocW, allocH);
        cairo_fill(cr);
        return TRUE;
    }

    double rx = std::min(self->dragStartX, self->dragCurX);
    double ry = std::min(self->dragStartY, self->dragCurY);
    double rw = std::abs(self->dragCurX - self->dragStartX);
    double rh = std::abs(self->dragCurY - self->dragStartY);

    cairo_save(cr);
    cairo_set_fill_rule(cr, CAIRO_FILL_RULE_EVEN_ODD);
    cairo_rectangle(cr, 0, 0, allocW, allocH);
    cairo_rectangle(cr, rx, ry, rw, rh);
    cairo_set_source_rgba(cr, 0.03, 0.06, 0.12, 0.36);
    cairo_fill(cr);
    cairo_restore(cr);

    cairo_set_source_rgb(cr, 0.22, 0.74, 0.97);
    cairo_set_line_width(cr, 2.0);
    double dashes[] = {6.0, 4.0};
    cairo_set_dash(cr, dashes, 2, 0.0);
    cairo_rectangle(cr, rx, ry, rw, rh);
    cairo_stroke(cr);

    return TRUE;
}

SersifPdfDockPanel::CapturedRegion SersifPdfDockPanel::captureViewRegion(XournalView* srcView, GtkWidget* refWidget,
                                                                       double x1, double y1, double x2,
                                                                       double y2) const {
    CapturedRegion res;
    if (!srcView || !refWidget || (x2 - x1) < 10.0 || (y2 - y1) < 10.0) {
        return res;
    }
    GtkWidget* canvasWidget = srcView->getWidget();
    if (!canvasWidget) {
        return res;
    }

    gint wx1 = 0, wy1 = 0, wx2 = 0, wy2 = 0;
    if (!gtk_widget_translate_coordinates(refWidget, canvasWidget, static_cast<gint>(std::floor(x1)),
                                          static_cast<gint>(std::floor(y1)), &wx1, &wy1) ||
        !gtk_widget_translate_coordinates(refWidget, canvasWidget, static_cast<gint>(std::ceil(x2)),
                                          static_cast<gint>(std::ceil(y2)), &wx2, &wy2)) {
        return res;
    }

    double scrollX = 0.0;
    double scrollY = 0.0;
    if (auto* sh = srcView->getScrollHandling()) {
        if (GtkAdjustment* hadj = sh->getHorizontal()) {
            scrollX = gtk_adjustment_get_value(hadj);
        }
        if (GtkAdjustment* vadj = sh->getVertical()) {
            scrollY = gtk_adjustment_get_value(vadj);
        }
    }

    double minX = static_cast<double>(std::min(wx1, wx2)) + scrollX;
    double minY = static_cast<double>(std::min(wy1, wy2)) + scrollY;
    double maxX = static_cast<double>(std::max(wx1, wx2)) + scrollX;
    double maxY = static_cast<double>(std::max(wy1, wy2)) + scrollY;
    double zoom = std::max(0.05, srcView->getZoom());

    double docW = (maxX - minX) / zoom;
    double docH = (maxY - minY) / zoom;
    if (docW < 4.0 || docH < 4.0) {
        return res;
    }

    constexpr double kMaxDim = 2600.0;
    double scale = 2.0;
    if (docW * scale > kMaxDim || docH * scale > kMaxDim) {
        scale = std::min(kMaxDim / docW, kMaxDim / docH);
    }
    int pxW = std::max(1, static_cast<int>(std::ceil(docW * scale)));
    int pxH = std::max(1, static_cast<int>(std::ceil(docH * scale)));

    cairo_surface_t* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, pxW, pxH);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surface);
        return res;
    }

    cairo_t* cr = cairo_create(surface);
    cairo_set_source_rgba(cr, 0, 0, 0, 0);
    cairo_set_operator(cr, CAIRO_OPERATOR_SOURCE);
    cairo_paint(cr);
    cairo_set_operator(cr, CAIRO_OPERATOR_OVER);
    cairo_scale(cr, scale, scale);

    DocumentView docView;
    docView.setPdfCache(srcView->getCache());

    bool drewAny = false;
    bool recordedAnchor = false;
    const auto& pages = srcView->getViewPages();
    for (size_t i = 0; i < pages.size(); ++i) {
        const auto& pvPtr = pages[i];
        if (!pvPtr) {
            continue;
        }
        auto pos = pvPtr->getPixelPosition();
        double px = static_cast<double>(pos.x);
        double py = static_cast<double>(pos.y);
        double pw = pvPtr->getDisplayWidthDouble();
        double ph = pvPtr->getDisplayHeight();
        if (px + pw < minX || px > maxX || py + ph < minY || py > maxY) {
            continue;
        }
        PageRef page = pvPtr->getPage();
        if (!page) {
            continue;
        }
        if (!recordedAnchor) {
            recordedAnchor = true;
            res.pageNr = i;
            res.docX = std::max(0.0, (minX - px) / zoom);
            res.docY = std::max(0.0, (minY - py) / zoom);
            res.docW = docW;
            res.docH = docH;
        }
        drewAny = true;
        cairo_save(cr);
        cairo_translate(cr, (px - minX) / zoom, (py - minY) / zoom);
        cairo_rectangle(cr, 0.0, 0.0, page->getWidth(), page->getHeight());
        cairo_clip(cr);
        docView.drawPage(page, cr, true, xoj::view::BACKGROUND_SHOW_ALL);
        cairo_restore(cr);
    }

    cairo_destroy(cr);
    if (!drewAny) {
        cairo_surface_destroy(surface);
        return res;
    }

    res.pixbuf.reset(gdk_pixbuf_get_from_surface(surface, 0, 0, pxW, pxH), xoj::util::adopt);
    cairo_surface_destroy(surface);
    return res;
}

void SersifPdfDockPanel::finishCrop(CropSource src, GtkWidget* refWidget, double x1, double y1, double x2, double y2) {
    XournalView* srcView = (src == CropSource::FromPdf) ?
                                   this->pdfXournalView :
                                   (this->mainWindow ? this->mainWindow->getBoardXournal() : nullptr);
    Control* srcCtrl = (src == CropSource::FromPdf) ? this->pdfControl : this->boardControl;

    GtkWidget* mainOv = this->mainWindow ? this->mainWindow->getMainOverlay() : nullptr;
    gint ox1 = 0, oy1 = 0, ox2 = 0, oy2 = 0;
    bool hasOverlayCoords =
            (mainOv && GTK_IS_OVERLAY(mainOv) && refWidget &&
             gtk_widget_translate_coordinates(refWidget, mainOv, static_cast<gint>(std::round(x1)),
                                              static_cast<gint>(std::round(y1)), &ox1, &oy1) &&
             gtk_widget_translate_coordinates(refWidget, mainOv, static_cast<gint>(std::round(x2)),
                                              static_cast<gint>(std::round(y2)), &ox2, &oy2));

    CapturedRegion cap;
    try {
        cap = captureViewRegion(srcView, refWidget, x1, y1, x2, y2);
    } catch (const std::exception& e) {
        g_warning("SersifPdfDockPanel: region capture failed: %s", e.what());
    }

    removeCropOverlays();

    if (!cap.pixbuf) {
        cancelActiveCrop();
        return;
    }

    if (hasOverlayCoords) {
        double fx = static_cast<double>(std::min(ox1, ox2));
        double fy = static_cast<double>(std::min(oy1, oy2));
        double fw = std::max(14.0, static_cast<double>(std::abs(ox2 - ox1)));
        double fh = std::max(14.0, static_cast<double>(std::abs(oy2 - oy1)));
        showFloatingCutout(std::move(cap.pixbuf), fx, fy, fw, fh);
    } else if (srcCtrl) {
        srcCtrl->clipboardPasteImageAt(cap.pixbuf.get(), cap.pageNr, cap.docX, cap.docY, cap.docW, cap.docH);
        cancelActiveCrop();
    } else {
        cancelActiveCrop();
    }
}

void SersifPdfDockPanel::showFloatingCutout(xoj::util::GObjectSPtr<GdkPixbuf> pixbuf, double overlayX, double overlayY,
                                            double overlayW, double overlayH) {
    removeFloatingCutout();

    GtkWidget* mainOv = this->mainWindow ? this->mainWindow->getMainOverlay() : nullptr;
    if (!mainOv || !GTK_IS_OVERLAY(mainOv) || !pixbuf) {
        cancelActiveCrop();
        return;
    }

    this->heldPixbuf = std::move(pixbuf);
    this->mainOverlayWidget = mainOv;
    this->floatX = overlayX;
    this->floatY = overlayY;
    this->floatW = overlayW;
    this->floatH = overlayH;
    this->isDraggingFloat = false;

    this->overlayPosHandlerId = g_signal_connect(mainOv, "get-child-position",
                                                 G_CALLBACK(onOverlayGetChildPosition), this);

    GtkWidget* card = gtk_drawing_area_new();
    gtk_widget_set_halign(card, GTK_ALIGN_START);
    gtk_widget_set_valign(card, GTK_ALIGN_START);
    gtk_widget_add_events(card, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK);
    g_signal_connect(card, "draw", G_CALLBACK(onFloatDraw), this);
    g_signal_connect(card, "button-press-event", G_CALLBACK(onFloatButtonPress), this);
    g_signal_connect(card, "motion-notify-event", G_CALLBACK(onFloatMotion), this);
    g_signal_connect(card, "button-release-event", G_CALLBACK(onFloatButtonRelease), this);

    auto applyGrabCursor = +[](GtkWidget* w, gpointer) {
        if (GdkWindow* gw = gtk_widget_get_window(w)) {
            GdkCursor* c = gdk_cursor_new_from_name(gtk_widget_get_display(w), "grab");
            if (!c) {
                c = gdk_cursor_new_from_name(gtk_widget_get_display(w), "fleur");
            }
            if (c) {
                gdk_window_set_cursor(gw, c);
                g_object_unref(c);
            }
        }
    };
    g_signal_connect(card, "realize", G_CALLBACK(applyGrabCursor), nullptr);

    this->floatingCutWidget = card;
    gtk_overlay_add_overlay(GTK_OVERLAY(mainOv), card);
    gtk_widget_show(card);
    gtk_widget_queue_resize(mainOv);
}

gboolean SersifPdfDockPanel::onOverlayGetChildPosition(GtkOverlay*, GtkWidget* child, GdkRectangle* alloc,
                                                       gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || child != self->floatingCutWidget || !alloc) {
        return FALSE;
    }
    alloc->x = static_cast<int>(std::round(self->floatX));
    alloc->y = static_cast<int>(std::round(self->floatY));
    alloc->width = std::max(14, static_cast<int>(std::round(self->floatW)));
    alloc->height = std::max(14, static_cast<int>(std::round(self->floatH)));
    return TRUE;
}

gboolean SersifPdfDockPanel::onFloatDraw(GtkWidget* widget, cairo_t* cr, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !self->heldPixbuf) {
        return FALSE;
    }
    int w = gtk_widget_get_allocated_width(widget);
    int h = gtk_widget_get_allocated_height(widget);
    int pw = std::max(1, gdk_pixbuf_get_width(self->heldPixbuf.get()));
    int ph = std::max(1, gdk_pixbuf_get_height(self->heldPixbuf.get()));

    // Crisp elevation halo + live captured image + dashed grab outline (zero text)
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.25);
    cairo_rectangle(cr, 0, 0, w, h);
    cairo_fill(cr);

    cairo_save(cr);
    cairo_scale(cr, static_cast<double>(w) / pw, static_cast<double>(h) / ph);
    gdk_cairo_set_source_pixbuf(cr, self->heldPixbuf.get(), 0.0, 0.0);
    cairo_paint(cr);
    cairo_restore(cr);

    cairo_set_source_rgb(cr, 0.22, 0.74, 0.97);
    cairo_set_line_width(cr, 2.2);
    double dashes[] = {6.0, 3.5};
    cairo_set_dash(cr, dashes, 2, 0.0);
    cairo_rectangle(cr, 1.1, 1.1, std::max(1.0, w - 2.2), std::max(1.0, h - 2.2));
    cairo_stroke(cr);
    return TRUE;
}

gboolean SersifPdfDockPanel::onFloatButtonPress(GtkWidget* widget, GdkEventButton* ev, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !ev) {
        return FALSE;
    }
    if (ev->button == 3) {
        self->cancelActiveCrop();
        return TRUE;
    }
    if (ev->button == 1) {
        self->isDraggingFloat = true;
        self->dragRootStartX = ev->x_root;
        self->dragRootStartY = ev->y_root;
        self->dragFloatStartX = self->floatX;
        self->dragFloatStartY = self->floatY;
        if (GdkWindow* gw = gtk_widget_get_window(widget)) {
            if (GdkCursor* c = gdk_cursor_new_from_name(gtk_widget_get_display(widget), "grabbing")) {
                gdk_window_set_cursor(gw, c);
                g_object_unref(c);
            }
        }
        return TRUE;
    }
    return FALSE;
}

gboolean SersifPdfDockPanel::onFloatMotion(GtkWidget* widget, GdkEventMotion* ev, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !ev || !self->isDraggingFloat) {
        return FALSE;
    }
    self->floatX = self->dragFloatStartX + (ev->x_root - self->dragRootStartX);
    self->floatY = self->dragFloatStartY + (ev->y_root - self->dragRootStartY);
    if (self->mainOverlayWidget && GTK_IS_WIDGET(self->mainOverlayWidget)) {
        int ovW = gtk_widget_get_allocated_width(self->mainOverlayWidget);
        int ovH = gtk_widget_get_allocated_height(self->mainOverlayWidget);
        if (ovW > 40 && ovH > 40) {
            self->floatX = std::clamp(self->floatX, -self->floatW * 0.5, ovW - self->floatW * 0.5);
            self->floatY = std::clamp(self->floatY, -self->floatH * 0.5, ovH - self->floatH * 0.5);
        }
    }
    gtk_widget_queue_resize(widget);
    return TRUE;
}

gboolean SersifPdfDockPanel::onFloatButtonRelease(GtkWidget*, GdkEventButton* ev, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !ev || !self->isDraggingFloat || ev->button != 1) {
        return FALSE;
    }
    self->isDraggingFloat = false;
    self->dropFloatingCutout();
    return TRUE;
}

void SersifPdfDockPanel::dropFloatingCutout() {
    if (!this->heldPixbuf || !this->mainWindow || !this->mainOverlayWidget) {
        cancelActiveCrop();
        return;
    }

    const double centerX = this->floatX + this->floatW * 0.5;
    const double centerY = this->floatY + this->floatH * 0.5;

    bool dstIsPdf = false;
    if (this->mainWindow->isPdfPanelVisible() && hasDocument() && this->pdfScrolledWin &&
        GTK_IS_WIDGET(this->pdfScrolledWin)) {
        gint px = 0, py = 0;
        if (gtk_widget_translate_coordinates(this->pdfScrolledWin, this->mainOverlayWidget, 0, 0, &px, &py)) {
            int pw = gtk_widget_get_allocated_width(this->pdfScrolledWin);
            int ph = gtk_widget_get_allocated_height(this->pdfScrolledWin);
            if (centerX >= px && centerX <= px + pw && centerY >= py && centerY <= py + ph) {
                dstIsPdf = true;
            }
        }
    }

    XournalView* dstView = dstIsPdf ? this->pdfXournalView : this->mainWindow->getBoardXournal();
    Control* dstCtrl = dstIsPdf ? this->pdfControl : this->boardControl;
    if (!dstView || !dstCtrl || !dstView->getWidget()) {
        cancelActiveCrop();
        return;
    }

    GtkWidget* canvasWidget = dstView->getWidget();
    gint vx = 0, vy = 0;
    if (!gtk_widget_translate_coordinates(this->mainOverlayWidget, canvasWidget,
                                          static_cast<gint>(std::round(this->floatX)),
                                          static_cast<gint>(std::round(this->floatY)), &vx, &vy)) {
        xoj::util::GObjectSPtr<GdkPixbuf> pb = this->heldPixbuf;
        cancelActiveCrop();
        dstCtrl->clipboardPasteImage(pb.get());
        this->mainWindow->setFocusedCanvas(dstIsPdf);
        return;
    }

    double scrollX = 0.0;
    double scrollY = 0.0;
    if (auto* sh = dstView->getScrollHandling()) {
        if (GtkAdjustment* hadj = sh->getHorizontal()) {
            scrollX = gtk_adjustment_get_value(hadj);
        }
        if (GtkAdjustment* vadj = sh->getVertical()) {
            scrollY = gtk_adjustment_get_value(vadj);
        }
    }

    const double zoom = std::max(0.05, dstView->getZoom());
    const double canvasLeft = static_cast<double>(vx) + scrollX;
    const double canvasTop = static_cast<double>(vy) + scrollY;
    const double canvasCenterX = canvasLeft + this->floatW * 0.5;
    const double canvasCenterY = canvasTop + this->floatH * 0.5;

    size_t targetPageNr = dstCtrl->getCurrentPageNo();
    double bestDist = std::numeric_limits<double>::max();
    double pagePixelX = 0.0;
    double pagePixelY = 0.0;
    double pageDocW = 595.28;
    double pageDocH = 841.89;

    const auto& pages = dstView->getViewPages();
    for (size_t i = 0; i < pages.size(); ++i) {
        const auto& pvPtr = pages[i];
        if (!pvPtr || !pvPtr->getPage()) {
            continue;
        }
        auto pos = pvPtr->getPixelPosition();
        double px = static_cast<double>(pos.x);
        double py = static_cast<double>(pos.y);
        double pw = pvPtr->getDisplayWidthDouble();
        double ph = pvPtr->getDisplayHeight();

        double dx = (canvasCenterX < px) ? (px - canvasCenterX) : (canvasCenterX > px + pw ? canvasCenterX - (px + pw) : 0.0);
        double dy = (canvasCenterY < py) ? (py - canvasCenterY) : (canvasCenterY > py + ph ? canvasCenterY - (py + ph) : 0.0);
        double d2 = dx * dx + dy * dy;
        if (d2 < bestDist) {
            bestDist = d2;
            targetPageNr = i;
            pagePixelX = px;
            pagePixelY = py;
            pageDocW = pvPtr->getPage()->getWidth();
            pageDocH = pvPtr->getPage()->getHeight();
            if (d2 == 0.0) {
                break;
            }
        }
    }

    double targetW = std::max(12.0, this->floatW / zoom);
    double targetH = std::max(12.0, this->floatH / zoom);
    if (targetW > pageDocW * 0.92) {
        double ratio = (pageDocW * 0.92) / targetW;
        targetW *= ratio;
        targetH *= ratio;
    }
    if (targetH > pageDocH * 0.92) {
        double ratio = (pageDocH * 0.92) / targetH;
        targetW *= ratio;
        targetH *= ratio;
    }

    double docX = std::clamp((canvasLeft - pagePixelX) / zoom, 0.0, std::max(0.0, pageDocW - targetW));
    double docY = std::clamp((canvasTop - pagePixelY) / zoom, 0.0, std::max(0.0, pageDocH - targetH));

    xoj::util::GObjectSPtr<GdkPixbuf> pb = this->heldPixbuf;
    cancelActiveCrop();
    dstCtrl->clipboardPasteImageAt(pb.get(), targetPageNr, docX, docY, targetW, targetH);
    this->mainWindow->setFocusedCanvas(dstIsPdf);
}
