/*
 * Sersif Board
 *
 * Sidebar preview layout
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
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
