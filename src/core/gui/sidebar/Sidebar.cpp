#include "Sidebar.h"

#include <cstdint>  // for int64_t
#include <memory>   // for std::make_unique and std::make_shared
#include <string>   // for string

#include <config-features.h>
#include <gdk/gdk.h>      // for gdk_display_get...
#include <glib-object.h>  // for G_CALLBACK, g_s...
#include <gtk/gtk.h>      // for gtk_toggle_tool_button_new...

#include "control/Control.h"                         // for Control
#include "control/settings/Settings.h"               // for Settings
#include "gui/GladeGui.h"                            // for GladeGui
#include "gui/sidebar/AbstractSidebarPage.h"         // for AbstractSidebar...
#include "gui/sidebar/SersifExtensionsSidebarPage.h" // for SersifExtensionsSidebarPage
#include "gui/sidebar/SersifGitSidebarPage.h"        // for SersifGitSidebarPage
#include "gui/sidebar/SersifProjectsSidebarPage.h"   // for SersifProjectsS...
#include "gui/sidebar/indextree/SidebarIndexPage.h"  // for SidebarIndexPage
#include "model/Document.h"                          // for Document
#include "model/XojPage.h"                           // for XojPage
#include "pdf/base/XojPdfPage.h"                     // for XojPdfPageSPtr
#include "previews/layer/SidebarPreviewLayers.h"     // for SidebarPreviewL...
#include "previews/page/SidebarPreviewPages.h"       // for SidebarPreviewP...
#include "util/Util.h"                               // for npos
#include "util/glib_casts.h"                         // for closure_notify_cb
#include "util/gtk4_helper.h"                        //
#include "util/i18n.h"                               // for _, FC, _F

Sidebar::Sidebar(GladeGui* gui, Control* control): control(control) {
    this->tbSelectTab = GTK_BOX(gui->get("bxSidebarTopActions"));
    if (this->tbSelectTab) {
        gtk_widget_set_name(GTK_WIDGET(this->tbSelectTab), "bxSidebarTopActions");
    }
    this->buttonCloseSidebar = gui->get("buttonCloseSidebar");

    this->sidebarContents = gui->get("sidebarContents");

    this->initTabs(sidebarContents);

    registerListener(control);
}

void Sidebar::initTabs(GtkWidget* sidebarContents) {
    addTab(std::make_unique<SersifProjectsSidebarPage>(this->control));
    addTab(std::make_unique<SidebarPreviewPages>(this->control));
    addTab(std::make_unique<SidebarIndexPage>(this->control));
    addTab(std::make_unique<SidebarPreviewLayers>(this->control, false));
    addTab(std::make_unique<SidebarPreviewLayers>(this->control, true));
    if (!this->control->isSecondary()) {
        auto gitPage = std::make_unique<SersifGitSidebarPage>(this->control);
        this->gitTabIdx = this->tabs.size();
        gitPage->setChangeCountCallback([this](size_t count) {
            if (!this->actGitBadge) {
                return;
            }
            if (count == 0) {
                gtk_widget_hide(this->actGitBadge);
            } else {
                std::string txt = count > 99 ? "99+" : std::to_string(count);
                gtk_label_set_text(GTK_LABEL(this->actGitBadge), txt.c_str());
                gtk_widget_show(this->actGitBadge);
            }
        });
        addTab(std::move(gitPage));
        auto extPage = std::make_unique<SersifExtensionsSidebarPage>(this->control);
        this->extTabIdx = this->tabs.size();
        addTab(std::move(extPage));
    }

    this->activityRail = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_name(this->activityRail, "sersifActivityBar");
    gtk_widget_set_size_request(this->activityRail, 48, -1);

    auto makeActivityBtn = [this](const char* iconName, const char* tooltip, bool autoPack = true) -> GtkWidget* {
        GtkWidget* btn = gtk_toggle_button_new();
        gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
        gtk_widget_set_can_focus(btn, FALSE);
        gtk_widget_add_css_class(btn, "sersif-act-btn");

        GtkWidget* ico = gtk_image_new_from_icon_name(iconName, GTK_ICON_SIZE_LARGE_TOOLBAR);
        gtk_image_set_pixel_size(GTK_IMAGE(ico), 24);
        gtk_widget_show(ico);
        gtk_button_set_image(GTK_BUTTON(btn), ico);
        gtk_button_set_always_show_image(GTK_BUTTON(btn), TRUE);
        gtk_widget_set_tooltip_text(btn, tooltip);
        g_signal_connect(btn, "clicked", G_CALLBACK(&onActivityBtnClicked), this);
        if (autoPack) {
            gtk_box_append(GTK_BOX(this->activityRail), btn);
        }
        return btn;
    };

    // VS Code Far-Left Activity Bar: Explorer, Source Control (Git), Pages & Calques
    this->actExplorerBtn = makeActivityBtn("sersif-act-explorer", "Explorer");

    if (this->gitTabIdx != npos) {
        GtkWidget* gitOverlay = gtk_overlay_new();
        this->actGitBtn = makeActivityBtn("sersif-act-git", "Source Control (Git)", false);
        gtk_container_add(GTK_CONTAINER(gitOverlay), this->actGitBtn);

        this->actGitBadge = gtk_label_new("");
        gtk_widget_add_css_class(this->actGitBadge, "sersif-act-badge");
        gtk_widget_set_halign(this->actGitBadge, GTK_ALIGN_END);
        gtk_widget_set_valign(this->actGitBadge, GTK_ALIGN_END);
        gtk_widget_set_margin_end(this->actGitBadge, 4);
        gtk_widget_set_margin_bottom(this->actGitBadge, 5);
        gtk_widget_set_no_show_all(this->actGitBadge, TRUE);
        gtk_widget_hide(this->actGitBadge);
        gtk_overlay_add_overlay(GTK_OVERLAY(gitOverlay), this->actGitBadge);
        gtk_overlay_set_overlay_pass_through(GTK_OVERLAY(gitOverlay), this->actGitBadge, TRUE);
        gtk_box_append(GTK_BOX(this->activityRail), gitOverlay);
    }

    this->actPagesBtn = makeActivityBtn("sersif-act-pages", "Pages & Calques");
    if (this->extTabIdx != npos) {
        this->actExtBtn = makeActivityBtn("sersif-act-extensions", "Extensions Marketplace (Ctrl+Shift+X)");
    }
    gtk_widget_show_all(this->activityRail);

    size_t i = 0;
    for (auto&& p: this->tabs) {
        if (i >= 1 && i != this->gitTabIdx && i != this->extTabIdx && this->tbSelectTab) {
            GtkWidget* btn = gtk_toggle_button_new();
            p->tabButton = btn;
            gtk_button_set_relief(GTK_BUTTON(btn), GTK_RELIEF_NONE);
            gtk_widget_set_can_focus(btn, FALSE);
            gtk_widget_add_css_class(btn, "sersif-sidebar-tab-btn");

            GtkWidget* ico = gtk_image_new_from_icon_name(p->getIconName().c_str(), GTK_ICON_SIZE_MENU);
            gtk_image_set_pixel_size(GTK_IMAGE(ico), 16);
            gtk_widget_show(ico);
            gtk_button_set_image(GTK_BUTTON(btn), ico);
            gtk_button_set_always_show_image(GTK_BUTTON(btn), TRUE);
            g_signal_connect_data(btn, "clicked", G_CALLBACK(&buttonClicked), new SidebarTabButton(this, i, p.get()),
                                  xoj::util::closure_notify_cb<SidebarTabButton>, GConnectFlags(0));
            gtk_widget_set_tooltip_text(btn, p->getName().c_str());
            gtk_box_append(GTK_BOX(this->tbSelectTab), btn);
        } else {
            p->tabButton = nullptr;
        }

        // Add widget to sidebar
        gtk_widget_set_vexpand(p->getWidget(), true);
        gtk_box_append(GTK_BOX(sidebarContents), p->getWidget());

        i++;
    }

    updateVisibleTabs();
}

void Sidebar::onActivityBtnClicked(GtkButton* button, Sidebar* sb) {
    if (!sb || sb->syncingActivityBtns) {
        return;
    }
    const bool clickedExplorer = (GTK_WIDGET(button) == sb->actExplorerBtn);
    const bool clickedGit = (sb->actGitBtn != nullptr && GTK_WIDGET(button) == sb->actGitBtn && sb->gitTabIdx != npos);
    const bool clickedExt = (sb->actExtBtn != nullptr && GTK_WIDGET(button) == sb->actExtBtn && sb->extTabIdx != npos);
    const bool currentlyExplorer = (sb->currentTabIdx == 0);
    const bool currentlyGit = (sb->gitTabIdx != npos && sb->currentTabIdx == sb->gitTabIdx);
    const bool currentlyExt = (sb->extTabIdx != npos && sb->currentTabIdx == sb->extTabIdx);
    const bool currentlyPages = (!currentlyExplorer && !currentlyGit && !currentlyExt);

    if (clickedExplorer) {
        if (sb->sidebarPanelVisible && currentlyExplorer) {
            sb->control->setShowSidebar(false);
        } else {
            sb->setSelectedTab(0);
            if (!sb->sidebarPanelVisible) {
                sb->control->setShowSidebar(true);
            }
        }
    } else if (clickedGit) {
        if (sb->sidebarPanelVisible && currentlyGit) {
            sb->control->setShowSidebar(false);
        } else {
            sb->setSelectedTab(sb->gitTabIdx);
            if (!sb->sidebarPanelVisible) {
                sb->control->setShowSidebar(true);
            }
        }
    } else if (clickedExt) {
        if (sb->sidebarPanelVisible && currentlyExt) {
            sb->control->setShowSidebar(false);
        } else {
            sb->setSelectedTab(sb->extTabIdx);
            if (!sb->sidebarPanelVisible) {
                sb->control->setShowSidebar(true);
            }
        }
    } else {
        if (sb->sidebarPanelVisible && currentlyPages) {
            sb->control->setShowSidebar(false);
        } else {
            size_t target = sb->lastPagesTabIdx;
            if (target < 1 || target >= sb->tabs.size() || target == sb->gitTabIdx || target == sb->extTabIdx ||
                !sb->tabs[target]->hasData()) {
                target = 1;
            }
            sb->setSelectedTab(target);
            if (!sb->sidebarPanelVisible) {
                sb->control->setShowSidebar(true);
            }
        }
    }
}

void Sidebar::buttonClicked(GtkButton* button, SidebarTabButton* buttonData) {
    if (!buttonData || !buttonData->sidebar || buttonData->sidebar->syncingActivityBtns) {
        return;
    }
    buttonData->sidebar->setSelectedTab(buttonData->index);
}

void Sidebar::addTab(std::unique_ptr<AbstractSidebarPage> tab) { this->tabs.push_back(std::move(tab)); }

Sidebar::~Sidebar() = default;

void Sidebar::selectPageNr(size_t page, size_t pdfPage) {
    for (auto&& p: this->tabs) {
        p->selectPageNr(page, pdfPage);
    }
}

void Sidebar::onSidebarVisibilityChanged(bool visible) {
    this->sidebarPanelVisible = visible;
    this->syncingActivityBtns = true;
    const bool isGit = (this->gitTabIdx != npos && this->currentTabIdx == this->gitTabIdx);
    const bool isExt = (this->extTabIdx != npos && this->currentTabIdx == this->extTabIdx);
    const bool isPages = (this->currentTabIdx >= 1 && !isGit && !isExt);
    if (this->actExplorerBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->actExplorerBtn), visible && (this->currentTabIdx == 0));
    }
    if (this->actGitBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->actGitBtn), visible && isGit);
    }
    if (this->actPagesBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->actPagesBtn), visible && isPages);
    }
    if (this->actExtBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->actExtBtn), visible && isExt);
    }
    this->syncingActivityBtns = false;
}

void Sidebar::refreshGitStatusAsync() {
    if (this->gitTabIdx != npos && this->gitTabIdx < this->tabs.size()) {
        if (auto* gitPage = dynamic_cast<SersifGitSidebarPage*>(this->tabs[this->gitTabIdx].get())) {
            gitPage->scheduleDebouncedRefresh();
        }
    }
}

void Sidebar::toggleGitSidebar() {
    if (this->gitTabIdx == npos || this->gitTabIdx >= this->tabs.size()) {
        return;
    }
    if (this->sidebarPanelVisible && this->currentTabIdx == this->gitTabIdx) {
        this->control->setShowSidebar(false);
    } else {
        this->setSelectedTab(this->gitTabIdx);
        if (!this->sidebarPanelVisible) {
            this->control->setShowSidebar(true);
        }
    }
}

void Sidebar::toggleExtensionsSidebar() {
    if (this->extTabIdx == npos || this->extTabIdx >= this->tabs.size()) {
        return;
    }
    if (this->sidebarPanelVisible && this->currentTabIdx == this->extTabIdx) {
        this->control->setShowSidebar(false);
    } else {
        this->setSelectedTab(this->extTabIdx);
        if (!this->sidebarPanelVisible) {
            this->control->setShowSidebar(true);
        }
    }
}

void Sidebar::setSelectedTab(size_t tab) {
    if (tab >= this->tabs.size()) {
        tab = 0;
    }

    this->visibleTab = nullptr;
    this->syncingActivityBtns = true;

    size_t i = 0;
    for (auto&& t: this->tabs) {
        if (tab == i) {
            gtk_widget_show(t->getWidget());
            if (t->tabButton) {
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(t->tabButton), TRUE);
            }
            this->visibleTab = t->getWidget();
            this->currentTabIdx = i;
            if (i >= 1 && i != this->gitTabIdx && i != this->extTabIdx) {
                this->lastPagesTabIdx = i;
            }
            t->enableSidebar();
        } else {
            t->disableSidebar();
            gtk_widget_hide(t->getWidget());
            if (t->tabButton) {
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(t->tabButton), FALSE);
            }
        }

        i++;
    }

    const bool isGit = (this->gitTabIdx != npos && tab == this->gitTabIdx);
    const bool isExt = (this->extTabIdx != npos && tab == this->extTabIdx);
    const bool isPages = (tab >= 1 && !isGit && !isExt);

    // Show top sub-tabs row (Pages / Index / Calques / Aperçu) only when Pages view is active
    if (this->tbSelectTab) {
        if (GtkWidget* topRow = gtk_widget_get_parent(GTK_WIDGET(this->tbSelectTab))) {
            const gboolean showSubTabs = isPages ? TRUE : FALSE;
            gtk_widget_set_no_show_all(topRow, showSubTabs ? FALSE : TRUE);
            gtk_widget_set_visible(topRow, showSubTabs);
        }
    }

    if (this->actExplorerBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->actExplorerBtn),
                                     this->sidebarPanelVisible && (tab == 0));
    }
    if (this->actGitBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->actGitBtn), this->sidebarPanelVisible && isGit);
    }
    if (this->actPagesBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->actPagesBtn), this->sidebarPanelVisible && isPages);
    }
    if (this->actExtBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->actExtBtn), this->sidebarPanelVisible && isExt);
    }

    this->syncingActivityBtns = false;
    if (this->visibleTab) {
        g_idle_add(
                [](gpointer data) -> gboolean {
                    Sidebar* sidebar = static_cast<Sidebar*>(data);
                    sidebar->layout();
                    return G_SOURCE_REMOVE;
                },
                this);
    }
}

void Sidebar::updateVisibleTabs() {
    size_t i = 0;
    size_t selected = npos;

    for (auto&& p: this->tabs) {
        if (p->tabButton) {
            gtk_widget_set_no_show_all(GTK_WIDGET(p->tabButton), TRUE);
            gtk_widget_set_visible(GTK_WIDGET(p->tabButton), p->hasData());
        }

        if (p->hasData() && selected == npos) {
            selected = i;
        }

        i++;
    }

    if (this->lastPagesTabIdx < 1 || this->lastPagesTabIdx >= this->tabs.size() ||
        this->lastPagesTabIdx == this->gitTabIdx || this->lastPagesTabIdx == this->extTabIdx ||
        !this->tabs[this->lastPagesTabIdx]->hasData()) {
        this->lastPagesTabIdx = 1;
    }

    if (this->currentTabIdx < this->tabs.size() && this->tabs[this->currentTabIdx]->hasData()) {
        selected = this->currentTabIdx;
    } else if (selected == npos) {
        selected = 0;
    }

    setSelectedTab(selected);
}

void Sidebar::setTmpDisabled(bool disabled) {
    gtk_widget_set_sensitive(this->buttonCloseSidebar, !disabled);
    gtk_widget_set_sensitive(GTK_WIDGET(this->tbSelectTab), !disabled);

    for (auto&& t: this->tabs) {
        t->setTmpDisabled(disabled);
    }

    gdk_display_sync(gdk_display_get_default());
}

void Sidebar::saveSize() {
    if (!this->sidebarPanelVisible || !this->sidebarContents) {
        return;
    }
    GtkAllocation alloc;
    gtk_widget_get_allocation(this->sidebarContents, &alloc);
    if (alloc.width >= 200) {
        this->control->getSettings()->setSidebarWidth(alloc.width);
    }
}

size_t Sidebar::getNumberOfTabs() const { return this->tabs.size(); }

size_t Sidebar::getSelectedTab() const { return this->currentTabIdx; }

auto Sidebar::getControl() -> Control* { return this->control; }

void Sidebar::documentChanged(DocumentChangeType type) {
    if (type == DOCUMENT_CHANGE_CLEARED || type == DOCUMENT_CHANGE_COMPLETE || type == DOCUMENT_CHANGE_PDF_BOOKMARKS) {
        updateVisibleTabs();
    }
}

SidebarTabButton::SidebarTabButton(Sidebar* sidebar, size_t index, AbstractSidebarPage* page):
        sidebar(sidebar), index(index), page(page) {}

void Sidebar::layout() {
    for (auto&& tab: this->tabs) {
        tab->layout();
    }
}
