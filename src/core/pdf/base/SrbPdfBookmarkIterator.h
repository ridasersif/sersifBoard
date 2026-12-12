/*
 * Sersif Board
 *
 * PDF Bookmark iterator interface
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once


class SrbPdfAction;

class SrbPdfBookmarkIterator {
public:
    SrbPdfBookmarkIterator();
    virtual ~SrbPdfBookmarkIterator();

public:
    virtual bool next() = 0;
    virtual bool isOpen() = 0;
    virtual SrbPdfBookmarkIterator* getChildIter() = 0;
    virtual SrbPdfAction* getAction() = 0;

private:
};
