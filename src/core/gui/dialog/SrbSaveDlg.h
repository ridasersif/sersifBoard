/*
 * Sersif Board
 *
 * GTK Save/Export dialog to select destination file
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <optional>

#include <gtk/gtk.h>  // for GtkWindow

#include "util/move_only_function.h"
#include "util/raii/GtkWindowUPtr.h"

#include "FileChooserFiltersHelper.h"
#include "filesystem.h"  // for path

class Settings;

namespace srb {
/// Helper class, for a single dialog
class SaveExportDialog {
public:
    /**
     * Shows a save file dialog. The callback is called with std::nullopt if no path were selected
     */
    static void showSaveFileDialog(GtkWindow* parent, Settings* settings, fs::path suggestedPath,
                                   srb::util::move_only_function<void(std::optional<fs::path>)> callback);
    /**
     * Shows an save file dialog for exporting. The callback is called with std::nullopt if no path were selected
     */
    static void showExportFileDialog(GtkWindow* parent, Settings* settings, fs::path suggestedPath,
                                     const FileType& filetype,
                                     srb::util::move_only_function<void(std::optional<fs::path>)> callback);

    /**
     * Creates a save or export file dialog. The callback is called with std::nullopt if no path were selected
     * @param callback(path)
     */
    SaveExportDialog(Settings* settings, fs::path suggestedPath, const char* windowTitle, const char* buttonLabel,
                     const FileType& filetype, srb::util::move_only_function<void(std::optional<fs::path>)> callback);
    SaveExportDialog(Settings* settings, fs::path suggestedPath, const char* windowTitle, const char* buttonLabel,
                     srb::util::move_only_function<void(std::optional<fs::path>)> callback);
    ~SaveExportDialog() = default;

    inline GtkNativeDialog* getNativeDialog() const { return window.get(); }
    inline GtkFileChooser* getFileChooser() const { return GTK_FILE_CHOOSER(window.get()); }

private:
    /// Closes the dialog and calls the callback on `path`
    void close(std::optional<fs::path> path);

    srb::util::GtkNativeDialogUPtr window;
    srb::util::move_only_function<void(std::optional<fs::path>)> callback;
    gulong signalId{};
};
};  // namespace srb
