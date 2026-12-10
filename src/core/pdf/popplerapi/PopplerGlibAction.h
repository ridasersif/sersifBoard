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

#include <memory>  // for shared_ptr
#include <string>  // for string

#include <poppler.h>  // for PopplerAction, PopplerDocument

#include "pdf/base/SrbPdfAction.h"  // for SrbPdfAction
#include "util/raii/GObjectSPtr.h"  // for GObjectSPtr

class LinkDestination;


class PopplerGlibAction: public SrbPdfAction {
public:
    PopplerGlibAction(PopplerAction* action, PopplerDocument* document);
    ~PopplerGlibAction() override;

public:
    virtual std::shared_ptr<const LinkDestination> getDestination() override;
    virtual std::string getTitle() override;

private:
    virtual std::shared_ptr<const LinkDestination> getDestination(PopplerAction* action);
    void linkFromDest(LinkDestination& link, PopplerDest* pDest);

private:
    srb::util::raii::GObjectSPtr<PopplerDocument> document;
    std::shared_ptr<const LinkDestination> destination;
    std::string title;
};
