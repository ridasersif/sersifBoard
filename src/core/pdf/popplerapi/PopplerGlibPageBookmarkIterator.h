/*
 * Sersif Board
 *
 * PDF Bookmark iterator interface
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <poppler.h>  // for PopplerDocument, Popple...

#include "pdf/base/SrbPdfBookmarkIterator.h"  // for SrbPdfBookmarkIterator

class SrbPdfAction;


class PopplerGlibPageBookmarkIterator: public SrbPdfBookmarkIterator {
public:
    PopplerGlibPageBookmarkIterator(PopplerIndexIter* iter, PopplerDocument* document);
    ~PopplerGlibPageBookmarkIterator() override;

public:
    bool next() override;
    bool isOpen() override;
    SrbPdfBookmarkIterator* getChildIter() override;
    SrbPdfAction* getAction() override;

private:
    PopplerIndexIter* iter;
    PopplerDocument* document;
};
