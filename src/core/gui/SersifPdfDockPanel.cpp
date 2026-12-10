/*
 * Sersif Board - Native Side-by-Side PDF Workspace Dock & Direct Cross-Canvas Drag-and-Drop Capture
 */

#include "SersifPdfDockPanel.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <system_error>
#include <vector>

#include <cairo.h>
#include <gdk/gdkkeysyms.h>
#include <glib.h>

#include "control/Control.h"
#include "control/PdfCache.h"
#include "control/ScrollHandler.h"
#include "control/settings/Settings.h"
#include "control/zoom/ZoomControl.h"
#include "gui/MainWindow.h"
#include "gui/PageView.h"
#include "gui/RegionTransferAnimation.h"
#include "gui/BoardView.h"
#include "gui/scroll/ScrollHandling.h"
#include "model/Document.h"
#include "model/DocumentChangeType.h"
#include "model/DocumentListener.h"
#include "model/PageRef.h"
#include "model/SrbPage.h"
#include "util/PathUtil.h"
#include "util/Rectangle.h"
#include "util/StringUtils.h"
#include "util/Util.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"
#include "view/DocumentView.h"

namespace {

TransferViewport buildTransferViewport(BoardView* dstView, double maxPageCoverage, double minDocDim) {
    TransferViewport vp;
    if (!dstView || !dstView->getWidget()) {
        return vp;
    }
    vp.width = static_cast<double>(gtk_widget_get_allocated_width(dstView->getWidget()));
    vp.height = static_cast<double>(gtk_widget_get_allocated_height(dstView->getWidget()));
    if (auto* sh = dstView->getScrollHandling()) {
        if (GtkAdjustment* hadj = sh->getHorizontal()) {
            vp.scrollX = gtk_adjustment_get_value(hadj);
            double ps = gtk_adjustment_get_page_size(hadj);
            if (ps > 10.0) {
                vp.width = ps;
            }
        }
        if (GtkAdjustment* vadj = sh->getVertical()) {
            vp.scrollY = gtk_adjustment_get_value(vadj);
            double ps = gtk_adjustment_get_page_size(vadj);
            if (ps > 10.0) {
                vp.height = ps;
            }
        }
    }
    vp.zoom = std::max(0.05, dstView->getZoom());
    vp.maxPageCoverage = maxPageCoverage;
    vp.minDocDim = minDocDim;
    return vp;
}

std::vector<TransferPageLayout> buildTransferPageLayouts(BoardView* dstView) {
    std::vector<TransferPageLayout> layouts;
    if (!dstView) {
        return layouts;
    }
    const auto& pages = dstView->getViewPages();
    layouts.reserve(pages.size());
    for (size_t i = 0; i < pages.size(); ++i) {
        const auto& pvPtr = pages[i];
        if (!pvPtr || !pvPtr->getPage()) {
            continue;
        }
        auto pos = pvPtr->getPixelPosition();
        TransferPageLayout layout;
        layout.pageNr = i;
        layout.pixelX = static_cast<double>(pos.x);
        layout.pixelY = static_cast<double>(pos.y);
        layout.displayW = pvPtr->getDisplayWidthDouble();
        layout.displayH = pvPtr->getDisplayHeightDouble();
        layout.docW = pvPtr->getPage()->getWidth();
        layout.docH = pvPtr->getPage()->getHeight();
        layouts.push_back(layout);
    }
    return layouts;
}

}  // namespace

class SersifPdfDockPanel::BoardDocListener final: public DocumentListener {
public:
    explicit BoardDocListener(SersifPdfDockPanel* owner): owner(owner) {}

    void documentChanged(DocumentChangeType type) override {
        if (type == DOCUMENT_CHANGE_COMPLETE && this->owner) {
            this->owner->onBoardDocumentChanged();
        }
    }

private:
    SersifPdfDockPanel* owner = nullptr;
};

SersifPdfDockPanel::SersifPdfDockPanel(MainWindow* mainWindow, Control* boardControl, Control* pdfControl,
                                       GtkWidget* pdfScrolledWin, BoardView* pdfBoardView,
                                       std::function<void()> onRequestClose):
        mainWindow(mainWindow),
        boardControl(boardControl),
        pdfControl(pdfControl),
        pdfScrolledWin(pdfScrolledWin),
        pdfBoardView(pdfBoardView),
        onRequestClose(std::move(onRequestClose)),
        transferAnimator(std::make_unique<RegionTransferAnimator>()) {
    if (this->boardControl) {
        this->boardDocListener = std::make_unique<BoardDocListener>(this);
        this->boardDocListener->registerListener(this->boardControl);
    }
    if (this->pdfScrolledWin && GTK_IS_WIDGET(this->pdfScrolledWin)) {
        g_signal_connect(
                this->pdfScrolledWin, "destroy",
                G_CALLBACK(+[](GtkWidget*, gpointer data) {
                    static_cast<SersifPdfDockPanel*>(data)->pdfScrolledWin = nullptr;
                }),
                this);
    }
    if (this->pdfBoardView && this->pdfBoardView->getCache()) {
        this->pdfBoardView->getCache()->setMaxMemoryBytes(64ULL * 1024ULL * 1024ULL);
    }
    buildUi();
}

SersifPdfDockPanel::~SersifPdfDockPanel() {
    this->boardDocListener.reset();
    if (this->aliveToken) {
        *this->aliveToken = false;
    }
    cancelActiveCrop();
    if (this->transferAnimator) {
        this->transferAnimator->cancelAll(false);
    }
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

    GtkWidget* openBtn = gtk_button_new_from_icon_name("sersif-pdf-open", GTK_ICON_SIZE_MENU);
    gtk_widget_add_css_class(openBtn, "sersif-pdf-icon-btn");
    gtk_widget_set_can_focus(openBtn, FALSE);
    gtk_widget_set_tooltip_text(openBtn, _("Open PDF"));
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
    gtk_widget_set_tooltip_text(this->pageBtn, _("Jump to PDF page"));
    this->pageLabel = gtk_label_new("—");
    gtk_container_add(GTK_CONTAINER(this->pageBtn), this->pageLabel);

    this->pagePopover = gtk_popover_new(this->pageBtn);
    GtkWidget* popBox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_set_margin_start(popBox, 8);
    gtk_widget_set_margin_end(popBox, 8);
    gtk_widget_set_margin_top(popBox, 8);
    gtk_widget_set_margin_bottom(popBox, 8);
    gtk_box_pack_start(GTK_BOX(popBox), gtk_label_new(_("Page:")), FALSE, FALSE, 0);
    this->pageSpin = gtk_spin_button_new_with_range(1, 1, 1);
    gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(this->pageSpin), TRUE);
    gtk_box_pack_start(GTK_BOX(popBox), this->pageSpin, FALSE, FALSE, 0);
    GtkWidget* goBtn = gtk_button_new_with_label(_("Go"));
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
    this->exportBtn = gtk_button_new_from_icon_name("sersif-pdf-save", GTK_ICON_SIZE_MENU);
    gtk_widget_add_css_class(this->exportBtn, "sersif-pdf-icon-btn");
    gtk_widget_set_can_focus(this->exportBtn, FALSE);
    gtk_widget_set_tooltip_text(this->exportBtn, _("Export Annotated PDF"));
    g_signal_connect(this->exportBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer selfPtr) {
                         auto* self = static_cast<SersifPdfDockPanel*>(selfPtr);
                         if (self && self->pdfControl && self->hasDocument()) {
                             self->pdfControl->exportAsPdf();
                         }
                     }),
                     this);
    gtk_box_pack_start(GTK_BOX(header), this->exportBtn, FALSE, FALSE, 0);

    // Hide split dock (keeps PDF & annotations preserved)
    GtkWidget* closeBtn = gtk_button_new_from_icon_name("sersif-close", GTK_ICON_SIZE_MENU);
    gtk_widget_add_css_class(closeBtn, "sersif-pdf-icon-btn");
    gtk_widget_set_can_focus(closeBtn, FALSE);
    gtk_widget_set_tooltip_text(closeBtn, _("Close PDF Panel (keeps PDF and annotations)"));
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

    // Content stack: empty prompt vs native BoardView PDF workspace inside GtkOverlay
    this->contentStack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(this->contentStack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(this->contentStack), 140);
    gtk_box_pack_start(GTK_BOX(this->rootBox), this->contentStack, TRUE, TRUE, 0);

    GtkWidget* emptyBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
    gtk_widget_set_halign(emptyBox, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(emptyBox, GTK_ALIGN_CENTER);
    gtk_widget_set_margin_start(emptyBox, 24);
    gtk_widget_set_margin_end(emptyBox, 24);

    GtkWidget* bigIcon = gtk_image_new_from_icon_name("sersif-pdf-doc", GTK_ICON_SIZE_DIALOG);
    gtk_image_set_pixel_size(GTK_IMAGE(bigIcon), 48);
    gtk_box_pack_start(GTK_BOX(emptyBox), bigIcon, FALSE, FALSE, 0);

    GtkWidget* emptyTitle = gtk_label_new(_("No PDF Open\nOpen a file or drop one here"));
    gtk_label_set_justify(GTK_LABEL(emptyTitle), GTK_JUSTIFY_CENTER);
    gtk_box_pack_start(GTK_BOX(emptyBox), emptyTitle, FALSE, FALSE, 0);

    GtkWidget* pickBtn = gtk_button_new_with_label(_("Open PDF"));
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
            _("Open PDF Document"), parent, GTK_FILE_CHOOSER_ACTION_OPEN, _("Open"), _("Cancel"));

    GtkFileFilter* pdfFilter = gtk_file_filter_new();
    gtk_file_filter_set_name(pdfFilter, _("PDF Documents (*.pdf)"));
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
    ++this->pdfDocGeneration;
    if (this->transferAnimator) {
        this->transferAnimator->flushDirection(TransferDirection::BoardToPdf, false);
    }

    bool ok = this->pdfControl->openSecondaryPdf(filepath);
    if (!ok) {
        return false;
    }
    if (this->pdfBoardView && this->pdfBoardView->getCache()) {
        this->pdfBoardView->getCache()->setMaxMemoryBytes(64ULL * 1024ULL * 1024ULL);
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
    if (this->boardControl) {
        this->boardControl->clearSelection();
    }
    if (this->pdfControl) {
        this->pdfControl->clearSelection();
    }
    startDualOverlays();
}

void SersifPdfDockPanel::startDualOverlays() {
    removeCropOverlays();
    removeFloatingCutout();

    this->cropModeActive = true;
    this->backdropCommitMode = false;
    this->activeDragSource = CropSource::None;
    this->activeTouchSeq = nullptr;
    this->isDraggingCrop = false;
    this->dragStartX = this->dragStartY = this->dragCurX = this->dragCurY = 0.0;

    auto createOverlayArea = [&](GtkWidget* parentOverlay, CropSource srcTag) -> GtkWidget* {
        if (!parentOverlay || !GTK_IS_OVERLAY(parentOverlay)) {
            return nullptr;
        }
        GtkWidget* area = gtk_drawing_area_new();
        gtk_widget_set_hexpand(area, TRUE);
        gtk_widget_set_vexpand(area, TRUE);
        gtk_widget_set_can_focus(area, TRUE);
        gtk_widget_set_support_multidevice(area, TRUE);
        gtk_widget_add_events(area, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK |
                                            GDK_TOUCH_MASK | GDK_KEY_PRESS_MASK);
        g_object_set_data(G_OBJECT(area), "sersif-crop-source", GINT_TO_POINTER(static_cast<int>(srcTag)));
        g_signal_connect(area, "draw", G_CALLBACK(onCropDraw), this);
        g_signal_connect(area, "button-press-event", G_CALLBACK(onCropButtonPress), this);
        g_signal_connect(area, "motion-notify-event", G_CALLBACK(onCropMotion), this);
        g_signal_connect(area, "button-release-event", G_CALLBACK(onCropButtonRelease), this);
        g_signal_connect(area, "touch-event", G_CALLBACK(onCropTouch), this);
        gtk_overlay_add_overlay(GTK_OVERLAY(parentOverlay), area);
        gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(parentOverlay), area, FALSE);
        gtk_widget_show(area);

        auto raiseAndSetCursor = +[](GtkWidget* w, gpointer) {
            if (GdkWindow* gw = gtk_widget_get_window(w)) {
                gdk_window_raise(gw);
                if (GdkCursor* cross = gdk_cursor_new_from_name(gtk_widget_get_display(w), "crosshair")) {
                    gdk_window_set_cursor(gw, cross);
                    g_object_unref(cross);
                }
            }
        };
        if (gtk_widget_get_window(area)) {
            raiseAndSetCursor(area, nullptr);
        } else {
            g_signal_connect(area, "realize", G_CALLBACK(raiseAndSetCursor), nullptr);
        }
        g_signal_connect(area, "map", G_CALLBACK(raiseAndSetCursor), nullptr);
        return area;
    };

    if (this->mainWindow && this->mainWindow->isPdfPanelVisible() && hasDocument() && this->pdfOverlay) {
        this->pdfCropArea = createOverlayArea(this->pdfOverlay, CropSource::FromPdf);
    }
    if (this->mainWindow && this->mainWindow->getWinBoard()) {
        GtkWidget* boardOverlay = gtk_widget_get_parent(this->mainWindow->getWinBoard());
        this->boardCropArea = createOverlayArea(boardOverlay, CropSource::FromBoard);
    }

    if (!this->pdfCropArea && !this->boardCropArea) {
        cancelActiveCrop();
        return;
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
            if (gtk_widget_has_grab(area)) {
                gtk_grab_remove(area);
            }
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
    this->backdropCommitMode = false;
    this->activeDragSource = CropSource::None;
    this->activeTouchSeq = nullptr;
    this->isDraggingCrop = false;
}

void SersifPdfDockPanel::switchOverlaysToClickBackdrop() {
    this->cropModeActive = false;
    this->backdropCommitMode = true;
    this->activeDragSource = CropSource::None;
    this->activeTouchSeq = nullptr;
    this->isDraggingCrop = false;

    auto resetArea = [](GtkWidget* area) {
        if (!area || !GTK_IS_WIDGET(area)) {
            return;
        }
        if (gtk_widget_has_grab(area)) {
            gtk_grab_remove(area);
        }
        gtk_widget_show(area);
        if (GdkWindow* gw = gtk_widget_get_window(area)) {
            gdk_window_set_cursor(gw, nullptr);
        }
        gtk_widget_queue_draw(area);
    };
    resetArea(this->pdfCropArea);
    resetArea(this->boardCropArea);
}

void SersifPdfDockPanel::removeFloatingCutout() {
    if (this->overlayPosHandlerId && this->mainOverlayWidget && GTK_IS_WIDGET(this->mainOverlayWidget)) {
        g_signal_handler_disconnect(this->mainOverlayWidget, this->overlayPosHandlerId);
    }
    this->overlayPosHandlerId = 0;

    auto removeOverlayWidget = [](GtkWidget*& w) {
        if (!w) {
            return;
        }
        if (GTK_IS_WIDGET(w)) {
            if (gtk_widget_has_grab(w)) {
                gtk_grab_remove(w);
            }
            if (GtkWidget* parent = gtk_widget_get_parent(w)) {
                gtk_container_remove(GTK_CONTAINER(parent), w);
            } else {
                gtk_widget_destroy(w);
            }
        }
        w = nullptr;
    };

    removeOverlayWidget(this->transferArrowBtn);
    removeOverlayWidget(this->floatingCutWidget);

    this->mainOverlayWidget = nullptr;
    this->heldPixbuf.reset();
    this->cutoutSource = CropSource::None;
    this->cutoutTransparentInk = false;
    this->cutoutBgColor = Color{0xffffffU};
    this->cutoutSrcPageNr = 0;
    this->cutoutSrcDocX = 0.0;
    this->cutoutSrcDocY = 0.0;
    this->cutoutSrcDocW = 0.0;
    this->cutoutSrcDocH = 0.0;
    this->floatDragMode = FloatDragMode::None;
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

void SersifPdfDockPanel::onPdfDockShown() {
    if (this->pdfBoardView) {
        if (auto* cache = this->pdfBoardView->getCache()) {
            cache->setMaxMemoryBytes(64ULL * 1024ULL * 1024ULL);
        }
        this->pdfBoardView->setMemoryCleanupActive(true);
    }
}

void SersifPdfDockPanel::onPdfDockHidden() {
    cancelActiveCrop();
    if (this->transferAnimator) {
        this->transferAnimator->flushDirection(TransferDirection::BoardToPdf, true);
    }
    if (this->pdfBoardView) {
        this->pdfBoardView->releaseAllBuffersAndCaches();
        this->pdfBoardView->setMemoryCleanupActive(false);
    }
}

void SersifPdfDockPanel::onBoardDocumentChanged() {
    ++this->boardDocGeneration;
    if (this->transferAnimator) {
        this->transferAnimator->flushDirection(TransferDirection::PdfToBoard, false);
    }
}

gboolean SersifPdfDockPanel::onWindowKeyPress(GtkWidget*, GdkEventKey* ev, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !ev) {
        return FALSE;
    }
    if ((ev->keyval == GDK_KEY_Escape || ev->keyval == GDK_KEY_Delete || ev->keyval == GDK_KEY_BackSpace) &&
        (self->cropModeActive || self->floatingCutWidget)) {
        self->cancelActiveCrop();
        return TRUE;
    }
    if ((ev->keyval == GDK_KEY_Return || ev->keyval == GDK_KEY_KP_Enter) && self->floatingCutWidget) {
        self->dropFloatingCutout();
        return TRUE;
    }
    return FALSE;
}

bool SersifPdfDockPanel::beginCropDrag(GtkWidget* widget, double x, double y) {
    if (!widget || !this->cropModeActive) {
        return false;
    }
    auto src = static_cast<CropSource>(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(widget), "sersif-crop-source")));
    this->activeDragSource = src;
    if (src == CropSource::FromPdf && this->boardCropArea && GTK_IS_WIDGET(this->boardCropArea)) {
        gtk_widget_hide(this->boardCropArea);
    } else if (src == CropSource::FromBoard && this->pdfCropArea && GTK_IS_WIDGET(this->pdfCropArea)) {
        gtk_widget_hide(this->pdfCropArea);
    }
    this->isDraggingCrop = true;
    this->dragStartX = x;
    this->dragStartY = y;
    this->dragCurX = x;
    this->dragCurY = y;
    gtk_grab_add(widget);
    gtk_widget_queue_draw(widget);
    return true;
}

bool SersifPdfDockPanel::updateCropDrag(GtkWidget* widget, double x, double y) {
    if (!widget || !this->isDraggingCrop) {
        return false;
    }
    this->dragCurX = x;
    this->dragCurY = y;
    gtk_widget_queue_draw(widget);
    return true;
}

bool SersifPdfDockPanel::endCropDrag(GtkWidget* widget, double x, double y) {
    if (!widget || !this->isDraggingCrop) {
        return false;
    }
    if (gtk_widget_has_grab(widget)) {
        gtk_grab_remove(widget);
    }
    CropSource src = this->activeDragSource;
    this->isDraggingCrop = false;
    this->activeTouchSeq = nullptr;
    double x1 = std::min(this->dragStartX, x);
    double y1 = std::min(this->dragStartY, y);
    double x2 = std::max(this->dragStartX, x);
    double y2 = std::max(this->dragStartY, y);
    finishCrop(src, widget, x1, y1, x2, y2);
    return true;
}

gboolean SersifPdfDockPanel::onCropButtonPress(GtkWidget* widget, GdkEventButton* ev, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !ev) {
        return FALSE;
    }
    if (gdk_event_get_pointer_emulated(reinterpret_cast<GdkEvent*>(ev))) {
        return TRUE;
    }
    if (self->backdropCommitMode && self->floatingCutWidget) {
        if (ev->button == 3) {
            self->cancelActiveCrop();
            return TRUE;
        }
        if (ev->button == 1) {
            self->dropFloatingCutout();
            return TRUE;
        }
        return TRUE;
    }
    if (ev->button == 3) {
        self->cancelActiveCrop();
        return TRUE;
    }
    if (ev->button == 1) {
        return self->beginCropDrag(widget, ev->x, ev->y) ? TRUE : FALSE;
    }
    return FALSE;
}

gboolean SersifPdfDockPanel::onCropMotion(GtkWidget* widget, GdkEventMotion* ev, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !ev) {
        return FALSE;
    }
    if (gdk_event_get_pointer_emulated(reinterpret_cast<GdkEvent*>(ev))) {
        return TRUE;
    }
    return self->updateCropDrag(widget, ev->x, ev->y) ? TRUE : FALSE;
}

gboolean SersifPdfDockPanel::onCropButtonRelease(GtkWidget* widget, GdkEventButton* ev, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !ev || ev->button != 1) {
        return FALSE;
    }
    if (gdk_event_get_pointer_emulated(reinterpret_cast<GdkEvent*>(ev))) {
        return TRUE;
    }
    return self->endCropDrag(widget, ev->x, ev->y) ? TRUE : FALSE;
}

gboolean SersifPdfDockPanel::onCropTouch(GtkWidget* widget, GdkEventTouch* ev, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !ev) {
        return FALSE;
    }
    if (self->backdropCommitMode && self->floatingCutWidget) {
        if (ev->type == GDK_TOUCH_BEGIN) {
            self->dropFloatingCutout();
        }
        return TRUE;
    }
    if (!self->cropModeActive) {
        return FALSE;
    }
    switch (ev->type) {
        case GDK_TOUCH_BEGIN:
            if (!self->isDraggingCrop) {
                self->activeTouchSeq = ev->sequence;
                return self->beginCropDrag(widget, ev->x, ev->y) ? TRUE : FALSE;
            }
            return TRUE;
        case GDK_TOUCH_UPDATE:
            if (self->isDraggingCrop && self->activeTouchSeq == ev->sequence) {
                self->updateCropDrag(widget, ev->x, ev->y);
            }
            return TRUE;
        case GDK_TOUCH_END:
            if (self->isDraggingCrop && self->activeTouchSeq == ev->sequence) {
                self->endCropDrag(widget, ev->x, ev->y);
            }
            return TRUE;
        case GDK_TOUCH_CANCEL:
            if (self->activeTouchSeq == ev->sequence) {
                self->cancelActiveCrop();
            }
            return TRUE;
        default:
            return FALSE;
    }
}

gboolean SersifPdfDockPanel::onCropDraw(GtkWidget* widget, cairo_t* cr, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self) {
        return FALSE;
    }
    if (self->backdropCommitMode) {
        return TRUE;
    }
    int allocW = gtk_widget_get_allocated_width(widget);
    int allocH = gtk_widget_get_allocated_height(widget);

    if (!self->isDraggingCrop) {
        cairo_set_source_rgba(cr, 0.03, 0.06, 0.12, 0.20);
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
    cairo_set_source_rgba(cr, 0.02, 0.05, 0.10, 0.48);
    cairo_fill(cr);
    cairo_restore(cr);

    // Outer dark halo + crisp sky-blue dashed border + corner handles
    cairo_save(cr);
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.55);
    cairo_set_line_width(cr, 3.5);
    cairo_rectangle(cr, rx, ry, rw, rh);
    cairo_stroke(cr);

    cairo_set_source_rgb(cr, 0.22, 0.74, 0.97);
    cairo_set_line_width(cr, 2.0);
    double dashes[] = {7.0, 4.0};
    cairo_set_dash(cr, dashes, 2, 0.0);
    cairo_rectangle(cr, rx, ry, rw, rh);
    cairo_stroke(cr);
    cairo_restore(cr);

    if (rw >= 20.0 && rh >= 20.0) {
        constexpr double kHandle = 7.0;
        const double pts[4][2] = {{rx, ry}, {rx + rw, ry}, {rx, ry + rh}, {rx + rw, ry + rh}};
        cairo_save(cr);
        for (const auto& pt: pts) {
            cairo_rectangle(cr, pt[0] - kHandle * 0.5, pt[1] - kHandle * 0.5, kHandle, kHandle);
        }
        cairo_set_source_rgb(cr, 0.98, 0.99, 1.0);
        cairo_fill_preserve(cr);
        cairo_set_source_rgb(cr, 0.06, 0.52, 0.88);
        cairo_set_line_width(cr, 1.5);
        cairo_stroke(cr);
        cairo_restore(cr);
    }

    return TRUE;
}

SersifPdfDockPanel::CapturedRegion SersifPdfDockPanel::captureViewRegion(BoardView* srcView, GtkWidget* refWidget,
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
    bool transparentInk = (srcView != this->pdfBoardView);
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
        if (page->getBackgroundType().isPdfPage() || page->getBackgroundType().isImagePage()) {
            transparentInk = false;
        }
    }

    if (!transparentInk && srcView == this->pdfBoardView) {
        cairo_save(cr);
        cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
        cairo_paint(cr);
        cairo_restore(cr);
    }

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
            res.bgColor = page->getBackgroundColor();
        }
        drewAny = true;
        cairo_save(cr);
        cairo_translate(cr, (px - minX) / zoom, (py - minY) / zoom);
        cairo_rectangle(cr, 0.0, 0.0, page->getWidth(), page->getHeight());
        cairo_clip(cr);
        static constexpr srb::view::BackgroundFlags kTransparentInkFlags = {
                srb::view::HIDE_PDF_BACKGROUND, srb::view::HIDE_IMAGE_BACKGROUND, srb::view::HIDE_RULING_BACKGROUND,
                srb::view::DONT_FORCE_BACKGROUND_COLOR, srb::view::USE_DOCUMENT_VISIBILITY};
        docView.drawPage(page, cr, true, transparentInk ? kTransparentInkFlags : srb::view::BACKGROUND_SHOW_ALL);
        cairo_restore(cr);
    }

    cairo_destroy(cr);
    if (!drewAny) {
        cairo_surface_destroy(surface);
        return res;
    }

    res.transparentInk = transparentInk;
    res.pixbuf.reset(gdk_pixbuf_get_from_surface(surface, 0, 0, pxW, pxH), srb::util::adopt);
    cairo_surface_destroy(surface);
    return res;
}

srb::util::GObjectSPtr<GdkPixbuf> SersifPdfDockPanel::flattenPixbufOnBg(GdkPixbuf* src, Color bgColor) const {
    if (!src) {
        return {};
    }
    int w = gdk_pixbuf_get_width(src);
    int h = gdk_pixbuf_get_height(src);
    if (w <= 0 || h <= 0) {
        return {};
    }
    cairo_surface_t* surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, w, h);
    if (cairo_surface_status(surface) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(surface);
        return {};
    }
    cairo_t* cr = cairo_create(surface);
    Util::cairo_set_source_rgbi(cr, bgColor, 1.0);
    cairo_paint(cr);
    gdk_cairo_set_source_pixbuf(cr, src, 0.0, 0.0);
    cairo_paint(cr);
    cairo_destroy(cr);

    srb::util::GObjectSPtr<GdkPixbuf> out(gdk_pixbuf_get_from_surface(surface, 0, 0, w, h), srb::util::adopt);
    cairo_surface_destroy(surface);
    return out;
}

void SersifPdfDockPanel::copyHeldPixbufToClipboard() const {
    if (!this->heldPixbuf) {
        return;
    }
    if (GtkClipboard* clip = gtk_clipboard_get(GDK_SELECTION_CLIPBOARD)) {
        gtk_clipboard_set_image(clip, this->heldPixbuf.get());
    }
}

void SersifPdfDockPanel::launchCrossCanvasTransfer(BoardView* dstView, Control* dstCtrl, bool dstIsPdf,
                                                   bool isDropPlacement, srb::util::GObjectSPtr<GdkPixbuf> pixbuf,
                                                   double dropWidgetLeft, double dropWidgetTop) {
    if (!dstView || !dstCtrl || !dstView->getWidget() || !pixbuf) {
        cancelActiveCrop();
        return;
    }

    const TransferRect srcOverlayRect{this->floatX, this->floatY, this->floatW, this->floatH};
    const bool transparentInk = (!dstIsPdf) && this->cutoutTransparentInk;

    const TransferViewport vp = buildTransferViewport(dstView, isDropPlacement ? 0.96 : 0.85,
                                                      isDropPlacement ? 12.0 : 16.0);
    const std::vector<TransferPageLayout> pageLayouts = buildTransferPageLayouts(dstView);
    const size_t fallbackPageNr = dstCtrl->getCurrentPageNo();

    const TransferPlacementResult placement =
            isDropPlacement ?
                    computeDropCanvasPlacement(vp, pageLayouts, fallbackPageNr, dropWidgetLeft, dropWidgetTop,
                                               srcOverlayRect.w, srcOverlayRect.h) :
                    computeOppositeCanvasPlacement(vp, pageLayouts, fallbackPageNr, srcOverlayRect.w,
                                                   srcOverlayRect.h);

    GtkWidget* mainOv = this->mainWindow ? this->mainWindow->getMainOverlay() : nullptr;
    GtkWidget* dstWidget = dstView->getWidget();
    gint originX = 0;
    gint originY = 0;
    const bool canAnimate = this->transferAnimator && mainOv && GTK_IS_OVERLAY(mainOv) &&
                            gtk_widget_get_mapped(mainOv) && dstWidget && GTK_IS_WIDGET(dstWidget) &&
                            gtk_widget_get_mapped(dstWidget) &&
                            gtk_widget_translate_coordinates(dstWidget, mainOv, 0, 0, &originX, &originY);

    cancelActiveCrop();

    const TransferDirection direction = dstIsPdf ? TransferDirection::BoardToPdf : TransferDirection::PdfToBoard;

    const uint64_t capturedGen = dstIsPdf ? this->pdfDocGeneration : this->boardDocGeneration;
    auto commitPaste = [alive = this->aliveToken, self = this, dstCtrl, pb = pixbuf, placement, dstIsPdf,
                        isDropPlacement, capturedGen]() {
        if (!alive || !*alive || !dstCtrl) {
            return;
        }
        const uint64_t currentGen = dstIsPdf ? self->pdfDocGeneration : self->boardDocGeneration;
        if (capturedGen != currentGen) {
            return;
        }
        Document* doc = dstCtrl->getDocument();
        if (!doc || placement.pageNr >= doc->getPageCount()) {
            return;
        }
        dstCtrl->clipboardPasteImageAt(pb.get(), placement.pageNr, placement.docX, placement.docY, placement.targetW,
                                       placement.targetH);
        if (isDropPlacement) {
            dstCtrl->clearSelection();
        }
        if (self->mainWindow) {
            self->mainWindow->setFocusedCanvas(dstIsPdf);
        }
    };

    if (canAnimate) {
        TransferFlightSpec spec;
        spec.pixbuf = std::move(pixbuf);
        spec.srcOverlayRect = srcOverlayRect;
        spec.dstOverlayRect = mapWidgetRectToOverlay(placement.dstWidgetRect, static_cast<double>(originX),
                                                     static_cast<double>(originY));
        spec.direction = direction;
        spec.transparentInk = transparentInk;
        spec.dstRectResolver = [alive = this->aliveToken, dstView, mainOv, pageNr = placement.pageNr,
                                docX = placement.docX, docY = placement.docY, targetW = placement.targetW,
                                targetH = placement.targetH]() -> std::optional<TransferRect> {
            if (!alive || !*alive || !dstView || !mainOv || !GTK_IS_OVERLAY(mainOv) ||
                !gtk_widget_get_mapped(mainOv)) {
                return std::nullopt;
            }
            GtkWidget* dw = dstView->getWidget();
            if (!dw || !GTK_IS_WIDGET(dw) || !gtk_widget_get_mapped(dw)) {
                return std::nullopt;
            }
            const auto& pages = dstView->getViewPages();
            if (pageNr >= pages.size() || !pages[pageNr] || !pages[pageNr]->getPage()) {
                return std::nullopt;
            }
            const auto widgetRect =
                    pages[pageNr]->toWidgetCoordinates(srb::util::Rectangle<double>{docX, docY, targetW, targetH});
            gint ox = 0;
            gint oy = 0;
            if (!gtk_widget_translate_coordinates(dw, mainOv, 0, 0, &ox, &oy)) {
                return std::nullopt;
            }
            return mapWidgetRectToOverlay(TransferRect{widgetRect.x, widgetRect.y, widgetRect.width, widgetRect.height},
                                          static_cast<double>(ox), static_cast<double>(oy));
        };
        spec.onLandCommit = std::move(commitPaste);
        this->transferAnimator->startFlight(mainOv, std::move(spec));
    } else {
        commitPaste();
    }
}

void SersifPdfDockPanel::sendCutoutToOppositeCanvas() {
    if (!this->heldPixbuf || !this->mainWindow) {
        cancelActiveCrop();
        return;
    }

    const bool dstIsPdf = (this->cutoutSource == CropSource::FromBoard);
    if (dstIsPdf && (!this->mainWindow->isPdfPanelVisible() || !hasDocument())) {
        return;
    }

    BoardView* dstView = dstIsPdf ? this->pdfBoardView : this->mainWindow->getMainBoard();
    Control* dstCtrl = dstIsPdf ? this->pdfControl : this->boardControl;
    if (!dstView || !dstCtrl || !dstView->getWidget()) {
        cancelActiveCrop();
        return;
    }

    srb::util::GObjectSPtr<GdkPixbuf> pb = this->heldPixbuf;
    if (dstIsPdf && this->cutoutTransparentInk) {
        if (auto flattened = flattenPixbufOnBg(pb.get(), this->cutoutBgColor)) {
            pb = std::move(flattened);
        }
    }

    launchCrossCanvasTransfer(dstView, dstCtrl, dstIsPdf, false, std::move(pb), 0.0, 0.0);
}

void SersifPdfDockPanel::finishCrop(CropSource src, GtkWidget* refWidget, double x1, double y1, double x2, double y2) {
    BoardView* srcView = (src == CropSource::FromPdf) ?
                                   this->pdfBoardView :
                                   (this->mainWindow ? this->mainWindow->getMainBoard() : nullptr);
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

    if (!cap.pixbuf) {
        cancelActiveCrop();
        return;
    }

    if (hasOverlayCoords) {
        switchOverlaysToClickBackdrop();
        double fx = static_cast<double>(std::min(ox1, ox2));
        double fy = static_cast<double>(std::min(oy1, oy2));
        double fw = std::max(18.0, static_cast<double>(std::abs(ox2 - ox1)));
        double fh = std::max(18.0, static_cast<double>(std::abs(oy2 - oy1)));
        showFloatingCutout(std::move(cap.pixbuf), fx, fy, fw, fh, src, cap.pageNr, cap.docX, cap.docY, cap.docW,
                           cap.docH, cap.transparentInk, cap.bgColor);
    } else if (srcCtrl) {
        cancelActiveCrop();
        srcCtrl->clipboardPasteImageAt(cap.pixbuf.get(), cap.pageNr, cap.docX, cap.docY, cap.docW, cap.docH);
    } else {
        cancelActiveCrop();
    }
}

namespace {
constexpr double kFloatPad = 18.0;
}

void SersifPdfDockPanel::showFloatingCutout(srb::util::GObjectSPtr<GdkPixbuf> pixbuf, double overlayX, double overlayY,
                                            double overlayW, double overlayH, CropSource src, size_t srcPageNr,
                                            double srcDocX, double srcDocY, double srcDocW, double srcDocH,
                                            bool transparentInk, Color bgColor) {
    removeFloatingCutout();

    GtkWidget* mainOv = this->mainWindow ? this->mainWindow->getMainOverlay() : nullptr;
    if (!mainOv || !GTK_IS_OVERLAY(mainOv) || !pixbuf) {
        cancelActiveCrop();
        return;
    }

    this->heldPixbuf = std::move(pixbuf);
    this->cutoutSource = src;
    this->cutoutTransparentInk = transparentInk;
    this->cutoutBgColor = bgColor;
    this->cutoutSrcPageNr = srcPageNr;
    this->cutoutSrcDocX = srcDocX;
    this->cutoutSrcDocY = srcDocY;
    this->cutoutSrcDocW = srcDocW;
    this->cutoutSrcDocH = srcDocH;
    this->mainOverlayWidget = mainOv;
    this->floatX = overlayX;
    this->floatY = overlayY;
    this->floatW = overlayW;
    this->floatH = overlayH;
    this->floatDragMode = FloatDragMode::None;
    this->isDraggingFloat = false;

    copyHeldPixbufToClipboard();

    this->overlayPosHandlerId = g_signal_connect(mainOv, "get-child-position",
                                                 G_CALLBACK(onOverlayGetChildPosition), this);

    GtkWidget* card = gtk_event_box_new();
    gtk_event_box_set_visible_window(GTK_EVENT_BOX(card), FALSE);
    gtk_event_box_set_above_child(GTK_EVENT_BOX(card), TRUE);
    gtk_widget_set_app_paintable(card, TRUE);
    gtk_widget_set_halign(card, GTK_ALIGN_START);
    gtk_widget_set_valign(card, GTK_ALIGN_START);
    gtk_widget_set_support_multidevice(card, TRUE);
    gtk_widget_add_events(card, GDK_BUTTON_PRESS_MASK | GDK_BUTTON_RELEASE_MASK | GDK_POINTER_MOTION_MASK |
                                        GDK_LEAVE_NOTIFY_MASK);
    g_signal_connect(card, "draw", G_CALLBACK(onFloatDraw), this);
    g_signal_connect(card, "button-press-event", G_CALLBACK(onFloatButtonPress), this);
    g_signal_connect(card, "motion-notify-event", G_CALLBACK(onFloatMotion), this);
    g_signal_connect(card, "button-release-event", G_CALLBACK(onFloatButtonRelease), this);
    g_signal_connect(card, "leave-notify-event",
                     G_CALLBACK(+[](GtkWidget* w, GdkEventCrossing*, gpointer userData) -> gboolean {
                         auto* self = static_cast<SersifPdfDockPanel*>(userData);
                         if (self && !self->isDraggingFloat) {
                             if (GdkWindow* gw = gtk_widget_get_window(w)) {
                                 gdk_window_set_cursor(gw, nullptr);
                             }
                         }
                         return FALSE;
                     }),
                     this);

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

    gtk_widget_set_size_request(card, std::max(24, static_cast<int>(std::round(overlayW + 2.0 * kFloatPad))),
                                std::max(24, static_cast<int>(std::round(overlayH + 2.0 * kFloatPad))));
    this->floatingCutWidget = card;
    gtk_overlay_add_overlay(GTK_OVERLAY(mainOv), card);
    gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(mainOv), card, FALSE);
    gtk_widget_show(card);

    const bool showArrow =
            (src == CropSource::FromPdf) ||
            (src == CropSource::FromBoard && this->mainWindow && this->mainWindow->isPdfPanelVisible() && hasDocument());
    if (showArrow) {
        GtkWidget* arrowBtn = gtk_button_new();
        gtk_widget_add_css_class(arrowBtn, "sersif-crop-arrow-btn");
        gtk_widget_set_halign(arrowBtn, GTK_ALIGN_START);
        gtk_widget_set_valign(arrowBtn, GTK_ALIGN_START);
        gtk_widget_set_can_focus(arrowBtn, FALSE);

        const char* iconName = (src == CropSource::FromPdf) ? "go-previous-symbolic" : "go-next-symbolic";
        const char* tip = (src == CropSource::FromPdf) ? _("Send to Board") : _("Send to PDF");
        GtkWidget* icon = gtk_image_new_from_icon_name(iconName, GTK_ICON_SIZE_BUTTON);
        gtk_button_set_image(GTK_BUTTON(arrowBtn), icon);
        gtk_button_set_always_show_image(GTK_BUTTON(arrowBtn), TRUE);
        gtk_widget_set_tooltip_text(arrowBtn, tip);

        g_signal_connect(arrowBtn, "clicked", G_CALLBACK(+[](GtkButton*, gpointer selfPtr) {
                             if (auto* self = static_cast<SersifPdfDockPanel*>(selfPtr)) {
                                 self->sendCutoutToOppositeCanvas();
                             }
                         }),
                         this);

        this->transferArrowBtn = arrowBtn;
        gtk_overlay_add_overlay(GTK_OVERLAY(mainOv), arrowBtn);
        gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(mainOv), arrowBtn, FALSE);
        gtk_widget_show_all(arrowBtn);
    }

    gtk_widget_queue_resize(mainOv);
}

gboolean SersifPdfDockPanel::onOverlayGetChildPosition(GtkOverlay* overlay, GtkWidget* child, GdkRectangle* alloc,
                                                       gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !alloc) {
        return FALSE;
    }
    if (child == self->floatingCutWidget) {
        alloc->x = static_cast<int>(std::round(self->floatX - kFloatPad));
        alloc->y = static_cast<int>(std::round(self->floatY - kFloatPad));
        alloc->width = std::max(24, static_cast<int>(std::round(self->floatW + 2.0 * kFloatPad)));
        alloc->height = std::max(24, static_cast<int>(std::round(self->floatH + 2.0 * kFloatPad)));
        return TRUE;
    }
    if (child == self->transferArrowBtn) {
        GtkRequisition natReq{};
        gtk_widget_get_preferred_size(child, nullptr, &natReq);
        int aw = std::max(44, natReq.width);
        int ah = std::max(30, natReq.height);
        int ovW = overlay ? gtk_widget_get_allocated_width(GTK_WIDGET(overlay)) : 0;
        int ovH = overlay ? gtk_widget_get_allocated_height(GTK_WIDGET(overlay)) : 0;

        int ax = static_cast<int>(std::round(self->floatX + (self->floatW - aw) * 0.5));
        int ay = static_cast<int>(std::round(self->floatY + self->floatH + 10.0));
        if (ovH > 80 && ay + ah > ovH - 10) {
            ay = static_cast<int>(std::round(self->floatY - ah - 10.0));
        }
        if (ovW > aw + 16) {
            ax = std::clamp(ax, 8, ovW - aw - 8);
        } else {
            ax = std::max(8, ax);
        }
        if (ovH > ah + 16) {
            ay = std::clamp(ay, 8, ovH - ah - 8);
        } else {
            ay = std::max(8, ay);
        }
        alloc->x = ax;
        alloc->y = ay;
        alloc->width = aw;
        alloc->height = ah;
        return TRUE;
    }
    return FALSE;
}

SersifPdfDockPanel::FloatDragMode SersifPdfDockPanel::hitTestFloatHandle(double localX, double localY) const {
    const double rx = kFloatPad;
    const double ry = kFloatPad;
    const double rw = std::max(18.0, this->floatW);
    const double rh = std::max(18.0, this->floatH);

    // Top-right close/delete red button
    const double closeCx = rx + rw + 9.0;
    const double closeCy = ry - 9.0;
    if (std::hypot(localX - closeCx, localY - closeCy) <= 9.5) {
        return FloatDragMode::CloseBtn;
    }

    auto nearHandle = [&](double hx, double hy) {
        return std::abs(localX - hx) <= 7.5 && std::abs(localY - hy) <= 7.5;
    };

    if (nearHandle(rx, ry)) {
        return FloatDragMode::ResizeNW;
    }
    if (nearHandle(rx + rw * 0.5, ry)) {
        return FloatDragMode::ResizeN;
    }
    if (nearHandle(rx + rw, ry)) {
        return FloatDragMode::ResizeNE;
    }
    if (nearHandle(rx + rw, ry + rh * 0.5)) {
        return FloatDragMode::ResizeE;
    }
    if (nearHandle(rx + rw, ry + rh)) {
        return FloatDragMode::ResizeSE;
    }
    if (nearHandle(rx + rw * 0.5, ry + rh)) {
        return FloatDragMode::ResizeS;
    }
    if (nearHandle(rx, ry + rh)) {
        return FloatDragMode::ResizeSW;
    }
    if (nearHandle(rx, ry + rh * 0.5)) {
        return FloatDragMode::ResizeW;
    }

    if (localX >= rx - 4.0 && localX <= rx + rw + 4.0 && localY >= ry - 4.0 && localY <= ry + rh + 4.0) {
        return FloatDragMode::Move;
    }
    return FloatDragMode::None;
}

void SersifPdfDockPanel::updateFloatCursor(GtkWidget* widget, FloatDragMode mode) const {
    if (!widget) {
        return;
    }
    GdkWindow* gw = gtk_widget_get_window(widget);
    if (!gw) {
        return;
    }
    const char* name = "grab";
    switch (mode) {
        case FloatDragMode::CloseBtn:
            name = "pointer";
            break;
        case FloatDragMode::ResizeNW:
        case FloatDragMode::ResizeSE:
            name = "nwse-resize";
            break;
        case FloatDragMode::ResizeNE:
        case FloatDragMode::ResizeSW:
            name = "nesw-resize";
            break;
        case FloatDragMode::ResizeN:
        case FloatDragMode::ResizeS:
            name = "ns-resize";
            break;
        case FloatDragMode::ResizeE:
        case FloatDragMode::ResizeW:
            name = "ew-resize";
            break;
        case FloatDragMode::Move:
            name = this->isDraggingFloat ? "grabbing" : "grab";
            break;
        case FloatDragMode::None:
        default:
            name = "default";
            break;
    }
    if (GdkCursor* c = gdk_cursor_new_from_name(gtk_widget_get_display(widget), name)) {
        gdk_window_set_cursor(gw, c);
        g_object_unref(c);
    }
}

gboolean SersifPdfDockPanel::onFloatDraw(GtkWidget* widget, cairo_t* cr, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !self->heldPixbuf) {
        return FALSE;
    }
    int w = gtk_widget_get_allocated_width(widget);
    int h = gtk_widget_get_allocated_height(widget);
    double rx = kFloatPad;
    double ry = kFloatPad;
    double rw = std::max(1.0, static_cast<double>(w) - 2.0 * kFloatPad);
    double rh = std::max(1.0, static_cast<double>(h) - 2.0 * kFloatPad);
    int pw = std::max(1, gdk_pixbuf_get_width(self->heldPixbuf.get()));
    int ph = std::max(1, gdk_pixbuf_get_height(self->heldPixbuf.get()));

    // Soft lift shadow behind framed selection
    cairo_set_source_rgba(cr, 0.0, 0.0, 0.0, 0.28);
    cairo_rectangle(cr, rx + 2.0, ry + 3.0, rw, rh);
    cairo_fill(cr);

    if (self->cutoutTransparentInk) {
        cairo_set_source_rgba(cr, 0.04, 0.09, 0.16, 0.65);
        cairo_rectangle(cr, rx, ry, rw, rh);
        cairo_fill(cr);
    }

    cairo_save(cr);
    cairo_translate(cr, rx, ry);
    cairo_scale(cr, rw / pw, rh / ph);
    gdk_cairo_set_source_pixbuf(cr, self->heldPixbuf.get(), 0.0, 0.0);
    cairo_paint(cr);
    cairo_restore(cr);

    // Crisp dashed sky-blue selection outline
    cairo_save(cr);
    cairo_set_source_rgb(cr, 0.22, 0.74, 0.97);
    cairo_set_line_width(cr, 2.0);
    double dashes[] = {6.0, 3.5};
    cairo_set_dash(cr, dashes, 2, 0.0);
    cairo_rectangle(cr, rx, ry, rw, rh);
    cairo_stroke(cr);
    cairo_restore(cr);

    // 8 white square resize handles (corners & edge midpoints)
    constexpr double kHs = 9.0;
    const double handles[8][2] = {{rx, ry},           {rx + rw * 0.5, ry}, {rx + rw, ry},
                                  {rx + rw, ry + rh * 0.5}, {rx + rw, ry + rh}, {rx + rw * 0.5, ry + rh},
                                  {rx, ry + rh},      {rx, ry + rh * 0.5}};
    cairo_save(cr);
    for (const auto& pt: handles) {
        cairo_rectangle(cr, pt[0] - kHs * 0.5, pt[1] - kHs * 0.5, kHs, kHs);
    }
    cairo_set_source_rgb(cr, 0.98, 0.99, 1.0);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.04, 0.52, 0.88);
    cairo_set_line_width(cr, 1.4);
    cairo_stroke(cr);
    cairo_restore(cr);

    // Red circular delete/cancel badge at top-right outside corner
    const double closeCx = rx + rw + 9.0;
    const double closeCy = ry - 9.0;
    cairo_save(cr);
    cairo_arc(cr, closeCx, closeCy, 8.0, 0.0, 2.0 * G_PI);
    cairo_set_source_rgb(cr, 0.90, 0.22, 0.26);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_set_line_width(cr, 1.4);
    cairo_stroke(cr);

    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_set_line_width(cr, 1.7);
    cairo_set_line_cap(cr, CAIRO_LINE_CAP_ROUND);
    cairo_move_to(cr, closeCx - 3.2, closeCy - 3.2);
    cairo_line_to(cr, closeCx + 3.2, closeCy + 3.2);
    cairo_move_to(cr, closeCx + 3.2, closeCy - 3.2);
    cairo_line_to(cr, closeCx - 3.2, closeCy + 3.2);
    cairo_stroke(cr);
    cairo_restore(cr);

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
        FloatDragMode mode = self->hitTestFloatHandle(ev->x, ev->y);
        if (mode == FloatDragMode::CloseBtn) {
            self->cancelActiveCrop();
            return TRUE;
        }
        if (mode == FloatDragMode::None) {
            self->dropFloatingCutout();
            return TRUE;
        }
        self->floatDragMode = mode;
        self->isDraggingFloat = true;
        self->dragRootStartX = ev->x_root;
        self->dragRootStartY = ev->y_root;
        self->dragFloatStartX = self->floatX;
        self->dragFloatStartY = self->floatY;
        self->dragFloatStartW = self->floatW;
        self->dragFloatStartH = self->floatH;
        if (self->transferArrowBtn && GTK_IS_WIDGET(self->transferArrowBtn)) {
            gtk_widget_hide(self->transferArrowBtn);
        }
        gtk_grab_add(widget);
        self->updateFloatCursor(widget, mode);
        return TRUE;
    }
    return FALSE;
}

gboolean SersifPdfDockPanel::onFloatMotion(GtkWidget* widget, GdkEventMotion* ev, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !ev) {
        return FALSE;
    }
    if (!self->isDraggingFloat) {
        self->updateFloatCursor(widget, self->hitTestFloatHandle(ev->x, ev->y));
        return TRUE;
    }

    const double dx = ev->x_root - self->dragRootStartX;
    const double dy = ev->y_root - self->dragRootStartY;
    constexpr double kMinSize = 20.0;

    if (self->floatDragMode == FloatDragMode::Move) {
        self->floatX = self->dragFloatStartX + dx;
        self->floatY = self->dragFloatStartY + dy;
        if (self->mainOverlayWidget && GTK_IS_WIDGET(self->mainOverlayWidget)) {
            int ovW = gtk_widget_get_allocated_width(self->mainOverlayWidget);
            int ovH = gtk_widget_get_allocated_height(self->mainOverlayWidget);
            if (ovW > 40 && ovH > 40) {
                self->floatX = std::clamp(self->floatX, -self->floatW * 0.5, ovW - self->floatW * 0.5);
                self->floatY = std::clamp(self->floatY, -self->floatH * 0.5, ovH - self->floatH * 0.5);
            }
        }
    } else {
        double nx = self->dragFloatStartX;
        double ny = self->dragFloatStartY;
        double nw = self->dragFloatStartW;
        double nh = self->dragFloatStartH;

        const bool resizeLeft = (self->floatDragMode == FloatDragMode::ResizeNW ||
                                 self->floatDragMode == FloatDragMode::ResizeW ||
                                 self->floatDragMode == FloatDragMode::ResizeSW);
        const bool resizeRight = (self->floatDragMode == FloatDragMode::ResizeNE ||
                                  self->floatDragMode == FloatDragMode::ResizeE ||
                                  self->floatDragMode == FloatDragMode::ResizeSE);
        const bool resizeTop = (self->floatDragMode == FloatDragMode::ResizeNW ||
                                self->floatDragMode == FloatDragMode::ResizeN ||
                                self->floatDragMode == FloatDragMode::ResizeNE);
        const bool resizeBottom = (self->floatDragMode == FloatDragMode::ResizeSW ||
                                   self->floatDragMode == FloatDragMode::ResizeS ||
                                   self->floatDragMode == FloatDragMode::ResizeSE);

        if (resizeLeft) {
            double clampedDx = std::min(dx, self->dragFloatStartW - kMinSize);
            nx = self->dragFloatStartX + clampedDx;
            nw = self->dragFloatStartW - clampedDx;
        } else if (resizeRight) {
            nw = std::max(kMinSize, self->dragFloatStartW + dx);
        }

        if (resizeTop) {
            double clampedDy = std::min(dy, self->dragFloatStartH - kMinSize);
            ny = self->dragFloatStartY + clampedDy;
            nh = self->dragFloatStartH - clampedDy;
        } else if (resizeBottom) {
            nh = std::max(kMinSize, self->dragFloatStartH + dy);
        }

        if ((ev->state & GDK_SHIFT_MASK) && (resizeLeft || resizeRight) && (resizeTop || resizeBottom)) {
            double aspect = self->dragFloatStartW / std::max(1.0, self->dragFloatStartH);
            if (nw / aspect > nh) {
                nh = std::max(kMinSize, nw / aspect);
                if (resizeTop) {
                    ny = self->dragFloatStartY + self->dragFloatStartH - nh;
                }
            } else {
                nw = std::max(kMinSize, nh * aspect);
                if (resizeLeft) {
                    nx = self->dragFloatStartX + self->dragFloatStartW - nw;
                }
            }
        }

        self->floatX = nx;
        self->floatY = ny;
        self->floatW = nw;
        self->floatH = nh;
        gtk_widget_set_size_request(widget, std::max(24, static_cast<int>(std::round(nw + 2.0 * kFloatPad))),
                                    std::max(24, static_cast<int>(std::round(nh + 2.0 * kFloatPad))));
    }

    if (self->mainOverlayWidget && GTK_IS_WIDGET(self->mainOverlayWidget)) {
        gtk_widget_queue_allocate(self->mainOverlayWidget);
    } else {
        gtk_widget_queue_allocate(widget);
    }
    gtk_widget_queue_draw(widget);
    return TRUE;
}

gboolean SersifPdfDockPanel::onFloatButtonRelease(GtkWidget* widget, GdkEventButton* ev, gpointer userData) {
    auto* self = static_cast<SersifPdfDockPanel*>(userData);
    if (!self || !ev || !self->isDraggingFloat || ev->button != 1) {
        return FALSE;
    }
    if (widget && gtk_widget_has_grab(widget)) {
        gtk_grab_remove(widget);
    }
    self->isDraggingFloat = false;
    self->floatDragMode = FloatDragMode::None;
    self->updateFloatCursor(widget, self->hitTestFloatHandle(ev->x, ev->y));
    if (self->transferArrowBtn && GTK_IS_WIDGET(self->transferArrowBtn)) {
        gtk_widget_show_all(self->transferArrowBtn);
    }
    if (self->mainOverlayWidget && GTK_IS_WIDGET(self->mainOverlayWidget)) {
        gtk_widget_queue_allocate(self->mainOverlayWidget);
    }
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

    BoardView* dstView = dstIsPdf ? this->pdfBoardView : this->mainWindow->getMainBoard();
    Control* dstCtrl = dstIsPdf ? this->pdfControl : this->boardControl;
    if (!dstView || !dstCtrl || !dstView->getWidget()) {
        cancelActiveCrop();
        return;
    }

    srb::util::GObjectSPtr<GdkPixbuf> pb = this->heldPixbuf;
    if (dstIsPdf && this->cutoutTransparentInk) {
        if (auto flattened = flattenPixbufOnBg(pb.get(), this->cutoutBgColor)) {
            pb = std::move(flattened);
        }
    }

    const bool isCrossCanvas =
            (this->cutoutSource == CropSource::FromPdf && !dstIsPdf) ||
            (this->cutoutSource == CropSource::FromBoard && dstIsPdf);

    GtkWidget* canvasWidget = dstView->getWidget();
    gint vx = 0, vy = 0;
    if (!gtk_widget_translate_coordinates(this->mainOverlayWidget, canvasWidget,
                                          static_cast<gint>(std::round(this->floatX)),
                                          static_cast<gint>(std::round(this->floatY)), &vx, &vy)) {
        cancelActiveCrop();
        dstCtrl->clipboardPasteImage(pb.get());
        dstCtrl->clearSelection();
        this->mainWindow->setFocusedCanvas(dstIsPdf);
        return;
    }

    if (isCrossCanvas) {
        launchCrossCanvasTransfer(dstView, dstCtrl, dstIsPdf, true, std::move(pb), static_cast<double>(vx),
                                  static_cast<double>(vy));
        return;
    }

    const TransferViewport vp = buildTransferViewport(dstView, 0.96, 12.0);
    const std::vector<TransferPageLayout> pageLayouts = buildTransferPageLayouts(dstView);
    const TransferPlacementResult placement = computeDropCanvasPlacement(
            vp, pageLayouts, dstCtrl->getCurrentPageNo(), static_cast<double>(vx), static_cast<double>(vy),
            this->floatW, this->floatH);

    cancelActiveCrop();
    dstCtrl->clipboardPasteImageAt(pb.get(), placement.pageNr, placement.docX, placement.docY, placement.targetW,
                                   placement.targetH);
    dstCtrl->clearSelection();
    this->mainWindow->setFocusedCanvas(dstIsPdf);
}
