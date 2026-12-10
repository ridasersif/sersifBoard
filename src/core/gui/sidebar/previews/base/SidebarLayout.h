/*
 * Sersif Board
 *
 * Sidebar preview layout
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

class SidebarPreviewBase;

class SidebarLayout {
public:
    SidebarLayout() = delete;
    ~SidebarLayout() = delete;

public:
    /**
     * Layouts the sidebar
     */
    static void layout(SidebarPreviewBase* sidebar);

private:
};
