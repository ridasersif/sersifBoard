/*
 * Sersif Board
 *
 * Prints a document
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <cstddef>  // for size_t

#include <gtk/gtk.h>  // for GtkWindow

class Document;

namespace PrintHandler {
void print(Document* doc, size_t currentPage, GtkWindow* parent);
}
