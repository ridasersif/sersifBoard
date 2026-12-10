/*
 * Sersif Board
 *
 * Poppler GLib Implementation
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <cstddef>  // for size_t
#include <memory>
#include <mutex>
#include <string>  // for string

#include <glib.h>     // for GError, gpointer, gsize
#include <poppler.h>  // for PopplerDocument

#include "pdf/base/SrbPdfDocumentInterface.h"  // for SrbPdfDocumentInterface
#include "pdf/base/SrbPdfPage.h"               // for SrbPdfPageSPtr

#include "filesystem.h"  // for path

class SrbPdfBookmarkIterator;

class PopplerGlibDocument: public SrbPdfDocumentInterface {
public:
    PopplerGlibDocument();
    PopplerGlibDocument(const PopplerGlibDocument& doc);
    ~PopplerGlibDocument() override;

public:
    void assign(SrbPdfDocumentInterface* doc) override;
    bool equals(SrbPdfDocumentInterface* doc) const override;

public:
    bool save(fs::path const& filepath, GError** error) const override;
    bool load(fs::path const& filepath, std::string password, GError** error) override;
    bool load(std::unique_ptr<std::string> data, std::string password, GError** error) override;
    bool isLoaded() const override;
    void reset() override;

    SrbPdfPageSPtr getPage(size_t page) const override;
    size_t getPageCount() const override;
    SrbPdfBookmarkIterator* getContentsIter() const override;
    auto cloneForWorker() const -> std::unique_ptr<SrbPdfDocumentInterface> override;

private:
    PopplerDocument* document = nullptr;
    std::shared_ptr<std::mutex> mutex;
    fs::path sourcePath;
    std::shared_ptr<const std::string> sourceBytes;
    std::string sourcePassword;
};
