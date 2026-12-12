#include "BoardView.h"

#include <algorithm>  // for max, min, sort
#include <iterator>   // for begin
#include <memory>     // for unique_ptr, make_unique
#include <optional>   // for optional
#include <unordered_set>
#include <vector>     // for vector

#include <gdk/gdk.h>         // for GdkEventKey, GDK_SHIF...
#include <gdk/gdkkeysyms.h>  // for GDK_KEY_Page_Down
#include <glib-object.h>     // for g_object_ref_sink

#include "control/Control.h"                     // for Control
#include "control/PdfCache.h"                    // for PdfCache
#include "control/ScrollHandler.h"               // for ScrollHandler
#include "control/ToolHandler.h"                 // for ToolHandler
#include "control/actions/ActionDatabase.h"      // for ActionDatabase
#include "control/jobs/SersifScheduler.h"       // for SersifScheduler
#include "control/settings/MetadataManager.h"    // for MetadataManager
#include "control/settings/Settings.h"           // for Settings
#include "control/tools/CursorSelectionType.h"   // for CURSOR_SELECTION_NONE
#include "control/tools/EditSelection.h"         // for EditSelection
#include "control/zoom/ZoomControl.h"            // for ZoomControl
#include "gui/MainWindow.h"                      // for MainWindow
#include "gui/PdfFloatingToolbox.h"              // for PdfFloatingToolbox
#include "gui/inputdevices/GeometryToolInputHandler.h"  // for GeometryToolInputHandler
#include "gui/inputdevices/HandRecognition.h"    // for HandRecognition
#include "gui/inputdevices/InputContext.h"       // for InputContext
#include "gui/scroll/ScrollHandling.h"           // for ScrollHandling
#include "gui/toolbarMenubar/ColorToolItem.h"    // for ColorToolItem
#include "gui/toolbarMenubar/ToolMenuHandler.h"  // for ToolMenuHandler
#include "gui/widgets/BoardWidget.h"           // for gtk_sersif_board_get_layout
#include "model/Document.h"                      // for Document
#include "model/Element.h"                       // for Element, ELEMENT_STROKE
#include "model/PageRef.h"                       // for PageRef
#include "model/Stroke.h"                        // for Stroke, StrokeTool::E...
#include "model/SrbPage.h"                       // for SrbPage
#include "undo/DeleteUndoAction.h"               // for DeleteUndoAction
#include "undo/UndoRedoHandler.h"                // for UndoRedoHandler
#include "util/Assert.h"                         // for srb_assert
#include "util/Point.h"                          // for Point
#include "util/Rectangle.h"                      // for Rectangle
#include "util/Util.h"                           // for npos
#include "util/glib_casts.h"                     // for wrap_v
#include "util/gtk4_helper.h"                    // for gtk_scrolled_window_set_child
#include "util/safe_casts.h"                     // for round_cast

#include "Layout.h"           // for Layout
#include "PageView.h"         // for SrbPageView
#include "RepaintHandler.h"   // for RepaintHandler
#include "SersifCursor.h"  // for SersifCursor

using srb::util::Rectangle;

constexpr int REGULAR_MOVE_AMOUNT = 3;
constexpr int SMALL_MOVE_AMOUNT = 1;
constexpr int LARGE_MOVE_AMOUNT = 10;

std::pair<size_t, size_t> BoardView::preloadPageBounds(size_t page, size_t maxPage) {
    if (page == npos || maxPage == 0) {
        return {0, 0};
    }
    const size_t preloadBefore = std::min<size_t>(this->control->getSettings()->getPreloadPagesBefore(), 1U);
    const size_t preloadAfter = std::min<size_t>(this->control->getSettings()->getPreloadPagesAfter(), 2U);
    const size_t lower = page > preloadBefore ? page - preloadBefore : 0;
    const size_t upper = (page < maxPage && preloadAfter < maxPage - page) ? (page + preloadAfter + 1) : maxPage;
    return {lower, upper};
}

BoardView::BoardView(GtkWidget* parent, Control* control, ScrollHandling* scrollHandling):
        scrollHandling(scrollHandling), control(control) {
    Document* doc = control->getDocument();
    doc->lock_shared();
    if (doc->getPdfPageCount() != 0) {
        this->cache = std::make_unique<PdfCache>(doc->getPdfDocument(), control->getSettings());
        this->cache->setAutoPrefetchEnabled(true);
    }
    doc->unlock_shared();

    if (auto* settings = control->getSettings()) {
        this->spotlightOverlay.setRadius(settings->getSpotlightRadius());
        this->spotlightOverlay.setDimOpacity(settings->getSpotlightDimOpacity());
        this->spotlightOverlay.setEnabled(control->isSpotlightMode());
    }
    control->setSpotlightModeListener([this](bool enabled) { this->setSpotlightEnabled(enabled); });

    registerListener(control);

    InputContext* inputContext = new InputContext(this, scrollHandling);
    this->widget = gtk_sersif_board_new(this, inputContext, scrollHandling->getVertical(), scrollHandling->getHorizontal());
    g_object_ref_sink(this->widget);  // take ownership without increasing the ref count

    gtk_container_add(GTK_CONTAINER(parent), this->widget);
    gtk_widget_show(this->widget);


    g_signal_connect(getWidget(), "realize", G_CALLBACK(+[](GtkWidget* widget, gpointer) {
                         // Disable event compression
                         if (gtk_widget_get_realized(widget)) {
                             gdk_window_set_event_compression(gtk_widget_get_window(widget), false);
                         } else {
                             g_warning("could not disable event compression");
                         }
                     }),
                     nullptr);

    this->repaintHandler = std::make_unique<RepaintHandler>(this);

    control->getZoomControl()->addZoomListener(this);

    gtk_widget_set_can_default(this->widget, true);
    gtk_widget_grab_default(this->widget);

    gtk_widget_grab_focus(this->widget);

    this->cleanupTimeout = g_timeout_add_seconds(5, srb::util::wrap_v<clearMemoryTimer>, this);
}

BoardView::~BoardView() {
    if (this->control) {
        this->control->setSpotlightModeListener(nullptr);
    }
    setMemoryCleanupActive(false);

    gtk_widget_destroy(this->widget);
    this->widget = nullptr;
}

bool BoardView::isActivelyDrawing() const { return this->control && this->control->isActivelyDrawing(); }

void BoardView::setMemoryCleanupActive(bool active) {
    constexpr guint NO_TIMER = std::numeric_limits<guint>::max();
    if (active) {
        if (this->cleanupTimeout == NO_TIMER || this->cleanupTimeout == 0) {
            this->cleanupTimeout = g_timeout_add_seconds(5, srb::util::wrap_v<clearMemoryTimer>, this);
        }
    } else {
        if (this->cleanupTimeout != NO_TIMER && this->cleanupTimeout != 0) {
            g_source_remove(this->cleanupTimeout);
            this->cleanupTimeout = NO_TIMER;
        }
    }
}

void BoardView::releaseAllBuffersAndCaches() {
    SersifScheduler* scheduler = this->control ? this->control->getScheduler() : nullptr;
    if (scheduler) {
        scheduler->lock();
        for (const auto& pv: this->viewPages) {
            scheduler->removePage(pv.get());
        }
    }

    for (const auto& pv: this->viewPages) {
        if (pv->hasBuffer()) {
            pv->deleteViewBuffer();
        }
    }

    if (this->cache) {
        this->cache->clear();
    }

    if (scheduler) {
        scheduler->unlock();
    }
}

auto BoardView::clearMemoryTimer(BoardView* widget) -> gboolean {
    if (widget->isActivelyDrawing()) {
        return G_SOURCE_CONTINUE;
    }
    widget->cleanupBufferCache();
    return G_SOURCE_CONTINUE;
}

auto BoardView::cleanupBufferCache() -> void {
    if (this->isActivelyDrawing()) {
        return;
    }

    constexpr size_t MAX_PAGE_BUFFER_POOL_BYTES = 160ULL * 1024ULL * 1024ULL;
    const auto& [pagesLower, pagesUpper] = this->preloadPageBounds(this->currentPage, this->viewPages.size());
    srb_assert(pagesLower <= pagesUpper);

    std::unordered_set<size_t> retainedPdfPages;
    size_t retainedBytes = 0;

    struct Candidate {
        size_t index;
        size_t distance;
    };
    std::vector<Candidate> offscreenPreload;

    for (size_t i = 0; i < this->viewPages.size(); i++) {
        auto&& page = this->viewPages[i];
        const bool isPreload = pagesLower <= i && i < pagesUpper;

        if (page->isVisible()) {
            retainedBytes += page->getBufferMemoryBytes();
            const size_t pdfPageNo = page->getPage()->getPdfPageNr();
            if (pdfPageNo != npos) {
                retainedPdfPages.insert(pdfPageNo);
            }
        } else if (isPreload) {
            const size_t dist = (this->currentPage != npos) ?
                                        (i > this->currentPage ? i - this->currentPage : this->currentPage - i) :
                                        i;
            offscreenPreload.push_back({i, dist});
        } else if (page->hasBuffer()) {
            page->deleteViewBuffer();
        }
    }

    std::sort(offscreenPreload.begin(), offscreenPreload.end(),
              [](const Candidate& a, const Candidate& b) { return a.distance < b.distance; });

    for (const Candidate& cand: offscreenPreload) {
        auto&& page = this->viewPages[cand.index];
        const size_t bufBytes = page->hasBuffer() ? page->getBufferMemoryBytes() : 0;
        if (retainedBytes + bufBytes <= MAX_PAGE_BUFFER_POOL_BYTES) {
            retainedBytes += bufBytes;
            const size_t pdfPageNo = page->getPage()->getPdfPageNr();
            if (pdfPageNo != npos) {
                retainedPdfPages.insert(pdfPageNo);
            }
        } else if (page->hasBuffer()) {
            page->deleteViewBuffer();
        }
    }

    if (this->cache) {
        this->cache->evictAllExcept(retainedPdfPages);
    }
}

auto BoardView::getCurrentPage() const -> size_t { return currentPage; }

const int scrollKeySize = 30;

auto BoardView::onKeyPressEvent(const KeyEvent& event) -> bool {
    size_t p = getCurrentPage();
    if (p != npos && p < this->viewPages.size()) {
        auto& v = this->viewPages[p];
        if (v->onKeyPressEvent(event)) {
            return true;
        }
    }

    auto keyval = event.keyval;
    auto state = event.state;
    if (auto* tool = getControl()->getWindow()->getPdfToolbox(); tool->hasSelection()) {
        if ((keyval == GDK_KEY_c && state == GDK_CONTROL_MASK) || keyval == GDK_KEY_Copy) {
            // Shortcut to get selected PDF text.
            tool->copyTextToClipboard();
            return true;
        }
    }

    if (auto* selection = getSelection(); selection) {
        if (keyval == GDK_KEY_Escape) {
            clearSelection();
            return true;
        }

        int d = REGULAR_MOVE_AMOUNT;
        if (state == GDK_MOD1_MASK) {
            d = SMALL_MOVE_AMOUNT;
        } else if (state == GDK_SHIFT_MASK) {
            d = LARGE_MOVE_AMOUNT;
        }

        int xdir = 0;
        int ydir = 0;
        if (keyval == GDK_KEY_Left) {
            xdir = -1;
        } else if (keyval == GDK_KEY_Up) {
            ydir = -1;
        } else if (keyval == GDK_KEY_Right) {
            xdir = 1;
        } else if (keyval == GDK_KEY_Down) {
            ydir = 1;
        }
        if (xdir != 0 || ydir != 0) {
            selection->moveSelection(d * xdir, d * ydir, /*addMoveUndo=*/true);
            selection->ensureWithinVisibleArea();
            return true;
        }
    }

    if (auto* geom = GTK_SERSIF_BOARD(widget)->input->getGeometryToolInputHandler(); geom && geom->keyPressed(event)) {
        return true;
    }

    Layout* layout = this->getLayout();

    if (!state) {
        if (keyval == GDK_KEY_Page_Down || keyval == GDK_KEY_KP_Page_Down) {
            control->getScrollHandler()->goToNextPage();
            return true;
        }
        if (keyval == GDK_KEY_Page_Up || keyval == GDK_KEY_KP_Page_Up) {
            control->getScrollHandler()->goToPreviousPage();
            return true;
        }
    }

    if (keyval == GDK_KEY_space) {
        GtkAllocation alloc = {0};
        gtk_widget_get_allocation(gtk_widget_get_parent(this->widget), &alloc);
        int windowHeight = alloc.height - scrollKeySize;

        if (!state) {
            layout->scrollRelative(0, windowHeight);
            return true;
        }
        if (state == GDK_SHIFT_MASK) {
            layout->scrollRelative(0, -windowHeight);
            return true;
        }
    }

    // Numeric keypad always navigates by page
    if (keyval == GDK_KEY_KP_Up) {
        this->pageRelativeXY(0, -1);
        return true;
    }

    if (keyval == GDK_KEY_KP_Down) {
        this->pageRelativeXY(0, 1);
        return true;
    }

    if (keyval == GDK_KEY_KP_Left) {
        this->pageRelativeXY(-1, 0);
        return true;
    }

    if (keyval == GDK_KEY_KP_Right) {
        this->pageRelativeXY(1, 0);
        return true;
    }


    if (keyval == GDK_KEY_Up || keyval == GDK_KEY_k || keyval == GDK_KEY_K) {
        if (control->getSettings()->isPresentationMode()) {
            control->getScrollHandler()->goToPreviousPage();
            return true;
        }

        if (state == GDK_SHIFT_MASK) {
            this->pageRelativeXY(0, -1);
            return true;
        }
        if (!state) {
            layout->scrollRelative(0, -scrollKeySize);
            return true;
        }
    }

    if (keyval == GDK_KEY_Down || keyval == GDK_KEY_j || keyval == GDK_KEY_J) {
        if (control->getSettings()->isPresentationMode()) {
            control->getScrollHandler()->goToNextPage();
            return true;
        }

        if (state == GDK_SHIFT_MASK) {
            this->pageRelativeXY(0, 1);
            return true;
        }
        if (!state) {
            layout->scrollRelative(0, scrollKeySize);
            return true;
        }
    }

    if (keyval == GDK_KEY_Left || keyval == GDK_KEY_h) {
        if (state == GDK_SHIFT_MASK) {
            this->pageRelativeXY(-1, 0);
            return true;
        }
        if (!state) {
            if (control->getSettings()->isPresentationMode()) {
                control->getScrollHandler()->goToPreviousPage();
            } else {
                layout->scrollRelative(-scrollKeySize, 0);
            }
            return true;
        }
    }

    if (keyval == GDK_KEY_Right || keyval == GDK_KEY_l) {
        if (state == GDK_SHIFT_MASK) {
            this->pageRelativeXY(1, 0);
            return true;
        }

        if (!state) {
            if (control->getSettings()->isPresentationMode()) {
                control->getScrollHandler()->goToNextPage();
            } else {
                layout->scrollRelative(scrollKeySize, 0);
            }
            return true;
        }
    }

    if (keyval == GDK_KEY_End || keyval == GDK_KEY_KP_End) {
        control->getScrollHandler()->goToLastPage();
        return true;
    }

    if (keyval == GDK_KEY_Home || keyval == GDK_KEY_KP_Home) {
        control->getScrollHandler()->goToFirstPage();
        return true;
    }

    // Switch color on number key
    auto& colors = control->getWindow()->getToolMenuHandler()->getColorToolItems();
    if (!state && (keyval >= GDK_KEY_0) && (keyval < GDK_KEY_0 + std::min((std::size_t)10, colors.size()))) {
        std::size_t index = std::min(colors.size() - 1, (std::size_t)(9 + (keyval - GDK_KEY_0)) % 10);
        const auto& colorToolItem = colors.at(index);
        if (auto* db = control->getActionDatabase(); db->isActionEnabled(Action::TOOL_COLOR)) {
            control->getActionDatabase()->fireChangeActionState(Action::TOOL_COLOR, colorToolItem->getColor());
        }
        return true;
    }
    return false;
}

auto BoardView::getRepaintHandler() const -> RepaintHandler* { return this->repaintHandler.get(); }

auto BoardView::onKeyReleaseEvent(const KeyEvent& event) -> bool {
    size_t p = getCurrentPage();
    if (p != npos && p < this->viewPages.size()) {
        auto& v = this->viewPages[p];
        if (v->onKeyReleaseEvent(event)) {
            return true;
        }
    }

    return false;
}

void BoardView::onSettingsChanged() {
    if (this->cache) {
        this->cache->updateSettings(control->getSettings());
    }
    if (auto* settings = control->getSettings()) {
        this->spotlightOverlay.setRadius(settings->getSpotlightRadius());
        this->spotlightOverlay.setDimOpacity(settings->getSpotlightDimOpacity());
        if (this->spotlightOverlay.isEnabled() && this->widget) {
            gtk_widget_queue_draw(this->widget);
        }
    }
}

// send the focus back to the appropriate widget
void BoardView::requestFocus() { gtk_widget_grab_focus(this->widget); }

auto BoardView::searchTextOnPage(const std::string& text, size_t pageNumber, size_t index, size_t* occurrences,
                                   SrbPdfRectangle* matchRect) -> bool {
    if (pageNumber == npos || pageNumber >= this->viewPages.size()) {
        return false;
    }
    auto& v = this->viewPages[pageNumber];

    return v->searchTextOnPage(text, index, occurrences, matchRect);
}

void BoardView::forceUpdatePagenumbers() {
    size_t p = this->currentPage;
    this->currentPage = npos;

    control->firePageSelected(p);
}

auto BoardView::getViewFor(size_t pageNr) const -> SrbPageView* {
    if (pageNr == npos || pageNr >= this->viewPages.size()) {
        return nullptr;
    }
    return this->viewPages[pageNr].get();
}

void BoardView::pageSelected(size_t page) {
    if (this->currentPage == page && this->lastSelectedPage == page) {
        return;
    }

    if (auto* win = control->getWindow()) {
        if (auto* pt = win->getPdfToolbox()) {
            pt->userCancelSelection();
        }
    }

    if (this->lastSelectedPage != npos && this->lastSelectedPage < this->viewPages.size()) {
        this->viewPages[this->lastSelectedPage]->setSelected(false);
    }

    endTextAllPages();

    this->currentPage = page;

    size_t pdfPage = npos;

    if (page != npos && page < viewPages.size()) {
        auto& vp = viewPages[page];
        vp->setSelected(true);
        lastSelectedPage = page;
        pdfPage = vp->getPage()->getPdfPageNr();
    }

    control->updatePageNumbers(currentPage, pdfPage);

    control->updateBackgroundSizeButton();

    if (control->getSettings()->isEagerPageCleanup()) {
        this->cleanupBufferCache();
    }

    // Load surrounding pages if they are not
    const auto& [pagesLower, pagesUpper] = preloadPageBounds(page, this->viewPages.size());
    srb_assert(pagesLower <= pagesUpper);
    for (size_t i = pagesLower; i < pagesUpper; i++) {
        if (!this->viewPages[i]->hasBuffer()) {
            this->viewPages[i]->rerenderPage();
        }
    }

    if (this->cache) {
        const double z = this->getZoom();
        const double dpiScale = static_cast<double>(std::max(1, this->widget ? this->getDpiScaleFactor() : 1));
        Document* doc = control->getDocument();
        doc->lock_shared();
        const size_t pdfCount = doc->getPdfPageCount();
        doc->unlock_shared();
        for (size_t i = pagesLower; i < pagesUpper; ++i) {
            const size_t pNo = this->viewPages[i]->getPage()->getPdfPageNr();
            if (pNo != npos && pNo < pdfCount) {
                this->cache->prefetchPage(pNo, z * dpiScale, 1, dpiScale, dpiScale);
            }
        }
    }
}

auto BoardView::getControl() const -> Control* { return control; }

void BoardView::scrollTo(size_t pageNo, SrbPdfRectangle rect) {
    double zoom = getZoom();
    if (pageNo >= this->viewPages.size()) {
        return;
    }

    // Make sure it is visible
    Layout* layout = this->getLayout();
    auto p = layout->getPixelCoordinatesOfEntry(pageNo);

    int x = p.x + round_cast<int>(rect.x1 * zoom);
    int y = p.y + round_cast<int>(rect.y1 * zoom);
    int width;
    int height;
    if (rect.x2 == -1 || rect.y2 == -1) {
        auto& v = this->viewPages[pageNo];
        width = v->getDisplayWidth();
        height = v->getDisplayHeight();
    } else {
        width = round_cast<int>((rect.x2 - rect.x1) * zoom);
        height = round_cast<int>((rect.y2 - rect.y1) * zoom);
    }

    layout->ensureRectIsVisible(x, y, width, height);

    // Select the page
    control->firePageSelected(pageNo);
}


void BoardView::pageRelativeXY(int offCol, int offRow) {
    Layout* layout = this->getLayout();
    auto optionalPageIndex = layout->getPageWithRelativePosition(getCurrentPage(), offCol, offRow);
    if (optionalPageIndex) {
        this->scrollTo(*optionalPageIndex);
    }
}


void BoardView::endTextAllPages(SrbPageView* except) const {
    for (auto& v: this->viewPages) {
        if (except != v.get()) {
            v->endText();
        }
    }
}

void BoardView::endLinkAllPages(SrbPageView* except) const {
    for (auto& v: this->viewPages) {
        if (except != v.get()) {
            v->endLink();
        }
    }
}

void BoardView::endSplineAllPages() const {
    for (auto& v: this->viewPages) {
        v->endSpline();
    }
}

void BoardView::layerChanged(size_t page) {
    if (page != npos && page < this->viewPages.size()) {
        this->viewPages[page]->rerenderPage();
    }
}

void BoardView::getPasteTarget(double& x, double& y) const {
    size_t pageNo = getCurrentPage();
    if (pageNo == npos) {
        return;
    }

    Rectangle<double>* rect = getVisibleRect(pageNo);

    if (rect) {
        x = rect->x + rect->width / 2;
        y = rect->y + rect->height / 2;
        delete rect;
    }
}

auto BoardView::getVisibleRect(size_t page) const -> Rectangle<double>* {
    if (page == npos || page >= this->viewPages.size()) {
        return nullptr;
    }
    auto& p = this->viewPages[page];

    return getVisibleRect(p.get());
}

auto BoardView::getVisibleRect(const SrbPageView* redrawable) const -> Rectangle<double>* {
    return gtk_sersif_board_get_visible_area(this->widget, redrawable);
}

void BoardView::recreatePdfCache() {
    this->cache.reset();

    Document* doc = control->getDocument();
    doc->lock_shared();
    if (doc->getPdfPageCount() != 0) {
        this->cache = std::make_unique<PdfCache>(doc->getPdfDocument(), control->getSettings());
        this->cache->setAutoPrefetchEnabled(true);
    }
    doc->unlock_shared();
}

/**
 * @return Helper class for Touch specific fixes
 */
auto BoardView::getHandRecognition() const -> HandRecognition* {
    return GTK_SERSIF_BOARD(widget)->input->getHandRecognition();
}

/**
 * @return Scrollbars
 */
auto BoardView::getScrollHandling() const -> ScrollHandling* { return scrollHandling; }

auto BoardView::getWidget() const -> GtkWidget* { return widget; }

void BoardView::ensureRectIsVisible(int x, int y, int width, int height) {
    Layout* layout = this->getLayout();
    layout->ensureRectIsVisible(x, y, width, height);
}

void BoardView::zoomChanged() {
    ZoomControl* zoom = control->getZoomControl();
    this->getLayout()->recomputeCenteringPadding();

    if (zoom->isZoomPresentationMode()) {
        scrollTo(this->getCurrentPage());
    } else if (zoom->isZoomSequenceActive()) {
        auto pos = zoom->getScrollPositionAfterZoom();
        Layout* layout = this->getLayout();
        layout->scrollAbs(pos.x, pos.y);
    }

    // Updates the Eraser's cursor icon in order to make it as big as the erasing area
    control->getCursor()->updateCursor();

    // if we changed the zoom of the page, we should hide the pdf floating toolbox
    // and if user clicked the selection again, the floating toolbox shows again
    if (auto* win = control->getWindow()) {
        if (auto* pt = win->getPdfToolbox()) {
            pt->hide();
        }
    }

    if (this->cache && this->currentPage != npos && this->currentPage < this->viewPages.size()) {
        const auto [pagesLower, pagesUpper] = preloadPageBounds(this->currentPage, this->viewPages.size());
        const double z = this->getZoom();
        const double dpiScale = static_cast<double>(std::max(1, this->widget ? this->getDpiScaleFactor() : 1));
        Document* doc = control->getDocument();
        doc->lock_shared();
        const size_t pdfCount = doc->getPdfPageCount();
        doc->unlock_shared();
        for (size_t i = pagesLower; i < pagesUpper; ++i) {
            const size_t pNo = this->viewPages[i]->getPage()->getPdfPageNr();
            if (pNo != npos && pNo < pdfCount) {
                this->cache->prefetchPage(pNo, z * dpiScale, 1, dpiScale, dpiScale);
            }
        }
    }

    this->control->getScheduler()->blockRerenderZoom();

    gtk_widget_queue_draw(getWidget());
    notifySelectionChanged();
    if (this->viewportChangedListener) {
        this->viewportChangedListener();
    }
}

void BoardView::pageSizeChanged(size_t page) {
    layoutPages();
    if (page != npos && page < this->viewPages.size()) {
        this->viewPages[page]->rerenderPage(/* sizeChanged */ true);
    }
}

void BoardView::pageChanged(size_t page) {
    if (page != npos && page < this->viewPages.size()) {
        this->viewPages[page]->rerenderPage();
    }
}

void BoardView::pageDeleted(size_t page) {
    const size_t currentPageNo = control->getCurrentPageNo();

    viewPages.erase(begin(viewPages) + static_cast<long>(page));

    if (this->pageLifecycleListener) {
        this->pageLifecycleListener(PageLifecycleEvent::PageDeleted, page);
    }

    layoutPages();

    if (currentPageNo > page) {
        control->getScrollHandler()->scrollToPage(currentPageNo - 1);
    } else {
        control->getScrollHandler()->scrollToPage(currentPageNo);
    }
}

auto BoardView::getTextEditor() const -> TextEditor* {
    for (auto&& page: viewPages) {
        if (page->getTextEditor()) {
            return page->getTextEditor();
        }
    }

    return nullptr;
}

auto BoardView::getCache() const -> PdfCache* { return this->cache.get(); }

void BoardView::pageInserted(size_t page) {
    Document* doc = control->getDocument();
    doc->lock_shared();
    auto pageView = std::make_unique<SrbPageView>(this, doc->getPage(page));
    doc->unlock_shared();

    viewPages.insert(begin(viewPages) + as_signed(page), std::move(pageView));

    layoutPages();
    // check which pages are visible and select the most visible page
    Layout* layout = this->getLayout();
    layout->updateVisibility();
}

auto BoardView::getZoom() const -> double { return control->getZoomControl()->getZoom(); }

auto BoardView::getDpiScaleFactor() const -> int { return gtk_widget_get_scale_factor(widget); }

void BoardView::clearSelection() {
    EditSelection* sel = GTK_SERSIF_BOARD(widget)->selection;
    GTK_SERSIF_BOARD(widget)->selection = nullptr;
    delete sel;

    control->setClipboardHandlerSelection(getSelection());

    getCursor()->setMouseSelectionType(CURSOR_SELECTION_NONE);
    control->getToolHandler()->setSelectionEditTools(false, false, false, false);
    notifySelectionChanged();
}

void BoardView::deleteSelection(EditSelection* sel) {
    if (sel == nullptr) {
        sel = getSelection();
    }

    if (sel && sel->hasLockedElements()) {
        return;
    }

    if (sel) {
        auto undo = std::make_unique<DeleteUndoAction>(sel->getSourcePage(), false);
        sel->fillUndoItem(undo.get());
        control->getUndoRedoHandler()->addUndoAction(std::move(undo));

        clearSelection();

        repaintSelection(true);
    }
}

void BoardView::setSelection(EditSelection* selection) {
    clearSelection();
    GTK_SERSIF_BOARD(this->widget)->selection = selection;

    control->setClipboardHandlerSelection(getSelection());

    bool canChangeSize = false;
    bool canChangeColor = false;
    bool canChangeFill = false;
    bool canChangeLineStyle = false;

    for (const Element* e: selection->getElementsView()) {
        switch (e->getType()) {
            case ELEMENT_TEXT:
                canChangeColor = true;
                continue;
            case ELEMENT_STROKE: {
                canChangeSize = true;

                const auto* s = dynamic_cast<const Stroke*>(e);
                if (s->getToolType() == StrokeTool::PEN) {
                    // can change everything, leave loop with break
                    canChangeColor = true;
                    canChangeFill = true;
                    canChangeLineStyle = true;
                    break;
                }
                if (s->getToolType() == StrokeTool::HIGHLIGHTER) {
                    canChangeColor = true;
                    canChangeFill = true;
                }
                continue;
            }
            default:
                continue;
        }

        // leave loop
        break;
    }

    control->getToolHandler()->setSelectionEditTools(canChangeColor, canChangeSize, canChangeFill, canChangeLineStyle);

    repaintSelection();
    notifySelectionChanged();
}

void BoardView::setSelectionChangedListener(std::function<void(EditSelection*)> listener) {
    this->selectionChangedListener = std::move(listener);
}

void BoardView::notifySelectionChanged() {
    if (this->selectionChangedListener) {
        this->selectionChangedListener(getSelection());
    }
}

void BoardView::setViewportChangedListener(std::function<void()> listener) {
    this->viewportChangedListener = std::move(listener);
}

void BoardView::setPageLifecycleListener(std::function<void(PageLifecycleEvent, size_t page)> listener) {
    this->pageLifecycleListener = std::move(listener);
}

void BoardView::setOutsideClickListener(std::function<void()> listener) {
    this->outsideClickListener = std::move(listener);
}

void BoardView::notifyOutsideClick() {
    if (this->outsideClickListener) {
        this->outsideClickListener();
    }
}

void BoardView::setSpotlightEnabled(bool enabled) {
    if (this->spotlightOverlay.isEnabled() == enabled) {
        return;
    }
    this->spotlightOverlay.setEnabled(enabled);
    if (this->control) {
        this->control->setSpotlightMode(enabled);
        if (auto* win = this->control->getWindow()) {
            win->syncSpotlightButtonState(enabled);
        }
    }
    if (this->widget) {
        gtk_widget_queue_draw(this->widget);
    }
}

bool BoardView::isSpotlightEnabled() const { return this->spotlightOverlay.isEnabled(); }

void BoardView::updateSpotlightPointer(double widgetX, double widgetY) {
    if (!this->spotlightOverlay.isEnabled() || !this->widget) {
        return;
    }
    const auto dirty = this->spotlightOverlay.updatePointer(widgetX, widgetY);
    const int allocW = gtk_widget_get_allocated_width(this->widget);
    const int allocH = gtk_widget_get_allocated_height(this->widget);
    if (allocW <= 0 || allocH <= 0) {
        return;
    }
    const int x1 = std::max(0, dirty.x);
    const int y1 = std::max(0, dirty.y);
    const int x2 = std::min(allocW, dirty.x + dirty.width);
    const int y2 = std::min(allocH, dirty.y + dirty.height);
    if (x2 > x1 && y2 > y1) {
        gtk_widget_queue_draw_area(this->widget, x1, y1, x2 - x1, y2 - y1);
    }
}

void BoardView::clearSpotlightPointer() {
    this->spotlightOverlay.clearPointer();
    if (this->spotlightOverlay.isEnabled() && this->widget) {
        gtk_widget_queue_draw(this->widget);
    }
}

void BoardView::drawSpotlight(cairo_t* cr, int viewportWidth, int viewportHeight) const {
    this->spotlightOverlay.draw(cr, viewportWidth, viewportHeight);
}

void BoardView::repaintSelection(bool evenWithoutSelection) {
    if (evenWithoutSelection) {
        gtk_widget_queue_draw(this->widget);
        return;
    }

    EditSelection* selection = getSelection();
    if (selection == nullptr) {
        return;
    }

    // repaint always the whole widget
    gtk_widget_queue_draw(this->widget);
}

void BoardView::layoutPages() {
    this->getLayout()->recalculate();
    if (this->viewportChangedListener) {
        this->viewportChangedListener();
    }
}

auto BoardView::getDisplayHeight() const -> int {
    GtkAllocation allocation = {0};
    gtk_widget_get_allocation(this->widget, &allocation);
    return allocation.height;
}

auto BoardView::getDisplayWidth() const -> int {
    GtkAllocation allocation = {0};
    gtk_widget_get_allocation(this->widget, &allocation);
    return allocation.width;
}

auto BoardView::isPageVisible(size_t page, int* visibleHeight) const -> bool {
    Rectangle<double>* rect = getVisibleRect(page);
    if (rect) {
        if (visibleHeight) {
            *visibleHeight = round_cast<int>(rect->height);
        }

        delete rect;
        return true;
    }
    if (visibleHeight) {
        *visibleHeight = 0;
    }

    return false;
}

void BoardView::documentChanged(DocumentChangeType type) {
    if (type != DOCUMENT_CHANGE_CLEARED && type != DOCUMENT_CHANGE_COMPLETE) {
        return;
    }

    SersifScheduler* scheduler = this->control->getScheduler();
    scheduler->lock();
    scheduler->removeAllJobs();

    clearSelection();

    recreatePdfCache();

    Document* doc = control->getDocument();
    doc->lock_shared();

    viewPages.clear();
    size_t pagecount = doc->getPageCount();
    viewPages.reserve(pagecount);
    for (size_t i = 0; i < pagecount; i++) {
        viewPages.emplace_back(std::make_unique<SrbPageView>(this, doc->getPage(i)));
    }

    doc->unlock_shared();

    layoutPages();
    scrollTo(0);

    scheduler->unlock();

    if (this->pageLifecycleListener) {
        this->pageLifecycleListener(PageLifecycleEvent::DocumentReset, npos);
    }
}

auto BoardView::cut() -> bool {
    if (EditSelection* sel = getSelection(); sel && sel->hasLockedElements()) {
        return true;
    }
    size_t p = getCurrentPage();
    if (p == npos || p >= viewPages.size()) {
        return false;
    }

    auto& page = viewPages[p];
    return page->cut();
}

auto BoardView::copy() -> bool {
    size_t p = getCurrentPage();
    if (p == npos || p >= viewPages.size()) {
        return false;
    }

    auto& page = viewPages[p];
    return page->copy();
}

auto BoardView::paste() -> bool {
    size_t p = getCurrentPage();
    if (p == npos || p >= viewPages.size()) {
        return false;
    }

    auto& page = viewPages[p];
    return page->paste();
}

auto BoardView::actionDelete() -> bool {
    if (EditSelection* sel = getSelection(); sel && sel->hasLockedElements()) {
        return true;
    }
    size_t p = getCurrentPage();
    if (p == npos || p >= viewPages.size()) {
        return false;
    }

    auto& page = viewPages[p];
    return page->actionDelete();
}

auto BoardView::getDocument() const -> Document* { return control->getDocument(); }

auto BoardView::getViewPages() const -> std::vector<std::unique_ptr<SrbPageView>> const& { return viewPages; }

auto BoardView::getCursor() const -> SersifCursor* { return control->getCursor(); }

auto BoardView::getSelection() const -> EditSelection* {
    g_return_val_if_fail(this->widget != nullptr, nullptr);
    g_return_val_if_fail(GTK_IS_SERSIF_BOARD(this->widget), nullptr);

    return GTK_SERSIF_BOARD(this->widget)->selection;
}

auto BoardView::getLayout() const -> Layout* { return gtk_sersif_board_get_layout(getWidget()); }
