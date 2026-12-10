/*
 * Sersif Board
 *
 * PDF Action Abstraction Interface
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <string>  // for string
#include <memory>
#include <vector>

#include "model/LinkDestination.h"  // for SrbLinkDest


class SrbPdfAction {
public:
    SrbPdfAction();
    virtual ~SrbPdfAction();

public:
    virtual std::shared_ptr<const LinkDestination> getDestination() = 0;
    virtual std::string getTitle() = 0;

private:
};
