/*
 * Sersif Board
 *
 * Copyright (C) 2026 Rida Sersif
 *
 */

#include "PenInputHandler.h"

#include <algorithm>  // for max, min
#include <cmath>      // for abs, atan, sqrt
#include <utility>    // for move

#include <glib.h>     // for gdouble, gint, g_message
#include <gtk/gtk.h>  // for gtk_adjustment_get_value

#include "control/Control.h"                    // for Control
#include "control/ToolEnums.h"                  // for TOOL_HAND, TOOL_IMAGE
#include "control/ToolHandler.h"                // for ToolHandler
#include "control/settings/Settings.h"          // for Settings
#include "control/tools/CursorSelectionType.h"  // for CursorSelectionType
#include "control/tools/EditSelection.h"        // for EditSelection
#include "control/zoom/ZoomControl.h"           // for ZoomControl
#include "gui/Layout.h"                         // for Layout
#include "gui/PageView.h"                       // for SrbPageView
#include "gui/BoardView.h"                    // for BoardView
#include "gui/SersifCursor.h"                // for SersifCursor
#include "gui/scroll/ScrollHandling.h"          // for ScrollHandling
#include "gui/widgets/BoardWidget.h"          // for GtkSersifBoard
#include "model/Point.h"                        // for Point, Point::NO_PRES...
#include "util/Assert.h"                        // for srb_assert
#include "util/Point.h"                         // for Point
#include "util/Util.h"                          // for execInUiThread
#include "util/safe_casts.h"

#include "AbstractInputHandler.h"  // for AbstractInputHandler
#include "InputContext.h"          // for InputContext
#include "PositionInputData.h"     // for PositionInputData
#include "config-debug.h"          // for DEBUG_INPUT

#define WIDGET_SCROLL_BORDER 25

PenInputHandler::PenInputHandler(InputContext* inputContext): AbstractInputHandler(inputContext) {}

PenInputHandler::~PenInputHandler() {
    if (this->aliveToken) {
        *this->aliveToken = false;
    }
    this->cancelLeaveWindowTimer();
}

void PenInputHandler::cancelLeaveWindowTimer() {
    if (this->leaveWindowTimerId != 0) {
        g_source_remove(this->leaveWindowTimerId);
        this->leaveWindowTimerId = 0;
    }
}

void PenInputHandler::updateLastEvent(InputEvent const& event) {
    if (!event) {
        return;
    }
    this->updateLastEvent(event, getPageAtCurrentPosition(event) != nullptr);
}

void PenInputHandler::updateLastEvent(InputEvent const& event, bool isOnPage) {
    if (!event) {
        return;
    }
    this->lastEvent = event;
    this->lastEventOnPage = isOnPage;
    if (isOnPage) {
        this->lastHitEvent = event;
        this->lastHitOnPage = true;
    }
}

void PenInputHandler::handleScrollEvent(InputEvent const& event) {
    // use root coordinates as reference point because
    // scrolling changes window relative coordinates
    // see github Gnome/evince@1adce5486b10e763bed869

    // GTK handles event compression/filtering differently between versions - this may be needed on certain hardware/GTK
    // combinations.
    if (std::abs((this->scrollStartPosition.x - event.absolute.x)) < 0.1 &&
        std::abs((this->scrollStartPosition.y - event.absolute.y)) < 0.1) {
        return;
    }

    if (this->scrollOffsetVector == srb::util::Point<double>(0., 0.)) {
        this->scrollOffsetVector = this->scrollStartPosition - event.absolute;

        Util::execInUiThread([this, alive = this->aliveToken]() {
            if (!*alive) {
                return;
            }
            this->inputContext->getBoard()->layout->scrollRelative(this->scrollOffsetVector.x,
                                                                     this->scrollOffsetVector.y);

            // Scrolling done, so reset our counters
            this->scrollOffsetVector = srb::util::Point<double>(0., 0.);
        });

        // Update the reference for the scroll-offset
        this->scrollStartPosition = event.absolute;
    }
}

auto PenInputHandler::actionStart(InputEvent const& event, std::optional<SrbPageView*> precomputedPage) -> bool {
    this->inputContext->focusWidget();

    this->lastActionStartTimeStamp = event.timestamp;
    this->sequenceStartPosition = event.absolute;

    SrbPageView* currentPage = precomputedPage.has_value() ? *precomputedPage : this->getPageAtCurrentPosition(event);
    const bool currentOnPage = (currentPage != nullptr);
    // set reference data for handling of entering/leaving page
    this->updateLastEvent(event, currentOnPage);
    this->inputContext->getBoard()->view->getCursor()->setInsidePage(currentOnPage);

    // Change the tool depending on the key
    if (!changeTool(event))
        return false;

    // Used for pressure inference
    this->lastPressure = 0.0;

    ToolHandler* toolHandler = this->inputContext->getToolHandler();

    ToolType toolType = toolHandler->getToolType();

    if (toolType != TOOL_IMAGE) {
        // Flag running input
        this->inputRunning = true;
    } else {
        this->deviceClassPressed = false;
    }

    this->penInWidget = true;
    this->cancelLeaveWindowTimer();
    this->sequenceStartPage = currentPage;

    GtkSersifBoard* board = this->inputContext->getBoard();

    // hand tool don't change the selection, so you can scroll e.g. with your touchscreen without remove the selection
    bool changeSelection = board->selection && toolType != TOOL_HAND;
    if ((event.state & GDK_SHIFT_MASK)) {
        // When tap single selection is enabled
        if (toolHandler->supportsTapFilter() && inputContext->getSettings()->getStrokeFilterEnabled()) {
            changeSelection = false;
        }
        // Selection tools does not change selection with Shift pressed
        if (isSelectToolTypeSingleLayer(toolType)) {
            changeSelection = false;
        }
    }
    if (changeSelection) {
        EditSelection* selection = board->selection;

        SrbPageView* view = selection->getView();
        PositionInputData selectionPos = this->getInputDataRelativeToCurrentPage(view, event);

        // Check if event modifies selection instead of page
        CursorSelectionType selType =
                selection->getSelectionTypeForPos(selectionPos.x, selectionPos.y, board->view->getZoom());
        if (selType) {

            if (selType == CURSOR_SELECTION_MOVE && modifier3) {
                selection->copySelection();
            }

            board->selection->mouseDown(selType, selectionPos.x, selectionPos.y);
            return true;
        }
        if (currentPage) {
            board->view->clearSelection();
            changeTool(event);
            // stop early to prevent drawing when clicking outside of the selection with the intention of deselecting
            if (toolHandler->isDrawingTool()) {
                return true;
            }
        }
    }

    if (!currentPage && toolHandler->pointActiveToolToToolType(TOOL_HAND)) {
        // If the input starts outside a page, we make it act as hand tool instead.
        this->inputStartedOutsidePageArea = true;
        toolHandler->fireToolChanged();
    }

    // By this point the tool may have changed due either `changeTool` or `pointActiveToolToToolType` above.
    toolType = toolHandler->getToolType();

    // Save the starting offset when hand-tool is selected to get a reference for the scroll-offset
    if (toolType == TOOL_HAND) {
        this->scrollStartPosition = event.absolute;
    }

    SersifCursor* cursor = board->view->getCursor();
    cursor->setMouseDown(true);

    // Forward event to page
    if (currentPage) {
        PositionInputData pos = this->getInputDataRelativeToCurrentPage(currentPage, event);
        if (pos.pressure != Point::NO_PRESSURE) {
            pressureMode = PressureMode::DEVICE_PRESSURE;
        } else if (this->inputContext->getSettings()->isPressureGuessingEnabled()) {
            pressureMode = PressureMode::INFERRED_PRESSURE;
        } else {
            pressureMode = PressureMode::NO_PRESSURE;
        }
        pos.pressure = this->filterPressure(pos, currentPage);

        return currentPage->onButtonPressEvent(pos);
    }

    return true;
}

double PenInputHandler::inferPressureValue(PositionInputData const& pos, SrbPageView* page) {
    PositionInputData lastPos = getInputDataRelativeToCurrentPage(page, this->lastEvent);

    double dt = (pos.timestamp - lastPos.timestamp) / 10.0;
    double distance = srb::util::Point<double>(pos.x, pos.y).distance(srb::util::Point<double>(lastPos.x, lastPos.y));
    double inverseSpeed = dt / (distance + 0.001);

    // This doesn't have to be exact. Arctan is used here for its sigmoid-like shape,
    // so that lim inverseSpeed->infinity (newPressure) is some finite value.
    double newPressure = 3.142 / 2.0 + std::atan(inverseSpeed * 3.14 - 1.3);

    // This weighted average both smooths abrupt changes in newPressure caused
    // by changes to inverseSpeed and causes an initial increase in pressure.
    newPressure = std::min(newPressure, 2.0) / 5.0 + this->lastPressure * 4.0 / 5.0;

    // Handle the single-point case.
    if (distance == 0) {
        newPressure = std::sqrt(dt / 10.0) - 0.1;
    }

    this->lastPressure = newPressure;

    // Final pressure tweaks...
    return (newPressure * 1.1 + 0.8) / 2.0;
}

double PenInputHandler::filterPressure(PositionInputData const& pos, SrbPageView* page) {
    if (pressureMode == PressureMode::NO_PRESSURE) {
        return Point::NO_PRESSURE;
    }

    double filteredPressure;
    if (pressureMode == PressureMode::INFERRED_PRESSURE) {
        filteredPressure = inferPressureValue(pos, page);
    } else {
        srb_assert(pressureMode == PressureMode::DEVICE_PRESSURE);
        /**
         * On some devices, the pressure value of some events is missing. Use the last recorded pressure value then.
         */
        if (pos.pressure == Point::NO_PRESSURE) {
            g_debug("Pressure-sensitive device omitted pressure this time");
            filteredPressure = lastPressure;
        } else {
            filteredPressure = pos.pressure;
            lastPressure = pos.pressure;  // Record in case the pressure value is omitted in the next event
        }
    }

    Settings* settings = this->inputContext->getSettings();
    srb_assert(settings->getMinimumPressure() >= 0.01);
    return std::max(settings->getMinimumPressure(), filteredPressure * settings->getPressureMultiplier());
}

bool PenInputHandler::isCurrentTapSelection(InputEvent const& event) const {
    if (!inputContext->getToolHandler()->supportsTapFilter()) {
        return false;
    }

    auto* settings = inputContext->getSettings();
    if (!settings->getStrokeFilterEnabled()) {
        return false;
    }

    int tapMaxDuration = 0, filterRepetitionTime = 0;
    double tapMaxDistance = NAN;  // in mm

    settings->getStrokeFilter(&tapMaxDuration, &tapMaxDistance, &filterRepetitionTime);

    const double dpmm = inputContext->getView()->getControl()->getZoomControl()->getZoom100Value() *
                        Util::DPI_NORMALIZATION_FACTOR / 25.4;
    const double dist = this->sequenceStartPosition.distance(event.absolute);

    const bool noMovement = dist < tapMaxDistance * dpmm;
    const bool fastEnoughTap = event.timestamp - this->lastActionStartTimeStamp < as_unsigned(tapMaxDuration);
    const bool notAnAftershock = event.timestamp - this->lastActionEndTimeStamp > as_unsigned(filterRepetitionTime);

    auto* selection = inputContext->getView()->getSelection();
    const bool notInSelectionDeleteButton = !selection || !selection->isDeleting();

    return noMovement && fastEnoughTap && notAnAftershock && notInSelectionDeleteButton;
}

auto PenInputHandler::actionMotion(InputEvent const& event) -> bool {
    /*
     * Workaround for misbehaving devices where Enter events are not published every time
     * This is required to disable outside scrolling again
     */
    if (!this->penInWidget) {
        gdouble eventX = event.relative.x;
        gdouble eventY = event.relative.y;

        GtkAdjustment* adjHorizontal = this->inputContext->getScrollHandling()->getHorizontal();
        GtkAdjustment* adjVertical = this->inputContext->getScrollHandling()->getVertical();
        double h = gtk_adjustment_get_value(adjHorizontal);
        double v = gtk_adjustment_get_value(adjVertical);
        eventX -= h;
        eventY -= v;

        GtkWidget* widget = this->inputContext->getView()->getWidget();
        gint width = gtk_widget_get_allocated_width(widget);
        gint height = gtk_widget_get_allocated_height(widget);

        if (eventX > WIDGET_SCROLL_BORDER && eventY > WIDGET_SCROLL_BORDER &&
            eventX < width - WIDGET_SCROLL_BORDER && eventY < height - WIDGET_SCROLL_BORDER) {
            this->penInWidget = true;
            this->cancelLeaveWindowTimer();
        }
    }


    GtkSersifBoard* board = this->inputContext->getBoard();
    ToolHandler* toolHandler = this->inputContext->getToolHandler();

    // If this is a drag starting outside the page area, we'd have set active tool to HAND.
    // In this case we don't want changeTool to change it back to the toolbar / button tool.
    if (!this->inputStartedOutsidePageArea) {
        this->changeTool(event);
    }

    if (toolHandler->getToolType() == TOOL_HAND) {
        if (this->deviceClassPressed) {
            this->lastEvent = event;
            this->lastEventOnPage = false;
            this->handleScrollEvent(event);
            return true;
        }
        SrbPageView* currentPage = getPageAtCurrentPosition(event);
        const bool onPage = (currentPage != nullptr);
        board->view->getCursor()->setInsidePage(onPage);
        this->updateLastEvent(event, onPage);
        return false;
    }

    bool isShiftDown = (event.state & GDK_SHIFT_MASK);
    bool handleSelectionMove = board->selection != nullptr;

    if (board->selection && isSelectToolTypeSingleLayer(toolHandler->getToolType()) &&
        !board->selection->isMoving()) {
        if (isShiftDown || this->deviceClassPressed) {
            handleSelectionMove = false;
            // Cursor mode to match the multiple-selection mode
            board->view->getCursor()->setMouseSelectionType(CURSOR_SELECTION_NONE);
        }
    }

    if (handleSelectionMove) {
        EditSelection* selection = board->selection;
        SrbPageView* view = selection->getView();

        PositionInputData pos = this->getInputDataRelativeToCurrentPage(view, event);

        if (board->selection->isMoving()) {
            selection->mouseMove(pos.x, pos.y, pos.isAltDown());
        } else if (!isShiftDown) {
            CursorSelectionType selType = selection->getSelectionTypeForPos(pos.x, pos.y, board->view->getZoom());
            board->view->getCursor()->setMouseSelectionType(selType);
            if (selType == CURSOR_SELECTION_NONE) {
                board->view->getCursor()->setInsidePage(getPageAtCurrentPosition(event) != nullptr);
            }
        }
        return true;
    }

    // Check if page was left / entered — compute currentPage ONCE per motion event
    SrbPageView* currentPage = getPageAtCurrentPosition(event);
    const bool currentOnPage = (currentPage != nullptr);

    if (!toolHandler->isSinglePageTool()) {
        /*
         * Get all events where the input sequence moved from one page to another without stopping the input.
         * Only trigger once the new page was entered to ensure that an input device can leave the page temporarily.
         * For these events we need to fake an end point in the old page and a start point in the new page.
         */
        if (this->deviceClassPressed && currentPage && currentPage != sequenceStartPage && this->lastHitOnPage) {
#ifdef DEBUG_INPUT
            g_message("PenInputHandler: Start new input on switching page...");
#endif
            this->actionEnd(this->lastHitEvent);
            this->updateLastEvent(event, true);

            bool result = this->actionStart(event, currentPage);
            this->updateLastEvent(event, true);
            return result;
        }
        /*
         * Get all events where the input sequence started outside of a page and moved into one.
         * For these events we need to fake a start point in the current page.
         */
        if (this->deviceClassPressed && currentPage && !this->lastEventOnPage && !this->lastHitOnPage) {
#ifdef DEBUG_INPUT
            g_message("PenInputHandler: Start new input on entering page...");
#endif
            bool result = this->actionStart(event, currentPage);
            this->updateLastEvent(event, true);
            return result;
        }
    }

    // Update the cursor
    board->view->getCursor()->setInsidePage(currentOnPage);

    // Selections and single-page elements will always work on one page so we need to handle them differently
    if (this->sequenceStartPage && toolHandler->isSinglePageTool()) {
        // Relay the event to the page
        PositionInputData pos = getInputDataRelativeToCurrentPage(sequenceStartPage, event);

        if (!toolHandler->acceptsOutOfPageEvents()) {
            // Enforce input to stay within page
            pos.x = std::clamp(pos.x, 0.0, static_cast<double>(sequenceStartPage->getDisplayWidth()));
            pos.y = std::clamp(pos.y, 0.0, static_cast<double>(sequenceStartPage->getDisplayHeight()));
        }

        pos.pressure = this->filterPressure(pos, sequenceStartPage);

        bool result = sequenceStartPage->onMotionNotifyEvent(pos);

        this->updateLastEvent(event, currentOnPage);  // Update the last position of the input device
        return result;
    }

    if (currentPage && this->penInWidget) {
        // Relay the event to the page
        PositionInputData pos = getInputDataRelativeToCurrentPage(currentPage, event);
        pos.pressure = this->filterPressure(pos, currentPage);

        bool result = currentPage->onMotionNotifyEvent(pos);

        this->updateLastEvent(event, true);  // Update the last position of the input device
        return result;
    }

    this->updateLastEvent(event, currentOnPage);  // Update the last position of the input device
    return false;
}

auto PenInputHandler::actionEnd(InputEvent const& event) -> bool {
    GtkSersifBoard* board = inputContext->getBoard();
    SersifCursor* cursor = board->view->getCursor();
    ToolHandler* toolHandler = inputContext->getToolHandler();
    EditSelection* selection = board->view->getSelection();

    cursor->setMouseDown(false);

    this->inputStartedOutsidePageArea = false;

    bool cancelAction = isCurrentTapSelection(event);

    // Holding shift (with selections) also does not imply drawing
    if (toolHandler->supportsTapFilter()) {
        if (inputContext->getSettings()->getStrokeFilterEnabled()) {
            // Tapping/Clicking in the selection delete button should still delete the selection
            cancelAction |= (event.state & GDK_SHIFT_MASK) && board->selection != nullptr && !selection->isDeleting();
        }
    }

    if (cancelAction) {
        // Cancel the sequence and trigger the necessary action
        SrbPageView* pageUnderTap = this->sequenceStartPage ? this->sequenceStartPage : getPageAtCurrentPosition(event);
        cursor->setInsidePage(pageUnderTap != nullptr);
        if (pageUnderTap) {
            PositionInputData pos = getInputDataRelativeToCurrentPage(pageUnderTap, event);
            pageUnderTap->onSequenceCancelEvent(pos.deviceId);
            pageUnderTap->onTapEvent(pos);
        }
        this->sequenceStartPage = nullptr;
        this->inputRunning = false;
        this->lastActionEndTimeStamp = event.timestamp;
        this->cancelLeaveWindowTimer();
        this->lastHitEvent = {};
        this->lastEventOnPage = false;
        this->lastHitOnPage = false;
        return false;
    }
    this->lastActionEndTimeStamp = event.timestamp;

    if (selection) {
        selection->mouseUp();
    }

    // Selections and single-page elements will always work on one page so we need to handle them differently
    if (this->sequenceStartPage && toolHandler->isSinglePageTool()) {
        cursor->setInsidePage(true);
        PositionInputData pos = getInputDataRelativeToCurrentPage(this->sequenceStartPage, event);
        pos.pressure = this->filterPressure(pos, this->sequenceStartPage);

        this->sequenceStartPage->onButtonReleaseEvent(pos);
    } else {
        // Relay the event to the page
        SrbPageView* currentPage = getPageAtCurrentPosition(event);
        cursor->setInsidePage(currentPage != nullptr);

        /*
         * Use the last active page if you can't find a page under the cursor position.
         * This is a workaround for input leaving the page while being active and then stopping outside.
         */
        if (!currentPage) {
            if (!this->lastHitEvent) {
                this->cancelLeaveWindowTimer();
                this->lastEventOnPage = false;
                this->lastHitOnPage = false;
                return false;
            }
            currentPage = getPageAtCurrentPosition(this->lastHitEvent);
        }

        if (currentPage) {
            PositionInputData pos = getInputDataRelativeToCurrentPage(currentPage, event);
            pos.pressure = this->filterPressure(pos, currentPage);

            currentPage->onButtonReleaseEvent(pos);
        }
    }

    // Reset the selection
    EditSelection* tmpSelection = board->selection;
    board->selection = nullptr;
    this->sequenceStartPage = nullptr;

    if (toolHandler->pointActiveToolToToolbarTool()) {
        toolHandler->fireToolChanged();
    }

    // we need this workaround so it's possible to select something with the middle button
    if (tmpSelection) {
        board->view->setSelection(tmpSelection);
    }

    this->cancelLeaveWindowTimer();
    this->lastHitEvent = {};
    this->lastEventOnPage = false;
    this->lastHitOnPage = false;
    this->inputRunning = false;

    return false;
}

void PenInputHandler::actionPerform(InputEvent const& event) {
#ifdef DEBUG_INPUT
    g_message("Discrete input action; modifier1=%s, modifier2=%s", this->modifier2 ? "true" : "false",
              this->modifier3 ? "true" : "false");
#endif

    SrbPageView* currentPage = this->getPageAtCurrentPosition(event);
    this->inputContext->getBoard()->view->getCursor()->setInsidePage(currentPage != nullptr);
    if (currentPage == nullptr) {
        return;
    }

    PositionInputData pos = this->getInputDataRelativeToCurrentPage(currentPage, event);
    if (event.type == BUTTON_2_PRESS_EVENT) {
        currentPage->onButtonDoublePressEvent(pos);
    } else if (event.type == BUTTON_3_PRESS_EVENT) {
        currentPage->onButtonTriplePressEvent(pos);
    }
}

void PenInputHandler::actionLeaveWindow(InputEvent const& event) {
    if (!this->penInWidget) {
        return;
    }

    if (!this->inputContext->getSettings()->getInputSystemDrawOutsideWindowEnabled()) {
        this->penInWidget = false;
    }

    // Stop input sequence if the tool is not a selection tool
    ToolHandler* toolHandler = this->inputContext->getToolHandler();
    if (this->inputRunning && !toolHandler->isSinglePageTool()) {
        if (!this->inputContext->getSettings()->getInputSystemDrawOutsideWindowEnabled()) {
            this->actionEnd(this->lastHitEvent);
        }
    } else if (this->deviceClassPressed && !this->penInWidget) {
        // scroll if we have an active selection
        gdouble eventX = event.relative.x;
        gdouble eventY = event.relative.y;

        GtkAdjustment* adjHorizontal = this->inputContext->getScrollHandling()->getHorizontal();
        GtkAdjustment* adjVertical = this->inputContext->getScrollHandling()->getVertical();
        double h = gtk_adjustment_get_value(adjHorizontal);
        double v = gtk_adjustment_get_value(adjVertical);
        eventX -= h;
        eventY -= v;

        GtkWidget* widget = this->inputContext->getView()->getWidget();
        gint width = gtk_widget_get_allocated_width(widget);
        gint height = gtk_widget_get_allocated_height(widget);

        int offsetX = 0, offsetY = 0;

        // TODO: make offset dependent on how big the distance between pen and view is
        if (eventX < WIDGET_SCROLL_BORDER) {
            offsetX = -10;
        }

        if (eventY < WIDGET_SCROLL_BORDER) {
            offsetY = -10;
        }

        if (eventX > width - WIDGET_SCROLL_BORDER) {
            offsetX = 10;
        }

        if (eventY > height - WIDGET_SCROLL_BORDER) {
            offsetY = 10;
        }

#ifdef DEBUG_INPUT
        g_message("Offset: X:%d\tY:%d", offsetX, offsetY);
#endif

        this->cancelLeaveWindowTimer();
        if (offsetX != 0 || offsetY != 0) {
            this->leaveScrollOffsetX = offsetX;
            this->leaveScrollOffsetY = offsetY;

            GtkSersifBoard* board = this->inputContext->getBoard();
            board->layout->scrollRelative(this->leaveScrollOffsetX, this->leaveScrollOffsetY);

            this->leaveWindowTimerId = g_timeout_add(
                    500,
                    +[](gpointer userData) -> gboolean {
                        auto* self = static_cast<PenInputHandler*>(userData);
                        if (self->penInWidget || !self->deviceClassPressed) {
                            self->leaveWindowTimerId = 0;
                            return G_SOURCE_REMOVE;
                        }
                        GtkSersifBoard* b = self->inputContext->getBoard();
                        b->layout->scrollRelative(self->leaveScrollOffsetX, self->leaveScrollOffsetY);
                        return G_SOURCE_CONTINUE;
                    },
                    this);
        }
    }
}

void PenInputHandler::actionEnterWindow(InputEvent const& event) {
    this->penInWidget = true;
    this->cancelLeaveWindowTimer();

    if (!this->inputContext->getSettings()->getInputSystemDrawOutsideWindowEnabled()) {
        // Restart input sequence if the tool is pressed and not a single-page tool
        ToolHandler* toolHandler = this->inputContext->getToolHandler();
        if (this->deviceClassPressed && !toolHandler->isSinglePageTool()) {
            this->actionStart(event);
        }
    }
}
