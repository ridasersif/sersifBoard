#include "PageView.h"

#include <algorithm>  // for max, find_if
#include <cinttypes>  // for int64_t
#include <cstdint>    // for int64_t
#include <cstdlib>    // for size_t
#include <iomanip>    // for operator<<, quoted
#include <memory>     // for unique_ptr, make_...
#include <optional>   // for optional
#include <sstream>    // for operator<<, basic...
#include <tuple>      // for tuple, tie
#include <utility>    // for move

#include <gdk/gdk.h>         // for GdkRectangle, Gdk...
#include <gdk/gdkkeysyms.h>  // for GDK_KEY_Escape
#include <glib-object.h>     // for G_CALLBACK, g_sig...
#include <glib.h>            // for gint, g_free, g_g...
#include <gtk/gtk.h>         // for GtkWidget, gtk_co...

#include "control/AudioController.h"                // for AudioController
#include "control/Control.h"                        // for Control
#include "control/LatexController.h"                // for LatexController
#include "control/ScrollHandler.h"                  // for ScrollHandler
#include "control/SearchControl.h"                  // for SearchControl
#include "control/Tool.h"                           // for Tool
#include "control/ToolEnums.h"                      // for DRAWING_TYPE_SPLINE
#include "control/ToolHandler.h"                    // for ToolHandler
#include "control/jobs/SersifScheduler.h"          // for SersifScheduler
#include "control/layer/LayerController.h"          // for LayerControl
#include "control/settings/Settings.h"              // for Settings
#include "control/tools/ArrowHandler.h"             // for ArrowHandler
#include "control/tools/CoordinateSystemHandler.h"  // for CoordinateSystemH...
#include "control/tools/EditSelection.h"            // for EditSelection
#include "control/tools/EllipseHandler.h"           // for EllipseHandler
#include "control/tools/EraseHandler.h"             // for EraseHandler
#include "control/tools/ImageHandler.h"             // for ImageHandler
#include "control/tools/ImageSizeSelection.h"       // for ImageSizeSelection
#include "control/tools/InputHandler.h"             // for InputHandler
#include "control/tools/LaserPointerHandler.h"      // for LaserPointerHandler
#include "control/tools/LinkHandler.h"              // for LinkHandler
#include "control/tools/PdfElemSelection.h"         // for PdfElemSelection
#include "control/tools/RectangleHandler.h"         // for RectangleHandler
#include "control/tools/RulerHandler.h"             // for RulerHandler
#include "control/tools/Selector.h"                 // for RectangularSelector
#include "control/tools/SplineHandler.h"            // for SplineHandler
#include "control/tools/StrokeHandler.h"            // for StrokeHandler
#include "control/tools/TextEditor.h"               // for TextEditor, TextE...
#include "control/tools/VerticalToolHandler.h"      // for VerticalToolHandler
#include "gui/FloatingToolbox.h"                    // for FloatingToolbox
#include "gui/MainWindow.h"                         // for MainWindow
#include "gui/PdfFloatingToolbox.h"                 // for PdfFloatingToolbox
#include "gui/SearchBar.h"                          // for SearchBar
#include "gui/inputdevices/PositionInputData.h"     // for PositionInputData
#include "gui/scroll/ScrollHandling.h"              // for ScrollHandling
#include "model/Document.h"                         // for Document
#include "model/Element.h"                          // for Element, ELEMENT_...
#include "model/Layer.h"                            // for Layer, Layer::Index
#include "model/LinkDestination.h"                  // for LinkDestination
#include "model/PageRef.h"                          // for PageRef
#include "model/Stroke.h"                           // for Stroke
#include "model/TexImage.h"                         // for TexImage
#include "model/Text.h"                             // for Text
#include "model/SrbPage.h"                          // for SrbPage
#include "pdf/base/SrbPdfAction.h"                  // for SrbPdfAction
#include "pdf/base/SrbPdfDocument.h"                // for SrbPdfDocument
#include "pdf/base/SrbPdfPage.h"                    // for SrbPdfRectangle
#include "undo/DeleteUndoAction.h"                  // for DeleteUndoAction
#include "undo/InsertUndoAction.h"                  // for InsertUndoAction
#include "undo/MoveUndoAction.h"                    // for MoveUndoAction
#include "undo/TextBoxUndoAction.h"                 // for TextBoxUndoAction
#include "undo/UndoRedoHandler.h"                   // for UndoRedoHandler
#include "util/Assert.h"                            // for srb_assert
#include "util/Color.h"                             // for rgb_to_GdkRGBA
#include "util/Range.h"                             // for Range
#include "util/Rectangle.h"                         // for Rectangle
#include "util/Util.h"                              // for npos
#include "util/SrbMsgBox.h"                         // for SrbMsgBox
#include "util/gtk4_helper.h"                       // for gtk_box_append
#include "util/i18n.h"                              // for _F, FC, FS, _
#include "util/raii/CLibrariesSPtr.h"               // for adopt
#include "util/safe_casts.h"                        // for ceil_cast, floor_cast, round_cast
#include "util/serdesstream.h"                      // for serdes_stream
#include "view/DebugShowRepaintBounds.h"            // for IF_DEBUG_REPAINT
#include "view/overlays/OverlayView.h"              // for OverlayView, Tool...
#include "view/overlays/PdfElementSelectionView.h"  // for PdfElementSelecti...
#include "view/overlays/SearchResultView.h"         // for SearchResultView
#include "view/overlays/SelectorView.h"             // for SelectionView
#include "view/overlays/TextEditionView.h"          // for TextEditionView

#include "PageViewFindObjectHelper.h"  // for SelectObject, Pla...
#include "RepaintHandler.h"            // for RepaintHandler
#include "BoardView.h"               // for BoardView
#include "SersifCursor.h"           // for SersifCursor
#include "filesystem.h"                // for path

class OverlayBase;

using std::string;
using srb::util::Rectangle;

SrbPageView::SrbPageView(BoardView* boardView, const PageRef& page):
        page(page),
        boardView(boardView),
        settings(boardView->getControl()->getSettings()),
        eraser(std::make_unique<EraseHandler>(boardView->getControl()->getUndoRedoHandler(),
                                              boardView->getControl()->getDocument(), this->page,
                                              boardView->getControl()->getToolHandler(), this)),
        oldtext(nullptr) {
    this->registerToHandler(this->page);
}

SrbPageView::~SrbPageView() {
    this->unregisterFromHandler();

    this->boardView->getControl()->getScheduler()->removePage(this);

    this->overlayViews.clear();
    endText();
    deleteViewBuffer();  // Ensures the mutex is locked during the buffer's destruction
}

void SrbPageView::addOverlayView(std::unique_ptr<srb::view::OverlayView> overlay) {
    this->overlayViews.emplace_back(std::move(overlay));
}

void SrbPageView::setIsVisible(bool visible) { this->visible = visible; }

void SrbPageView::deleteViewBuffer() {
    std::lock_guard lock(this->drawingMutex);
    this->buffer.reset();
}

auto SrbPageView::containsPoint(int x, int y, bool local) const -> bool {
    if (!local) {
        auto p = this->getPixelPosition();
        return p.x <= x && x <= p.x + this->getDisplayWidth() && p.y <= y && y <= p.y + this->getDisplayHeight();
    }


    return x >= 0 && y >= 0 && x <= this->getWidth() && y <= this->getHeight();
}

auto SrbPageView::searchTextOnPage(const std::string& text, size_t index, size_t* occurrences,
                                   SrbPdfRectangle* matchRect) -> bool {
    if (!this->search) {
        if (text.empty()) {
            return true;
        }

        auto pNr = this->page->getPdfPageNr();
        SrbPdfPageSPtr pdf = nullptr;
        if (pNr != npos) {
            Document* doc = boardView->getControl()->getDocument();

            doc->lock_shared();
            pdf = doc->getPdfPage(pNr);
            doc->unlock_shared();
        }
        this->search = std::make_unique<SearchControl>(page, pdf);
        this->overlayViews.emplace_back(std::make_unique<srb::view::SearchResultView>(
                this->search.get(), this, settings->getSelectionColor(), settings->getActiveSelectionColor()));
    }

    bool found = this->search->search(text, index, occurrences, matchRect);

    repaintPage();

    return found;
}

void SrbPageView::endText() { this->textEditor.reset(); }

void SrbPageView::endLink() { this->linkHandler.reset(); }

void SrbPageView::startText(double x, double y) {
    this->boardView->endTextAllPages(this);
    this->boardView->getControl()->getSearchBar()->showSearchBar(false);

    if (this->textEditor != nullptr) {
        if (!this->textEditor->isEventInEditor(x, y)) {
            endText();
        } else {
            this->textEditor->mousePressed(x, y);
        }
    }

    if (this->textEditor == nullptr) {
        this->textEditor = std::make_unique<TextEditor>(boardView->getControl(), page, boardView->getWidget(), x, y);
        this->overlayViews.emplace_back(std::make_unique<srb::view::TextEditionView>(this->textEditor.get(), this));
    }
}

void SrbPageView::startLink() {
    this->boardView->endLinkAllPages(this);
    if (this->linkHandler == nullptr) {
        this->linkHandler = std::make_unique<LinkHandler>(boardView);
        this->overlayViews.emplace_back(this->linkHandler->createView(this));
    }
}

#ifndef NDEBUG
// used in srb_assert()
[[maybe_unused]] static bool hasNoViewOf(const std::vector<std::unique_ptr<srb::view::OverlayView>>& views,
                                         const OverlayBase* o) {
    return std::find_if(views.begin(), views.end(), [o](auto& v) { return v->isViewOf(o); }) == views.end();
}
#endif

static void eraseViewsOf(std::vector<std::unique_ptr<srb::view::OverlayView>>& views, const OverlayBase* o) {
    views.erase(std::remove_if(views.begin(), views.end(), [o](auto& v) { return v->isViewOf(o); }), views.end());
    srb_assert(hasNoViewOf(views, o));
}

void SrbPageView::endSpline() {
    if (SplineHandler* h = dynamic_cast<SplineHandler*>(this->inputHandler.get()); h) {
        h->finalizeSpline();
        srb_assert(hasNoViewOf(overlayViews, inputHandler.get()));
        this->inputHandler.reset();
    }
}

void SrbPageView::deleteLaserPointerHandler() {
    srb_assert(hasNoViewOf(overlayViews, laserPointer.get()));
    laserPointer.reset();
}

auto SrbPageView::onButtonPressEvent(const PositionInputData& pos) -> bool {
    if (currentSequenceDeviceId) {
        // An input sequence is already under way from another device
        return false;
    }
    currentSequenceDeviceId = pos.deviceId;

    Control* control = boardView->getControl();

    if (!this->selected) {
        control->firePageSelected(this->page);
    }

    ToolHandler* h = control->getToolHandler();

    double x = pos.x;
    double y = pos.y;

    if (x < 0 || y < 0) {
        return false;
    }

    double zoom = boardView->getZoom();
    x /= zoom;
    y /= zoom;

    SersifCursor* cursor = boardView->getCursor();
    cursor->setMouseDown(true);

    if (((h->getToolType() == TOOL_PEN || h->getToolType() == TOOL_HIGHLIGHTER) &&
         h->getDrawingType() != DRAWING_TYPE_SPLINE) ||
        (h->getToolType() == TOOL_ERASER && h->getEraserType() == ERASER_TYPE_WHITEOUT)) {

        if (this->inputHandler) {
            /**
             * Due to https://github.com/xournalpp/xournalpp/issues/4377
             * some devices under some configurations can start an action while another one has already started
             * This is a workaround to avoid mem leaks and segfaults
             * This `if` statement can probably be replaced by an `assert` once #4377 is fixed
             */
            g_warning("InputHandler already exists upon SrbPageView::onButtonPressEvent. Deleting it (and its views)");
            eraseViewsOf(this->overlayViews, this->inputHandler.get());
            this->inputHandler.reset();
        }

        Control* control = this->boardView->getControl();
        switch (h->getDrawingType()) {
            case DRAWING_TYPE_LINE:
                this->inputHandler = std::make_unique<RulerHandler>(control, getPage());
                break;
            case DRAWING_TYPE_RECTANGLE:
                this->inputHandler = std::make_unique<RectangleHandler>(control, getPage());
                break;
            case DRAWING_TYPE_ELLIPSE:
                this->inputHandler = std::make_unique<EllipseHandler>(control, getPage());
                break;
            case DRAWING_TYPE_ARROW:
                this->inputHandler = std::make_unique<ArrowHandler>(control, getPage(), false);
                break;
            case DRAWING_TYPE_DOUBLE_ARROW:
                this->inputHandler = std::make_unique<ArrowHandler>(control, getPage(), true);
                break;
            case DRAWING_TYPE_COORDINATE_SYSTEM:
                this->inputHandler = std::make_unique<CoordinateSystemHandler>(control, getPage());
                break;
            default:
                this->inputHandler = std::make_unique<StrokeHandler>(control, getPage());
        }
        this->inputHandler->onButtonPressEvent(pos, zoom);
        this->overlayViews.emplace_back(this->inputHandler->createView(this));

    } else if ((h->getToolType() == TOOL_PEN || h->getToolType() == TOOL_HIGHLIGHTER) &&
               h->getDrawingType() == DRAWING_TYPE_SPLINE) {
        if (!this->inputHandler) {
            this->inputHandler = std::make_unique<SplineHandler>(this->boardView->getControl(), getPage());
            this->inputHandler->onButtonPressEvent(pos, zoom);
            this->overlayViews.emplace_back(this->inputHandler->createView(this));
        } else {
            this->inputHandler->onButtonPressEvent(pos, zoom);
        }
    } else if (h->getToolType() == TOOL_ERASER) {
        this->eraser->erase(x, y);
        this->inEraser = true;
    } else if (h->getToolType() == TOOL_LASER_POINTER_PEN || h->getToolType() == TOOL_LASER_POINTER_HIGHLIGHTER) {
        if (!this->laserPointer) {
            this->laserPointer = std::make_unique<LaserPointerHandler>(this, control, getPage());
            this->laserPointer->onButtonPressEvent(pos, zoom);
            this->overlayViews.emplace_back(this->laserPointer->createView(this));
        } else {
            this->laserPointer->onButtonPressEvent(pos, zoom);
        }
    } else if (h->getToolType() == TOOL_VERTICAL_SPACE) {
        if (this->verticalSpace) {
            control->getUndoRedoHandler()->addUndoAction(this->verticalSpace->finalize());
            this->verticalSpace.reset();
        }
        auto* zoomControl = this->getBoard()->getControl()->getZoomControl();
        this->verticalSpace = std::make_unique<VerticalToolHandler>(this->page, this->getBoard()->getControl(), y,
                                                                    pos.isControlDown());
        this->overlayViews.emplace_back(this->verticalSpace->createView(this, zoomControl, this->settings));
    } else if (h->getToolType() == TOOL_SELECT_RECT || h->getToolType() == TOOL_SELECT_REGION ||
               h->getToolType() == TOOL_SELECT_MULTILAYER_RECT || h->getToolType() == TOOL_SELECT_MULTILAYER_REGION ||
               h->getToolType() == TOOL_PLAY_OBJECT || h->getToolType() == TOOL_SELECT_OBJECT ||
               h->getToolType() == TOOL_SELECT_PDF_TEXT_LINEAR || h->getToolType() == TOOL_SELECT_PDF_TEXT_RECT) {
        if (h->getToolType() == TOOL_SELECT_RECT) {
            if (!selector) {
                this->selector = std::make_unique<RectangularSelector>(x, y);
                this->overlayViews.emplace_back(std::make_unique<srb::view::SelectorView>(
                        this->selector.get(), this, this->settings->getSelectionColor()));
            } else {
                srb_assert_message(
                        settings->getInputSystemTPCButtonEnabled(),
                        "the selection has already been created by a stylus button press while the stylus was "
                        "hovering!");
            }
        } else if (h->getToolType() == TOOL_SELECT_REGION) {
            if (!selector) {
                this->selector = std::make_unique<LassoSelector>(x, y);
                this->overlayViews.emplace_back(std::make_unique<srb::view::SelectorView>(
                        this->selector.get(), this, this->settings->getSelectionColor()));
            } else {
                srb_assert_message(
                        settings->getInputSystemTPCButtonEnabled(),
                        "the selection has already been created by a stylus button press while the stylus was "
                        "hovering!");
            }
        } else if (h->getToolType() == TOOL_SELECT_MULTILAYER_RECT) {
            if (!selector) {
                this->selector = std::make_unique<RectangularSelector>(x, y, /*multiLayer*/ true);
                this->overlayViews.emplace_back(std::make_unique<srb::view::SelectorView>(
                        this->selector.get(), this, this->settings->getSelectionColor()));
            } else {
                srb_assert_message(
                        settings->getInputSystemTPCButtonEnabled(),
                        "the selection has already been created by a stylus button press while the stylus was "
                        "hovering!");
            }
        } else if (h->getToolType() == TOOL_SELECT_MULTILAYER_REGION) {
            if (!selector) {
                this->selector = std::make_unique<LassoSelector>(x, y, /*multiLayer*/ true);
                this->overlayViews.emplace_back(std::make_unique<srb::view::SelectorView>(
                        this->selector.get(), this, this->settings->getSelectionColor()));
            } else {
                srb_assert_message(
                        settings->getInputSystemTPCButtonEnabled(),
                        "the selection has already been created by a stylus button press while the stylus was "
                        "hovering!");
            }
        } else if (h->getToolType() == TOOL_SELECT_PDF_TEXT_LINEAR || h->getToolType() == TOOL_SELECT_PDF_TEXT_RECT) {
            // so if we selected something && the pdf selection toolbox is hidden && we hit within the selection
            // we could call the pdf floating toolbox again
            auto* pdfToolbox = control->getWindow()->getPdfToolbox();

            if (pdfToolbox->hasSelection()) {
                bool isPdfToolboxHidden = pdfToolbox->isHidden();
                bool keepOldSelection = isPdfToolboxHidden && pdfToolbox->getSelection()->contains(x, y);
                if (!keepOldSelection) {
                    pdfToolbox->userCancelSelection();
                    repaintPage();
                } else {
                    showPdfToolbox(pos);
                }
            }

            if (this->page->getPdfPageNr() != npos && !pdfToolbox->hasSelection()) {
                pdfToolbox->selectionStyle = PdfElemSelection::selectionStyleForToolType(h->getToolType());
                auto sel = pdfToolbox->newSelection(x, y);
                this->overlayViews.emplace_back(
                        std::make_unique<srb::view::PdfElementSelectionView>(sel, this, settings->getSelectionColor()));
            }
        } else if (h->getToolType() == TOOL_SELECT_OBJECT) {
            SelectObject select(this);
            if (pos.isShiftDown() && boardView->getSelection()) {
                select.atAggregate(x, y);
            } else {
                select.at(x, y);
            }
        } else if (h->getToolType() == TOOL_PLAY_OBJECT) {
            PlayObject play(this);
            play.at(x, y);
            if (play.playbackStatus) {
                auto& status = *play.playbackStatus;
                if (!status.success) {
                    string message = FS(_F("Unable to play audio recording {1}") % status.filename.u8string());
                    SrbMsgBox::showErrorToUser(this->boardView->getControl()->getGtkWindow(), message);
                }
            }
        }
    } else if (h->getToolType() == TOOL_TEXT) {
        startText(x, y);
    } else if (h->getToolType() == TOOL_LATEX) {
        /* The latex dialog will be opened only at the onButtonReleaseEvent. */
        this->inLatex = true;
    } else if (h->getToolType() == TOOL_IMAGE) {
        // start selecting the size for the image
        this->imageSizeSelection = std::make_unique<ImageSizeSelection>(x, y);
        this->overlayViews.emplace_back(std::make_unique<srb::view::ImageSizeSelectionView>(
                this->imageSizeSelection.get(), this, settings->getSelectionColor()));
    }

    this->onButtonClickEvent(pos);

    return true;
}

auto SrbPageView::onButtonClickEvent(const PositionInputData& pos) -> bool {
    Control* control = boardView->getControl();
    double x = pos.x;
    double y = pos.y;

    if (x < 0 || y < 0) {
        return false;
    }

    ToolHandler* h = control->getToolHandler();

    if (h->getToolType() == TOOL_FLOATING_TOOLBOX) {
        this->showFloatingToolbox(pos);
    }

    return true;
}

auto SrbPageView::onButtonDoublePressEvent(const PositionInputData& pos) -> bool {
    // This method assumes that it is called after onButtonPressEvent but before
    // onButtonReleaseEvent
    double zoom = this->boardView->getZoom();
    double x = pos.x / zoom;
    double y = pos.y / zoom;
    if (x < 0 || y < 0) {
        return false;
    }

    ToolHandler* toolHandler = this->boardView->getControl()->getToolHandler();
    ToolType toolType = toolHandler->getToolType();
    DrawingType drawingType = toolHandler->getDrawingType();

    EditSelection* selection = boardView->getSelection();
    bool hasNoModifiers = !pos.isShiftDown() && !pos.isControlDown();

    if (hasNoModifiers && selection != nullptr) {
        // Find a selected object under the cursor, if possible. The selection doesn't change the
        // element coordinates until it is finalized, so we need to use position relative to the
        // original coordinates of the selection.
        double origx = x - (selection->getXOnView() - selection->getOriginalXOnView());
        double origy = y - (selection->getYOnView() - selection->getOriginalYOnView());
        auto elems = selection->getElementsView();
        auto it = std::find_if(elems.begin(), elems.end(), [&](const Element* elem) {
            return elem->intersectsArea(origx - 5, origy - 5, 5, 5) && elem->distanceTo(x, y) < 5;
        });
        if (it != elems.end()) {
            // Enter editing mode on the selected object
            const Element* object = *it;
            ElementType elemType = object->getType();
            if (elemType == ELEMENT_TEXT) {
                this->boardView->clearSelection();
                toolHandler->selectTool(TOOL_TEXT);
                toolHandler->fireToolChanged();
                // Simulate a button press; there's too many things that we
                // could forget to do if we manually call startText
                this->onButtonPressEvent(pos);
            } else if (elemType == ELEMENT_TEXIMAGE) {
                // Open latex dialog... but only after the buttonReleaseEvent
                this->inLatexDoubleClick = true;
                // Make sure the buttonReleaseEvent corresponding to this device gets processed
                currentSequenceDeviceId = pos.deviceId;
            } else if (elemType == ELEMENT_LINK) {
                this->startEditingOnButtonRelease = true;
            }
        }
    } else if (toolType == TOOL_TEXT) {
        this->startText(x, y);
        this->textEditor->selectAtCursor(TextEditor::SelectType::WORD);
    } else if (toolType == TOOL_SELECT_PDF_TEXT_LINEAR || toolType == TOOL_SELECT_PDF_TEXT_RECT) {
        auto* pdfToolbox = this->boardView->getControl()->getWindow()->getPdfToolbox();
        if (auto* selection = pdfToolbox->getSelection()) {
            pdfToolbox->selectionStyle = SrbPdfPageSelectionStyle::Word;
            selection->currentPos(x, y, pdfToolbox->selectionStyle);
        }
    } else if (drawingType == DRAWING_TYPE_SPLINE) {
        if (this->inputHandler) {
            this->inputHandler->onButtonDoublePressEvent(pos, zoom);
            srb_assert(hasNoViewOf(overlayViews, inputHandler.get()));
            this->inputHandler.reset();
        }
    } else if (toolType == TOOL_LINK) {
        this->startEditingOnButtonRelease = true;
    }

    return true;
}

auto SrbPageView::onButtonTriplePressEvent(const PositionInputData& pos) -> bool {
    // This method assumes that it is called after onButtonDoubleEvent but before
    // onButtonReleaseEvent
    double zoom = this->boardView->getZoom();
    double x = pos.x / zoom;
    double y = pos.y / zoom;
    if (x < 0 || y < 0) {
        return false;
    }

    ToolHandler* toolHandler = this->boardView->getControl()->getToolHandler();
    ToolType toolType = toolHandler->getToolType();

    if (toolType == TOOL_TEXT) {
        this->startText(x, y);
        this->textEditor->selectAtCursor(TextEditor::SelectType::PARAGRAPH);
    } else if (toolType == TOOL_SELECT_PDF_TEXT_LINEAR || toolType == TOOL_SELECT_PDF_TEXT_RECT) {
        auto* pdfToolbox = this->boardView->getControl()->getWindow()->getPdfToolbox();
        if (auto* selection = pdfToolbox->getSelection()) {
            pdfToolbox->selectionStyle = SrbPdfPageSelectionStyle::Line;
            selection->currentPos(x, y, pdfToolbox->selectionStyle);
        }
    }
    return true;
}

auto SrbPageView::onMotionNotifyEvent(const PositionInputData& pos) -> bool {
    if (currentSequenceDeviceId && currentSequenceDeviceId != pos.deviceId) {
        // This motion event is not from the device which started the sequence: reject it
        return false;
    }

    double zoom = boardView->getZoom();
    double x = pos.x / zoom;
    double y = pos.y / zoom;

    ToolHandler* h = boardView->getControl()->getToolHandler();
    auto* pdfToolbox = this->boardView->getControl()->getWindow()->getPdfToolbox();

    if (this->inputHandler && this->inputHandler->onMotionNotifyEvent(pos, zoom)) {
        // input handler used this event
    } else if (this->imageSizeSelection) {
        this->imageSizeSelection->updatePosition(x, y);
    } else if (this->selector) {
        this->selector->currentPos(x, y);
    } else if (auto* selection = pdfToolbox->getSelection(); selection && !selection->isFinalized()) {
        selection->currentPos(x, y, pdfToolbox->selectionStyle);
    } else if (this->verticalSpace) {
        this->verticalSpace->currentPos(x, y);
    } else if (this->textEditor) {
        SersifCursor* cursor = getBoard()->getCursor();
        cursor->setInvisible(false);

        this->textEditor->mouseMoved(x, y);
    } else if (this->laserPointer && this->laserPointer->onMotionNotifyEvent(pos, zoom)) {
        // used this event
    } else if (h->getToolType() == TOOL_ERASER && h->getEraserType() != ERASER_TYPE_WHITEOUT && this->inEraser) {
        this->eraser->erase(x, y);
    } else if (h->getActiveTool()->getToolType() == TOOL_LINK) {
        startLink();
        this->linkHandler->highlight(this->getPage(), round_cast<int>(x), round_cast<int>(y), this);
    }

    return false;
}

void SrbPageView::onSequenceCancelEvent(DeviceId deviceId) {
    if (currentSequenceDeviceId != deviceId) {
        // This motion event is not from the device which started the sequence: reject it
        return;
    }
    currentSequenceDeviceId.reset();

    if (this->inputHandler) {
        this->inputHandler->onSequenceCancelEvent();

        if (auto* h = dynamic_cast<SplineHandler*>(this->inputHandler.get()); h) {
            // SplineHandler can survive a sequence cancellation
            if (!h->getStroke()) {
                srb_assert(hasNoViewOf(overlayViews, inputHandler.get()));
                this->inputHandler.reset();
            }
        } else {
            srb_assert(hasNoViewOf(overlayViews, inputHandler.get()));
            this->inputHandler.reset();
        }
    } else if (this->laserPointer) {
        this->laserPointer->onSequenceCancelEvent();
    }
}

void SrbPageView::onTapEvent(const PositionInputData& pos) {
    if (this->inputHandler) {
        /*
         * We only want tap events to trigger special actions if no tool is currently under use
         * (e.g. a spline is currently under edition)
         * Feed the event to the InputHandler as a click
         */
        const double zoom = getZoom();
        this->inputHandler->onButtonPressEvent(pos, zoom);
        this->inputHandler->onButtonReleaseEvent(pos, zoom);
        if (!this->inputHandler->getStroke()) {
            // The InputHandler finalized its edition
            srb_assert(hasNoViewOf(overlayViews, inputHandler.get()));
            this->inputHandler.reset();
        }
        return;
    }

    auto* settings = boardView->getControl()->getSettings();
    bool doAction = settings->getDoActionOnStrokeFiltered();
    if (settings->getTrySelectOnStrokeFiltered()) {
        double zoom = boardView->getZoom();
        SelectObject select(this);
        if (pos.isShiftDown()) {
            if (select.atAggregate(pos.x / zoom, pos.y / zoom)) {
                doAction = false;  // selection made.. no action.
            }
        } else {
            if (select.at(pos.x / zoom, pos.y / zoom)) {
                doAction = false;  // selection made.. no action.
            }
        }
    }

    if (doAction)  // pop up a menu
    {
        this->showFloatingToolbox(pos);
    }
}

auto SrbPageView::showPdfToolbox(const PositionInputData& pos) -> void {
    // Convert to the widget-coordinate system
    auto p = srb::util::Point{pos.x, pos.y} - this->boardView->getScrollHandling()->getPosition();
    auto q = srb::util::Point{round_cast<int>(p.x), round_cast<int>(p.y)} + this->getPixelPosition();

    this->getBoard()->getControl()->getWindow()->getPdfToolbox()->show(q.x, q.y);
}

void SrbPageView::deleteView(srb::view::OverlayView* view) {
    auto it = std::find_if(this->overlayViews.begin(), this->overlayViews.end(),
                           [view](const auto& v) { return view == v.get(); });
    if (it != this->overlayViews.end()) {
        this->overlayViews.erase(it);
    }
}

auto SrbPageView::onButtonReleaseEvent(const PositionInputData& pos) -> bool {
    double zoom = boardView->getZoom();
    auto x = round_cast<int>(pos.x / zoom);
    auto y = round_cast<int>(pos.y / zoom);

    if (this->startEditingOnButtonRelease) {
        this->startEditingOnButtonRelease = false;
        if (this->boardView->getSelection()) {
            this->boardView->clearSelection();
            ToolHandler* h = this->boardView->getControl()->getToolHandler();
            h->selectTool(TOOL_LINK);
            h->fireToolChanged();
        }
        startLink();
        this->linkHandler->startEditing(this->getPage(), x, y);
    }

    if (currentSequenceDeviceId != pos.deviceId) {
        // This event is not from the device which started the sequence: reject it
        return false;
    }
    currentSequenceDeviceId.reset();

    Control* control = boardView->getControl();

    if (this->inputHandler) {
        double zoom = boardView->getZoom();
        this->inputHandler->onButtonReleaseEvent(pos, zoom);

        ToolHandler* h = control->getToolHandler();
        bool isDrawingTypeSpline = h->getDrawingType() == DRAWING_TYPE_SPLINE;
        if (!isDrawingTypeSpline || !this->inputHandler->getStroke()) {  // The Spline Tool finalizes drawing manually
            srb_assert(hasNoViewOf(overlayViews, inputHandler.get()));
            this->inputHandler.reset();
        }
    } else if (auto tt = control->getToolHandler()->getToolType();
               this->laserPointer && (tt == TOOL_LASER_POINTER_PEN || tt == TOOL_LASER_POINTER_HIGHLIGHTER)) {
        this->laserPointer->onButtonReleaseEvent(pos, boardView->getZoom());
    } else if (control->getToolHandler()->getToolType() == TOOL_LINK) {
        startLink();
        this->linkHandler->select(this->getPage(), x, y, pos.isControlDown(), this);
    }

    if (this->inEraser) {
        this->inEraser = false;
        Document* doc = this->boardView->getControl()->getDocument();
        doc->lock();
        this->eraser->finalize();
        doc->unlock();
    }
    if (this->inLatex) {
        this->inLatex = false;
        const double zoom = boardView->getZoom();
        LatexController::insertLatex(this->page, control, pos.x / zoom, pos.y / zoom);
    }
    if (this->inLatexDoubleClick) {
        this->inLatexDoubleClick = false;
        this->boardView->clearSelection();
        const double zoom = boardView->getZoom();
        ToolHandler* toolHandler = this->boardView->getControl()->getToolHandler();
        toolHandler->selectTool(TOOL_LATEX);
        toolHandler->fireToolChanged();
        LatexController::insertLatex(this->page, this->boardView->getControl(), pos.x / zoom, pos.y / zoom);
    }

    if (this->verticalSpace) {
        control->getUndoRedoHandler()->addUndoAction(this->verticalSpace->finalize());
        this->verticalSpace.reset();
    }

    auto* pdfToolbox = control->getWindow()->getPdfToolbox();
    if (auto* selection = pdfToolbox->getSelection()) {
        if (!selection->isFinalized() && selection->finalizeSelectionAndRepaint(pdfToolbox->selectionStyle)) {
            // Selection was created, so reposition the toolbox and display.
            showPdfToolbox(pos);
        }
    }

    ToolType toolType = control->getToolHandler()->getActiveTool()->getToolType();
    if (srb::tool::isPdfSelectionTool(toolType)) {
        const double zoom = boardView->getZoom();
        // Attempt PDF selection
        auto& pdfDoc = this->boardView->getDocument()->getPdfDocument();
        if (this->getPage()->getPdfPageNr() != npos) {
            auto page = pdfDoc.getPage(this->getPage()->getPdfPageNr());

            const double pageX = pos.x / zoom;
            const double pageY = pos.y / zoom;

            displayLinkPopover(page, pageX, pageY);
        }
    }

    if (this->selector) {
        const bool aggregate = pos.isShiftDown() && boardView->getSelection();
        size_t layerOfFinalizedSel = this->selector->finalize(this->page, aggregate, control->getDocument());

        if (layerOfFinalizedSel) {
            boardView->setSelection([&]() {
                if (aggregate) {
                    // Aggregate selection
                    auto sel = selector->releaseElements();
                    return SelectionFactory::addElementsFromActiveLayer(control, boardView->getSelection(), sel);
                } else {
                    // if selection->multiLayer == true, the selected objects might be on another layer
                    boardView->getControl()->getLayerController()->switchToLay(layerOfFinalizedSel);
                    return SelectionFactory::createFromElementsOnActiveLayer(control, page, this,
                                                                             selector->releaseElements());
                }
            }()
                                          .release());
        } else if (const double zoom = boardView->getZoom(); selector->userTapped(zoom)) {
            if (aggregate) {
                SelectObject(this).atAggregate(pos.x / zoom, pos.y / zoom);
            } else {
                SelectObject(this).at(pos.x / zoom, pos.y / zoom, this->selector->isMultiLayerSelection());
            }
        }
        this->selector.reset();
    } else if (this->textEditor) {
        this->textEditor->mouseReleased();
    }

    if (this->imageSizeSelection) {
        // size for image has been selected, now the image can be added
        auto spaceForImage = this->imageSizeSelection->getSelectedSpace();
        ImageHandler imgHandler(control);
        imgHandler.insertImageWithSize(this->page, spaceForImage);

        imageSizeSelection->finalize();
        this->imageSizeSelection.reset();
    }

    return false;
}

auto SrbPageView::onKeyPressEvent(const KeyEvent& event) -> bool {
    if (this->textEditor) {
        if (this->textEditor->onKeyPressEvent(event)) {
            return true;
        }
    } else if (this->inputHandler) {
        if (this->inputHandler->onKeyPressEvent(event)) {
            return true;
        }
    } else if (this->verticalSpace) {
        if (this->verticalSpace->onKeyPressEvent(event)) {
            return true;
        }
    }

    // Esc leaves text edition
    if (event.keyval == GDK_KEY_Escape) {
        if (this->textEditor) {
            endText();
            return true;
        }

        return false;
    }

    return false;
}

auto SrbPageView::onKeyReleaseEvent(const KeyEvent& event) -> bool {
    if (this->textEditor && this->textEditor->onKeyReleaseEvent(event)) {
        return true;
    }

    if (this->inputHandler && this->inputHandler->onKeyReleaseEvent(event)) {
        DrawingType drawingType = this->boardView->getControl()->getToolHandler()->getDrawingType();
        if (drawingType == DRAWING_TYPE_SPLINE) {  // Spline drawing has been finalized
            if (this->inputHandler) {
                srb_assert(hasNoViewOf(overlayViews, inputHandler.get()));
                this->inputHandler.reset();
            }
        }

        return true;
    }

    if (this->verticalSpace && this->verticalSpace->onKeyReleaseEvent(event)) {
        return true;
    }

    return false;
}

void SrbPageView::rerenderPage(bool sizeChanged) {
    {
        std::lock_guard lock(this->repaintRectMutex);
        this->rerenderComplete = true;
        this->sizeChanged = this->sizeChanged || sizeChanged;
        this->rerenderRects.clear();
    }
    this->boardView->getControl()->getScheduler()->addRerenderPage(this);
}

void SrbPageView::repaintPage() const { boardView->getRepaintHandler()->repaintPage(this); }

void SrbPageView::repaintArea(double x1, double y1, double x2, double y2) const {
    double zoom = boardView->getZoom();
    boardView->getRepaintHandler()->repaintPageArea(this, floor_cast<int>(x1 * zoom), floor_cast<int>(y1 * zoom),
                                                  ceil_cast<int>(x2 * zoom), ceil_cast<int>(y2 * zoom));
}

void SrbPageView::flagDirtyRegion(const Range& rg) const { repaintArea(rg.minX, rg.minY, rg.maxX, rg.maxY); }

void SrbPageView::drawAndDeleteToolView(srb::view::ToolView* v, const Range& rg) {
    if (v->isViewOf(this->inputHandler.get()) || v->isViewOf(this->verticalSpace.get()) ||
        v->isViewOf(this->textEditor.get())) {
        // Draw the inputHandler's view onto the page buffer.
        std::lock_guard lock(this->drawingMutex);
        if (auto cr = buffer.get(); cr) {
            v->drawWithoutDrawingAids(cr);
        } else {
            rerenderPage();
        }
    }
    this->deleteOverlayView(v, rg);
}

void SrbPageView::deleteOverlayView(srb::view::OverlayView* v, const Range& rg) {
    this->deleteView(v);
    if (!rg.empty()) {
        srb_assert(rg.isValid());
        this->flagDirtyRegion(rg);
    }
}

double SrbPageView::getZoom() const { return boardView->getZoom(); }

ZoomControl* SrbPageView::getZoomControl() const { return this->getBoard()->getControl()->getZoomControl(); }

Range SrbPageView::getVisiblePart() const {
    std::unique_ptr<srb::util::Rectangle<double>> rect(boardView->getVisibleRect(this));
    if (rect) {
        return Range(*rect);
    }
    return Range();  // empty range
}

double SrbPageView::getWidth() const { return page->getWidth(); }

double SrbPageView::getHeight() const { return page->getHeight(); }

cairo_operator_t SrbPageView::getHighlighterOperator() const { return page->getHighlighterOperator(); }

auto SrbPageView::toWidgetCoordinates(const srb::util::Point<double>& q) const -> srb::util::Point<double> {
    double zoom = this->getZoom();
    auto p = this->getPixelPosition();
    auto scrollDelta = this->getBoard()->getScrollHandling()->getPosition();
    return {q.x * zoom + p.x - scrollDelta.x, q.y * zoom + p.y - scrollDelta.y};
}
auto SrbPageView::toWidgetCoordinates(const srb::util::Rectangle<double>& r) const -> srb::util::Rectangle<double> {
    double zoom = this->getZoom();
    auto p = this->getPixelPosition();
    auto scrollDelta = this->getBoard()->getScrollHandling()->getPosition();
    return {r.x * zoom + p.x - scrollDelta.x, r.y * zoom + p.y - scrollDelta.y, r.width * zoom, r.height * zoom};
}

void SrbPageView::rerenderRect(double x, double y, double width, double height) {
    auto rect = Rectangle<double>{x, y, width, height};

    {
        std::lock_guard lock(this->repaintRectMutex);
        if (this->rerenderComplete) {
            return;
        }

        for (auto&& r: this->rerenderRects) {
            // its faster to redraw only one rect than repaint twice the same area
            // so loop through the rectangles to be redrawn, if new rectangle
            // intersects any of them, replace it by the union with the new one
            if (r.intersects(rect)) {
                r.unite(rect);
                return;
            }
        }

        this->rerenderRects.push_back(rect);
    }

    this->boardView->getControl()->getScheduler()->addRerenderPage(this);
}

void SrbPageView::setSelected(bool selected) {
    if (this->selected == selected) {
        return;
    }
    this->selected = selected;

    if (selected) {
        this->boardView->requestFocus();
    } else {
        this->endSpline();
    }
    this->boardView->getRepaintHandler()->repaintPageBorder(this);
}

auto SrbPageView::cut() -> bool {
    if (this->textEditor) {
        this->textEditor->cutToClipboard();
        return true;
    }
    return false;
}

auto SrbPageView::copy() -> bool {
    if (this->textEditor) {
        this->textEditor->copyToClipboard();
        return true;
    }
    return false;
}

auto SrbPageView::paste() -> bool {
    if (this->textEditor) {
        this->textEditor->pasteFromClipboard();
        return true;
    }
    return false;
}

auto SrbPageView::actionDelete() -> bool {
    if (this->textEditor) {
        this->textEditor->deleteFromCursor(GTK_DELETE_CHARS, 1);
        return true;
    }
    return false;
}

void SrbPageView::drawLoadingPage(cairo_t* cr) {
    static const string txtLoading = _("Loading...");

    cairo_set_source_rgb(cr, 1, 1, 1);
    cairo_rectangle(cr, 0, 0, page->getWidth(), page->getHeight());
    cairo_fill(cr);

    cairo_set_source_rgb(cr, 0.5, 0.5, 0.5);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL, CAIRO_FONT_WEIGHT_BOLD);
    cairo_set_font_size(cr, 32.0);
    cairo_text_extents_t ex;
    cairo_text_extents(cr, txtLoading.c_str(), &ex);
    cairo_move_to(cr, (page->getWidth() - ex.width) / 2 - ex.x_bearing,
                  (page->getHeight() - ex.height) / 2 - ex.y_bearing);
    cairo_text_path(cr, txtLoading.c_str());

    rerenderPage();
}

bool SrbPageView::displayLinkPopover(std::shared_ptr<SrbPdfPage> page, double pageX, double pageY) {
    // Search for selected link
    const auto links = page->getLinks();

    for (auto&& [rect, action]: links) {
        std::shared_ptr<const LinkDestination> dest = action->getDestination();

        if (!(rect.x1 <= pageX && pageX <= rect.x2 && rect.y1 <= pageY && pageY <= rect.y2)) {
            continue;
        }

        GtkWidget* box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 5);
        GtkWidget* popover = makePopover(rect, box);

        if (auto uriOpt = dest->getURI()) {
            const std::string& uri = uriOpt.value();
            char* uriLabel = g_markup_escape_text(uri.c_str(), -1);

            auto labelMarkup = serdes_stream<std::stringstream>();
            labelMarkup << "<a href=" << std::quoted(uri) << ">" << uriLabel << "</a>";

            std::string linkMarkup = labelMarkup.str();

            g_free(uriLabel);

            GtkWidget* label = gtk_label_new(nullptr);
            gtk_label_set_markup(GTK_LABEL(label), linkMarkup.c_str());
            gtk_box_append(GTK_BOX(box), label);
        } else {
            size_t pdfPage = dest->getPdfPage();

            Document* doc = boardView->getControl()->getDocument();
            doc->lock_shared();
            const size_t pageId = doc->findPdfPage(pdfPage);
            doc->unlock_shared();

            GtkWidget* button{};
            if (pageId != npos) {
                const auto pageNo = static_cast<int64_t>(pageId + 1);
                button = gtk_button_new_with_label(FC(_F("Scroll to page {1}") % pageNo));
            } else {
                button = gtk_button_new_with_label(FC(_F("Add missing page")));
            }
            gtk_box_append(GTK_BOX(box), button);

            using State = std::tuple<SrbPageView*, std::shared_ptr<const LinkDestination>, GtkWidget*>;
            g_signal_connect_data(GTK_BUTTON(button), "clicked", G_CALLBACK(+[](GtkButton* bt, gpointer state) {
                                      SrbPageView* self;
                                      std::shared_ptr<const LinkDestination> dest;
                                      GtkWidget* popover;
                                      std::tie(self, dest, popover) = *static_cast<State*>(state);

                                      self->getBoard()->getControl()->getScrollHandler()->scrollToLinkDest(*dest);
                                      gtk_popover_popdown(GTK_POPOVER(popover));
                                  }),
                                  new State(this, dest, popover), srb::util::closure_notify_cb<State>,
                                  (GConnectFlags)0);
        }

        gtk_widget_show_all(popover);
        gtk_popover_popup(GTK_POPOVER(popover));
        return true;
    }

    return false;
}

GtkWidget* SrbPageView::makePopover(const SrbPdfRectangle& rect, GtkWidget* child) {
    double zoom = boardView->getZoom();

    GtkWidget* popover = gtk_popover_new(this->getBoard()->getWidget());
    gtk_popover_set_child(GTK_POPOVER(popover), child);

    auto p = getPixelPosition();
    auto q = this->getBoard()->getScrollHandling()->getPosition();
    auto x = floor_cast<int>(p.x - q.x + rect.x1 * zoom);
    auto y = floor_cast<int>(p.y - q.y + rect.y1 * zoom);
    auto w = ceil_cast<int>((rect.x2 - rect.x1) * zoom);
    auto h = ceil_cast<int>((rect.y2 - rect.y1) * zoom);

    GdkRectangle canvasRect{x, y, w, h};
    gtk_popover_set_pointing_to(GTK_POPOVER(popover), &canvasRect);
    gtk_popover_set_constrain_to(GTK_POPOVER(popover), GTK_POPOVER_CONSTRAINT_WINDOW);

    return popover;
}

auto SrbPageView::paintPage(cairo_t* cr, GdkRectangle* rect) -> bool {

    double zoom = boardView->getZoom();
    srb::util::CairoSaveGuard saveGuard(cr);
    cairo_scale(cr, zoom, zoom);

    {
        std::lock_guard lock(this->drawingMutex);  // Lock the mutex first
        srb::util::CairoSaveGuard saveGuard(cr);   // see comment at the end of the scope
        if (!this->hasBuffer()) {
            drawLoadingPage(cr);
            return true;
        }

        const double bufZoom = this->buffer.getZoom();
        if (bufZoom == zoom) {
            cairo_scale(cr, 1.0 / zoom, 1.0 / zoom);
            cairo_set_source_surface(cr, cairo_get_target(this->buffer.get()), 0.0, 0.0);
            cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_NEAREST);
            cairo_paint(cr);
        } else {
            rerenderPage();
            cairo_scale(cr, 1.0 / bufZoom, 1.0 / bufZoom);
            cairo_set_source_surface(cr, cairo_get_target(this->buffer.get()), 0.0, 0.0);
            cairo_pattern_set_filter(cairo_get_source(cr), CAIRO_FILTER_FAST);
            cairo_paint(cr);
        }
    }  // Restore the state of cr and then release the mutex
       // restoring the state of cr ensures this->buffer.surface is not longer referenced as the source in cr.

    /**
     * All the overlay painters below follow the assumption:
     *  * The given cairo context is in page coordinates: no further scaling/offset is ever required.
     *
     * To anyone adding another painter here: please keep this assumption true
     */
    for (const auto& v: this->overlayViews) {
        v->draw(cr);
    }

    return true;
}

/**
 * GETTER / SETTER
 */

auto SrbPageView::isSelected() const -> bool { return selected; }

auto SrbPageView::hasBuffer() const -> bool { return this->buffer.isInitialized(); }

size_t SrbPageView::getBufferMemoryBytes() const {
    std::lock_guard lock(this->drawingMutex);
    if (!this->buffer.isInitialized()) {
        return 0;
    }
    cairo_t* bufCr = const_cast<srb::view::Mask&>(this->buffer).get();
    if (!bufCr) {
        return 0;
    }
    cairo_surface_t* surf = cairo_get_target(bufCr);
    if (!surf || cairo_surface_get_type(surf) != CAIRO_SURFACE_TYPE_IMAGE) {
        return 0;
    }
    const int stride = cairo_image_surface_get_stride(surf);
    const int height = cairo_image_surface_get_height(surf);
    if (stride <= 0 || height <= 0) {
        return 0;
    }
    return static_cast<size_t>(stride) * static_cast<size_t>(height);
}

auto SrbPageView::getSelectionColor() -> GdkRGBA { return Util::rgb_to_GdkRGBA(settings->getSelectionColor()); }

auto SrbPageView::getTextEditor() -> TextEditor* { return textEditor.get(); }

auto SrbPageView::getPixelPosition() const -> srb::util::Point<int> {
    return this->boardView->getLayout()->getPixelCoordinatesOfEntry(this->gridCoordinates);
}

auto SrbPageView::getPage() const -> const PageRef { return page; }

auto SrbPageView::getBoard() const -> BoardView* { return this->boardView; }

auto SrbPageView::getDisplayWidth() const -> int {
    return round_cast<int>(this->page->getWidth() * this->boardView->getZoom());
}

auto SrbPageView::getDisplayHeight() const -> int {
    return round_cast<int>(this->page->getHeight() * this->boardView->getZoom());
}

auto SrbPageView::getDisplayWidthDouble() const -> double { return this->page->getWidth() * this->boardView->getZoom(); }

auto SrbPageView::getDisplayHeightDouble() const -> double {
    return this->page->getHeight() * this->boardView->getZoom();
}

void SrbPageView::rectChanged(Rectangle<double>& rect) { rerenderRect(rect.x, rect.y, rect.width, rect.height); }

void SrbPageView::rangeChanged(Range& range) { rerenderRange(range); }

void SrbPageView::pageChanged() { rerenderPage(); }

void SrbPageView::elementChanged(const Element* elem) {
    /*
     * The input handlers issue an elementChanged event when creating an element.
     * There is however no need to redraw the element in this case: the element was already painted to the buffer via a
     * call to drawAndDeleteToolView
     * There are a couple of exceptions:
     *  * if the added element is not on the top-most layer, a rerendering is required to draw it under the upper layers
     *  * if the added element overflows out of the visible part of the page, the ToolView may not have drawn to the
     *    page buffer the part outside the visible area. Rerendering as well
     */
    const bool noRerender = inputHandler && elem == inputHandler->getStroke() &&
                            page->getSelectedLayerId() == page->getLayerCount() &&
                            getVisiblePart().contains(elem->getBoundingBox());
    if (!noRerender) {
        rerenderElement(elem);
    }
}

void SrbPageView::elementsChanged(const std::vector<const Element*>& elements, const Range& range) {
    if (!range.empty()) {
        rerenderRange(range);
    }
}

void SrbPageView::showFloatingToolbox(const PositionInputData& pos) {
    // Convert to the widget-coordinate system
    auto p = srb::util::Point{pos.x, pos.y} - this->boardView->getScrollHandling()->getPosition();
    auto q = srb::util::Point{round_cast<int>(p.x), round_cast<int>(p.y)} + this->getPixelPosition();

    this->getBoard()->getControl()->getWindow()->getFloatingToolbox()->show(q.x, q.y);
}

void SrbPageView::setGridCoordinates(srb::util::Point<int> coords) { this->gridCoordinates = coords; }
auto SrbPageView::getGridCoordinates() const -> srb::util::Point<int> { return this->gridCoordinates; }
