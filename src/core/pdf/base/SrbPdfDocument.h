/*
 * Sersif Board
 *
 * PDF Document Container
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstddef>  // for size_t
#include <memory>   // for unique_ptr
#include <optional>
#include <string>   // for string
#include <vector>

#include <glib.h>  // for GError, gpointer, gsize

#include "SrbPdfDocumentInterface.h"  // for SrbPdfDocumentInterface
#include "SrbPdfPage.h"               // for SrbPdfPageSPtr
#include "filesystem.h"               // for path

class SrbPdfBookmarkIterator;


class SrbPdfDocument {
public:
    SrbPdfDocument();
    SrbPdfDocument(const SrbPdfDocument& doc);
    SrbPdfDocument(SrbPdfDocument&& doc) noexcept;
    ~SrbPdfDocument();

public:
    SrbPdfDocument& operator=(const SrbPdfDocument& doc);
    SrbPdfDocument& operator=(SrbPdfDocument&& doc) noexcept;
    bool operator==(SrbPdfDocument& doc) const;
    void assign(SrbPdfDocumentInterface* doc);
    bool equals(SrbPdfDocumentInterface* doc) const;

public:
    bool save(fs::path const& file, GError** error) const;
    bool load(fs::path const& file, std::string password, GError** error);
    bool load(std::unique_ptr<std::string> data, std::string password, GError** error);
    bool isLoaded() const;
    void reset();

    SrbPdfPageSPtr getPage(size_t page) const;
    size_t getPageCount() const;
    SrbPdfBookmarkIterator* getContentsIter() const;

    /**
     * @brief Create an independent worker-thread document instance backed by its own PopplerDocument* and mutex.
     */
    SrbPdfDocument cloneForWorker() const;

private:
    explicit SrbPdfDocument(std::unique_ptr<SrbPdfDocumentInterface> impl);

    SrbPdfDocumentInterface* doc;
};
