/*
 * Sersif Board
 *
 * RAII wrappers for C library classes
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <memory>

#include <gtk/gtk.h>

namespace srb::util {

inline namespace raii {
namespace specialization {
struct GtkPaperSizeDeleter {
    void operator()(GtkPaperSize* ps) {
        if (ps) {
            gtk_paper_size_free(ps);
        }
    }
};
};  // namespace specialization
using GtkPaperSizeUPtr = std::unique_ptr<GtkPaperSize, specialization::GtkPaperSizeDeleter>;


};  // namespace raii
};  // namespace srb::util