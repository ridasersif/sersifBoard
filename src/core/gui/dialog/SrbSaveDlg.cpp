#include "SrbSaveDlg.h"

#include <optional>

#include "control/settings/Settings.h"
#include "util/PathUtil.h"            // for fromGFile, toGFile
#include "util/PopupWindowWrapper.h"  // for PopupWindowWrapper
#include "util/Util.h"
#include "util/SrbMsgBox.h"
#include "util/gtk4_helper.h"         // for gtk_file_chooser_set_current_folder
#include "util/i18n.h"                // for _
#include "util/raii/GObjectSPtr.h"    // for GObjectSPtr
#include "util/raii/GtkWindowUPtr.h"  // for GtkWindowUPtr

#include "FileChooserFiltersHelper.h"

static GtkNativeDialog* makeWindow(Settings* settings, fs::path suggestedPath, const char* windowTitle,
                                   const char* buttonLabel) {
    auto* dialog =
            gtk_file_chooser_native_new(windowTitle, nullptr, GTK_FILE_CHOOSER_ACTION_SAVE, buttonLabel, _("_Cancel"));

#if GTK_MAJOR_VERSION == 3
    // On GTK4, this is enabled by default and can no longer be configured.
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dialog), true);
#endif

    if (!suggestedPath.empty()) {
        gtk_file_chooser_set_current_folder(GTK_FILE_CHOOSER(dialog), Util::toGFile(suggestedPath.parent_path()).get(),
                                            nullptr);
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog),
                                          Util::toGFilename(suggestedPath.filename()).c_str());
    }
    if (settings) {
        gtk_file_chooser_add_shortcut_folder(GTK_FILE_CHOOSER(dialog), Util::toGFile(settings->getLastOpenPath()).get(),
                                             nullptr);
    }

    return GTK_NATIVE_DIALOG(dialog);
}

srb::SaveExportDialog::SaveExportDialog(Settings* settings, fs::path suggestedPath, const char* windowTitle,
                                        const char* buttonLabel,
                                        srb::util::move_only_function<void(std::optional<fs::path>)> callback):
        window(makeWindow(settings, std::move(suggestedPath), windowTitle, buttonLabel)),
        callback(std::move(callback)) {
    this->signalId = g_signal_connect(
            window.get(), "response", G_CALLBACK(+[](GtkNativeDialog* win, int response, gpointer data) {
                auto* self = static_cast<SaveExportDialog*>(data);
                auto* fc = GTK_FILE_CHOOSER(win);
                if (response == GTK_RESPONSE_ACCEPT) {
                    auto file = Util::fromGFile(
                            srb::util::GObjectSPtr<GFile>(gtk_file_chooser_get_file(fc), srb::util::adopt).get());
                    self->callback(file);
                } else {
                    self->callback(std::nullopt);
                }
                delete self;
            }),
            this);
}

srb::SaveExportDialog::SaveExportDialog(Settings* settings, fs::path suggestedPath, const char* windowTitle,
                                        const char* buttonLabel, const FileType& filetype,
                                        srb::util::move_only_function<void(std::optional<fs::path>)> callback):
        SaveExportDialog(settings, suggestedPath.replace_extension(filetype.extension), windowTitle, buttonLabel,
                         std::move(callback)) {
    srb::addFilterForFile(getFileChooser(), filetype);
}

void srb::SaveExportDialog::showSaveFileDialog(GtkWindow* parent, Settings* settings, fs::path suggestedPath,
                                               srb::util::move_only_function<void(std::optional<fs::path>)> callback) {
    auto popup = srb::popup::PopupWindowWrapper<SaveExportDialog>(settings, std::move(suggestedPath), _("Save File"),
                                                                  _("Save"), srb::FileTypes::SRB, std::move(callback));
    popup.showNative(parent);
}

void srb::SaveExportDialog::showExportFileDialog(
        GtkWindow* parent, Settings* settings, fs::path suggestedPath, const FileType& filetype,
        srb::util::move_only_function<void(std::optional<fs::path>)> callback) {
    auto popup = srb::popup::PopupWindowWrapper<SaveExportDialog>(settings, std::move(suggestedPath), _("Export File"),
                                                                  _("Export"), filetype, std::move(callback));
    popup.showNative(parent);
}
