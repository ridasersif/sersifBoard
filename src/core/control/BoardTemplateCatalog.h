/*
 * Sersif Board
 *
 * Canonical catalog of board templates for the New Board & Templates Hub
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "model/PageType.h"
#include "util/Color.h"

struct BoardTemplateSpec {
    std::string id;
    std::string title;
    std::string subtitle;
    PageTypeFormat format{PageTypeFormat::Plain};
    std::string config;
    Color backgroundColor{0xffffffU};
    Color defaultPenColor{0x0f172aU};
    Color previewAccent{0x0284c7U};
};

class BoardTemplateCatalog {
public:
    static const std::vector<BoardTemplateSpec>& getDefaultTemplates();
    static std::optional<BoardTemplateSpec> findById(std::string_view id);
};
