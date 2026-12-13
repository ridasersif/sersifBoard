/*
 * Sersif Board
 *
 * Helper functions to add filters to GtkFileChooserDialogs
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <array>

#include <gtk/gtk.h>

#include "util/i18n.h"

namespace srb {
struct FileType {
    const char* extension;
    const char* mimetype;
    const char* description;
};

/// The filetypes we may save or export to, in SaveFileDialogs
namespace FileTypes {
// Use N_ for the descriptions so it is send to translators (but still constexpr)
constexpr FileType PDF = {"pdf", "application/pdf", N_("PDF files")};
constexpr FileType SRB = {"srb", "application/x-srb", N_("Sersif Board files")};
constexpr FileType SRBT = {"srbt", "application/x-srbt", N_("Sersif Board template")};
constexpr FileType SVG = {"svg", "image/svg+xml", N_("SVG graphics")};
constexpr FileType PNG = {"png", "image/png", N_("PNG graphics")};
constexpr FileType ZIP = {"zip", "application/zip", N_("ZIP archive")};
};  // namespace FileTypes
void addFilterForFile(GtkFileChooser* fc, const FileType& f);

inline void addFilterPdf(GtkFileChooser* fc) { addFilterForFile(fc, FileTypes::PDF); }
inline void addFilterSrb(GtkFileChooser* fc) { addFilterForFile(fc, FileTypes::SRB); }
inline void addFilterSrbt(GtkFileChooser* fc) { addFilterForFile(fc, FileTypes::SRBT); }
inline void addFilterSvg(GtkFileChooser* fc) { addFilterForFile(fc, FileTypes::SVG); }
inline void addFilterPng(GtkFileChooser* fc) { addFilterForFile(fc, FileTypes::PNG); }

void addFilterAllFiles(GtkFileChooser* fc);
void addFilterSupported(GtkFileChooser* fc);
void addFilterImages(GtkFileChooser* fc);  ///< All images supported by GdkPixbuf
void addFilterTex(GtkFileChooser* fc);
};  // namespace srb
