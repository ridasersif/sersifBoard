/*
 * Sersif Board
 *
 * PDF Bookmark iterator interface
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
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
