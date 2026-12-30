#include "Control.h"

#include <algorithm>  // for max
#include <cctype>     // for tolower
#include <cstdlib>    // for size_t
#include <exception>  // for exce...
#include <functional>  // for bind
#include <iterator>    // for end
#include <memory>      // for make...
#include <optional>    // for opti...
#include <regex>       // for regex
#include <string>      // for string
#include <utility>     // for move

#include "control/AudioController.h"       // for Audi...
#include "control/BoardTemplateCatalog.h"  // for Boar...
#include "control/ClipboardHandler.h"      // for Clip...
#include "control/CompassController.h"     // for Comp...
#include "control/NavigationHistory.h"     // for Navi...
#include "control/RecentManager.h"         // for Rece...
#include "control/ScrollHandler.h"         // for Scro...
#include "control/SetsquareController.h"   // for Sets...
#include "control/Tool.h"                  // for Tool
#include "control/ToolHandler.h"           // for Tool...
#include "control/UpdateCheckService.h"
#include "control/WorkspaceManager.h"
#include "control/actions/ActionDatabase.h"         // for Acti...
#include "control/jobs/AutosaveJob.h"               // for Auto...
#include "control/jobs/BaseExportJob.h"             // for Base...
#include "control/jobs/CustomExportJob.h"           // for Cust...
#include "control/jobs/ExportParameters.h"          // for Cust...
#include "control/jobs/PdfExportJob.h"              // for PdfE...
#include "control/jobs/SaveJob.h"                   // for SaveJob
#include "control/jobs/Scheduler.h"                 // for JOB_...
#include "control/jobs/SersifScheduler.h"           // for Sers...
#include "control/layer/LayerController.h"          // for Laye...
#include "control/pagetype/PageTypeHandler.h"       // for Page...
#include "control/settings/ButtonConfig.h"          // for Butt...
#include "control/settings/MetadataManager.h"       // for Meta...
#include "control/settings/PageTemplateSettings.h"  // for Page...
#include "control/settings/Settings.h"              // for Sett...
#include "control/settings/SettingsEnums.h"         // for Button
#include "control/settings/ViewModes.h"             // for ViewM..
#include "control/srbfile/LoadHandler.h"            // for Load...
#include "control/srbfile/SaveHandler.h"            // for Save...
#include "control/tools/TextEditor.h"               // for Text...
#include "control/zoom/ZoomControl.h"               // for Zoom...
#include "extensions/ExtensionInstaller.h"
#include "extensions/MarketplaceClient.h"
#include "extensions/SersifExtensionService.h"                   // for Upda...
#include "gui/BoardView.h"                                       // for Boar...
#include "gui/FloatingToolbox.h"                                 // for Floa...
#include "gui/MainWindow.h"                                      // for Main...
#include "gui/PageView.h"                                        // for SrbP...
#include "gui/PdfFloatingToolbox.h"                              // for PdfF...
#include "gui/SearchBar.h"                                       // for Sear...
#include "gui/SersifCursor.h"                                    // for Sers...
#include "gui/dialog/AboutDialog.h"                              // for Abou...
#include "gui/dialog/ExportDialog.h"                             // for ExportDialog
#include "gui/dialog/FormatDialog.h"                             // for Form...
#include "gui/dialog/GotoDialog.h"                               // for Goto...
#include "gui/dialog/PageTemplateDialog.h"                       // for Page...
#include "gui/dialog/SelectBackgroundColorDialog.h"              // for Sele...
#include "gui/dialog/SelectOpacityDialog.h"                      // for Opac...
#include "gui/dialog/SrbOpenDlg.h"                               // for OpenDlg
#include "gui/dialog/SrbSaveDlg.h"                               // for Save...
#include "gui/dialog/ToolbarManageDialog.h"                      // for Tool...
#include "gui/dialog/toolbarCustomize/ToolbarDragDropHandler.h"  // for Tool...
#include "gui/inputdevices/CompassInputHandler.h"                // for Comp...
#include "gui/inputdevices/GeometryToolInputHandler.h"           // for Geom...
#include "gui/inputdevices/HandRecognition.h"                    // for Hand...
#include "gui/inputdevices/SetsquareInputHandler.h"              // for Sets...
#include "gui/menus/menubar/Menubar.h"                           // for Menubar
#include "gui/menus/menubar/PageTypeSubmenu.h"                   // for PageTypeSubmenu
#include "gui/sidebar/Sidebar.h"                                 // for Sidebar
#include "gui/toolbarMenubar/ToolMenuHandler.h"                  // for Tool...
#include "gui/toolbarMenubar/model/ToolbarData.h"                // for Tool...
#include "gui/toolbarMenubar/model/ToolbarModel.h"               // for Tool...
#include "model/BackgroundImage.h"                               // for Back...
#include "model/Compass.h"                                       // for Comp...
#include "model/Document.h"                                      // for Docu...
#include "model/DocumentChangeType.h"                            // for DOCU...
#include "model/DocumentListener.h"                              // for Docu...
#include "model/Element.h"                                       // for Element
#include "model/Font.h"                                          // for SrbFont
#include "model/Image.h"                                         // for Image
#include "model/Layer.h"                                         // for Layer
#include "model/LineStyle.h"                                     // for Line...
#include "model/Link.h"                                          // for Link
#include "model/PageType.h"                                      // for Page...
#include "model/Setsquare.h"                                     // for Sets...
#include "model/SrbPage.h"                                       // for SrbPage
#include "model/Stroke.h"                                        // for Stroke
#include "model/StrokeStyle.h"                                   // for Stro...
#include "model/TexImage.h"                                      // for TexI...
#include "model/Text.h"                                          // for Text
#include "pdf/base/SrbPdfPage.h"                                 // for SrbP...
#include "plugin/PluginController.h"                             // for Plug...
#include "settings/RecolorParameters.h"                          // for RecolorParameters
#include "undo/AddUndoAction.h"                                  // for AddU...
#include "undo/InsertDeletePageUndoAction.h"                     // for Inse...
#include "undo/InsertUndoAction.h"                               // for Inse...
#include "undo/MoveSelectionToLayerUndoAction.h"                 // for Move...
#include "undo/PageSizeChangeUndoAction.h"                       // for PageSizeChangeUndoAction
#include "undo/SwapUndoAction.h"                                 // for SwapUndoAction
#include "undo/UndoAction.h"                                     // for Undo...
#include "util/Assert.h"                                         // for srb_assert
#include "util/Color.h"                                          // for oper...
#include "util/PathUtil.h"                                       // for clea...
#include "util/PlaceholderString.h"                              // for Plac...
#include "util/PopupWindowWrapper.h"                             // for PopupWindowWrapper
#include "util/SrbMsgBox.h"                                      // for SrbM...
#include "util/Stacktrace.h"                                     // for Stac...
#include "util/StringUtils.h"                                    // for char_cast
#include "util/UpdateCheck.h"                                    // for Upda...
#include "util/Util.h"                                           // for exec...
#include "util/glib_casts.h"                                     // for wrap_v
#include "util/i18n.h"                                           // for _, FS
#include "util/safe_casts.h"                                     // for as_unsigned
#include "util/serializing/InputStreamException.h"               // for Inpu...
#include "util/serializing/ObjectInputStream.h"                  // for Obje...
#include "view/CompassView.h"                                    // for Comp...
#include "view/SetsquareView.h"                                  // for Sets...
#include "view/overlays/OverlayView.h"                           // for Over...

#include "CrashHandler.h"                    // for emer...
#include "PageBackgroundChangeController.h"  // for Page...
#include "PrintHandler.h"                    // for print
#include "UndoRedoController.h"              // for Undo...
#include "config-dev.h"                      // for SETT...
#include "config.h"                          // for PROJ...

using std::string;

Control::Control(GApplication* gtkApp, GladeSearchpath* gladeSearchPath): gtkApp(gtkApp) {
    this->undoRedo = new UndoRedoHandler(this);
    this->undoRedo->addUndoRedoListener(this);
    this->isBlocking = false;

    this->gladeSearchPath = gladeSearchPath;

    this->metadata = new MetadataManager();
    this->cursor = new SersifCursor(this);

    auto name = Util::getConfigFileWithFallback(SETTINGS_XML_FILE);
    auto saveName = Util::getConfigFile(SETTINGS_XML_FILE);

    if (name != saveName) {
        this->settings = new Settings(std::move(saveName), std::move(name));
    } else {
        this->settings = new Settings(std::move(name));
    }
    this->settings->load();
    this->loadPaletteFromSettings();

    this->pageTypes = new PageTypeHandler(gladeSearchPath);

    this->scrollHandler = new ScrollHandler(this);

    this->scheduler = new SersifScheduler();

    this->doc = new Document(this);

    // for crashhandling
    setEmergencyDocument(this->doc);


    this->zoom = new ZoomControl();

    this->toolHandler = new ToolHandler(this, this->settings);
    this->toolHandler->loadState();
    this->toolHandler->loadButtonSettings();

    /**
     * This is needed to update the previews
     */
    this->changeTimout = g_timeout_add_seconds(5, srb::util::wrap_v<checkChangedDocument>, this);

    this->pageBackgroundChangeController = std::make_unique<PageBackgroundChangeController>(this);

    this->layerController = new LayerController(this);
    this->layerController->registerListener(this);

    this->pluginController = new PluginController(this);
    this->pluginController->registerToolbar();

    this->updateCheckService = std::make_unique<UpdateCheckService>();

    this->extensionService = std::make_unique<srb::ext::SersifExtensionService>(this);
    this->marketplaceClient = std::make_unique<srb::ext::MarketplaceClient>(this->extensionService->getExtensionsRoot());
    this->extensionInstaller =
            std::make_unique<srb::ext::ExtensionInstaller>(*this->extensionService, *this->marketplaceClient);
    this->extensionInstaller->cleanupOrphanedState();
    this->extensionService->scanInstalledExtensions();
}

Control::Control(Control* primary, MainWindow* mainWin):
        gtkApp(primary->gtkApp),
        secondaryWorkspace(true),
        primaryControl(primary) {
    this->win = mainWin;
    this->isBlocking = false;
    this->gladeSearchPath = primary->gladeSearchPath;
    this->settings = primary->settings;
    this->toolHandler = primary->toolHandler;
    this->pageTypes = primary->pageTypes;
    this->metadata = primary->metadata;
    this->sharedActionDB = primary->getActionDatabase();

    this->undoRedo = new UndoRedoHandler(this);
    this->undoRedo->addUndoRedoListener(this);
    this->cursor = new SersifCursor(this);
    this->scheduler = new SersifScheduler();
    this->doc = new Document(this);
    this->zoom = new ZoomControl();
    this->scrollHandler = new ScrollHandler(this);
    this->pageBackgroundChangeController = std::make_unique<PageBackgroundChangeController>(this);
    this->layerController = new LayerController(this);
    this->layerController->registerListener(this);

    this->changeTimout = g_timeout_add_seconds(5, srb::util::wrap_v<checkChangedDocument>, this);
    primary->setSecondaryToolListener(this);
}

void Control::initSecondaryWindow(MainWindow* mainWin) {
    this->win = mainWin;
    if (this->scheduler) {
        this->scheduler->start();
    }
    if (this->clipboardHandler == nullptr) {
        if (GtkWidget* cbWidget = (this->win ? this->win->getWindow() : nullptr)) {
            this->clipboardHandler = new ClipboardHandler(this, cbWidget);
        }
    }
    if (auto* xv = getBoardView()) {
        xv->forceUpdatePagenumbers();
    }
    this->updatePageNumbers(0, npos);
}

bool Control::isActiveWorkspace() const {
    if (!this->win) {
        return true;
    }
    return this->win->getActiveControl() == this;
}

bool Control::isActivelyDrawing() const { return this->cursor && this->cursor->isMouseDown(); }

Control* Control::getActiveControl() {
    if (!this->win) {
        return this;
    }
    return this->win->getActiveControl();
}

BoardView* Control::getBoardView() const {
    if (!this->win) {
        return nullptr;
    }
    return this->win->getBoardFor(this);
}

void Control::syncActionDatabaseState() {
    auto* db = getActionDatabase();
    if (!db || !this->win) {
        return;
    }
    db->enableAction(Action::UNDO, this->undoRedo && this->undoRedo->canUndo());
    db->enableAction(Action::REDO, this->undoRedo && this->undoRedo->canRedo());
    if (this->undoRedo) {
        this->win->setUndoDescription(this->undoRedo->undoDescription());
        this->win->setRedoDescription(this->undoRedo->redoDescription());
    }
    if (this->zoom) {
        db->setActionState(Action::ZOOM, this->zoom->getZoomReal());
        db->setActionState(Action::ZOOM_FIT, this->zoom->isZoomFitMode());
    }
    if (auto* xv = getBoardView()) {
        bool hasSel = xv->getSelection() != nullptr;
        db->enableAction(Action::CUT, hasSel);
        db->enableAction(Action::COPY, hasSel);
    }
    if (!this->secondaryWorkspace) {
        db->setActionState(Action::SPOTLIGHT_MODE, this->spotlightMode);
    }
    updatePageActions();
    updateBackgroundSizeButton();
}

Control::~Control() {
    if (this->extensionService) {
        this->extensionService->shutdownAllHosts();
    }
    this->extensionInstaller.reset();
    this->marketplaceClient.reset();
    this->extensionService.reset();

    if (this->startupUpdateTimeoutId) {
        g_source_remove(this->startupUpdateTimeoutId);
        this->startupUpdateTimeoutId = 0;
    }
    if (this->updateCheckService) {
        this->updateCheckService->invalidate();
        this->updateCheckService.reset();
    }
    if (this->changeTimout) {
        g_source_remove(this->changeTimout);
        this->changeTimout = 0;
    }
    this->autosaveRequested = false;
    if (this->autosaveTimeout) {
        g_source_remove(this->autosaveTimeout);
        this->autosaveTimeout = 0;
    }
    if (this->autosaveDeferTimeout) {
        g_source_remove(this->autosaveDeferTimeout);
        this->autosaveDeferTimeout = 0;
    }
    if (this->secondaryWorkspace) {
        if (this->primaryControl) {
            this->primaryControl->setSecondaryToolListener(nullptr);
            this->primaryControl = nullptr;
        }
        if (this->scheduler) {
            this->scheduler->stop();
        }
        this->changedPages.clear();

        delete this->clipboardHandler;
        this->clipboardHandler = nullptr;
        delete this->undoRedo;
        this->undoRedo = nullptr;
        delete this->doc;
        this->doc = nullptr;
        delete this->scrollHandler;
        this->scrollHandler = nullptr;
        delete this->cursor;
        this->cursor = nullptr;
        delete this->zoom;
        this->zoom = nullptr;
        delete this->scheduler;
        this->scheduler = nullptr;
        delete this->layerController;
        this->layerController = nullptr;

        // Shared objects belong to primaryControl
        this->settings = nullptr;
        this->toolHandler = nullptr;
        this->pageTypes = nullptr;
        this->metadata = nullptr;
        this->sharedActionDB = nullptr;
        return;
    }

    deleteLastAutosaveFile();
    this->scheduler->stop();
    this->changedPages.clear();  // can be removed, will be done by implicit destructor

    delete this->pluginController;
    this->pluginController = nullptr;
    delete this->clipboardHandler;
    this->clipboardHandler = nullptr;
    delete this->undoRedo;
    this->undoRedo = nullptr;
    delete this->settings;
    this->settings = nullptr;
    delete this->toolHandler;
    this->toolHandler = nullptr;
    delete this->sidebar;
    this->sidebar = nullptr;

    setEmergencyDocument(nullptr);
    delete this->doc;
    this->doc = nullptr;
    delete this->searchBar;
    this->searchBar = nullptr;
    delete this->scrollHandler;
    this->scrollHandler = nullptr;
    delete this->pageTypes;
    this->pageTypes = nullptr;
    delete this->metadata;
    this->metadata = nullptr;
    delete this->cursor;
    this->cursor = nullptr;
    delete this->zoom;
    this->zoom = nullptr;
    delete this->scheduler;
    this->scheduler = nullptr;
    delete this->dragDropHandler;
    this->dragDropHandler = nullptr;
    delete this->layerController;
    this->layerController = nullptr;
}

struct Control::MissingPdfData {
    bool wasPdfAttached;
    fs::path missingFileName;
};

void Control::setLastAutosaveFile(fs::path newAutosaveFile) {
    try {
        if (!this->lastAutosaveFilename.empty() && !fs::equivalent(newAutosaveFile, this->lastAutosaveFilename) &&
            fs::exists(newAutosaveFile)) {
            deleteLastAutosaveFile();
        }
    } catch (const fs::filesystem_error& e) {
        auto fmtstr = FS(_F("Filesystem error: {1}") % e.what());
        Util::execInUiThread([fmtstr, win = getGtkWindow()]() { SrbMsgBox::showErrorToUser(win, fmtstr); });
    }
    this->lastAutosaveFilename = std::move(newAutosaveFile);
}

void Control::deleteLastAutosaveFile() {
    if (this->lastAutosaveFilename.empty()) {
        return;
    }
    try {
        if (fs::exists(this->lastAutosaveFilename)) {
            fs::remove(this->lastAutosaveFilename);
        }
    } catch (const fs::filesystem_error& e) {
        auto fmtstr = FS(_F("Could not remove old autosave file \"{1}\": {2}") % this->lastAutosaveFilename.u8string() %
                         e.what());
        Util::execInUiThread([fmtstr, win = getGtkWindow()]() { SrbMsgBox::showErrorToUser(win, fmtstr); });
    }
    this->lastAutosaveFilename.clear();
}

auto Control::checkChangedDocument(Control* control) -> bool {
    if (control->isActivelyDrawing()) {
        return true;
    }
    if (!control->doc->try_lock_shared()) {
        // call again later
        return true;
    }
    for (auto const& page: control->changedPages) {
        auto p = control->doc->indexOf(page);
        if (p != npos) {
            for (DocumentListener* dl: control->changedDocumentListeners) {
                dl->pageChanged(p);
            }
        }
    }
    control->changedPages.clear();
    control->doc->unlock_shared();

    // Call again
    return true;
}

void Control::saveSettings() {
    if (this->secondaryWorkspace) {
        return;
    }
    this->toolHandler->saveState();

    gint width = 0;
    gint height = 0;
    gtk_window_get_size(getGtkWindow(), &width, &height);

    if (!this->win->isMaximized()) {
        this->settings->setMainWndSize(width, height);
    }
    this->settings->setMainWndMaximized(this->win->isMaximized());

    this->sidebar->saveSize();
}

void Control::initWindow(MainWindow* win, bool disableAudio) {
    this->win = win;

#ifdef ENABLE_AUDIO
    if (!(disableAudio || this->settings->isAudioDisabled())) {
        try {
            this->audioController = std::make_unique<AudioController>(*this->settings, *this);
        } catch (const std::exception& e) {
            SrbMsgBox::showErrorToUser(
                    GTK_WINDOW(win->getWindow()),
                    FC(_F("Initialization of audio devices failed. You can disable audio support in Settings->Audio") %
                       e.what()));
        }
    }
#endif

    this->actionDB = std::make_unique<ActionDatabase>(this);
    this->navHistory = std::make_unique<NavigationHistory>(this);

    selectTool(toolHandler->getToolType());
    this->sidebar = new Sidebar(win, this);

    SrbMsgBox::setDefaultWindow(getGtkWindow());

    updatePageNumbers(0, npos);

    // toolHandler->eraserTypeChanged();

    this->searchBar = new SearchBar(this);

    if (settings->isPresentationMode()) {
        setViewPresentationMode(true);
    } else if (settings->isViewFixedRows()) {
        setViewRows(settings->getViewRows());
    } else {
        setViewColumns(settings->getViewColumns());
    }

    setViewLayoutVert(settings->getViewLayoutVert());
    setViewLayoutR2L(settings->getViewLayoutR2L());
    setViewLayoutB2T(settings->getViewLayoutB2T());

    setViewPairedPages(settings->isShowPairedPages());

    toolLineStyleChanged();

    this->clipboardHandler = new ClipboardHandler(this, getBoardView()->getWidget());

    this->enableAutosave(settings->isAutosaveEnabled());
}

auto Control::autosaveCallback(Control* control) -> bool {
    if (!control->undoRedo || !control->undoRedo->isChangedAutosave()) {
        // do nothing, nothing changed
        return true;
    }

    if (control->isActivelyDrawing()) {
        control->scheduleDeferredAutosave();
        control->autosaveTimeout = 0;
        return false;
    }

    auto* job = new AutosaveJob(control);
    control->scheduler->addJob(job, JOB_PRIORITY_NONE);
    job->unref();

    return true;
}

void Control::scheduleDeferredAutosave() {
    if (this->autosaveDeferTimeout != 0) {
        return;
    }
    this->autosaveDeferTimeout = g_timeout_add_seconds(
            2,
            +[](gpointer data) -> gboolean {
                auto* ctrl = static_cast<Control*>(data);
                if (!ctrl->undoRedo || !ctrl->undoRedo->isChangedAutosave()) {
                    ctrl->autosaveDeferTimeout = 0;
                    if (ctrl->autosaveRequested || (ctrl->settings && ctrl->settings->isSersifVscodeAutoSave())) {
                        ctrl->enableAutosave(ctrl->autosaveRequested);
                    }
                    return G_SOURCE_REMOVE;
                }
                if (ctrl->isActivelyDrawing()) {
                    return G_SOURCE_CONTINUE;
                }
                ctrl->autosaveDeferTimeout = 0;
                auto* job = new AutosaveJob(ctrl);
                ctrl->scheduler->addJob(job, JOB_PRIORITY_NONE);
                job->unref();
                if (ctrl->autosaveRequested || (ctrl->settings && ctrl->settings->isSersifVscodeAutoSave())) {
                    ctrl->enableAutosave(ctrl->autosaveRequested);
                }
                return G_SOURCE_REMOVE;
            },
            this);
}

void Control::enableAutosave(bool enable) {
    if (this->secondaryWorkspace) {
        return;
    }
    this->autosaveRequested = enable;
    if (this->autosaveTimeout) {
        g_source_remove(this->autosaveTimeout);
        this->autosaveTimeout = 0;
    }
    if (this->autosaveDeferTimeout) {
        g_source_remove(this->autosaveDeferTimeout);
        this->autosaveDeferTimeout = 0;
    }

    const bool vscodeMode = settings && settings->isSersifVscodeAutoSave();
    if (enable || vscodeMode) {
        const guint timeout = vscodeMode ? 12U : guint(settings->getAutosaveTimeout()) * 60U;
        this->autosaveTimeout = g_timeout_add_seconds(timeout, srb::util::wrap_v<autosaveCallback>, this);
    }
}

void Control::updatePageNumbers(size_t page, size_t pdfPage) {
    if (this->win == nullptr) {
        return;
    }

    if (this->secondaryWorkspace) {
        this->win->notifySecondaryPageChanged(page, this->doc->getPageCount());
        return;
    }

    this->win->updatePageNumbers(page, this->doc->getPageCount(), pdfPage);
    if (this->sidebar) {
        this->sidebar->selectPageNr(page, pdfPage);
    }

    this->metadata->storeMetadata(this->doc->getEvMetadataFilename(), static_cast<int>(page),
                                  getZoomControl()->getZoomReal());
    if (settings->isPageNumberInTitlebarShown()) {
        this->updateWindowTitle();
    }

    updatePageActions();

    if (navHistory) {
        navHistory->prune();
        navHistory->updateActions();
    }
}

NavigationHistory* Control::getNavigationHistory() const { return navHistory.get(); }

bool Control::toggleCompass() {
    return toggleGeometryTool<Compass, srb::view::CompassView, CompassController, CompassInputHandler,
                              GeometryToolType::COMPASS>();
}
bool Control::toggleSetsquare() {
    return toggleGeometryTool<Setsquare, srb::view::SetsquareView, SetsquareController, SetsquareInputHandler,
                              GeometryToolType::SETSQUARE>();
}

template <class ToolClass, class ViewClass, class ControllerClass, class InputHandlerClass, GeometryToolType toolType>
bool Control::toggleGeometryTool() {
    bool needsNewGeometryTool = !this->geometryToolController || this->geometryToolController->getType() != toolType;
    this->resetGeometryTool();
    if (!needsNewGeometryTool) {
        return false;
    }
    const auto view = getBoardView()->getViewFor(getCurrentPageNo());
    const auto* board = GTK_SERSIF_BOARD(getBoardView()->getWidget());
    auto tool = new ToolClass();
    view->addOverlayView(std::make_unique<ViewClass>(tool, view, zoom));
    this->geometryTool = std::unique_ptr<GeometryTool>(tool);
    this->geometryToolController = std::make_unique<ControllerClass>(view, tool);
    auto geometryToolInputHandler =
            std::make_unique<InputHandlerClass>(getBoardView(), geometryToolController.get());
    Range range = view->getVisiblePart();
    if (range.isValid()) {
        double originX = (range.minX + range.maxX) * .5;
        double originY = (range.minY + range.maxY) * .5;
        geometryToolController->translate({originX, originY});
    } else {
        geometryToolController->translate({view->getWidth() * .5, view->getHeight() * .5});
    }
    board->input->setGeometryToolInputHandler(std::move(geometryToolInputHandler));
    geometryTool->notify();
    return true;
}

void Control::resetGeometryTool() {
    this->geometryToolController.reset();
    this->geometryTool.reset();
    auto* xv = getBoardView();
    if (!xv) {
        return;
    }
    auto* board = GTK_SERSIF_BOARD(xv->getWidget());
    board->input->resetGeometryToolInputHandler();
}

void Control::showFloatingToolbox(int x, int y) {
    GtkWidget* mainWindow = GTK_WIDGET(this->getGtkWindow());
    GtkWidget* mainBox = this->getWindow()->get("mainBox");

    gint mainBoxX, mainBoxY;
    gtk_widget_translate_coordinates(mainWindow, mainBox, x, y, &mainBoxX, &mainBoxY);

    this->getWindow()->getFloatingToolbox()->show(mainBoxX, mainBoxY);
}

auto Control::copy() -> bool {
    if (auto* xv = getBoardView(); xv && xv->copy()) {
        return true;
    }
    return this->clipboardHandler && this->clipboardHandler->copy();
}

auto Control::cut() -> bool {
    if (auto* xv = getBoardView(); xv && xv->cut()) {
        return true;
    }
    return this->clipboardHandler && this->clipboardHandler->cut();
}

auto Control::paste() -> bool {
    if (auto* xv = getBoardView(); xv && xv->paste()) {
        return true;
    }
    return this->clipboardHandler && this->clipboardHandler->paste();
}

void Control::selectAlpha(OpacityFeature feature) {
    int alpha = 0;

    switch (feature) {
        case OPACITY_FILL_PEN:
            alpha = this->toolHandler->getPenFill();
            break;
        case OPACITY_FILL_HIGHLIGHTER:
            alpha = this->toolHandler->getHighlighterFill();
            break;
        case OPACITY_SELECT_PDF_TEXT_MARKER:
            alpha = this->toolHandler->getSelectPDFTextMarkerOpacity();
            break;
        default:
            g_warning("Unhandled OpacityFeature for selectAlpha event: %s", opacityFeatureToString(feature).data());
            Stacktrace::printStacktrace();
            break;
    }
    auto dlg = srb::popup::PopupWindowWrapper<srb::popup::SelectOpacityDialog>(
            gladeSearchPath, alpha, feature, [&th = *toolHandler](int alpha, OpacityFeature feature) {
                switch (feature) {
                    case OPACITY_FILL_PEN:
                        th.setPenFill(alpha);
                        break;
                    case OPACITY_FILL_HIGHLIGHTER:
                        th.setHighlighterFill(alpha);
                        break;
                    case OPACITY_SELECT_PDF_TEXT_MARKER:
                        th.setSelectPDFTextMarkerOpacity(alpha);
                        break;
                    default:
                        g_warning("Unhandled OpacityFeature for callback of SelectOpacityDialog: %s",
                                  opacityFeatureToString(feature).data());
                        Stacktrace::printStacktrace();
                        break;
                }
            });
    dlg.show(getGtkWindow());
}

void Control::clearSelectionEndText() {
    clearSelection();
    if (auto* xv = getBoardView()) {
        xv->endTextAllPages();
    }
}

void Control::selectAllOnPage() {
    auto pageNr = getCurrentPageNo();
    auto* xv = getBoardView();
    if (pageNr == npos || !xv) {
        return;
    }

    xv->clearSelection();

    this->doc->lock();
    SrbPageView* view = xv->getViewFor(pageNr);
    if (view == nullptr) {
        this->doc->unlock();
        return;
    }

    PageRef page = this->doc->getPage(pageNr);
    Layer* layer = page->getSelectedLayer();

    auto elements = layer->clearNoFree();
    this->doc->unlock();

    if (!elements.empty()) {
        InsertionOrder insertionOrder;
        insertionOrder.reserve(elements.size());
        Element::Index n = 0;
        for (auto&& e: elements) {
            insertionOrder.emplace_back(std::move(e), n++);
        }
        auto [sel, rg] =
                SelectionFactory::createFromFloatingElements(this, page, layer, view, std::move(insertionOrder));

        page->fireRangeChanged(rg);

        xv->setSelection(sel.release());
    }
}

void Control::reorderSelection(EditSelection::OrderChange change) {
    auto* xv = getBoardView();
    EditSelection* sel = xv ? xv->getSelection() : nullptr;
    if (!sel) {
        return;
    }

    auto undoAction = sel->rearrangeInsertionOrder(change);
    this->undoRedo->addUndoAction(std::move(undoAction));
}

/**
 * Fire page selected, but first check if the page Number is valid
 *
 * @return the page ID or size_t_npos if the page is not found
 */
auto Control::firePageSelected(const PageRef& page) -> size_t {
    this->doc->lock_shared();
    size_t pageId = this->doc->indexOf(page);
    this->doc->unlock_shared();
    if (pageId == npos) {
        return npos;
    }

    firePageSelected(pageId);
    return pageId;
}

void Control::firePageSelected(size_t page) {
    if (page != this->getCurrentPageNo()) {
        DocumentHandler::firePageSelected(page);
    }
}

void Control::manageToolbars() {
    srb::popup::PopupWindowWrapper<ToolbarManageDialog> dlg(
            this->gladeSearchPath, this->win->getToolbarModel(), [win = this->win]() {
                if (const auto& tbs = win->getToolbarModel()->getToolbars();
                    std::none_of(tbs.begin(), tbs.end(),
                                 [tb = win->getSelectedToolbar()](const auto& t) { return t.get() == tb; })) {
                    // The active toolbar has been deleted!
                    srb_assert(!tbs.empty());
                    win->toolbarSelected(tbs.front().get());
                    SrbMsgBox::showErrorToUser(
                            GTK_WINDOW(win->getWindow()),
                            _("You deleted the active toolbar. Falling back to the default toolbar."));
                }

                win->updateToolbarMenu();
                auto filepath = Util::getConfigFile(TOOLBAR_CONFIG);
                win->getToolbarModel()->save(filepath);
            });
    dlg.show(GTK_WINDOW(this->win->getWindow()));

    this->win->updateToolbarMenu();
    auto filepath = Util::getConfigFile(TOOLBAR_CONFIG);
    this->win->getToolbarModel()->save(filepath);
}

void Control::customizeToolbars() {
    srb_assert(this->win != nullptr);

    if (this->win->getSelectedToolbar()->isPredefined()) {
        enum { YES = 1, NO };
        SrbMsgBox::askQuestion(getGtkWindow(),
                               FC(_F("The Toolbarconfiguration \"{1}\" is predefined, "
                                     "would you create a copy to edit?") %
                                  this->win->getSelectedToolbar()->getName()),
                               std::string(), {{_("Yes"), YES}, {_("No"), NO}}, [ctrl = this](int response) {
                                   if (response == YES) {
                                       auto data = std::make_unique<ToolbarData>(*ctrl->win->getSelectedToolbar());
                                       ToolbarModel* model = ctrl->win->getToolbarModel();
                                       model->initCopyNameId(data.get());
                                       ctrl->win->toolbarSelected(model->add(std::move(data)));
                                       ctrl->win->updateToolbarMenu();

                                       srb_assert(!ctrl->win->getSelectedToolbar()->isPredefined());
                                       ctrl->customizeToolbars();
                                   }
                               });
    } else {
        if (!this->dragDropHandler) {
            this->dragDropHandler = new ToolbarDragDropHandler(this);
        }
        this->dragDropHandler->configure();
    }
}

void Control::setToolDrawingType(DrawingType type) {
    if (this->toolHandler->getDrawingType() != type) {

        if (this->toolHandler->getDrawingType() == DRAWING_TYPE_SPLINE) {
            // Shape changed from spline to something else: finish ongoing splines
            if (win) {
                if (auto* xv = this->getBoardView()) {
            xv->endSplineAllPages();
        }
            }
        }
        this->toolHandler->setDrawingType(type);
    }
}

void Control::setFullscreen(bool enabled) {
    win->setFullscreen(enabled);
    actionDB->setActionState(Action::FULLSCREEN, enabled);
}

void Control::setShowSidebar(bool enabled) {
    win->setSidebarVisible(enabled);
    actionDB->setActionState(Action::SHOW_SIDEBAR, enabled);

    if (settings->isSidebarVisible() != enabled &&
        settings->getActiveViewMode() == PresetViewModeIds::VIEW_MODE_DEFAULT) {
        settings->setSidebarVisible(enabled);
        ViewMode viewMode = settings->getViewModes()[PresetViewModeIds::VIEW_MODE_DEFAULT];
        viewMode.showSidebar = enabled;
        settings->setViewMode(PresetViewModeIds::VIEW_MODE_DEFAULT, viewMode);
    }
}

void Control::setShowToolbar(bool enabled) {
    win->setToolbarVisible(enabled);
    actionDB->setActionState(Action::SHOW_TOOLBAR, enabled);

    if (settings->isToolbarVisible() != enabled &&
        settings->getActiveViewMode() == PresetViewModeIds::VIEW_MODE_DEFAULT) {
        settings->setToolbarVisible(enabled);
        ViewMode viewMode = settings->getViewModes()[PresetViewModeIds::VIEW_MODE_DEFAULT];
        viewMode.showToolbar = enabled;
        settings->setViewMode(PresetViewModeIds::VIEW_MODE_DEFAULT, viewMode);
    }
}

void Control::setShowMenubar(bool enabled) {
    win->setMenubarVisible(enabled);
    actionDB->setActionState(Action::SHOW_MENUBAR, enabled);
}

void Control::setSpotlightMode(bool enabled) {
    if (this->spotlightMode == enabled) {
        return;
    }
    this->spotlightMode = enabled;
    if (auto* db = getActionDatabase()) {
        db->setActionState(Action::SPOTLIGHT_MODE, enabled);
    }
    if (this->spotlightModeListener) {
        this->spotlightModeListener(enabled);
    }
}

void Control::setSpotlightModeListener(std::function<void(bool)> listener) {
    this->spotlightModeListener = std::move(listener);
}

void Control::disableSidebarTmp(bool disabled) {
    if (this->sidebar) {
        this->sidebar->setTmpDisabled(disabled);
    }
}

void Control::addDefaultPage(const std::optional<PageTemplateSettings>& pageTemplate, Document* doc) {
    const auto& model = pageTemplate.value_or(this->settings->getPageTemplateSettings());

    auto page = std::make_shared<SrbPage>(model.getPageWidth(), model.getPageHeight());
    page->setBackgroundColor(model.getBackgroundColor());
    page->setBackgroundType(model.getBackgroundType());

    if (doc == nullptr || doc == this->doc) {
        // Apply to the curent document
        this->doc->lock();
        this->doc->addPage(std::move(page));
        this->doc->unlock();
    } else {
        doc->addPage(std::move(page));
    }
}

void Control::updatePageActions() {
    auto* db = getActionDatabase();
    if (!db || !isActiveWorkspace()) {
        return;
    }
    auto currentPage = getCurrentPageNo();
    auto pageCount = this->doc->getPageCount();
    db->enableAction(Action::DELETE_PAGE, pageCount > 1);
    db->enableAction(Action::MOVE_PAGE_TOWARDS_BEGINNING, currentPage != 0);
    db->enableAction(Action::MOVE_PAGE_TOWARDS_END, currentPage < pageCount - 1);

    db->enableAction(Action::GOTO_FIRST, currentPage != 0);
    db->enableAction(Action::GOTO_PREVIOUS, currentPage != 0);
    db->enableAction(Action::GOTO_PREVIOUS_ANNOTATED_PAGE, currentPage != 0);
    db->enableAction(Action::GOTO_PAGE, pageCount > 1);
    db->enableAction(Action::GOTO_NEXT, currentPage < pageCount - 1);
    db->enableAction(Action::GOTO_LAST, currentPage < pageCount - 1);
    db->enableAction(Action::GOTO_NEXT_ANNOTATED_PAGE, currentPage < pageCount - 1);
}

void Control::deletePage() {
    clearSelectionEndText();

    // if the current page contains the geometry tool, reset it
    size_t pNr = getCurrentPageNo();
    if (geometryToolController) {
        doc->lock_shared();
        auto page = doc->indexOf(geometryToolController->getPage());
        doc->unlock_shared();
        if (page == pNr) {
            resetGeometryTool();
        }
    }
    // don't allow delete pages if we have less than 2 pages,
    // so we can be (more or less) sure there is at least one page.
    if (this->doc->getPageCount() < 2) {
        return;
    }

    if (pNr == npos || pNr > this->doc->getPageCount()) {
        // something went wrong...
        return;
    }

    this->doc->lock_shared();
    PageRef page = doc->getPage(pNr);
    this->doc->unlock_shared();

    // first send event, then delete page...
    firePageDeleted(pNr);

    this->doc->lock();
    doc->deletePage(pNr);
    this->doc->unlock();

    this->undoRedo->addUndoAction(std::make_unique<InsertDeletePageUndoAction>(page, pNr, false));

    if (pNr >= this->doc->getPageCount()) {
        pNr = this->doc->getPageCount() - 1;
    }

    scrollHandler->scrollToPage(pNr);
    if (auto* xv = getBoardView()) {
        xv->forceUpdatePagenumbers();
    }
}

void Control::duplicatePage() {
    auto page = getCurrentPage();
    if (!page) {
        return;
    }
    auto pageCopy = std::make_shared<SrbPage>(*page);

    insertPage(pageCopy, getCurrentPageNo() + 1);
}

void Control::movePageTowardsBeginning() {
    auto currentPageNo = this->getCurrentPageNo();
    if (currentPageNo < 1) {
        g_warning("Control::movePageTowardsBeginning() called on the first page");
        return;
    }
    if (currentPageNo == npos) {
        g_warning("Control::movePageTowardsBeginning() called with current page selected");
        return;
    }

    auto lock = std::unique_lock(*this->doc);
    PageRef page = this->doc->getPage(currentPageNo);
    PageRef otherPage = doc->getPage(currentPageNo - 1);
    if (!page || !otherPage) {
        g_warning("Control::movePageTowardsBeginning() called but no page %zu or %zu", currentPageNo,
                  currentPageNo - 1);
        return;
    }

    doc->deletePage(currentPageNo);
    doc->insertPage(page, currentPageNo - 1);
    lock.unlock();

    UndoRedoHandler* undo = this->getUndoRedoHandler();
    undo->addUndoAction(std::make_unique<SwapUndoAction>(currentPageNo - 1, true, page, otherPage));

    this->firePageDeleted(currentPageNo);
    this->firePageInserted(currentPageNo - 1);
    this->firePageSelected(currentPageNo - 1);

    this->getScrollHandler()->scrollToPage(currentPageNo - 1);
}


void Control::movePageTowardsEnd() {
    auto currentPageNo = this->getCurrentPageNo();
    if (currentPageNo == npos) {
        g_warning("Control::movePageTowardsEnd() called with current page selected");
        return;
    }

    auto lock = std::unique_lock(*this->doc);
    auto nbPage = this->doc->getPageCount();
    if (currentPageNo >= nbPage - 1) {
        g_warning("Control::movePageTowardsEnd() called on last page");
        return;
    }

    PageRef page = this->doc->getPage(currentPageNo);
    PageRef otherPage = doc->getPage(currentPageNo + 1);
    if (!page || !otherPage) {
        g_warning("Control::movePageTowardsEnd() called but no page %zu or %zu", currentPageNo, currentPageNo + 1);
        return;
    }

    doc->deletePage(currentPageNo);
    doc->insertPage(page, currentPageNo + 1);
    lock.unlock();

    this->undoRedo->addUndoAction(std::make_unique<SwapUndoAction>(currentPageNo, false, page, otherPage));

    this->firePageDeleted(currentPageNo);
    this->firePageInserted(currentPageNo + 1);
    this->firePageSelected(currentPageNo + 1);

    this->getScrollHandler()->scrollToPage(currentPageNo + 1);
}

/// Remove mnemonic indicators in menu labels
static std::string removeMnemonics(std::string orig) {
    std::regex reg("_(.)");
    return std::regex_replace(orig, reg, "$1");
}

void Control::askInsertPdfPage(size_t pdfPage) {
    using Responses = enum { CANCEL = 1, AFTER = 2, END = 3 };
    std::vector<SrbMsgBox::Button> buttons = {{_("Cancel"), Responses::CANCEL},
                                              {_("Insert after current page"), Responses::AFTER},
                                              {_("Insert at end"), Responses::END}};

    // Must match the labels in mainmenubar.xml and PageTypeHandler.cpp
    std::string pathToMenuEntry = removeMnemonics(_("_Board") + std::string(" → ") + _("Paper B_ackground") +
                                                  std::string(" → ") + _("With PDF background"));

    SrbMsgBox::askQuestion(this->getGtkWindow(),
                           FC(_F("Your current document does not contain PDF Page no {1}\n"
                                 "Would you like to insert this page?\n\n"
                                 "Tip: You can select {2} to insert a PDF page.") %
                              static_cast<int64_t>(pdfPage + 1) % pathToMenuEntry),
                           "", buttons, [ctrl = this, pdfPage](int response) {
                               if (response == Responses::AFTER || response == Responses::END) {
                                   Document* doc = ctrl->getDocument();

                                   doc->lock_shared();
                                   size_t position = response == Responses::AFTER ? ctrl->getCurrentPageNo() + 1 :
                                                                                    doc->getPageCount();
                                   SrbPdfPageSPtr pdf = doc->getPdfPage(pdfPage);
                                   doc->unlock_shared();

                                   if (pdf) {
                                       auto page = std::make_shared<SrbPage>(pdf->getWidth(), pdf->getHeight());
                                       page->setBackgroundPdfPageNr(pdfPage);
                                       ctrl->insertPage(page, position);
                                   }
                               }
                           });
}

void Control::insertNewPage(size_t position, bool automatedInsertion) {
    pageBackgroundChangeController->insertNewPage(position, automatedInsertion);
}

void Control::appendNewPdfPages() {
    auto pageCount = this->doc->getPageCount();
    // find last page with pdf background and get its pdf page number
    auto currentPdfPageCount = [&]() {
        for (size_t i = pageCount; i != 0; --i) {
            if (auto page = doc->getPage(i - 1); page && page->getBackgroundType().isPdfPage()) {
                return page->getPdfPageNr() + 1;
            }
        }
        return size_t{0U};
    }();

    auto pdfPageCount = this->doc->getPdfPageCount();
    auto insertCount = pdfPageCount - currentPdfPageCount;

    if (insertCount == 0) {
        string msg = FS(_F("No pdf pages available to append. You may need to reopen the document first."));
        SrbMsgBox::showErrorToUser(getGtkWindow(), msg);
    }
    for (size_t i = 0; i != insertCount; ++i) {

        doc->lock_shared();
        SrbPdfPageSPtr pdf = doc->getPdfPage(currentPdfPageCount + i);
        doc->unlock_shared();

        if (pdf) {
            auto newPage = std::make_shared<SrbPage>(pdf->getWidth(), pdf->getHeight());
            newPage->setBackgroundPdfPageNr(currentPdfPageCount + i);
            insertPage(newPage, pageCount + i);
        } else {
            string msg = FS(_F("Unable to retrieve pdf page."));  // should not happen
            SrbMsgBox::showErrorToUser(getGtkWindow(), msg);
        }
    }
}

void Control::insertPage(const PageRef& page, size_t position, bool shouldScrollToPage) {
    this->doc->lock();
    this->doc->insertPage(page, position);  // insert the new page to the document and update page numbers
    this->doc->unlock();
    undoRedo->addUndoAction(std::make_unique<InsertDeletePageUndoAction>(page, position, true));

    // notify document listeners about the inserted page; this creates the new SrbPageView, recalculates the layout
    // and creates a preview page in the sidebar
    firePageInserted(position);

    getCursor()->updateCursor();

    // make the inserted page fully visible (or at least as much from the top which fits on the screen),
    // and make the page appear selected
    if (shouldScrollToPage) {
        scrollHandler->scrollToPage(position);
        firePageSelected(position);
    }

    updatePageActions();
    updateBackgroundSizeButton();
}

void Control::gotoPage() {
    auto popup = srb::popup::PopupWindowWrapper<srb::popup::GotoDialog>(
            this->gladeSearchPath, this->getCurrentPageNo(), this->doc->getPageCount(),
            [scroll = this->scrollHandler](size_t pageNumber) {
                srb_assert(pageNumber != 0);
                scroll->jumpToPage(pageNumber - 1);
            });
    popup.show(GTK_WINDOW(this->win->getWindow()));
}

void Control::updateBackgroundSizeButton() {
    auto* db = getActionDatabase();
    if (this->win == nullptr || !db || !isActiveWorkspace()) {
        return;
    }

    // Update paper color button
    auto const& p = getCurrentPage();
    if (!p) {
        return;
    }

    PageType bg = p->getBackgroundType();
    db->enableAction(Action::PAPER_BACKGROUND_COLOR, !bg.isSpecial());
    // PDF page size is defined, you cannot change it
    db->enableAction(Action::PAPER_FORMAT, !bg.isPdfPage());
}

void Control::paperTemplate() {
    auto popup = srb::popup::PopupWindowWrapper<srb::popup::PageTemplateDialog>(this->gladeSearchPath, settings,
                                                                                win->getToolMenuHandler(), pageTypes);
    popup.show(GTK_WINDOW(this->win->getWindow()));
}

namespace {
bool atomicWriteDocumentSync(Document* doc, const fs::path& targetPath);
}  // namespace

void Control::applyBoardTemplate(const BoardTemplateSpec& spec) {
    if (!this->doc) {
        return;
    }

    if (this->win) {
        clearSelectionEndText();
    }

    PageType pt(spec.format);
    pt.config = spec.config;

    this->doc->lock();
    if (this->doc->getPageCount() == 0) {
        this->doc->unlock();
        this->addDefaultPage(std::nullopt);
        this->doc->lock();
    }

    const size_t pageCount = this->doc->getPageCount();
    const size_t curPageNo = this->getCurrentPageNo();
    if (PageRef p0 = this->doc->getPage(0)) {
        p0->setBackgroundType(pt);
        p0->setBackgroundColor(spec.backgroundColor);
    }
    if (curPageNo != npos && curPageNo != 0 && curPageNo < pageCount) {
        if (PageRef curP = this->doc->getPage(curPageNo)) {
            curP->setBackgroundType(pt);
            curP->setBackgroundColor(spec.backgroundColor);
        }
    }
    this->doc->unlock();

    if (this->settings) {
        PageTemplateSettings tpl = this->settings->getPageTemplateSettings();
        tpl.setCopyLastPageSettings(false);
        tpl.setBackgroundType(pt);
        tpl.setBackgroundColor(spec.backgroundColor);
        this->settings->setPageTemplateSettings(tpl);
    }

    if (this->pageBackgroundChangeController) {
        this->pageBackgroundChangeController->setPageTypeForNewPages(std::nullopt);
        this->pageBackgroundChangeController->setPaperSizeForNewPages(std::nullopt);
        this->pageBackgroundChangeController->setBoardColorForNewPages(std::nullopt);
    }

    this->applyAdaptivePaletteForBoardColor(spec.backgroundColor, true);

    if (auto* th = this->getToolHandler()) {
        th->getTool(TOOL_PEN).setColor(spec.defaultPenColor);
        th->getTool(TOOL_TEXT).setColor(spec.defaultPenColor);
        if (th->getToolType() == TOOL_PEN || th->getToolType() == TOOL_TEXT) {
            th->setColor(spec.defaultPenColor, false);
        }
        this->toolColorChanged();
    }

    this->firePageChanged(0);
    if (curPageNo != npos && curPageNo != 0 && curPageNo < pageCount) {
        this->firePageChanged(curPageNo);
    }

    if (this->win && this->win->getMenubar()) {
        this->win->getMenubar()->getPageTypeSubmenu().setSelectedPT(pt);
    }
    this->updateBackgroundSizeButton();

    if (this->win && !this->secondaryWorkspace && this->settings && this->settings->isSersifVscodeAutoSave()) {
        const fs::path draftTarget = this->getEffectiveProjectPath();
        if (!draftTarget.empty()) {
            if (atomicWriteDocumentSync(this->doc, draftTarget)) {
                if (this->undoRedo) {
                    this->undoRedo->documentAutosaved();
                    this->undoRedo->documentSaved();
                }
                this->notifyProjectUiRefresh();
            }
        }
    }
}

void Control::paperFormat() {
    auto const& page = getCurrentPage();
    if (!page || page->getBackgroundType().isPdfPage()) {
        return;
    }
    clearSelectionEndText();

    auto popup = srb::popup::PopupWindowWrapper<srb::popup::FormatDialog>(
            this->gladeSearchPath, settings, page->getWidth(), page->getHeight(),
            [ctrl = this, page](double width, double height) {
                ctrl->doc->lock();
                double oldW = page->getWidth();
                double oldH = page->getHeight();
                Document::setPageSize(page, width, height);
                size_t pageNo = ctrl->doc->indexOf(page);
                size_t pageCount = ctrl->doc->getPageCount();
                ctrl->doc->unlock();
                ctrl->undoRedo->addUndoAction(std::make_unique<PageSizeChangeUndoAction>(page, oldW, oldH));
                if (pageNo != npos && pageNo < pageCount) {
                    ctrl->firePageSizeChanged(pageNo);
                }
            });
    popup.show(GTK_WINDOW(this->win->getWindow()));
}

void Control::changePageBackgroundColor() {
    auto pNr = getCurrentPageNo();
    this->doc->lock_shared();
    auto const& p = this->doc->getPage(pNr);
    this->doc->unlock_shared();

    if (!p) {
        return;
    }

    clearSelectionEndText();

    PageType bg = p->getBackgroundType();
    if (bg.isSpecial()) {
        return;
    }

    srb::popup::PopupWindowWrapper<SelectBackgroundColorDialog> dlg(this, [p, pNr, ctrl = this](Color color) {
        p->setBackgroundColor(color);
        ctrl->firePageChanged(pNr);
    });
    dlg.show(GTK_WINDOW(this->win->getWindow()));
}

void Control::setViewPairedPages(bool enabled) {
    settings->setShowPairedPages(enabled);
    if (auto* xv = getBoardView()) {
        xv->layoutPages();
    }
    scrollHandler->scrollToPage(getCurrentPageNo());
}

void Control::setViewFullscreenMode(bool enabled) {
    if (enabled) {
        this->loadViewMode(VIEW_MODE_FULLSCREEN);
    } else {
        this->loadViewMode(VIEW_MODE_DEFAULT);
    }
}

void Control::setViewPresentationMode(bool enabled) {
    if (enabled) {
        this->loadViewMode(VIEW_MODE_PRESENTATION);

        bool success = zoom->updateZoomPresentationValue();
        if (!success) {
            g_warning("Error calculating zoom value");
            return;
        }
    } else {
        this->loadViewMode(VIEW_MODE_DEFAULT);

        if (settings->isViewFixedRows()) {
            setViewRows(settings->getViewRows());
        } else {
            setViewColumns(settings->getViewColumns());
        }

        setViewLayoutVert(settings->getViewLayoutVert());
        setViewLayoutR2L(settings->getViewLayoutR2L());
        setViewLayoutB2T(settings->getViewLayoutB2T());
    }
    zoom->setZoomPresentationMode(enabled);
    settings->setPresentationMode(enabled);

    // Disable Zoom
    if (auto* db = getActionDatabase()) {
        db->enableAction(Action::ZOOM_IN, !enabled);
        db->enableAction(Action::ZOOM_OUT, !enabled);
        db->enableAction(Action::ZOOM_FIT, !enabled);
        db->enableAction(Action::ZOOM_100, !enabled);
        db->enableAction(Action::ZOOM, !enabled);

        // TODO Figure out how to replace this
        // fireEnableAction(ACTION_FOOTER_ZOOM_SLIDER, !enabled);

        db->enableAction(Action::SET_LAYOUT_BOTTOM_TO_TOP, !enabled);
        db->enableAction(Action::SET_LAYOUT_RIGHT_TO_LEFT, !enabled);
        db->enableAction(Action::SET_LAYOUT_VERTICAL, !enabled);
        db->enableAction(Action::SET_COLUMNS_OR_ROWS, !enabled);
    }

    // disable selection of scroll hand tool
    // TODO Figure out how to replace this
    // fireEnableAction(ACTION_TOOL_HAND, !enabled);

    if (auto* xv = getBoardView()) {
        xv->layoutPages();
    }
    scrollHandler->scrollToPage(getCurrentPageNo());
}

void Control::setPairsOffset(int numOffset) {
    settings->setPairsOffset(numOffset);
    if (auto* xv = getBoardView()) {
        xv->layoutPages();
    }
    scrollHandler->scrollToPage(getCurrentPageNo());
}

void Control::setViewColumns(int numColumns) {
    settings->setViewColumns(numColumns);
    settings->setViewFixedRows(false);
    if (auto* xv = getBoardView()) {
        xv->layoutPages();
    }
    scrollHandler->scrollToPage(getCurrentPageNo());
}

void Control::setViewRows(int numRows) {
    settings->setViewRows(numRows);
    settings->setViewFixedRows(true);
    if (auto* xv = getBoardView()) {
        xv->layoutPages();
    }
    scrollHandler->scrollToPage(getCurrentPageNo());
}

void Control::setViewLayoutVert(bool vert) {
    settings->setViewLayoutVert(vert);
    if (auto* xv = getBoardView()) {
        xv->layoutPages();
    }
    scrollHandler->scrollToPage(getCurrentPageNo());
}

void Control::setViewLayoutR2L(bool r2l) {
    settings->setViewLayoutR2L(r2l);
    if (auto* xv = getBoardView()) {
        xv->layoutPages();
    }
    scrollHandler->scrollToPage(getCurrentPageNo());
}

void Control::setViewLayoutB2T(bool b2t) {
    settings->setViewLayoutB2T(b2t);
    if (auto* xv = getBoardView()) {
        xv->layoutPages();
    }
    scrollHandler->scrollToPage(getCurrentPageNo());
}

auto Control::getCurrentPageNo() const -> size_t {
    if (auto* xv = getBoardView()) {
        return xv->getCurrentPage();
    }
    return 0;
}

auto Control::searchTextOnPage(const std::string& text, size_t pageNumber, size_t index, size_t* occurrences,
                               SrbPdfRectangle* matchRect) -> bool {
    auto* xv = getBoardView();
    return xv ? xv->searchTextOnPage(text, pageNumber, index, occurrences, matchRect) : false;
}

auto Control::getCurrentPage() -> PageRef {
    this->doc->lock_shared();
    PageRef p = this->doc->getPage(getCurrentPageNo());
    this->doc->unlock_shared();

    return p;
}

void Control::undoRedoChanged() {
    auto* db = getActionDatabase();
    if (db && isActiveWorkspace()) {
        db->enableAction(Action::UNDO, undoRedo->canUndo());
        db->enableAction(Action::REDO, undoRedo->canRedo());

        if (win) {
            win->setUndoDescription(undoRedo->undoDescription());
            win->setRedoDescription(undoRedo->redoDescription());
        }
    }

    if (!this->secondaryWorkspace && this->win) {
        const bool isDirty = this->undoRedo && this->undoRedo->isChanged();
        fs::path curRefPath;
        if (this->doc) {
            this->doc->lock_shared();
            curRefPath = !doc->getFilepath().empty()     ? doc->getFilepath() :
                         !doc->getPdfFilepath().empty()  ? doc->getPdfFilepath() :
                                                           this->activeDraftSessionPath;
            this->doc->unlock_shared();
        }
        if (!this->hasLastTitleState || isDirty != this->lastTitleDirty || curRefPath != this->lastTitleRefPath) {
            updateWindowTitle();
        }
    }
}

void Control::undoRedoPageChanged(PageRef page) {
    if (std::find(begin(this->changedPages), end(this->changedPages), page) == end(this->changedPages)) {
        this->changedPages.emplace_back(std::move(page));
    }
}

void Control::selectTool(ToolType type) {
    // keep text-selection when switching from text to seletion tool
    auto oldTool = getToolHandler()->getActiveTool();
    auto* boardView = this->getBoardView();
    if (oldTool && boardView && isSelectToolType(type) && oldTool->getToolType() == ToolType::TOOL_TEXT &&
        boardView->getTextEditor() && !(boardView->getTextEditor()->bufferEmpty())) {
        Text* textobj = boardView->getTextEditor()->getTextElement();
        clearSelectionEndText();

        auto pageNr = getCurrentPageNo();
        SrbPageView* view = boardView->getViewFor(pageNr);
        srb_assert(view != nullptr);
        PageRef page = view->getPage();
        auto sel = SelectionFactory::createFromElementOnActiveLayer(this, page, view, textobj);

        boardView->setSelection(sel.release());
    }

    toolHandler->selectTool(type);
    toolHandler->fireToolChanged();
}

void Control::selectDefaultTool() {
    ButtonConfig* cfg = settings->getButtonConfig(Button::BUTTON_DEFAULT);
    cfg->applyConfigToToolbarTool(toolHandler);

    if (toolHandler->getToolType() != TOOL_NONE) {
        selectTool(toolHandler->getToolType());
    }
}

void Control::toolChanged() {
    ToolType type = toolHandler->getToolType();

    if (!this->secondaryWorkspace && this->actionDB) {
        this->actionDB->setActionState(Action::SELECT_TOOL, type);

        this->actionDB->enableAction(Action::TOOL_DRAW_LINE, toolHandler->hasCapability(TOOL_CAP_RULER));
        this->actionDB->enableAction(Action::TOOL_DRAW_RECTANGLE, toolHandler->hasCapability(TOOL_CAP_RECTANGLE));
        this->actionDB->enableAction(Action::TOOL_DRAW_ELLIPSE, toolHandler->hasCapability(TOOL_CAP_ELLIPSE));
        this->actionDB->enableAction(Action::TOOL_DRAW_ARROW, toolHandler->hasCapability(TOOL_CAP_ARROW));
        this->actionDB->enableAction(Action::TOOL_DRAW_DOUBLE_ARROW, toolHandler->hasCapability(TOOL_CAP_DOUBLE_ARROW));
        this->actionDB->enableAction(Action::TOOL_DRAW_COORDINATE_SYSTEM, toolHandler->hasCapability(TOOL_CAP_ARROW));
        this->actionDB->enableAction(Action::TOOL_DRAW_SPLINE, toolHandler->hasCapability(TOOL_CAP_SPLINE));
        this->actionDB->enableAction(Action::TOOL_DRAW_SHAPE_RECOGNIZER, toolHandler->hasCapability(TOOL_CAP_RECOGNIZER));

        DrawingType dt = toolHandler->getDrawingType();
        this->actionDB->setActionState(Action::TOOL_DRAW_LINE, dt == DRAWING_TYPE_LINE);
        this->actionDB->setActionState(Action::TOOL_DRAW_RECTANGLE, dt == DRAWING_TYPE_RECTANGLE);
        this->actionDB->setActionState(Action::TOOL_DRAW_ELLIPSE, dt == DRAWING_TYPE_ELLIPSE);
        this->actionDB->setActionState(Action::TOOL_DRAW_ARROW, dt == DRAWING_TYPE_ARROW);
        this->actionDB->setActionState(Action::TOOL_DRAW_DOUBLE_ARROW, dt == DRAWING_TYPE_DOUBLE_ARROW);
        this->actionDB->setActionState(Action::TOOL_DRAW_COORDINATE_SYSTEM, dt == DRAWING_TYPE_COORDINATE_SYSTEM);
        this->actionDB->setActionState(Action::TOOL_DRAW_SPLINE, dt == DRAWING_TYPE_SPLINE);
        this->actionDB->setActionState(Action::TOOL_DRAW_SHAPE_RECOGNIZER, dt == DRAWING_TYPE_SHAPE_RECOGNIZER);

        bool enableSize = toolHandler->hasCapability(TOOL_CAP_SIZE);
        this->actionDB->enableAction(Action::TOOL_SIZE, enableSize);
        if (enableSize) {
            toolSizeChanged();
        }

        // Set or reset the lineStyle
        toolLineStyleChanged();

        bool enableFill = toolHandler->hasCapability(TOOL_CAP_FILL);
        this->actionDB->enableAction(Action::TOOL_FILL, enableFill);
        this->actionDB->enableAction(Action::TOOL_FILL_OPACITY, enableFill);
        if (enableFill) {
            toolFillChanged();
        }

        bool enableColor = toolHandler->hasCapability(TOOL_CAP_COLOR);
        this->actionDB->enableAction(Action::TOOL_COLOR, enableColor);
        this->actionDB->enableAction(Action::SELECT_COLOR, enableColor);
        if (enableColor) {
            toolColorChanged();
        }

        bool enableTextAlign = toolHandler->hasCapability(TOOL_CAP_ALIGN);
        this->actionDB->enableAction(Action::TEXT_ALIGNMENT, enableTextAlign);
        if (enableTextAlign) {
            this->actionDB->setActionState(Action::TEXT_ALIGNMENT, toolHandler->getActiveTool()->getTextAlignment());
        }
        bool enableTextJustify = toolHandler->hasCapability(TOOL_CAP_JUSTIFY);
        this->actionDB->enableAction(Action::TEXT_JUSTIFY, enableTextJustify);
        if (enableTextAlign) {
            this->actionDB->setActionState(Action::TEXT_JUSTIFY, toolHandler->getActiveTool()->getTextJustify());
        }
    }

    if (auto* c = getCursor()) {
        c->updateCursor();
    }

    if (auto* xv = getBoardView()) {
        if (type != TOOL_TEXT) {
            xv->endTextAllPages();
        }
        if (type != TOOL_LINK) {
            xv->endLinkAllPages();
        }
        if (toolHandler->getDrawingType() != DRAWING_TYPE_SPLINE) {
            xv->endSplineAllPages();
        }
    }

    if (!this->secondaryWorkspace && this->secondaryToolListener) {
        this->secondaryToolListener->toolChanged();
    }
}

void Control::eraserSizeChanged() {
    if (!this->secondaryWorkspace && this->actionDB) {
        this->actionDB->setActionState(Action::TOOL_ERASER_SIZE, toolHandler->getEraserSize());
    }
}

void Control::penSizeChanged() {
    if (!this->secondaryWorkspace && this->actionDB) {
        this->actionDB->setActionState(Action::TOOL_PEN_SIZE, toolHandler->getPenSize());
    }
}

void Control::highlighterSizeChanged() {
    if (!this->secondaryWorkspace && this->actionDB) {
        this->actionDB->setActionState(Action::TOOL_HIGHLIGHTER_SIZE, toolHandler->getHighlighterSize());
    }
}

void Control::toolSizeChanged() {
    if (!this->secondaryWorkspace && this->actionDB) {
        if (toolHandler->getToolType() == TOOL_PEN) {
            penSizeChanged();
        } else if (toolHandler->getToolType() == TOOL_ERASER) {
            eraserSizeChanged();
        } else if (toolHandler->getToolType() == TOOL_HIGHLIGHTER) {
            highlighterSizeChanged();
        }

        this->actionDB->setActionState(Action::TOOL_SIZE, toolHandler->getSize());
    }

    if (auto* c = getCursor()) {
        c->updateCursor();
    }
    if (!this->secondaryWorkspace && this->secondaryToolListener) {
        this->secondaryToolListener->toolSizeChanged();
    }
}

void Control::toolFillChanged() {
    if (!this->secondaryWorkspace && this->actionDB) {
        this->actionDB->setActionState(Action::TOOL_FILL, toolHandler->getFill() != -1);
        this->actionDB->setActionState(Action::TOOL_PEN_FILL, toolHandler->getPenFillEnabled());
        this->actionDB->setActionState(Action::TOOL_HIGHLIGHTER_FILL, toolHandler->getHighlighterFillEnabled());
    }
    if (!this->secondaryWorkspace && this->secondaryToolListener) {
        this->secondaryToolListener->toolFillChanged();
    }
}

void Control::toolLineStyleChanged() {
    if (!this->secondaryWorkspace && this->actionDB) {
        std::optional<string> style = getLineStyleToSelect();
        this->actionDB->setActionState(Action::TOOL_PEN_LINE_STYLE, style ? style->c_str() : "none");
    }
    if (!this->secondaryWorkspace && this->secondaryToolListener) {
        this->secondaryToolListener->toolLineStyleChanged();
    }
}

void Control::eraserTypeChanged() {
    if (!this->secondaryWorkspace && this->actionDB) {
        this->actionDB->setActionState(Action::TOOL_ERASER_TYPE, this->toolHandler->getEraserType());
    }
    if (!this->secondaryWorkspace && this->secondaryToolListener) {
        this->secondaryToolListener->eraserTypeChanged();
    }
}

auto Control::getLineStyleToSelect() -> std::optional<string> const {
    std::optional<std::string> style;
    if (auto* tool = toolHandler->getActiveTool(); tool->getToolType() == TOOL_PEN) {
        style = StrokeStyle::formatStyle(tool->getLineStyle());
    }

    auto* xv = getBoardView();
    if (!xv) {
        return style;
    }

    const EditSelection* sel = xv->getSelection();
    if (!sel) {
        return style;
    }

    bool isFirstPenStrokeElement = true;
    std::optional<std::string> previous_style;

    // Todo(cpp20) Replace with std::ranges::filter_view and for_first_then_for_each
    for (const Element* e: sel->getElementsView()) {
        if (e->getType() == ELEMENT_STROKE) {
            const auto* s = dynamic_cast<const Stroke*>(e);

            if (s->getToolType().hasLineStyle()) {
                style = StrokeStyle::formatStyle(s->getLineStyle());

                if (isFirstPenStrokeElement) {
                    previous_style = style;
                    isFirstPenStrokeElement = false;
                } else {
                    if (style != previous_style) {
                        return std::nullopt;
                    }
                }
            }
        }
    }

    return style;
}

void Control::toolColorChanged() {
    if (!this->secondaryWorkspace && this->actionDB) {
        this->actionDB->setActionState(Action::TOOL_COLOR, getToolHandler()->getColorMaskAlpha());
    }
    if (auto* c = getCursor()) {
        c->updateCursor();
    }
    if (!this->secondaryWorkspace && this->secondaryToolListener) {
        this->secondaryToolListener->toolColorChanged();
    }
}

void Control::changeColorOfSelection() {
    if (!isActiveWorkspace()) {
        if (!this->secondaryWorkspace && this->secondaryToolListener) {
            this->secondaryToolListener->changeColorOfSelection();
        }
        return;
    }
    if (auto* xv = getBoardView(); xv && toolHandler->hasCapability(TOOL_CAP_COLOR)) {
        EditSelection* sel = xv->getSelection();
        if (sel) {
            undoRedo->addUndoAction(sel->setColor(toolHandler->getColor()));
        }

        TextEditor* edit = getTextEditor();

        if (this->toolHandler->getToolType() == TOOL_TEXT && edit != nullptr) {
            // Todo move into selection
            edit->setColor(toolHandler->getColor());
        }
    }
}

void Control::showSettings() {
    if (this->win) {
        this->win->showSersifSettingsModal();
    }
}

static std::unique_ptr<Document> createNewDocument(Control* ctrl, fs::path filepath,
                                                   const std::optional<PageTemplateSettings>& pageTemplate) {
    auto newDoc = std::make_unique<Document>(ctrl);
    if (!filepath.empty()) {
        newDoc->setFilepath(std::move(filepath));
    }
    ctrl->addDefaultPage(pageTemplate, newDoc.get());
    return newDoc;
}

void Control::newFile(fs::path filepath) {
    if (this->win && !this->secondaryWorkspace) {
        this->win->hideWelcomeScreen();
    }
    const bool showHub = filepath.empty() && !this->secondaryWorkspace;
    if (showHub && this->settings && this->settings->isSersifVscodeAutoSave()) {
        this->createNewProjectTab();
        if (this->win) {
            this->win->showNewBoardHub();
        }
        return;
    }
    this->close(
            [ctrl = this, filepath = std::move(filepath), showHub](bool closed) {
                if (closed) {
                    ctrl->replaceDocument(createNewDocument(ctrl, std::move(filepath), std::nullopt), -1);
                    if (showHub && ctrl->win) {
                        ctrl->win->showNewBoardHub();
                    }
                }
            },
            true);
}

/**
 * Check if this is an autosave file, return false in this case and display a user instruction
 */
static auto shouldFileOpen(fs::path const& filepath, GtkWindow* win) -> bool {
    auto basePath = Util::getCacheSubfolder("");
    auto isChild = Util::isChildOrEquivalent(filepath, basePath);
    if (isChild) {
        string msg = FS(_F("Do not open Autosave files. They may will be overwritten!\n"
                           "Copy the files to another folder.\n"
                           "Files from Folder {1} cannot be opened.") %
                        basePath.u8string());
        SrbMsgBox::showErrorToUser(win, msg);
    }
    return !isChild;
}

void Control::askToOpenFile() {
    /**
     * Question: in case the current file has not been saved yet, do we want:
     *      1. First ask to save it, save it or discard it and then show the FileChooserDialog to open a new file
     *      2. First show the FileChooserDialog, and if a valid file has been selected and successfully opened, ask to
     *         save or discard the current file
     * For now, this implements option 1.
     */
    this->close([ctrl = this](bool closed) {
        if (closed) {
            srb::OpenDlg::showOpenFileDialog(ctrl->getGtkWindow(), ctrl->settings, [ctrl](fs::path path) {
                g_message("%s", (_F("file: {1}") % path.string()).c_str());
                if (ctrl->win && !ctrl->secondaryWorkspace) {
                    ctrl->win->hideWelcomeScreen();
                }
                ctrl->openFileWithoutSavingTheCurrentDocument(std::move(path), false, -1, [](bool) {});
            });
        }
    });
}

void Control::replaceDocument(std::unique_ptr<Document> doc, int scrollToPage) {
    this->closeDocument();

    fs::path filepath = doc->getFilepath();

    this->doc->lock();
    *this->doc = *doc;  // This calls fireDocumentChanged(DOCUMENT_CHANGE_COMPLETE). No need to fire it again
    this->doc->unlock();

    setEmergencyDocument(this->doc);

    // Set folder as last save path, so the next save will be at the current document location
    if (!filepath.empty()) {
        settings->setLastSavePath(filepath.parent_path());
    }

    fileLoaded(scrollToPage);
}

static auto formatErrorMessages(const std::vector<std::string>& errorMessages) -> std::string {
    // Deduplicate identical repeated messages
    std::vector<std::string> deduplicated;

    for (std::size_t i = 0; i < errorMessages.size();) {
        std::size_t j = i + 1;
        while (j < errorMessages.size() && errorMessages[j] == errorMessages[i]) {
            ++j;
        }
        const std::size_t count = j - i;

        deduplicated.emplace_back(StringUtils::markup_escape(errorMessages[i]));
        if (count == 2) {
            deduplicated.emplace_back(deduplicated.back());
        } else if (count > 2) {
            deduplicated.emplace_back(FS(_F("<i>Above error repeated {1} times</i>") % (count - 1)));
        }

        i = j;
    }

    // Remove middle messages if the list is still too long
    constexpr std::size_t MAX_MESSAGE_COUNT = 12;
    if (deduplicated.size() > MAX_MESSAGE_COUNT) {
        constexpr std::size_t BEFORE = MAX_MESSAGE_COUNT / 2;
        constexpr std::size_t AFTER = MAX_MESSAGE_COUNT - BEFORE - 1;  // reserve one line for the overflow indication
        deduplicated[BEFORE] =
                FS(_F("<i>&lt;{1} more lines of error messages&gt;</i>") % (deduplicated.size() - (BEFORE + AFTER)));
        deduplicated.erase(deduplicated.begin() + BEFORE + 1, deduplicated.end() - AFTER);
    }

    if (deduplicated.empty()) {
        return "";
    }

    // Todo(C++23): use std::views::join_with
    std::size_t totalSize = deduplicated.size() - 1;  // for '\n' characters
    for (auto& str: deduplicated) {
        totalSize += str.size();
    }
    std::string result;
    result.reserve(totalSize);
    result.append(deduplicated.front());
    for (auto it = deduplicated.begin() + 1; it != deduplicated.end(); ++it) {
        result.append('\n' + *it);
    }
    return result;
}

void Control::openSrbFile(fs::path filepath, int scrollToPage, std::function<void(bool)> callback) {
    std::unique_ptr<Document> doc{};
    std::optional<MissingPdfData> missingPdf{};
    int fileVersion{};
    std::vector<std::string> errorMessages{};

    try {
        LoadHandler loadHandler(&errorMessages);
        doc = loadHandler.loadDocument(filepath);

        if (!loadHandler.getMissingPdfFilename().empty() || loadHandler.isAttachedPdfMissing()) {
            missingPdf = {loadHandler.isAttachedPdfMissing(), loadHandler.getMissingPdfFilename()};
        }
        fileVersion = loadHandler.getFileVersion();
    } catch (std::exception& e) {
        g_warning("LoadHandler failed to load document: %s", e.what());

        std::string msg = FS(_F("Error opening file \"{1}\".\n\n"
                                "<tt>{2}</tt>\n<b>{3}</b>") %
                             filepath.u8string() % formatErrorMessages(errorMessages) % e.what());
        SrbMsgBox::showMarkupMessageToUser(this->getGtkWindow(), msg, "", GTK_MESSAGE_ERROR);
        callback(false);
        return;
    }

    auto afterOpen = [ctrl = this, missingPdf = std::move(missingPdf), errorMessages = std::move(errorMessages),
                      doc = std::move(doc), filepath, scrollToPage]() mutable {
        ctrl->replaceDocument(std::move(doc), scrollToPage);

        if (!errorMessages.empty()) {
            std::string msg =
                    FS(_F("There were some errors while loading the file. Some information might have been lost. "
                          "Do not overwrite your old file unless you are sure everything you need was loaded "
                          "correctly.\n\n"
                          "Error messages:\n<tt>{1}</tt>") %
                       formatErrorMessages(errorMessages));
            SrbMsgBox::showMarkupMessageToUser(ctrl->getGtkWindow(), msg, "", GTK_MESSAGE_WARNING);
        }

        if (missingPdf && (missingPdf->wasPdfAttached || !missingPdf->missingFileName.empty())) {
            // give the user a second chance to select a new PDF filepath, or to discard the PDF
            ctrl->promptMissingPdf(missingPdf.value(), filepath);
        }
    };

    if (fileVersion > FILE_FORMAT_VERSION) {
        enum { YES = 1, NO };
        std::vector<SrbMsgBox::Button> buttons = {{_("Yes"), YES}, {_("No"), NO}};
        SrbMsgBox::askQuestion(
                this->getGtkWindow(), _("File version mismatch"),
                _("The file being loaded has a file format version newer than the one currently supported by this "
                  "version of Sersif Board, so it may not load properly. Open anyways?"),
                buttons, [afterOpen = std::move(afterOpen), callback = std::move(callback)](int response) mutable {
                    if (response == YES) {
                        afterOpen();
                        callback(true);
                    } else {
                        callback(false);
                    }
                });
    } else {
        afterOpen();
        callback(true);
    }
}

bool Control::openPdfFile(fs::path filepath, bool attachToDocument, int scrollToPage) {
    this->getCursor()->setCursorBusy(true);
    auto doc = std::make_unique<Document>(this);
    bool success = doc->readPdf(filepath, /*initPages=*/true, attachToDocument);
    if (success) {
        this->replaceDocument(std::move(doc), scrollToPage);
    } else {
        std::string msg = FS(_F("Error reading PDF file \"{1}\"\n{2}") % filepath.u8string() % doc->getLastErrorMsg());
        SrbMsgBox::showErrorToUser(this->getGtkWindow(), msg);
    }
    this->getCursor()->setCursorBusy(false);
    return success;
}

bool Control::openPngFile(fs::path filepath, bool attachToDocument, int scrollToPage) {
    fs::path imagePath(filepath);
    this->getCursor()->setCursorBusy(true);
    this->replaceDocument(createNewDocument(this, std::move(filepath), std::nullopt), -1);

    // Put a png file directly in the page
    this->doc->lock();
    const size_t pageNr = this->getCurrentPageNo();
    PageRef page = this->doc->getPage(pageNr);
    BackgroundImage img;
    GError* error = nullptr;
    img.loadFile(imagePath, &error);

    if (error) {
        std::string msg = FS(_F("Error reading PNG file \"{1}\"") % imagePath.u8string());
        SrbMsgBox::showErrorToUser(this->getGtkWindow(), msg);
        g_error_free(error);
        this->doc->unlock();
        this->getCursor()->setCursorBusy(false);
        return false;
    }

    page->setBackgroundImage(std::move(img));
    page->setBackgroundType(PageType(PageTypeFormat::Image));

    // Apply correct page size
    GdkPixbuf* pixbuf = page->getBackgroundImage().getPixbuf();
    if (pixbuf) {
        page->setSize(gdk_pixbuf_get_width(pixbuf), gdk_pixbuf_get_height(pixbuf));
    } else {
        g_warning("PageBackgroundChangeController::setPageImageBackground(): Page with image background but nullptr "
                  "pixbuf");
    }

    this->doc->unlock();
    this->getCursor()->setCursorBusy(false);
    return true;
}

bool Control::openSrbtFile(fs::path filepath) {
    auto pageTemplate = Util::readString(filepath);
    if (!pageTemplate) {
        // Unable to read the template from the file
        // Error message has already been displayed
        return false;
    }

    PageTemplateSettings model;
    if (!model.parse(*pageTemplate)) {
        const auto msg = FS(_F("Error reading template file \"{1}\"") % filepath.u8string());
        SrbMsgBox::showErrorToUser(this->getGtkWindow(), msg);
        return false;
    }

    this->replaceDocument(createNewDocument(this, std::move(filepath), model), -1);
    return true;
}

void Control::openFileWithoutSavingTheCurrentDocument(fs::path filepath, bool attachToDocument, int scrollToPage,
                                                      std::function<void(bool)> callback) {
    if (filepath.empty()) {
        this->replaceDocument(createNewDocument(this, fs::path(), std::nullopt), -1);
        callback(true);
        return;
    }

    if (std::error_code err; !fs::exists(filepath, err)) {
        std::string message =
                err ? FS(_F("Failed to determine if path exists \"{1}\": {2}") % filepath.u8string() % err.message()) :
                      FS(_F("That file does not exist:\n\"{1}\"") % filepath.u8string());
        SrbMsgBox::showErrorToUser(getGtkWindow(), message);
        // We create an empty document to avoid ever being in a "no document" state.
        this->replaceDocument(createNewDocument(this, fs::path(), std::nullopt), -1);
        callback(false);
        return;
    }

    if (StringUtils::toLowerCase(filepath.extension().string()) == ".srbt") {
        callback(this->openSrbtFile(std::move(filepath)));
        return;
    }

    if (Util::hasPngFileExt(filepath)) {
        callback(this->openPngFile(std::move(filepath), attachToDocument, scrollToPage));
        return;
    }

    if (Util::hasPdfFileExt(filepath)) {
        if (!attachToDocument && this->settings->isAutoloadPdfSrb()) {
            const std::vector<std::string> exts = {".srb", ".pdf.srb"};
            fs::path root = filepath;
            Util::clearExtensions(root, ".pdf");
            for (const std::string& ext: exts) {
                fs::path f = root;
                f += ext;
                if (fs::exists(f)) {
                    this->openSrbFile(std::move(f), scrollToPage, std::move(callback));
                    return;
                }
            }
        }
        callback(this->openPdfFile(std::move(filepath), attachToDocument, scrollToPage));
        return;
    }

    this->openSrbFile(std::move(filepath), scrollToPage, std::move(callback));
}

void Control::openFile(fs::path filepath, std::function<void(bool)> callback, int scrollToPage, bool forceOpen) {
    if (filepath.empty() || (!forceOpen && !shouldFileOpen(filepath, getGtkWindow()))) {
        return;
    }

    if (this->win && !this->secondaryWorkspace) {
        this->win->hideWelcomeScreen();
    }

    if (!forceOpen && !this->secondaryWorkspace && this->settings && this->settings->isSersifVscodeAutoSave()) {
        if (Util::hasBoardFileExt(filepath)) {
            this->openProjectTab(std::move(filepath), std::move(callback), scrollToPage);
            return;
        }
    }

    this->close(
            [ctrl = this, filepath = std::move(filepath), cb = std::move(callback), scrollToPage](bool closed) mutable {
                if (closed) {
                    ctrl->openFileWithoutSavingTheCurrentDocument(std::move(filepath), false, scrollToPage,
                                                                  std::move(cb));
                }
            },
            false, true, forceOpen);
}

void Control::fileLoaded(int scrollToPage) {
    this->doc->lock_shared();
    auto filepath = this->doc->getEvMetadataFilename();
    this->doc->unlock_shared();

    if (!filepath.empty()) {
        auto md = MetadataManager::getForFile(filepath);
        if (md) {
            if (scrollToPage >= 0) {
                md->page = scrollToPage;
            }
            loadMetadata(*md);
        }
        RecentManager::addRecentFileFilename(filepath);
        this->lastRecentAddedPath = filepath;

        if (settings->getForceZoomToFitOnLoad()) {
            zoom->updateZoomFitValue();
            zoom->setZoomFitMode(true);
        }

    } else {
        zoom->updateZoomFitValue();
        zoom->setZoomFitMode(true);

        const auto& tpl = settings->getPageTemplateSettings();
        if (this->pageBackgroundChangeController && (tpl.getHeaderStyle() > 0 || tpl.getWmStyle() > 0)) {
            this->pageBackgroundChangeController->applySersifBrandingToPage(0, tpl.getHeaderStyle(), tpl.getWmStyle());
        }
        if (this->doc && this->doc->getPageCount() > 0) {
            if (PageRef p0 = this->doc->getPage(0)) {
                const Color boardCol = p0->getBackgroundType().isSpecial() ? Color{0xFFFFFFU} : p0->getBackgroundColor();
                applyAdaptivePaletteForBoardColor(boardCol, false);
            }
        }
    }

    updateWindowTitle();
    if (auto* xv = getBoardView()) {
        xv->forceUpdatePagenumbers();
    }
    if (auto* c = getCursor()) {
        c->updateCursor();
    }
    updatePageActions();
    updateBackgroundSizeButton();
}

enum class MissingPdfDialogOptions : gint { USE_PROPOSED, SELECT_OTHER, REMOVE, CANCEL };

void Control::promptMissingPdf(Control::MissingPdfData& missingPdf, const fs::path& filepath) {
    const fs::path& missingFilePath = missingPdf.missingFileName;

    // create error message
    std::string parentFolderPath;
    std::string filename;
#if defined(WIN32)
    parentFolderPath = missingFilePath.parent_path().string();
    filename = missingFilePath.filename().string();
#else
    // since POSIX systems detect the whole Windows path as a filename, this checks whether missingFilePath
    // contains a Windows path
    std::regex regex(R"([A-Z]:\\(?:.*\\)*(.*))");
    std::cmatch matchInfo;

    if (std::regex_match(missingFilePath.filename().string().c_str(), matchInfo, regex) && matchInfo[1].matched) {
        parentFolderPath = missingFilePath.filename().string();
        filename = matchInfo[1].str();
    } else {
        parentFolderPath = missingFilePath.parent_path().string();
        filename = missingFilePath.filename().string();
    }
#endif
    std::string msg;
    if (missingPdf.wasPdfAttached) {
        msg = FS(_F("The attached background file could not be found. It might have been moved, "
                    "renamed or deleted."));
    } else {
        msg = FS(_F("The background file \"{1}\" could not be found. It might have been moved, renamed or "
                    "deleted.\nIt was last seen at: \"{2}\"") %
                 filename % parentFolderPath);
    }

    // try to find file in current directory
    auto proposedPdfFilepath = filepath.parent_path() / filename;
    bool proposePdfFile = !missingPdf.wasPdfAttached && !filename.empty() && fs::exists(proposedPdfFilepath) &&
                          !fs::is_directory(proposedPdfFilepath);
    if (proposePdfFile) {
        msg += FS(_F("\nProposed replacement file: \"{1}\"") % proposedPdfFilepath.u8string());
    }

    // show the dialog
    std::vector<SrbMsgBox::Button> buttons = {
            {_("Select another PDF"), static_cast<int>(MissingPdfDialogOptions::SELECT_OTHER)},
            {_("Remove PDF Background"), static_cast<int>(MissingPdfDialogOptions::REMOVE)},
            {_("Cancel"), static_cast<int>(MissingPdfDialogOptions::CANCEL)}};
    if (proposePdfFile) {
        buttons.insert(buttons.begin(),
                       {_("Use proposed PDF"), static_cast<int>(MissingPdfDialogOptions::USE_PROPOSED)});
    }
    SrbMsgBox::askQuestion(
            this->getGtkWindow(), _("Missing PDF background file"), msg, buttons,
            std::bind(&Control::missingPdfDialogResponseHandler, this, proposedPdfFilepath, std::placeholders::_1));
}

void Control::missingPdfDialogResponseHandler(fs::path proposedPdfFilepath, int responseId) {
    switch (static_cast<MissingPdfDialogOptions>(responseId)) {
        case MissingPdfDialogOptions::USE_PROPOSED:
            if (!proposedPdfFilepath.empty()) {
                this->pageBackgroundChangeController->changePdfPagesBackground(proposedPdfFilepath, false);
            }
            break;
        case MissingPdfDialogOptions::SELECT_OTHER:
            Util::execInUiThread([this]() {
                srb::OpenDlg::showAnnotatePdfDialog(getGtkWindow(), settings, [this](fs::path path, bool attachPdf) {
                    if (!path.empty()) {
                        this->pageBackgroundChangeController->changePdfPagesBackground(path, attachPdf);
                    }
                });
            });
            break;
        case MissingPdfDialogOptions::REMOVE:
            this->pageBackgroundChangeController->applyBackgroundToAllPages(PageType(PageTypeFormat::Plain));
            break;
        default:
            break;
    }
}

class MetadataCallbackData {
public:
    Control* ctrl{};
    MetadataEntry md;
};

/**
 * Load the data after processing the document...
 */
auto Control::loadMetadataCallback(MetadataCallbackData* data) -> bool {
    ZoomControl* zoom = data->ctrl->zoom;
    if (zoom->isZoomPresentationMode()) {
        data->ctrl->setViewPresentationMode(true);
    } else if (zoom->isZoomFitMode()) {
        zoom->updateZoomFitValue();
        zoom->setZoomFitMode(true);
    } else {
        zoom->setZoomFitMode(false);
        zoom->setZoom(data->md.zoom * zoom->getZoom100Value());
    }
    data->ctrl->scrollHandler->scrollToPage(as_unsigned(data->md.page));
    // Do not call again!
    return false;
}

void Control::loadMetadata(MetadataEntry md) {
    auto* data = new MetadataCallbackData();
    data->md = std::move(md);
    data->ctrl = this;

    g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, srb::util::wrap_v<loadMetadataCallback>, data,
                    &srb::util::destroy_cb<MetadataCallbackData>);
}

void Control::askToAnnotatePdf() {
    this->close([ctrl = this](bool closed) {
        if (closed) {
            srb::OpenDlg::showAnnotatePdfDialog(ctrl->getGtkWindow(), ctrl->settings,
                                                [ctrl](fs::path path, bool attachPdf) {
                                                    if (!path.empty()) {
                                                        if (ctrl->win && !ctrl->secondaryWorkspace) {
                                                            ctrl->win->hideWelcomeScreen();
                                                        }
                                                        ctrl->openPdfFile(std::move(path), attachPdf, -1);
                                                    }
                                                });
        }
    });
}

void Control::print() {
    this->doc->lock_shared();
    PrintHandler::print(this->doc, getCurrentPageNo(), this->getGtkWindow());
    this->doc->unlock_shared();
}

void Control::block(const string& name) {
    if (this->isBlocking) {
        return;
    }

    // Disable all gui Control, to get full control over the application
    win->setDynamicallyGeneratedSubmenuDisabled(true);
    if (auto* db = getActionDatabase()) {
        db->disableAll();
    }
    getCursor()->setCursorBusy(true);
    disableSidebarTmp(true);

    this->statusbar = this->win->get("statusbar");
    this->lbState = GTK_LABEL(this->win->get("lbState"));
    this->pgState = GTK_PROGRESS_BAR(this->win->get("pgState"));

    gtk_label_set_text(this->lbState, name.c_str());
    gtk_widget_show(this->statusbar);

    this->maxState = 100;
    this->isBlocking = true;
}

void Control::unblock() {
    if (!this->isBlocking) {
        return;
    }

    this->win->setDynamicallyGeneratedSubmenuDisabled(false);
    if (auto* db = getActionDatabase()) {
        db->resetEnableStatus();
    }
    getCursor()->setCursorBusy(false);
    disableSidebarTmp(false);

    gtk_widget_hide(this->statusbar);

    this->isBlocking = false;
}

void Control::setMaximumState(size_t max) { this->maxState = max; }

void Control::setCurrentState(size_t state) {
    Util::execInUiThread([state, this]() {
        gtk_progress_bar_set_fraction(this->pgState,
                                      static_cast<gdouble>(state) / static_cast<gdouble>(this->maxState));
    });
}

void Control::showFontDialog() {
    this->actionDB->enableAction(Action::SELECT_FONT, false);  // Only one dialog
    auto* dlg = gtk_font_chooser_dialog_new(_("Select font"), GTK_WINDOW(this->win->getWindow()));
    gtk_font_chooser_set_font(GTK_FONT_CHOOSER(dlg), settings->getFont().asString().c_str());

    auto popup = srb::popup::PopupWindowWrapper<SrbMsgBox>(
            GTK_DIALOG(dlg),
            [this, dlg](int response) {
                if (response == GTK_RESPONSE_OK) {
                    auto font =
                            srb::util::OwnedCString::assumeOwnership(gtk_font_chooser_get_font(GTK_FONT_CHOOSER(dlg)));
                    this->actionDB->fireChangeActionState(Action::FONT, font.get());
                }
                this->actionDB->enableAction(Action::SELECT_FONT, true);
            },
            SrbMsgBox::IMMEDIATE);  // We need IMMEDIATE so accessing GTK_FONT_CHOOSER(dlg) is not UB
    popup.show(GTK_WINDOW(this->win->getWindow()));
}

void Control::showColorChooserDialog() {
    this->actionDB->enableAction(Action::SELECT_COLOR, false);  // Only one dialog
    auto* dlg = gtk_color_chooser_dialog_new(_("Select color"), GTK_WINDOW(this->win->getWindow()));
    GdkRGBA c = Util::argb_to_GdkRGBA(toolHandler->getColor());
    gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(dlg), &c);
    gtk_color_chooser_set_use_alpha(GTK_COLOR_CHOOSER(dlg), false);

    auto popup = srb::popup::PopupWindowWrapper<SrbMsgBox>(
            GTK_DIALOG(dlg),
            [this, dlg](int response) {
                if (response == GTK_RESPONSE_OK) {
                    GdkRGBA c;
                    gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(dlg), &c);
                    this->actionDB->fireChangeActionState(Action::TOOL_COLOR, Util::GdkRGBA_to_rgb(c));
                }
                this->actionDB->enableAction(Action::SELECT_COLOR, true);
            },
            SrbMsgBox::IMMEDIATE);  // We need IMMEDIATE so accessing GTK_COLOR_CHOOSER(dlg) is not UB
    popup.show(GTK_WINDOW(this->win->getWindow()));
}

void Control::updateWindowTitle() {
    if (!this->win) {
        return;
    }
    if (this->secondaryWorkspace) {
        this->win->notifySecondaryPageChanged(getCurrentPageNo(), this->doc->getPageCount());
        return;
    }
    std::string title{};  ///< Actually a UTF-8 string

    this->doc->lock_shared();
    const fs::path& refPath = !doc->getFilepath().empty()     ? doc->getFilepath() :
                              !doc->getPdfFilepath().empty()  ? doc->getPdfFilepath() :
                                                                this->activeDraftSessionPath;
    const bool isDirty = undoRedo && undoRedo->isChanged();
    this->lastTitleDirty = isDirty;
    this->lastTitleRefPath = refPath;
    this->hasLastTitleState = true;
    if (refPath.empty()) {
        title = _("Unsaved Document");
    } else {
        if (settings->isPageNumberInTitlebarShown()) {
            title = "[" + std::to_string(getCurrentPageNo() + 1) + "/" + std::to_string(doc->getPageCount()) + "]  ";
        }
        if (isDirty) {
            title += "*";
        }

        if (settings->isFilepathInTitlebarShown() && !isSersifSessionDraftPath(refPath)) {
            title += std::string("[") + char_cast(refPath.parent_path().u8string().c_str()) + "] - ";
        }
        title += char_cast(refPath.filename().u8string());
    }
    this->doc->unlock_shared();

    this->win->setDocumentDisplayTitle(title);
    this->win->syncSersifDirtyUiState(isDirty);

    title += " - Sersif Board";

    gtk_window_set_title(getGtkWindow(), title.c_str());
}

static fs::path createExportFilePath(Document* doc, const Settings* settings) {
    doc->lock_shared();
    fs::path suggestedPath = doc->createSaveFoldername(settings->getLastSavePath());
    suggestedPath /=
            doc->createSaveFilename(Document::PDF, settings->getDefaultSaveName(), settings->getDefaultPdfExportName());
    doc->unlock_shared();
    return suggestedPath;
}

void Control::exportAsPdf() {
    this->clearSelectionEndText();

    auto suggestedPath = createExportFilePath(this->doc, this->settings);

    auto callback = [ctrl = this](std::optional<fs::path> out) {
        if (out) {
            auto* job = new PdfExportJob(ctrl, std::move(*out));
            ctrl->scheduler->addJob(job, JOB_PRIORITY_NONE);
            job->unref();
        }
    };

    srb::SaveExportDialog::showExportFileDialog(this->getGtkWindow(), this->settings, std::move(suggestedPath),
                                                srb::FileTypes::PDF, std::move(callback));
}

static const srb::FileType& getFileType(ExportFormat fmt) {
    switch (fmt) {
        case EXPORT_GRAPHICS_PNG:
            return srb::FileTypes::PNG;
        case EXPORT_GRAPHICS_SVG:
            return srb::FileTypes::SVG;
        case EXPORT_GRAPHICS_PDF:
        default:
            return srb::FileTypes::PDF;
    }
}

void Control::exportAs() {
    this->clearSelectionEndText();

    // First open the ExportDialog selecting the format and various parameters
    srb::popup::PopupWindowWrapper<srb::popup::ExportDialog> popup(
            this->getGladeSearchPath(), this->getCurrentPageNo() + 1, this->getDocument()->getPageCount(),
            !this->getDocument()->getPdfFilepath().empty(), [ctrl = this](std::unique_ptr<ExportParameters> params) {
                auto suggestedPath = createExportFilePath(ctrl->doc, ctrl->settings);
                const auto& filetype = getFileType(params->format);

                // Then open a file chooser dialog to pick where to export
                srb::SaveExportDialog::showExportFileDialog(
                        ctrl->getGtkWindow(), ctrl->settings, std::move(suggestedPath), filetype,
                        [ctrl, params = std::move(params)](std::optional<fs::path> p) mutable {
                            if (p) {
                                auto* job = new CustomExportJob(ctrl, std::move(p.value()), std::move(params));
                                ctrl->getScheduler()->addJob(job, JOB_PRIORITY_NONE);
                                job->unref();
                            }
                        });
            });
    popup.show(this->getGtkWindow());
}

void Control::save(std::function<void(bool)> callback) { saveImpl(false, std::move(callback)); }

void Control::saveAs(std::function<void(bool)> callback) { saveImpl(true, std::move(callback)); }

void Control::saveImpl(bool saveAs, std::function<void(bool)> callback) {
    // clear selection before saving
    clearSelectionEndText();

    this->doc->lock_shared();
    fs::path filepath = this->doc->getFilepath();
    this->doc->unlock_shared();

    auto doSave = [ctrl = this, cb = std::move(callback)]() {
        // clear selection before saving
        ctrl->clearSelectionEndText();

        auto* job = new SaveJob(ctrl, std::move(cb));
        ctrl->scheduler->addJob(job, JOB_PRIORITY_URGENT);
        job->unref();
    };

    if (saveAs || filepath.empty()) {
        // No need to backup the old saved file, as there is none
        this->doc->lock_shared();
        this->doc->setCreateBackupOnSave(false);
        auto suggestedPath = this->doc->createSaveFoldername(this->settings->getLastSavePath());
        suggestedPath /= this->doc->createSaveFilename(Document::SRB, this->settings->getDefaultSaveName());
        this->doc->unlock_shared();
        srb::SaveExportDialog::showSaveFileDialog(getGtkWindow(), settings, std::move(suggestedPath),
                                                  [doSave = std::move(doSave), ctrl = this](std::optional<fs::path> p) {
                                                      if (p && !p->empty()) {
                                                          ctrl->settings->setLastSavePath(p->parent_path());
                                                          ctrl->doc->lock();
                                                          ctrl->doc->setFilepath(std::move(p.value()));
                                                          ctrl->doc->unlock();
                                                          doSave();
                                                      }
                                                  });
    } else {
        doSave();
    }
}

void Control::resetSavedStatus() {
    this->doc->lock_shared();
    auto filepath = this->doc->getFilepath();
    this->doc->unlock_shared();

    if (!filepath.empty() && !this->activeDraftSessionPath.empty() &&
        this->activeDraftSessionPath != filepath) {
        fs::path oldDraft = this->activeDraftSessionPath;
        this->activeDraftSessionPath.clear();
        this->renameOpenProjectTab(oldDraft, filepath);
        std::error_code ec;
        if (fs::exists(oldDraft, ec)) {
            fs::remove(oldDraft, ec);
        }
    } else if (!filepath.empty()) {
        this->registerProjectTabPath(filepath, true);
    }

    this->undoRedo->documentSaved();
    RecentManager::addRecentFileFilename(filepath);
    this->lastRecentAddedPath = filepath;
    this->updateWindowTitle();
    this->notifyProjectUiRefresh();
}

namespace {
std::string pathToUtf8Std(const fs::path& p) {
    auto u8 = p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}
fs::path utf8ToPathStd(const std::string& s) {
    return fs::path(std::u8string_view(reinterpret_cast<const char8_t*>(s.data()), s.size()));
}
bool atomicWriteDocumentSync(Document* doc, const fs::path& targetPath) {
    if (!doc || targetPath.empty()) {
        return false;
    }
    std::error_code ec;
    if (targetPath.has_parent_path()) {
        fs::create_directories(targetPath.parent_path(), ec);
    }
    SaveHandler handler;
    doc->lock_shared();
    handler.prepareSave(doc, targetPath);
    doc->unlock_shared();

    fs::path tempFile = targetPath;
    tempFile += u8"~";
    handler.saveTo(tempFile);

    doc->lock();
    handler.updateDocumentInfo(doc);
    doc->unlock();

    if (!handler.getErrorMessage().empty()) {
        fs::remove(tempFile, ec);
        return false;
    }
    try {
        if (fs::exists(targetPath, ec)) {
            fs::path swapFile = targetPath;
            swapFile += u8".swap";
            Util::safeRenameFile(targetPath, swapFile);
            Util::safeRenameFile(tempFile, targetPath);
            fs::remove(swapFile, ec);
        } else {
            Util::safeRenameFile(tempFile, targetPath);
        }
        return true;
    } catch (const fs::filesystem_error& e) {
        g_warning("atomicWriteDocumentSync failed for %s: %s", char_cast(targetPath.u8string().c_str()), e.what());
        return false;
    }
}
}  // namespace

fs::path Control::getSersifSessionsDir() { return Util::getConfigSubfolder("sessions"); }

bool Control::isSersifSessionDraftPath(const fs::path& p) {
    if (p.empty()) {
        return false;
    }
    std::error_code ec;
    fs::path sessDir = fs::weakly_canonical(getSersifSessionsDir(), ec);
    fs::path parent = fs::weakly_canonical(p.parent_path(), ec);
    return !sessDir.empty() && parent == sessDir;
}

fs::path Control::getEffectiveProjectPath() const {
    if (this->doc) {
        fs::path fp = this->doc->getFilepath();
        if (!fp.empty()) {
            return fp;
        }
    }
    return this->activeDraftSessionPath;
}

void Control::notifyProjectUiRefresh() const {
    if (this->projectUiRefreshCb) {
        this->projectUiRefreshCb();
    }
}

void Control::registerProjectTabPath(const fs::path& p, bool makeActive) {
    if (!this->settings || p.empty()) {
        return;
    }
    std::string utf8 = pathToUtf8Std(p);
    auto tabs = this->settings->getSersifOpenProjects();
    if (std::find(tabs.begin(), tabs.end(), utf8) == tabs.end()) {
        tabs.push_back(utf8);
        this->settings->setSersifOpenProjects(tabs);
    }
    if (makeActive) {
        this->settings->setSersifActiveProject(utf8);
    }
}

void Control::renameOpenProjectTab(const fs::path& oldPath, const fs::path& newPath) {
    remapMovedProjectPaths(oldPath, newPath);
}

void Control::remapMovedProjectPaths(const fs::path& oldPath, const fs::path& newPath) {
    if (!this->settings || oldPath.empty() || newPath.empty()) {
        return;
    }
    auto toLowerKey = [](const fs::path& p) -> std::string {
        std::string s = pathToUtf8Std(p.lexically_normal());
        std::replace(s.begin(), s.end(), '\\', '/');
        while (s.size() > 1 && s.back() == '/') {
            s.pop_back();
        }
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    };
    auto remapOne = [&](const fs::path& candidate, fs::path& outMapped) -> bool {
        if (candidate.empty()) {
            return false;
        }
        std::string candKey = toLowerKey(candidate);
        std::string oldKey = toLowerKey(oldPath);
        if (candKey == oldKey) {
            outMapped = newPath;
            return true;
        }
        if (candKey.size() > oldKey.size() && candKey.compare(0, oldKey.size(), oldKey) == 0 &&
            candKey[oldKey.size()] == '/') {
            std::string relUtf8 = pathToUtf8Std(candidate.lexically_normal());
            std::replace(relUtf8.begin(), relUtf8.end(), '\\', '/');
            std::string tail = relUtf8.substr(oldKey.size() + 1);
            outMapped = newPath / utf8ToPathStd(tail);
            return true;
        }
        return false;
    };

    auto tabs = this->settings->getSersifOpenProjects();
    std::vector<std::string> dedup;
    for (const auto& t: tabs) {
        if (t.empty()) {
            continue;
        }
        fs::path mapped;
        std::string nextStr = remapOne(utf8ToPathStd(t), mapped) ? pathToUtf8Std(mapped) : t;
        if (!nextStr.empty() && std::find(dedup.begin(), dedup.end(), nextStr) == dedup.end()) {
            dedup.push_back(nextStr);
        }
    }
    this->settings->setSersifOpenProjects(dedup);

    std::string activeStr = this->settings->getSersifActiveProject();
    fs::path mappedActiveSetting;
    if (!activeStr.empty() && remapOne(utf8ToPathStd(activeStr), mappedActiveSetting)) {
        this->settings->setSersifActiveProject(pathToUtf8Std(mappedActiveSetting));
    }

    fs::path cur = getEffectiveProjectPath();
    fs::path mappedDoc;
    if (!cur.empty() && remapOne(cur, mappedDoc) && this->doc && !isSersifSessionDraftPath(mappedDoc)) {
        this->doc->lock();
        this->doc->setFilepath(mappedDoc);
        this->doc->unlock();
        this->updateWindowTitle();
    }
    this->notifyProjectUiRefresh();
}

bool Control::flushCurrentWorkspaceSaveSync() {
    if (this->secondaryWorkspace || !this->doc) {
        return false;
    }
    this->clearSelectionEndText();

    fs::path target = getEffectiveProjectPath();
    if (target.empty()) {
        if (!(this->undoRedo && this->undoRedo->isChanged())) {
            return false;
        }
        fs::path sessDir = getSersifSessionsDir();
        for (int n = 1; n <= 999; ++n) {
            fs::path cand = sessDir / ("Draft-" + std::to_string(n) + ".srb");
            std::error_code ec;
            if (!fs::exists(cand, ec)) {
                target = cand;
                break;
            }
        }
        if (target.empty()) {
            target = sessDir / "Draft-1.srb";
        }
        this->activeDraftSessionPath = target;
    }

    this->registerProjectTabPath(target, true);

    std::error_code ec;
    const bool needsSave = (this->undoRedo && this->undoRedo->isChanged()) || !fs::exists(target, ec);
    if (!needsSave) {
        return true;
    }

    if (atomicWriteDocumentSync(this->doc, target)) {
        if (this->undoRedo) {
            this->undoRedo->documentAutosaved();
            this->undoRedo->documentSaved();
        }
        if (!isSersifSessionDraftPath(target)) {
            RecentManager::addRecentFileFilename(target);
            this->lastRecentAddedPath = target;
        }
        this->deleteLastAutosaveFile();
        this->updateWindowTitle();
        this->notifyProjectUiRefresh();
        return true;
    }
    return false;
}

void Control::onVscodeAutosaveDone(const fs::path& savedTarget) {
    if (!this->doc) {
        return;
    }
    if (this->undoRedo) {
        this->undoRedo->documentSaved();
    }
    if (!savedTarget.empty() && !isSersifSessionDraftPath(savedTarget) && savedTarget != this->lastRecentAddedPath) {
        RecentManager::addRecentFileFilename(savedTarget);
        this->lastRecentAddedPath = savedTarget;
    }
    this->deleteLastAutosaveFile();
    const bool isDirty = this->undoRedo && this->undoRedo->isChanged();
    if (this->win) {
        this->win->syncSersifDirtyUiState(isDirty);
    }
    if (!this->secondaryWorkspace && this->win) {
        fs::path curRefPath;
        this->doc->lock_shared();
        curRefPath = !this->doc->getFilepath().empty()     ? this->doc->getFilepath() :
                     !this->doc->getPdfFilepath().empty()  ? this->doc->getPdfFilepath() :
                                                             this->activeDraftSessionPath;
        this->doc->unlock_shared();
        if (!this->hasLastTitleState || isDirty != this->lastTitleDirty || curRefPath != this->lastTitleRefPath) {
            this->updateWindowTitle();
        }
    }
}

void Control::openProjectTab(const fs::path& projectPath, std::function<void(bool)> callback, int scrollToPage) {
    if (projectPath.empty()) {
        callback(false);
        return;
    }
    if (this->win) {
        this->win->hideWelcomeScreen();
        this->win->hideNewBoardHub();
    }
    std::error_code ec;
    fs::path cur = getEffectiveProjectPath();
    if (!cur.empty() && fs::equivalent(cur, projectPath, ec)) {
        callback(true);
        return;
    }

    this->flushCurrentWorkspaceSaveSync();
    this->registerProjectTabPath(projectPath, true);

    const bool isDraft = isSersifSessionDraftPath(projectPath);
    this->openSrbFile(projectPath, scrollToPage,
                      [ctrl = this, projectPath, isDraft, cb = std::move(callback)](bool ok) mutable {
                          if (ok) {
                              if (isDraft) {
                                  ctrl->doc->lock();
                                  ctrl->doc->setFilepath("");
                                  ctrl->doc->unlock();
                                  ctrl->setActiveDraftSessionPath(projectPath);
                              } else {
                                  ctrl->setActiveDraftSessionPath(fs::path{});
                              }
                              ctrl->registerProjectTabPath(projectPath, true);
                              ctrl->syncAdaptivePaletteToCurrentPage();
                              ctrl->updateWindowTitle();
                              ctrl->notifyProjectUiRefresh();
                          }
                          cb(ok);
                      });
}

void Control::createNewProjectTab(const fs::path& namedPath, bool flushOld) {
    if (this->secondaryWorkspace) {
        return;
    }
    if (this->win) {
        this->win->hideWelcomeScreen();
    }
    if (flushOld) {
        this->flushCurrentWorkspaceSaveSync();
    }

    fs::path target = namedPath;
    if (target.empty()) {
        std::string wsUtf8 = (this->settings && this->settings->hasSelectedWorkspace()) ?
                                     this->settings->getSersifWorkspaceFolder() :
                                     "";
        fs::path targetDir = !wsUtf8.empty() ? utf8ToPathStd(wsUtf8) : getSersifSessionsDir();
        std::error_code ec;
        fs::create_directories(targetDir, ec);
        auto openTabs = this->settings ? this->settings->getSersifOpenProjects() : std::vector<std::string>{};
        for (int n = 1; n <= 999; ++n) {
            fs::path cand = targetDir / ("Board_" + std::to_string(n) + ".srb");
            std::string candUtf8 = pathToUtf8Std(cand);
            if (!fs::exists(cand, ec) && std::find(openTabs.begin(), openTabs.end(), candUtf8) == openTabs.end()) {
                target = cand;
                break;
            }
        }
        if (target.empty()) {
            target = targetDir / "Board_1.srb";
        }
    }

    const bool isDraft = isSersifSessionDraftPath(target);
    this->activeDraftSessionPath = isDraft ? target : fs::path{};
    auto newDoc = createNewDocument(this, isDraft ? fs::path{} : target, std::nullopt);
    this->replaceDocument(std::move(newDoc), -1);

    atomicWriteDocumentSync(this->doc, target);
    if (this->undoRedo) {
        this->undoRedo->documentAutosaved();
        this->undoRedo->documentSaved();
    }
    this->registerProjectTabPath(target, true);
    this->syncAdaptivePaletteToCurrentPage();
    this->updateWindowTitle();
    this->notifyProjectUiRefresh();
}

void Control::closeProjectTab(const fs::path& tabPath) {
    if (!this->settings || tabPath.empty()) {
        return;
    }
    std::error_code ec;
    fs::path cur = getEffectiveProjectPath();
    const bool closingActive = !cur.empty() && (cur == tabPath || fs::equivalent(cur, tabPath, ec));

    if (closingActive) {
        this->flushCurrentWorkspaceSaveSync();
    }

    auto tabs = this->settings->getSersifOpenProjects();
    std::string targetUtf8 = pathToUtf8Std(tabPath);
    size_t removedIdx = npos;
    std::vector<std::string> remaining;
    for (size_t i = 0; i < tabs.size(); ++i) {
        fs::path tp = utf8ToPathStd(tabs[i]);
        if (tabs[i] == targetUtf8 || fs::equivalent(tp, tabPath, ec)) {
            if (removedIdx == npos) {
                removedIdx = i;
            }
        } else {
            remaining.push_back(tabs[i]);
        }
    }
    this->settings->setSersifOpenProjects(remaining);

    // If closing an unused/closed session draft tab, remove draft file ONLY when user explicitly clicked X
    if (isSersifSessionDraftPath(tabPath) && fs::exists(tabPath, ec)) {
        fs::remove(tabPath, ec);
    }

    if (closingActive) {
        this->activeDraftSessionPath.clear();
        if (!remaining.empty()) {
            size_t startIdx = std::min(removedIdx == npos ? 0 : removedIdx, remaining.size() - 1);
            for (size_t offset = 0; offset < remaining.size(); ++offset) {
                size_t nextIdx = (startIdx + offset) % remaining.size();
                fs::path nextPath = utf8ToPathStd(remaining[nextIdx]);
                if (fs::exists(nextPath, ec)) {
                    const bool isDraft = isSersifSessionDraftPath(nextPath);
                    this->settings->setSersifActiveProject(remaining[nextIdx]);
                    this->notifyProjectUiRefresh();
                    this->openSrbFile(nextPath, -1, [ctrl = this, nextPath, isDraft](bool ok) {
                        if (ok) {
                            if (isDraft) {
                                ctrl->doc->lock();
                                ctrl->doc->setFilepath("");
                                ctrl->doc->unlock();
                                ctrl->setActiveDraftSessionPath(nextPath);
                            } else {
                                ctrl->setActiveDraftSessionPath(fs::path{});
                            }
                            ctrl->syncAdaptivePaletteToCurrentPage();
                            ctrl->updateWindowTitle();
                            ctrl->notifyProjectUiRefresh();
                        }
                    });
                    return;
                }
            }
        }
        // All real tabs closed: detach old doc so it is NOT re-added to tabs, and open an internal session draft
        if (this->doc) {
            this->doc->lock();
            this->doc->setFilepath("");
            this->doc->unlock();
        }
        if (this->undoRedo) {
            this->undoRedo->documentAutosaved();
            this->undoRedo->documentSaved();
        }
        fs::path sessDir = getSersifSessionsDir();
        fs::path draftTarget = sessDir / "Draft-1.srb";
        for (int n = 1; n <= 999; ++n) {
            fs::path cand = sessDir / ("Draft-" + std::to_string(n) + ".srb");
            if (!fs::exists(cand, ec)) {
                draftTarget = cand;
                break;
            }
        }
        this->createNewProjectTab(draftTarget, false);
    } else {
        this->notifyProjectUiRefresh();
    }
}

namespace {
bool isPathEqualOrInsideDir(const fs::path& candidate, const fs::path& base) {
    if (candidate.empty() || base.empty()) {
        return false;
    }
    std::error_code ec;
    if (fs::equivalent(candidate, base, ec)) {
        return true;
    }
    auto normKey = [](const fs::path& p) {
        std::string s = pathToUtf8Std(p.lexically_normal());
        std::replace(s.begin(), s.end(), '\\', '/');
        while (s.size() > 1 && s.back() == '/') {
            s.pop_back();
        }
#ifdef _WIN32
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
#endif
        return s;
    };
    const std::string ck = normKey(candidate);
    const std::string bk = normKey(base);
    return ck == bk || (ck.size() > bk.size() && ck.compare(0, bk.size(), bk) == 0 && ck[bk.size()] == '/');
}
}  // namespace

bool Control::hasActiveDismissibleBoard() const {
    if (!getEffectiveProjectPath().empty()) {
        return true;
    }
    if (this->doc && !this->doc->getPdfFilepath().empty()) {
        return true;
    }
    return this->undoRedo && this->undoRedo->isChanged();
}

void Control::askToOpenWorkspaceFolder() {
    fs::path preset;
    if (this->settings && this->settings->hasSelectedWorkspace()) {
        const fs::path ws = utf8ToPathStd(this->settings->getSersifWorkspaceFolder());
        if (WorkspaceManager::isValidWorkspaceFolder(ws)) {
            preset = ws;
        }
    }
    srb::OpenDlg::showSelectFolderDialog(getGtkWindow(), _("Open Folder"), preset, [this](fs::path folder) {
        if (!folder.empty()) {
            this->openWorkspaceFolder(folder);
        }
    });
}

void Control::finalizeOpenedWorkspace(const fs::path& folderPath) {
    if (this->secondaryWorkspace || !this->settings || !this->settings->hasSelectedWorkspace()) {
        return;
    }
    const fs::path currentWs = utf8ToPathStd(this->settings->getSersifWorkspaceFolder());
    if (!isPathEqualOrInsideDir(folderPath, currentWs)) {
        return;
    }

    if (this->settings->isSersifVscodeAutoSave()) {
        std::error_code ec;
        const fs::path curEff = getEffectiveProjectPath();
        if (!curEff.empty() && isPathEqualOrInsideDir(curEff, folderPath) && fs::exists(curEff, ec)) {
            this->updateWindowTitle();
            this->notifyProjectUiRefresh();
            if (this->sidebar) {
                this->sidebar->refreshExplorer();
            }
            return;
        }

        fs::path tabToOpen;
        const std::string& activeStr = this->settings->getSersifActiveProject();
        if (!activeStr.empty()) {
            fs::path ap = utf8ToPathStd(activeStr);
            if (fs::exists(ap, ec) && isPathEqualOrInsideDir(ap, folderPath)) {
                tabToOpen = ap;
            }
        }
        if (tabToOpen.empty()) {
            for (const auto& t: this->settings->getSersifOpenProjects()) {
                fs::path tp = utf8ToPathStd(t);
                if (fs::exists(tp, ec) && isPathEqualOrInsideDir(tp, folderPath)) {
                    tabToOpen = tp;
                    break;
                }
            }
        }

        if (!tabToOpen.empty()) {
            this->openProjectTab(tabToOpen, [this](bool) {
                if (this->sidebar) {
                    this->sidebar->refreshExplorer();
                }
            });
            return;
        }

        this->createNewProjectTab(fs::path{}, false);
        if (this->sidebar) {
            this->sidebar->refreshExplorer();
        }
    }
}

void Control::openWorkspaceFolder(const fs::path& folderPath) {
    if (this->secondaryWorkspace || !this->settings) {
        return;
    }
    const std::string folderUtf8 = pathToUtf8Std(folderPath);
    if (!WorkspaceManager::isValidWorkspaceFolder(folderPath)) {
        this->settings->removeRecentWorkspace(folderUtf8);
        const std::string msg = FS(_F("Workspace folder not found: {1}") % folderUtf8);
        if (this->win) {
            this->win->refreshWelcomeScreen();
            if (this->win->isWelcomeScreenVisible()) {
                this->win->showWelcomeStatusNotice(msg);
            } else {
                SrbMsgBox::showErrorToUser(getGtkWindow(), msg);
            }
        } else {
            SrbMsgBox::showErrorToUser(getGtkWindow(), msg);
        }
        return;
    }

    const bool wasEmpty = WorkspaceManager::isWorkspaceFolderEmpty(folderPath);

    if (this->settings->hasSelectedWorkspace() || this->settings->isSersifVscodeAutoSave()) {
        this->flushCurrentWorkspaceSaveSync();
    }

    std::error_code ec;
    std::vector<std::string> remainingTabs;
    for (const auto& t: this->settings->getSersifOpenProjects()) {
        fs::path tp = utf8ToPathStd(t);
        if (fs::exists(tp, ec) && isPathEqualOrInsideDir(tp, folderPath)) {
            remainingTabs.push_back(t);
        }
    }

    std::string nextActiveStr;
    const std::string& prevActive = this->settings->getSersifActiveProject();
    if (!prevActive.empty()) {
        fs::path ap = utf8ToPathStd(prevActive);
        if (fs::exists(ap, ec) && isPathEqualOrInsideDir(ap, folderPath)) {
            nextActiveStr = prevActive;
        }
    }
    if (nextActiveStr.empty() && !remainingTabs.empty()) {
        nextActiveStr = remainingTabs.front();
    }

    const fs::path curEff = getEffectiveProjectPath();
    if (!curEff.empty() && !isPathEqualOrInsideDir(curEff, folderPath)) {
        this->activeDraftSessionPath.clear();
        if (this->doc) {
            this->doc->lock();
            this->doc->setFilepath("");
            this->doc->unlock();
        }
        if (this->undoRedo) {
            this->undoRedo->documentAutosaved();
            this->undoRedo->documentSaved();
        }
    }

    this->settings->transactionStart();
    this->settings->setSersifWorkspaceFolder(folderUtf8);
    this->settings->setHasSelectedWorkspace(true);
    this->settings->addRecentWorkspace(folderUtf8);
    this->settings->setSersifOpenProjects(remainingTabs);
    this->settings->setSersifActiveProject(nextActiveStr);
    this->settings->transactionEnd();

    if (this->win) {
        this->win->hideWelcomeScreen();
        this->win->hideNewBoardHub();
    }
    if (this->sidebar) {
        this->sidebar->showExplorerSidebar();
    }
    if (this->win) {
        this->setShowSidebar(true);
    }
    if (this->sidebar) {
        this->sidebar->refreshExplorer();
    }
    this->notifyProjectUiRefresh();

    if (wasEmpty) {
        enum { CREATE = 1, SKIP = 2 };
        const std::string title = _("Starter Workspace Layout");
        const std::string msg = _(
                "This folder is empty. Would you like to create a starter teaching folder layout "
                "(Courses/, Exercises/, Exams/, Quick Notes/)?");
        SrbMsgBox::askQuestion(
                getGtkWindow(), title, msg, {{_("Create Starter Folders"), CREATE}, {_("Keep Empty"), SKIP}},
                [this, folderPath](int resp) {
                    if (resp == CREATE) {
                        std::string errMsg;
                        if (!WorkspaceManager::createStarterWorkspaceLayout(folderPath, &errMsg)) {
                            SrbMsgBox::showErrorToUser(getGtkWindow(), errMsg);
                        }
                        if (this->sidebar) {
                            this->sidebar->refreshExplorer();
                        }
                    }
                    this->finalizeOpenedWorkspace(folderPath);
                });
    } else {
        this->finalizeOpenedWorkspace(folderPath);
    }
}

void Control::closeWorkspace() {
    if (this->secondaryWorkspace) {
        return;
    }
    this->clearSelectionEndText();

    if (this->settings && this->settings->isSersifVscodeAutoSave()) {
        if (!getEffectiveProjectPath().empty() || (this->undoRedo && this->undoRedo->isChanged())) {
            this->flushCurrentWorkspaceSaveSync();
        }
    }

    if (this->settings) {
        this->settings->transactionStart();
        this->settings->setHasSelectedWorkspace(false);
        this->settings->setSersifOpenProjects({});
        this->settings->setSersifActiveProject("");
        this->settings->transactionEnd();
    }

    this->activeDraftSessionPath.clear();
    this->replaceDocument(createNewDocument(this, fs::path{}, std::nullopt), -1);
    if (this->undoRedo) {
        this->undoRedo->documentAutosaved();
        this->undoRedo->documentSaved();
    }

    if (this->sidebar) {
        this->sidebar->refreshExplorer();
    }
    this->updateWindowTitle();
    this->notifyProjectUiRefresh();

    if (this->win) {
        this->win->hideNewBoardHub();
        this->win->closeExtensionDetails();
        this->win->showWelcomeScreen();
    }
}

void Control::showWelcomeScreen() {
    if (this->secondaryWorkspace || !this->win) {
        return;
    }
    this->win->showWelcomeScreen();
}

void Control::startQuickBoard() {
    if (this->secondaryWorkspace) {
        return;
    }
    if (this->win) {
        this->win->hideWelcomeScreen();
        this->win->hideNewBoardHub();
    }

    const bool untouchedBlank = getEffectiveProjectPath().empty() &&
                                (!this->doc || this->doc->getPdfFilepath().empty()) &&
                                !(this->undoRedo && this->undoRedo->isChanged());

    if (this->settings && this->settings->isSersifVscodeAutoSave()) {
        this->createNewProjectTab(fs::path{}, !untouchedBlank);
    } else if (!untouchedBlank) {
        this->close(
                [ctrl = this](bool closed) {
                    if (closed) {
                        ctrl->replaceDocument(createNewDocument(ctrl, fs::path{}, std::nullopt), -1);
                    }
                },
                true);
    } else {
        this->updateWindowTitle();
        this->notifyProjectUiRefresh();
    }
}

void Control::askToOpenFileFromWelcome() {
    srb::OpenDlg::showOpenFileDialog(getGtkWindow(), this->settings, [ctrl = this](fs::path path) {
        if (path.empty()) {
            return;
        }
        if (ctrl->win && !ctrl->secondaryWorkspace) {
            ctrl->win->hideWelcomeScreen();
        }
        ctrl->openFile(std::move(path));
    });
}

void Control::closeProjectTabsUnderPath(const fs::path& pathOrDir) {
    if (!this->settings || pathOrDir.empty()) {
        return;
    }
    auto toLowerKey = [](const fs::path& p) -> std::string {
        std::string s = pathToUtf8Std(p.lexically_normal());
        std::replace(s.begin(), s.end(), '\\', '/');
        while (s.size() > 1 && s.back() == '/') {
            s.pop_back();
        }
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return s;
    };
    std::string targetKey = toLowerKey(pathOrDir);
    auto matchesTarget = [&](const fs::path& candidate) -> bool {
        if (candidate.empty()) {
            return false;
        }
        std::error_code ec;
        if (fs::equivalent(candidate, pathOrDir, ec)) {
            return true;
        }
        std::string ck = toLowerKey(candidate);
        if (ck == targetKey) {
            return true;
        }
        return ck.size() > targetKey.size() && ck.compare(0, targetKey.size(), targetKey) == 0 &&
               ck[targetKey.size()] == '/';
    };

    auto tabs = this->settings->getSersifOpenProjects();
    std::vector<std::string> remaining;
    for (const auto& t: tabs) {
        if (!t.empty() && !matchesTarget(utf8ToPathStd(t))) {
            remaining.push_back(t);
        }
    }
    this->settings->setSersifOpenProjects(remaining);

    fs::path cur = getEffectiveProjectPath();
    if (!cur.empty() && matchesTarget(cur)) {
        // Detach deleted file immediately so Auto-Save / flush never recreates it
        this->activeDraftSessionPath.clear();
        if (this->doc) {
            this->doc->lock();
            this->doc->setFilepath("");
            this->doc->unlock();
        }
        if (this->undoRedo) {
            this->undoRedo->documentAutosaved();
            this->undoRedo->documentSaved();
        }

        std::error_code ec;
        for (const auto& r: remaining) {
            fs::path nextPath = utf8ToPathStd(r);
            if (fs::exists(nextPath, ec)) {
                const bool isDraft = isSersifSessionDraftPath(nextPath);
                this->settings->setSersifActiveProject(r);
                this->openSrbFile(nextPath, -1, [ctrl = this, nextPath, isDraft](bool ok) {
                    if (ok) {
                        if (isDraft) {
                            ctrl->doc->lock();
                            ctrl->doc->setFilepath("");
                            ctrl->doc->unlock();
                            ctrl->setActiveDraftSessionPath(nextPath);
                        } else {
                            ctrl->setActiveDraftSessionPath(fs::path{});
                        }
                        ctrl->syncAdaptivePaletteToCurrentPage();
                        ctrl->updateWindowTitle();
                        ctrl->notifyProjectUiRefresh();
                    }
                });
                return;
            }
        }
        fs::path sessDir = getSersifSessionsDir();
        fs::path draftTarget = sessDir / "Draft-1.srb";
        for (int n = 1; n <= 999; ++n) {
            fs::path cand = sessDir / ("Draft-" + std::to_string(n) + ".srb");
            if (!fs::exists(cand, ec)) {
                draftTarget = cand;
                break;
            }
        }
        this->createNewProjectTab(draftTarget, false);
    } else {
        this->notifyProjectUiRefresh();
    }
}

void Control::quit(bool allowCancel) {
    g_message("Quitting");
    auto startMainClose = [this, allowCancel]() {
        const bool vscodeAutoSave = this->settings && this->settings->isSersifVscodeAutoSave();
        if (vscodeAutoSave && !this->secondaryWorkspace) {
            this->flushCurrentWorkspaceSaveSync();
        }
        auto afterClosed = [this, allowCancel](bool closed) {
            if (!closed) {
                g_message("Closing document failed or cancelled");
                if (!allowCancel) {
                    // Cancel is not allowed, and the user close or did not save
                    // This is probably called from macOS, where the Application
                    // now will be killed - therefore do an emergency save.
                    emergencySave();
                }
            } else {
#ifdef ENABLE_AUDIO
                if (audioController) {
                    audioController->stopRecording();
                }
#endif
                this->scheduler->lock();
                this->scheduler->removeAllJobs();
                this->scheduler->unlock();
                this->scheduler->stop();  // Finish current task. Must be called to finish pending saves.
                this->closeDocument();    // Must be done after all jobs has finished (Segfault on save/export)
                settings->save();
                g_application_quit(G_APPLICATION(gtkApp));
            }
        };

        this->close(std::move(afterClosed), true, allowCancel, vscodeAutoSave);
    };

    if (allowCancel && this->win && this->win->getPdfBoard()) {
        if (Control* pdfCtrl = this->win->getPdfBoard()->getControl();
            pdfCtrl && pdfCtrl->getUndoRedoHandler() && pdfCtrl->getUndoRedoHandler()->isChanged()) {
            enum { EXPORT_PDF = 1, DISCARD_PDF, CANCEL_QUIT };
            std::vector<SrbMsgBox::Button> buttons = {
                    {_("Export PDF"), EXPORT_PDF},
                    {_("Exit Without Exporting"), DISCARD_PDF},
                    {_("Cancel"), CANCEL_QUIT},
            };
            SrbMsgBox::askQuestion(getGtkWindow(),
                                   _("The side-by-side PDF document has unexported annotations."), "",
                                   std::move(buttons), [pdfCtrl, startMainClose](int response) mutable {
                                       if (response == EXPORT_PDF) {
                                           pdfCtrl->exportAsPdf();
                                       } else if (response == DISCARD_PDF) {
                                           startMainClose();
                                       }
                                   });
            return;
        }
    }

    startMainClose();
}

void Control::close(std::function<void(bool)> callback, const bool allowDestroy, const bool allowCancel,
                    const bool forceClose) {
    clearSelectionEndText();

    doc->lock_shared();
    auto const& file = doc->getEvMetadataFilename();
    doc->unlock_shared();
    metadata->storeMetadata(file, static_cast<int>(getCurrentPageNo()), zoom->getZoomReal());
    metadata->documentChanged();

    resetGeometryTool();

    bool safeToClose = forceClose || !undoRedo->isChanged();
    if (!safeToClose) {
        fs::path path = doc->getFilepath();
        const bool fileRemoved = !path.empty() && !fs::exists(path);
        const auto message = fileRemoved ? _("Document file was removed.") : _("This document is not saved yet.");
        const bool saveAs = fileRemoved || path.empty();
        const auto saveLabel = saveAs ? _("Save As...") : _("Save");

        enum { SAVE = 1, DISCARD, CANCEL };
        std::vector<SrbMsgBox::Button> buttons = {{saveLabel, SAVE}, {_("Discard"), DISCARD}};
        if (allowCancel) {
            buttons.emplace_back(_("Cancel"), CANCEL);
        }
        SrbMsgBox::askQuestion(getGtkWindow(), message, std::string(), std::move(buttons),
                               [ctrl = this, saveAs, allowDestroy, callback = std::move(callback)](int response) {
                                   auto execAfter = [allowDestroy, ctrl, cb = std::move(callback)](bool saved) {
                                       if (saved && allowDestroy) {
                                           ctrl->closeDocument();
                                       }
                                       cb(saved);
                                   };
                                   if (response == SAVE) {
                                       ctrl->saveImpl(saveAs, std::move(execAfter));
                                       return;
                                   }
                                   bool safeToClose = response == DISCARD;
                                   execAfter(safeToClose);
                               });
    } else {
        if (allowDestroy) {
            this->closeDocument();
        }
        callback(true);
    }
}

void Control::closeDocument() {
    this->undoRedo->clearContents();

    this->doc->lock();
    // FIXME: there could potentially be a data race if a job requires the old document but runs after it is closed
    this->doc->clearDocument(true);
    this->doc->unlock();

    if (navHistory) {
        navHistory->reset();
    }

    this->undoRedoChanged();
}

void Control::showAbout() {
    auto popup = srb::popup::PopupWindowWrapper<srb::popup::AboutDialog>(this->gladeSearchPath);
    popup.show(GTK_WINDOW(this->win->getWindow()));
}

void Control::scheduleStartupUpdateCheck() {
    if (this->secondaryWorkspace || !this->updateCheckService || this->startupUpdateTimeoutId != 0) {
        return;
    }
    this->startupUpdateTimeoutId = g_timeout_add(
            1500,
            +[](gpointer data) -> gboolean {
                auto* ctrl = static_cast<Control*>(data);
                ctrl->startupUpdateTimeoutId = 0;
                ctrl->checkForUpdates(false);
                return G_SOURCE_REMOVE;
            },
            this);
}

void Control::checkForUpdates(bool userInitiated) {
    if (this->secondaryWorkspace) {
        if (this->primaryControl) {
            this->primaryControl->checkForUpdates(userInitiated);
        }
        return;
    }
    if (!this->updateCheckService) {
        return;
    }

    auto token = this->updateCheckService->getAliveToken();
    this->updateCheckService->checkAsync(
            userInitiated, [this, token, userInitiated](srb::update::UpdateCheckResult result) {
                if (!token || !token->load() || this->win == nullptr) {
                    return;
                }

                if (result.status == srb::update::UpdateStatus::UpdateAvailable) {
                    this->win->showUpdateAvailableBanner(result);
                    return;
                }

                if (!userInitiated) {
                    return;
                }

                GtkWindow* gtkWin = this->getGtkWindow();
                if (result.status == srb::update::UpdateStatus::UpToDate ||
                    result.status == srb::update::UpdateStatus::SkippedPrereleaseOrDraft) {
                    SrbMsgBox::showMessageToUser(
                            gtkWin, _("Sersif Board is up to date"),
                            FS(_F("You are running the latest version ({1}).") % result.currentVersion),
                            GTK_MESSAGE_INFO);
                } else {
                    SrbMsgBox::showMessageToUser(
                            gtkWin, _("Update Check Failed"),
                            FS(_F("Could not check for updates: {1}") % result.errorMessage), GTK_MESSAGE_WARNING);
                }
            });
}

static void onGtkDemoShown(GObject* proc_object, GAsyncResult* res, gpointer) {
    gboolean success = g_subprocess_wait_finish(G_SUBPROCESS(proc_object), res, NULL);

    if (success) {
        g_message("Gtk demo run successfully!\n");
    } else {
        g_message("Something went wrong running the Gtk demo!\n");
    }
}

void Control::showGtkDemo() {
    std::string binary = "gtk3-demo";
#ifdef __APPLE__
    if (!srb::util::OwnedCString::assumeOwnership(g_find_program_in_path(binary.c_str()))) {
        // Try absolute path for binary
        auto path = Util::getExePath() / binary;

        binary = Util::toGFilename(path).c_str();
    }
#endif
    gchar* prog = g_find_program_in_path(binary.c_str());
    if (!prog) {
        SrbMsgBox::showErrorToUser(getGtkWindow(), "gtk3-demo was not found in path");
        return;
    }
    GError* err = nullptr;
    GSubprocess* process = g_subprocess_new(G_SUBPROCESS_FLAGS_NONE, &err, prog, nullptr);
    g_free(prog);

    if (err != nullptr) {
        std::string message =
                FS(_F("Creating Gtk demo subprocess failed: {1} (exit code: {2})") % err->message % err->code);
        SrbMsgBox::showErrorToUser(getGtkWindow(), message);
        g_error_free(err);
    }

    g_subprocess_wait_async(process, nullptr, reinterpret_cast<GAsyncReadyCallback>(onGtkDemoShown), nullptr);
}

auto Control::loadViewMode(ViewModeId mode) -> bool {
    if (!settings->loadViewMode(mode)) {
        return false;
    }
    this->win->setMenubarVisible(settings->isMenubarVisible());
    this->win->setToolbarVisible(settings->isToolbarVisible());
    this->win->setSidebarVisible(settings->isSidebarVisible());
    setFullscreen(settings->isFullscreen());
    return false;
}

void Control::clipboardCutCopyEnabled(bool enabled) {
    auto* db = getActionDatabase();
    if (db && isActiveWorkspace()) {
        db->enableAction(Action::CUT, enabled);
        db->enableAction(Action::COPY, enabled);
    }
}

void Control::clipboardPasteEnabled(bool enabled) {
    auto* db = getActionDatabase();
    if (db && isActiveWorkspace()) {
        db->enableAction(Action::PASTE, enabled);
    }
}

void Control::clipboardPasteText(string text) {
    auto t = std::make_unique<Text>();
    t->setText(std::move(text));
    t->setFont(settings->getFont());
    t->setColor(toolHandler->getTool(TOOL_TEXT).getColor());
    t->setAlignment(toolHandler->getTool(TOOL_TEXT).getTextAlignment());
    t->setJustify(toolHandler->getTool(TOOL_TEXT).getTextJustify());

    clipboardPaste(std::move(t));
}

void Control::clipboardPasteImage(GdkPixbuf* img) {
    auto image = std::make_unique<Image>();
    srb::util::GObjectSPtr<GdkPixbuf> pixbuf(gdk_pixbuf_apply_embedded_orientation(img), srb::util::adopt);

    gchar* pngBuffer = nullptr;
    gsize pngSize = 0;
    GError* saveErr = nullptr;
    if (gdk_pixbuf_save_to_buffer(pixbuf.get(), &pngBuffer, &pngSize, "png", &saveErr, nullptr)) {
        image->setImage(std::string(pngBuffer, pngSize));
        g_free(pngBuffer);
    } else {
        if (saveErr) {
            g_warning("Clipboard image PNG encode failed: %s", saveErr->message);
            g_error_free(saveErr);
        }
        return;
    }

    auto zoom100 = this->getZoomControl()->getZoom100Value();

    auto width = static_cast<double>(gdk_pixbuf_get_width(pixbuf.get())) / zoom100;
    auto height = static_cast<double>(gdk_pixbuf_get_height(pixbuf.get())) / zoom100;

    auto pageNr = getCurrentPageNo();
    if (pageNr == npos) {
        return;
    }

    this->doc->lock_shared();
    PageRef page = this->doc->getPage(pageNr);
    auto pageWidth = page->getWidth();
    auto pageHeight = page->getHeight();
    page.reset();  // No need to hold a ref to the page anymore
    this->doc->unlock_shared();

    // Size: 3/4 of the page size
    pageWidth = pageWidth * 3.0 / 4.0;
    pageHeight = pageHeight * 3.0 / 4.0;


    double scaling = 1;

    if (width > pageWidth) {
        scaling = pageWidth / width;
    }
    if (height > pageHeight) {
        scaling = std::min(scaling, pageHeight / height);
    }

    scaling /= zoom100;

    image->setTransformation(srb::util::Matrix::SCALING(scaling, scaling));

    clipboardPaste(std::move(image));
}

void Control::clipboardPasteImageAt(GdkPixbuf* img, size_t pageNr, double x, double y, double targetW, double targetH) {
    if (!img) {
        return;
    }
    auto image = std::make_unique<Image>();
    srb::util::GObjectSPtr<GdkPixbuf> pixbuf(gdk_pixbuf_apply_embedded_orientation(img), srb::util::adopt);

    gchar* pngBuffer = nullptr;
    gsize pngSize = 0;
    GError* saveErr = nullptr;
    if (gdk_pixbuf_save_to_buffer(pixbuf.get(), &pngBuffer, &pngSize, "png", &saveErr, nullptr)) {
        image->setImage(std::string(pngBuffer, pngSize));
        g_free(pngBuffer);
    } else {
        if (saveErr) {
            g_error_free(saveErr);
        }
        return;
    }

    auto* xv = getBoardView();
    SrbPageView* view = xv ? xv->getViewFor(pageNr) : nullptr;
    if (!view || pageNr >= this->doc->getPageCount()) {
        clipboardPasteImage(img);
        return;
    }

    double sx = std::max(0.05, targetW / std::max(1.0, static_cast<double>(gdk_pixbuf_get_width(pixbuf.get()))));
    double sy = std::max(0.05, targetH / std::max(1.0, static_cast<double>(gdk_pixbuf_get_height(pixbuf.get()))));
    image->setTransformation({sx, 0.0, 0.0, sy, {std::max(0.0, x), std::max(0.0, y)}});

    this->doc->lock_shared();
    PageRef page = this->doc->getPage(pageNr);
    Layer* layer = page->getSelectedLayer();
    this->doc->unlock_shared();

    undoRedo->addUndoAction(std::make_unique<InsertUndoAction>(page, layer, image.get()));
    auto sel = SelectionFactory::createFromFloatingElement(this, page, layer, view, std::move(image));
    xv->setSelection(sel.release());
}

void Control::clipboardPaste(ElementPtr e) {
    double x = 0;
    double y = 0;
    auto pageNr = getCurrentPageNo();
    if (pageNr == npos) {
        return;
    }

    auto* xv = getBoardView();
    SrbPageView* view = xv ? xv->getViewFor(pageNr) : nullptr;
    if (view == nullptr) {
        return;
    }

    this->doc->lock_shared();
    PageRef page = this->doc->getPage(pageNr);
    Layer* layer = page->getSelectedLayer();
    this->doc->unlock_shared();

    xv->getPasteTarget(x, y);

    const auto& box = e->getBoundingBox();

    x = std::max(0.0, x - box.width / 2);
    y = std::max(0.0, y - box.height / 2);

    e->move(x, y);

    undoRedo->addUndoAction(std::make_unique<InsertUndoAction>(page, layer, e.get()));
    auto sel = SelectionFactory::createFromFloatingElement(this, page, layer, view, std::move(e));

    xv->setSelection(sel.release());
}

void Control::clipboardPasteMultiple(std::vector<ElementPtr> elements) {
    if (elements.empty()) {
        return;
    }
    if (elements.size() == 1) {
        clipboardPaste(std::move(elements.front()));
        return;
    }
    auto pageNr = getCurrentPageNo();
    auto* xv = getBoardView();
    if (pageNr == npos || !xv) {
        return;
    }
    SrbPageView* view = xv->getViewFor(pageNr);
    if (view == nullptr) {
        return;
    }

    this->doc->lock_shared();
    PageRef page = this->doc->getPage(pageNr);
    Layer* layer = page->getSelectedLayer();
    this->doc->unlock_shared();

    double minX = std::numeric_limits<double>::max();
    double minY = std::numeric_limits<double>::max();
    double maxX = std::numeric_limits<double>::lowest();
    double maxY = std::numeric_limits<double>::lowest();
    for (const auto& el: elements) {
        const auto& box = el->getBoundingBox();
        minX = std::min(minX, box.x);
        minY = std::min(minY, box.y);
        maxX = std::max(maxX, box.x + box.width);
        maxY = std::max(maxY, box.y + box.height);
    }

    double tx = 0;
    double ty = 0;
    xv->getPasteTarget(tx, ty);
    double dx = std::max(0.0, tx - (maxX - minX) * 0.5) - minX;
    double dy = std::max(0.0, ty - (maxY - minY) * 0.5) - minY;

    auto addUndo = std::make_unique<AddUndoAction>(page, false);
    InsertionOrder order;
    order.reserve(elements.size());
    Element::Index idx = 0;
    for (auto& el: elements) {
        el->move(dx, dy);
        addUndo->addElement(layer, el.get(), layer->indexOf(el.get()));
        order.emplace_back(std::move(el), idx++);
    }
    undoRedo->addUndoAction(std::move(addUndo));

    auto [sel, bounds] = SelectionFactory::createFromFloatingElements(this, page, layer, view, std::move(order));
    page->fireRangeChanged(bounds);
    xv->setSelection(sel.release());
}

bool Control::openSecondaryPdf(const fs::path& filepath) {
    if (filepath.empty()) {
        return false;
    }
    clearSelectionEndText();
    return this->openPdfFile(filepath, /*attachToDocument=*/true, /*scrollToPage=*/0);
}

void Control::registerPluginToolButtons(ToolMenuHandler* toolMenuHandler) {
    pluginController->registerToolButtons(toolMenuHandler);
}

void Control::clipboardPasteBoard(ObjectInputStream& in) {
    auto pNr = getCurrentPageNo();
    if (pNr == npos && win != nullptr) {
        return;
    }

    this->doc->lock();
    PageRef page = this->doc->getPage(pNr);
    Layer* layer = page->getSelectedLayer();

    auto* xv = getBoardView();
    SrbPageView* view = xv ? xv->getViewFor(pNr) : nullptr;

    if (!view || !page) {
        this->doc->unlock();
        return;
    }

    auto selection = std::make_unique<EditSelection>(this, page, page->getSelectedLayer(), view);
    this->doc->unlock();

    try {
        ElementPtr element;
        std::string version = in.readString();
        if (version != PROJECT_STRING) {
            g_warning("Paste from Sersif Board Version %s to Sersif Board Version %s", version.c_str(), PROJECT_STRING);
        }

        selection->readSerialized(in);

        // document lock not needed anymore, because we don't change the document, we only change the selection

        int count = in.readInt();
        auto pasteAddUndoAction = std::make_unique<AddUndoAction>(page, false);
        // this will undo a group of elements that are inserted

        for (int i = 0; i < count; i++) {
            std::string name = in.getNextObjectName();
            element.reset();

            if (name == "Stroke") {
                element = std::make_unique<Stroke>();
            } else if (name == "Image") {
                element = std::make_unique<Image>();
            } else if (name == "TexImage") {
                element = std::make_unique<TexImage>();
            } else if (name == "Text") {
                element = std::make_unique<Text>();
            } else if (name == "Link") {
                element = std::make_unique<Link>();
            } else {
                throw InputStreamException(FS(FORMAT_STR("Get unknown object {1}") % name), __FILE__, __LINE__);
            }

            element->readSerialized(in);

            pasteAddUndoAction->addElement(layer, element.get(), layer->indexOf(element.get()));
            // Todo: unique_ptr
            selection->addElement(std::move(element), std::numeric_limits<Element::Index>::max());
        }
        undoRedo->addUndoAction(std::move(pasteAddUndoAction));

        double x = 0;
        double y = 0;
        // calculate x/y of paste target, see clipboardPaste(Element* e)
        xv->getPasteTarget(x, y);

        x = std::max(0.0, x - selection->getWidth() / 2);
        y = std::max(0.0, y - selection->getHeight() / 2);

        // calculate difference between current selection position and destination
        auto dx = x - selection->getXOnView();
        auto dy = y - selection->getYOnView();

        selection->moveSelection(dx, dy);
        // update all Elements (same procedure as moving a element selection by hand and releasing the mouse button)
        selection->mouseUp();

        xv->setSelection(selection.release());
    } catch (const std::exception& e) {
        g_warning("could not paste, Exception occurred: %s", e.what());
        Stacktrace::printStacktrace();
    }
}

void Control::moveSelectionToLayer(size_t layerNo) {
    PageRef currentP = getCurrentPage();
    if (layerNo >= currentP->getLayerCount()) {
        return;
    }
    auto* xv = getBoardView();
    auto selection = xv ? xv->getSelection() : nullptr;
    if (!selection || selection->hasLockedElements()) {
        return;
    }

    auto* oldLayer = currentP->getSelectedLayer();
    auto* newLayer = currentP->getLayers().at(layerNo);
    auto moveSelUndo = std::make_unique<MoveSelectionToLayerUndoAction>(currentP, getLayerController(), oldLayer,
                                                                        currentP->getSelectedLayerId() - 1, layerNo);
    for (const auto* e: selection->getElementsView()) {
        moveSelUndo->addElement(newLayer, e, newLayer->indexOf(e));
    }
    undoRedo->addUndoAction(std::move(moveSelUndo));

    getLayerController()->switchToLay(layerNo + 1, /*hideShow=*/false, /*clearSelection=*/false);
}

void Control::deleteSelection() {
    if (auto* xv = getBoardView()) {
        xv->deleteSelection();
    }
}

void Control::clearSelection() {
    if (auto* xv = getBoardView()) {
        xv->clearSelection();
    }
    if (this->win) {
        this->win->getPdfToolbox()->userCancelSelection();
    }
}

void Control::setClipboardHandlerSelection(EditSelection* selection) {
    if (this->clipboardHandler) {
        this->clipboardHandler->setSelection(selection);
    }
}

void Control::addChangedDocumentListener(DocumentListener* dl) { this->changedDocumentListeners.push_back(dl); }

void Control::removeChangedDocumentListener(DocumentListener* dl) { this->changedDocumentListeners.remove(dl); }

void Control::setCopyCutEnabled(bool enabled) { this->clipboardHandler->setCopyCutEnabled(enabled); }

void Control::setFill(bool fill) {
    EditSelection* sel = nullptr;
    if (auto* xv = getBoardView()) {
        sel = xv->getSelection();
    }

    if (sel) {
        undoRedo->addUndoAction(UndoActionPtr(
                sel->setFill(fill ? toolHandler->getPenFill() : -1, fill ? toolHandler->getHighlighterFill() : -1)));
    }
    toolHandler->setFillEnabled(fill);
}

void Control::setLineStyle(const string& style) {
    LineStyle stl = StrokeStyle::parseStyle(style);

    if (auto* xv = getBoardView(); xv && xv->getSelection()) {
        undoRedo->addUndoAction(xv->getSelection()->setLineStyle(stl));
    } else if (this->toolHandler->getActiveTool()->getToolType() != TOOL_PEN) {
        this->selectTool(TOOL_PEN);
    }
    this->toolHandler->setLineStyle(stl);
}

void Control::setEraserType(EraserType type) {
    if (type != ERASER_TYPE_NONE) {
        if (this->toolHandler->getActiveTool()->getToolType() != TOOL_ERASER) {
            this->selectTool(TOOL_ERASER);
        }
    }
    this->toolHandler->setEraserType(type);
}

void Control::setToolSize(ToolSize size) {
    EditSelection* sel = nullptr;
    if (auto* xv = getBoardView()) {
        sel = xv->getSelection();
    }

    if (sel) {
        undoRedo->addUndoAction(UndoActionPtr(sel->setSize(toolHandler->getToolThickness(TOOL_PEN)[size],
                                                           toolHandler->getToolThickness(TOOL_HIGHLIGHTER)[size],
                                                           toolHandler->getToolThickness(TOOL_ERASER)[size])));
    }
    this->toolHandler->setSize(size);
}

void Control::fontChanged(const SrbFont& font) {
    settings->setFont(font);

    if (auto* xv = getBoardView()) {
        if (EditSelection* sel = xv->getSelection(); sel) {
            undoRedo->addUndoAction(UndoActionPtr(sel->setFont(font)));
        }
    }

    if (TextEditor* editor = getTextEditor(); editor) {
        editor->setFont(font);
    }
}

/**
 * GETTER / SETTER
 */

auto Control::getUndoRedoHandler() const -> UndoRedoHandler* { return this->undoRedo; }

auto Control::getZoomControl() const -> ZoomControl* { return this->zoom; }

auto Control::getCursor() const -> SersifCursor* { return this->cursor; }

auto Control::getDocument() const -> Document* { return this->doc; }

auto Control::getToolHandler() const -> ToolHandler* { return this->toolHandler; }

auto Control::getScheduler() const -> SersifScheduler* { return this->scheduler; }

auto Control::getWindow() const -> MainWindow* { return this->win; }

auto Control::getGtkWindow() const -> GtkWindow* {
    return this->win ? GTK_WINDOW(this->win->getWindow()) : nullptr;
}

void Control::setRotationSnapping(bool enable) {
    settings->setSnapRotation(enable);
    this->actionDB->setActionState(Action::ROTATION_SNAPPING, enable);
}

void Control::setGridSnapping(bool enable) {
    settings->setSnapGrid(enable);
    this->actionDB->setActionState(Action::GRID_SNAPPING, enable);
}

auto Control::getTextEditor() -> TextEditor* {
    if (auto* xv = getBoardView()) {
        return xv->getTextEditor();
    }
    return nullptr;
}

auto Control::getGladeSearchPath() const -> GladeSearchpath* { return this->gladeSearchPath; }

auto Control::getSettings() const -> Settings* { return settings; }

auto Control::getScrollHandler() const -> ScrollHandler* { return this->scrollHandler; }

auto Control::getSidebar() const -> Sidebar* { return this->sidebar; }

auto Control::getSearchBar() const -> SearchBar* { return this->searchBar; }

auto Control::getAudioController() const -> AudioController* { return this->audioController.get(); }

auto Control::getPageTypes() const -> PageTypeHandler* { return this->pageTypes; }

auto Control::getPageBackgroundChangeController() const -> PageBackgroundChangeController* {
    return this->pageBackgroundChangeController.get();
}

auto Control::getLayerController() const -> LayerController* { return this->layerController; }

auto Control::getPluginController() const -> PluginController* { return this->pluginController; }

auto Control::getPalette() const -> const Palette& { return *(this->palette); }

auto Control::loadPaletteFromSettings() -> void {
    const auto palettePath = this->settings->getColorPaletteSetting();
    if (palettePath.empty()) {
        this->palette->load_default();
        return;
    }

    auto newPalette = std::make_unique<Palette>(palettePath);
    this->palette = std::move(newPalette);

    // If file does not exist there is no need to attempt parsing it
    if (!fs::exists(this->palette->getFilePath())) {
        this->palette->load_default();
        return;
    }

    try {
        this->palette->load();
    } catch (const std::exception& e) {
        this->palette->parseErrorDialog(e);
        this->palette->load_default();
    }
}

void Control::applyAdaptivePaletteForBoardColor(Color boardColor, bool forceSetDefaultInk) {
    if (!this->palette) {
        return;
    }

    const int r = static_cast<int>(boardColor.red);
    const int g = static_cast<int>(boardColor.green);
    const int b = static_cast<int>(boardColor.blue);
    const double lum = (0.299 * r + 0.587 * g + 0.114 * b) / 255.0;
    const bool isDark = lum < 0.52;

    std::vector<NamedColor> colors;
    colors.reserve(11);

    if (isDark) {
        const bool isGreenBoard = (g > r + 18) && (g >= b + 8);
        const bool isNavyBoard = (!isGreenBoard) && (b > r + 14) && (b >= g);
        const bool isChalkDustSlate =
                ((boardColor.red == 0x1cU && boardColor.green == 0x1eU && boardColor.blue == 0x22U) ||
                 (boardColor.red == 0x2eU && boardColor.green == 0x33U && boardColor.blue == 0x34U));
        if (isGreenBoard) {
            // Green Chalkboard (High-contrast chalk)
            colors.emplace_back(0, "Main Text — White Chalk", Color{0xFFFFFFFFU});
            colors.emplace_back(1, "Headings — Yellow Chalk", Color{0xFFFEF08AU});
            colors.emplace_back(2, "Subheadings — Ice Blue", Color{0xFF7DD3FCU});
            colors.emplace_back(3, "Formulas / Alert — Coral Pink", Color{0xFFFDA4AFU});
            colors.emplace_back(4, "Notes — Peach Orange", Color{0xFFFDBA74U});
            colors.emplace_back(5, "Definitions — Light Lilac", Color{0xFFDDD6FEU});
            colors.emplace_back(6, "Examples / Rules — Light Lime", Color{0xFFBEF264U});
            colors.emplace_back(7, "Grid / Secondary — Soft Ivory", Color{0xFFE2E8F0U});
            colors.emplace_back(8, "Light Cyan", Color{0xFF5EEAD4U});
            colors.emplace_back(9, "Pastel Rose", Color{0xFFF9A8D4U});
            colors.emplace_back(10, "Dark Ink", Color{0xFF0F172AU});
        } else if (isNavyBoard) {
            // Navy / Blue Chalkboard
            colors.emplace_back(0, "Main Text — Snow Chalk", Color{0xFFFFFFFFU});
            colors.emplace_back(1, "Headings — Warm Gold", Color{0xFFFCD34DU});
            colors.emplace_back(2, "Subheadings — Sky Blue", Color{0xFF38BDF8U});
            colors.emplace_back(3, "Formulas / Alert — Bright Coral", Color{0xFFFB7185U});
            colors.emplace_back(4, "Theorems / Examples — Light Mint", Color{0xFF6EE7B7U});
            colors.emplace_back(5, "Notes — Tangerine", Color{0xFFFDBA74U});
            colors.emplace_back(6, "Diagrams / Vectors — Lavender", Color{0xFFC4B5FDU});
            colors.emplace_back(7, "Grid / Secondary — Ice Silver", Color{0xFFE2E8F0U});
            colors.emplace_back(8, "Lemon Yellow", Color{0xFFFDE047U});
            colors.emplace_back(9, "Neon Pink", Color{0xFFF472B6U});
            colors.emplace_back(10, "Dark Ink", Color{0xFF0F172AU});
        } else if (isChalkDustSlate) {
            // Slate / Graphite Board (max contrast on gray chalk dust)
            colors.emplace_back(0, "Main Text — Pure Chalk", Color{0xFFFFFFFFU});
            colors.emplace_back(1, "Headings — Solar Yellow", Color{0xFFFDE047U});
            colors.emplace_back(2, "Subheadings — Azure Blue", Color{0xFF38BDF8U});
            colors.emplace_back(3, "Formulas / Alert — Salmon Pink", Color{0xFFFDA4AFU});
            colors.emplace_back(4, "Theorems / Examples — Bright Pistachio", Color{0xFF86EFACU});
            colors.emplace_back(5, "Notes / Steps — Bright Peach", Color{0xFFFDBA74U});
            colors.emplace_back(6, "Diagrams / Guides — Pastel Iris", Color{0xFFDDD6FEU});
            colors.emplace_back(7, "Secondary Notes — Pearl White", Color{0xFFF1F5F9U});
            colors.emplace_back(8, "Chalk Turquoise", Color{0xFF5EEAD4U});
            colors.emplace_back(9, "Chalk Rose", Color{0xFFF9A8D4U});
            colors.emplace_back(10, "Deep Black", Color{0xFF0F172AU});
        } else {
            // Blackboard (Solid Black / Dark)
            colors.emplace_back(0, "Main Text — Chalk White", Color{0xFFF8FAFCU});
            colors.emplace_back(1, "Headings — Bright Gold", Color{0xFFFACC15U});
            colors.emplace_back(2, "Subheadings — Neon Sky Blue", Color{0xFF38BDF8U});
            colors.emplace_back(3, "Formulas / Alert — Coral Red", Color{0xFFFB7185U});
            colors.emplace_back(4, "Theorems / Examples — Mint Green", Color{0xFF4ADE80U});
            colors.emplace_back(5, "Notes / Steps — Amber Orange", Color{0xFFFB923CU});
            colors.emplace_back(6, "Diagrams / Guides — Neon Lavender", Color{0xFFC084FCU});
            colors.emplace_back(7, "Secondary Notes — Pearl Gray", Color{0xFFCBD5E1U});
            colors.emplace_back(8, "Bright Turquoise", Color{0xFF2DD4BFU});
            colors.emplace_back(9, "Neon Pink", Color{0xFFF472B6U});
            colors.emplace_back(10, "Black", Color{0xFF0F172AU});
        }
    } else {
        // Light Boards / Paper Notebooks (White, Cream, Rose, Sky Blue, Mint, Lavender)
        const bool isMintTint = (g > r + 10) && (g >= b + 4);
        const bool isSkyTint = (b > r + 12) && (b > g);
        const bool isRoseTint = (r > g + 10) && (r > b);
        const bool isCreamTint = (r > 235 && g > 225 && b < 215);
        const bool isLavenderTint = (r > g + 8 && b > g + 16);

        const Color titleRed = isRoseTint ? Color{0xFF9F1239U} : Color{0xFFBE123CU};
        const Color subBlue = isSkyTint ? Color{0xFF1E3A8AU} : Color{0xFF1D4ED8U};
        const Color exampleGreen = isMintTint ? Color{0xFF0F766EU} : Color{0xFF047857U};
        const Color noteOrange = isCreamTint ? Color{0xFFC2410CU} : Color{0xFFEA580CU};
        const Color demoViolet = isLavenderTint ? Color{0xFF5B21B6U} : Color{0xFF6D28D9U};

        colors.emplace_back(0, "Main Text — Black Ink", Color{0xFF0F172AU});
        colors.emplace_back(1, "Headings — Crimson Red", titleRed);
        colors.emplace_back(2, "Subheadings — Royal Blue", subBlue);
        colors.emplace_back(3, "Theorems / Examples — Emerald Green", exampleGreen);
        colors.emplace_back(4, "Notes / Callouts — Burnt Orange", noteOrange);
        colors.emplace_back(5, "Proofs — Royal Violet", demoViolet);
        colors.emplace_back(6, "Axes / Graphs — Deep Cyan", Color{0xFF0369A1U});
        colors.emplace_back(7, "Grid / Secondary — Slate Gray", Color{0xFF475569U});
        colors.emplace_back(8, "Gold Highlight", Color{0xFFCA8A04U});
        colors.emplace_back(9, "Academic Rose", Color{0xFFDB2777U});
        colors.emplace_back(10, "Correction White", Color{0xFFFFFFFFU});
    }

    this->palette->loadFromColors(std::move(colors));

    if (this->win && this->win->getToolMenuHandler()) {
        this->win->getToolMenuHandler()->updateColorToolItems(*(this->palette));
    }

    if (auto* th = this->getToolHandler()) {
        const Color curPenCol = th->getTool(TOOL_PEN).getColor();
        const double curLum = (0.299 * curPenCol.red + 0.587 * curPenCol.green + 0.114 * curPenCol.blue) / 255.0;
        const bool curPenIsDark = (curLum < 0.52);
        const bool mismatchContrast = (isDark && curPenIsDark) || (!isDark && !curPenIsDark);
        const bool isUnmappedStockPen = ((uint32_t(curPenCol) & 0x00FFFFFFU) == 0x003333ccU);
        if (forceSetDefaultInk || mismatchContrast || isUnmappedStockPen) {
            const Color primaryInk = this->palette->getColorAt(0).getColor();
            th->getTool(TOOL_PEN).setColor(primaryInk);
            th->getTool(TOOL_TEXT).setColor(primaryInk);
            if (th->getToolType() == TOOL_PEN || th->getToolType() == TOOL_TEXT) {
                th->setColor(primaryInk, false);
            }
        }
        this->toolColorChanged();
    }
}

void Control::syncAdaptivePaletteToCurrentPage() {
    if (auto curPage = this->getCurrentPage()) {
        const Color boardCol = curPage->getBackgroundType().isSpecial() ? Color{0xFFFFFFU} : curPage->getBackgroundColor();
        this->applyAdaptivePaletteForBoardColor(boardCol, false);
    } else {
        this->applyAdaptivePaletteForBoardColor(Color{0xFFFFFFU}, false);
    }
}

auto Control::getExtensionService() const -> srb::ext::SersifExtensionService* {
    if (this->secondaryWorkspace && this->primaryControl) {
        return this->primaryControl->getExtensionService();
    }
    return this->extensionService.get();
}

auto Control::getMarketplaceClient() const -> srb::ext::MarketplaceClient* {
    if (this->secondaryWorkspace && this->primaryControl) {
        return this->primaryControl->getMarketplaceClient();
    }
    return this->marketplaceClient.get();
}

auto Control::getExtensionInstaller() const -> srb::ext::ExtensionInstaller* {
    if (this->secondaryWorkspace && this->primaryControl) {
        return this->primaryControl->getExtensionInstaller();
    }
    return this->extensionInstaller.get();
}
