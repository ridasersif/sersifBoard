/*
 * Sersif Board
 *
 * PDF Document Container Interface
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstddef>  // for size_t
#include <memory>   // for unique_ptr
#include <string>   // for string

#include <glib.h>  // for GError, gpointer, gsize

#include "SrbPdfPage.h"  // for SrbPdfPageSPtr
#include "filesystem.h"  // for path

class SrbPdfBookmarkIterator;

class SrbPdfDocumentInterface {
public:
    SrbPdfDocumentInterface();
    virtual ~SrbPdfDocumentInterface();

public:
    virtual void assign(SrbPdfDocumentInterface* doc) = 0;
    virtual bool equals(SrbPdfDocumentInterface* doc) const = 0;

public:
    virtual bool save(fs::path const& file, GError** error) const = 0;
    virtual bool load(fs::path const& file, std::string password, GError** error) = 0;
    virtual bool load(std::unique_ptr<std::string> data, std::string password, GError** error) = 0;
    virtual bool isLoaded() const = 0;
    virtual void reset() = 0;

    virtual SrbPdfPageSPtr getPage(size_t page) const = 0;
    virtual size_t getPageCount() const = 0;
    virtual SrbPdfBookmarkIterator* getContentsIter() const = 0;
    virtual auto cloneForWorker() const -> std::unique_ptr<SrbPdfDocumentInterface> = 0;

private:
};
