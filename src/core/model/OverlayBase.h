/*
 * Sersif Board
 *
 *
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

/**
 * Empty base class for overlays: anything that is drawn over a document, but not in the document
 *  (e.g. active tools, selections, search results highlighting...).
 *
 * This class is only used for pointer comparison.
 */
class OverlayBase {
public:
    virtual ~OverlayBase() = default;
};
