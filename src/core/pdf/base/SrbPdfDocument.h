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
#include <string>   // for string
#include <optional>
#include <string>
#include <vector>

#include <glib.h>  // for GError, gpointer, gsize

#include "SrbPdfDocumentInterface.h"  // for SrbPdfDocumentInterface
#include "SrbPdfPage.h"               // for SrbPdfPageSPtr
#include "filesystem.h"               // for path

class SrbPdfBookmarkIterator;


class SrbPdfDocument: SrbPdfDocumentInterface {
public:
    SrbPdfDocument();
    SrbPdfDocument(const SrbPdfDocument& doc);
    ~SrbPdfDocument() override;

public:
    SrbPdfDocument& operator=(const SrbPdfDocument& doc);
    bool operator==(SrbPdfDocument& doc) const;
    void assign(SrbPdfDocumentInterface* doc) override;
    bool equals(SrbPdfDocumentInterface* doc) const override;

public:
    bool save(fs::path const& file, GError** error) const override;
    bool load(fs::path const& file, std::string password, GError** error) override;
    bool load(std::unique_ptr<std::string> data, std::string password, GError** error) override;
    bool isLoaded() const override;
    void reset() override;

    SrbPdfPageSPtr getPage(size_t page) const override;
    size_t getPageCount() const override;
    SrbPdfBookmarkIterator* getContentsIter() const override;

private:
    SrbPdfDocumentInterface* doc;
};
