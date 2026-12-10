#include "AutosaveJob.h"

#include <glib.h>  // for g_message, g_warning

#include "control/Control.h"              // for Control
#include "control/jobs/Job.h"             // for JOB_TYPE_AUTOSAVE, JobType
#include "control/settings/Settings.h"    // for Settings
#include "control/srbfile/SaveHandler.h"  // for SaveHandler
#include "model/Document.h"               // for Document
#include "undo/UndoRedoHandler.h"         // for UndoRedoHandler
#include "util/PathUtil.h"                // for clearExtensions, getAutosav...
#include "util/Util.h"                    // for execInUiThread
#include "util/SrbMsgBox.h"               // for SrbMsgBox
#include "util/i18n.h"                    // for FS, _F

#include "filesystem.h"  // for path

namespace {
class AutosaveSaveHandler final: public SaveHandler {
public:
    bool hasBackgroundImageUpdates() const { return !this->backgroundImages.empty(); }
};
}  // namespace

AutosaveJob::AutosaveJob(Control* control): control(control) {}

AutosaveJob::~AutosaveJob() = default;

void AutosaveJob::afterRun() {
    std::string msg = FS(_F("Error while autosaving: {1}") % this->error);
    SrbMsgBox::showErrorToUser(control->getGtkWindow(), msg);
}

void AutosaveJob::run() {
    AutosaveSaveHandler handler;

    control->getUndoRedoHandler()->documentAutosaved();

    Document* doc = control->getDocument();
    const bool vscodeAutoSave = control->getSettings() && control->getSettings()->isSersifVscodeAutoSave();

    doc->lock_shared();
    auto docPath = doc->getFilepath();
    fs::path draftPath = control->getActiveDraftSessionPath();
    fs::path filepath = !docPath.empty() ? docPath : draftPath;

    const bool directWorkspaceTarget = vscodeAutoSave && !filepath.empty();
    if (!directWorkspaceTarget) {
        if (docPath.empty()) {
            filepath = Util::getAutosaveFilepath();
        } else {
            filepath = docPath;
            filepath.replace_filename(fs::path(".") += filepath.filename());
        }
        Util::clearExtensions(filepath);
        filepath += ".autosave.srb";
    } else if (filepath.has_parent_path()) {
        std::error_code ec;
        fs::create_directories(filepath.parent_path(), ec);
    }

    handler.prepareSave(doc, filepath);
    doc->unlock_shared();

    g_message("%s", FS(_F("Autosaving to {1}") % filepath.string()).c_str());

    fs::path tempfile = filepath;
    tempfile += u8"~";
    handler.saveTo(tempfile);

    if (handler.hasBackgroundImageUpdates()) {
        doc->lock();
        handler.updateDocumentInfo(doc);
        doc->unlock();
    }

    this->error = handler.getErrorMessage();
    if (!this->error.empty()) {
        std::error_code ec;
        fs::remove(tempfile, ec);
        callAfterRun();
    } else {
        try {
            if (fs::exists(filepath)) {
                fs::path swaptmpfile = filepath;
                swaptmpfile += u8".swap";
                Util::safeRenameFile(filepath, swaptmpfile);
                Util::safeRenameFile(tempfile, filepath);
                // All went well, we can delete the old autosave file
                fs::remove(swaptmpfile);
            } else {
                Util::safeRenameFile(tempfile, filepath);
            }
            if (directWorkspaceTarget) {
                Control* ctrl = this->control;
                Util::execInUiThread([ctrl, filepath]() { ctrl->onVscodeAutosaveDone(filepath); });
            } else {
                control->setLastAutosaveFile(filepath);
            }
        } catch (const fs::filesystem_error& e) {
            auto fmtstr = _F("Could not rename autosave file from \"{1}\" to \"{2}\": {3}");
            this->error = FS(fmtstr % tempfile.u8string() % filepath.u8string() % e.what());
        }
    }
}

auto AutosaveJob::getType() -> JobType { return JOB_TYPE_AUTOSAVE; }
