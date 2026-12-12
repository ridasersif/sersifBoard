/*
 * Sersif Board
 *
 * Document listener
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <cstddef>  // for size_t

#include "DocumentChangeType.h"  // for DocumentChangeType

class DocumentHandler;

class DocumentListener {
public:
    DocumentListener();
    virtual ~DocumentListener();

public:
    void registerListener(DocumentHandler* handler);
    void unregisterListener();

    virtual void documentChanged(DocumentChangeType type);
    virtual void pageSizeChanged(size_t page);
    virtual void pageChanged(size_t page);
    virtual void pageInserted(size_t page);
    virtual void pageDeleted(size_t page);
    virtual void pageSelected(size_t page);

private:
    DocumentHandler* handler = nullptr;
};
