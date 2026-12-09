/*
 * Sersif Board - Native Side-by-Side PDF Workspace Dock & Unified Capture/Transfer
 */

#pragma once

#include <functional>
#include <memory>
#include <string>

#include <gdk-pixbuf/gdk-pixbuf.h>
#include <gtk/gtk.h>

#include "filesystem.h"
#include "util/Color.h"
#include "util/raii/GObjectSPtr.h"

class Control;
class MainWindow;
class XournalView;

class SersifPdfDockPanel {
public:
    SersifPdfDockPanel(MainWindow* mainWindow, Control* boardControl, Control* pdfControl, GtkWidget* pdfScrolledWin,
                       XournalView* pdfXournalView, std::function<void()> onRequestClose);
    ~SersifPdfDockPanel();

    SersifPdfDockPanel(const SersifPdfDockPanel&) = delete;
    SersifPdfDockPanel& operator=(const SersifPdfDockPanel&) = delete;

    GtkWidget* getWidget() const;
    bool hasDocument() const;
    fs::path getCurrentFilePath() const;

    bool tryRestoreLastPdf();
    bool showOpenFileDialog();
    bool loadPdf(const fs::path& filepath, int scrollToPage = 0);
    void updatePageInfo(size_t currentPageZeroBased, size_t pageCount);

    void startUnifiedCapture();
    void cancelActiveCrop();

private:
    enum class CropSource { None, FromPdf, FromBoard };
    enum class FloatDragMode {
        None,
        Move,
        ResizeNW,
        ResizeN,
        ResizeNE,
        ResizeE,
        ResizeSE,
        ResizeS,
        ResizeSW,
        ResizeW,
        CloseBtn
    };

    struct CapturedRegion {
        xoj::util::GObjectSPtr<GdkPixbuf> pixbuf;
        size_t pageNr = 0;
        double docX = 0.0;
        double docY = 0.0;
        double docW = 0.0;
        double docH = 0.0;
        bool transparentInk = false;
        Color bgColor{0xffffffU};
    };

    void buildUi();
    void startDualOverlays();
    void removeCropOverlays();
    void removeFloatingCutout();
    void showFloatingCutout(xoj::util::GObjectSPtr<GdkPixbuf> pixbuf, double overlayX, double overlayY, double overlayW,
                            double overlayH, CropSource src, size_t srcPageNr, double srcDocX, double srcDocY,
                            double srcDocW, double srcDocH, bool transparentInk, Color bgColor);
    void finishCrop(CropSource src, GtkWidget* refWidget, double x1, double y1, double x2, double y2);
    void dropFloatingCutout();
    void sendCutoutToOppositeCanvas();
    void switchOverlaysToClickBackdrop();
    FloatDragMode hitTestFloatHandle(double localX, double localY) const;
    void updateFloatCursor(GtkWidget* widget, FloatDragMode mode) const;
    void copyHeldPixbufToClipboard() const;
    xoj::util::GObjectSPtr<GdkPixbuf> flattenPixbufOnBg(GdkPixbuf* src, Color bgColor) const;

    bool beginCropDrag(GtkWidget* widget, double x, double y);
    bool updateCropDrag(GtkWidget* widget, double x, double y);
    bool endCropDrag(GtkWidget* widget, double x, double y);

    static gboolean onCropDraw(GtkWidget* widget, cairo_t* cr, gpointer userData);
    static gboolean onCropButtonPress(GtkWidget* widget, GdkEventButton* ev, gpointer userData);
    static gboolean onCropMotion(GtkWidget* widget, GdkEventMotion* ev, gpointer userData);
    static gboolean onCropButtonRelease(GtkWidget* widget, GdkEventButton* ev, gpointer userData);
    static gboolean onCropTouch(GtkWidget* widget, GdkEventTouch* ev, gpointer userData);

    static gboolean onFloatDraw(GtkWidget* widget, cairo_t* cr, gpointer userData);
    static gboolean onFloatButtonPress(GtkWidget* widget, GdkEventButton* ev, gpointer userData);
    static gboolean onFloatMotion(GtkWidget* widget, GdkEventMotion* ev, gpointer userData);
    static gboolean onFloatButtonRelease(GtkWidget* widget, GdkEventButton* ev, gpointer userData);
    static gboolean onOverlayGetChildPosition(GtkOverlay* overlay, GtkWidget* child, GdkRectangle* alloc,
                                              gpointer userData);
    static gboolean onWindowKeyPress(GtkWidget* widget, GdkEventKey* ev, gpointer userData);

    CapturedRegion captureViewRegion(XournalView* srcView, GtkWidget* refWidget, double x1, double y1, double x2,
                                     double y2) const;

    MainWindow* mainWindow = nullptr;
    Control* boardControl = nullptr;
    Control* pdfControl = nullptr;
    GtkWidget* pdfScrolledWin = nullptr;
    XournalView* pdfXournalView = nullptr;
    std::function<void()> onRequestClose;

    GtkWidget* rootBox = nullptr;
    GtkWidget* fileLabel = nullptr;
    GtkWidget* pageBtn = nullptr;
    GtkWidget* pageLabel = nullptr;
    GtkWidget* pagePopover = nullptr;
    GtkWidget* pageSpin = nullptr;
    GtkWidget* contentStack = nullptr;
    GtkWidget* pdfOverlay = nullptr;
    GtkWidget* exportBtn = nullptr;

    GtkWidget* pdfCropArea = nullptr;
    GtkWidget* boardCropArea = nullptr;
    GtkWidget* floatingCutWidget = nullptr;
    GtkWidget* transferArrowBtn = nullptr;
    GtkWidget* mainOverlayWidget = nullptr;
    gulong overlayPosHandlerId = 0;
    gulong keyPressHandlerId = 0;

    CropSource activeDragSource = CropSource::None;
    CropSource cutoutSource = CropSource::None;
    GdkEventSequence* activeTouchSeq = nullptr;
    bool cropModeActive = false;
    bool isDraggingCrop = false;
    double dragStartX = 0.0;
    double dragStartY = 0.0;
    double dragCurX = 0.0;
    double dragCurY = 0.0;

    xoj::util::GObjectSPtr<GdkPixbuf> heldPixbuf;
    bool cutoutTransparentInk = false;
    Color cutoutBgColor{0xffffffU};
    bool backdropCommitMode = false;
    size_t cutoutSrcPageNr = 0;
    double cutoutSrcDocX = 0.0;
    double cutoutSrcDocY = 0.0;
    double cutoutSrcDocW = 0.0;
    double cutoutSrcDocH = 0.0;
    FloatDragMode floatDragMode = FloatDragMode::None;
    bool isDraggingFloat = false;
    double floatX = 0.0;
    double floatY = 0.0;
    double floatW = 0.0;
    double floatH = 0.0;
    double dragRootStartX = 0.0;
    double dragRootStartY = 0.0;
    double dragFloatStartX = 0.0;
    double dragFloatStartY = 0.0;
    double dragFloatStartW = 0.0;
    double dragFloatStartH = 0.0;

    bool documentLoaded = false;
    fs::path currentPdfPath;
    size_t currentPageCount = 0;
    std::shared_ptr<bool> aliveToken = std::make_shared<bool>(true);
};
