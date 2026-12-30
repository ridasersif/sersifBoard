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
#include "gui/sidebar/ExtensionsSidebarPage.h"       // for ExtensionsSidebarPage
#include "gui/sidebar/SersifProjectsSidebarPage.h"   // for SersifProjectsS...
#include "gui/sidebar/indextree/SidebarIndexPage.h"  // for SidebarIndexPage
#include "model/Document.h"                          // for Document
#include "model/SrbPage.h"                           // for SrbPage
#include "pdf/base/SrbPdfPage.h"                     // for SrbPdfPageSPtr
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
    auto projects = std::make_unique<SersifProjectsSidebarPage>(this->control);
    this->projectsPage = projects.get();
    addTab(std::move(projects));
    addTab(std::make_unique<SidebarPreviewPages>(this->control));
    addTab(std::make_unique<SidebarIndexPage>(this->control));
    addTab(std::make_unique<SidebarPreviewLayers>(this->control, false));
    addTab(std::make_unique<SidebarPreviewLayers>(this->control, true));
    this->extensionsTabIdx = this->tabs.size();
    addTab(std::make_unique<ExtensionsSidebarPage>(this->control));

    this->activityRail = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_name(this->activityRail, "sersifActivityBar");
    gtk_widget_set_size_request(this->activityRail, 48, -1);

    auto makeActivityBtn = [this](const char* iconName, const char* tooltip) -> GtkWidget* {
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
        gtk_box_append(GTK_BOX(this->activityRail), btn);
        return btn;
    };

    // Explorer, Pages & Layers, and Extensions Marketplace in the far-left VS Code Activity Bar
    this->actExplorerBtn = makeActivityBtn("sersif-act-explorer", _("Explorer"));
    this->actPagesBtn = makeActivityBtn("sersif-act-pages", _("Pages & Layers"));
    this->actExtensionsBtn = makeActivityBtn("sersif-act-extensions", _("Extensions (Ctrl+Shift+X)"));
    gtk_widget_show_all(this->activityRail);

    size_t i = 0;
    for (auto&& p: this->tabs) {
        if (i >= 1 && i < this->extensionsTabIdx && this->tbSelectTab) {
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
                                  srb::util::closure_notify_cb<SidebarTabButton>, GConnectFlags(0));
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

    this->sidebarPanelVisible = this->control && this->control->getSettings() ?
                                        this->control->getSettings()->isSidebarVisible() :
                                        true;
    updateVisibleTabs();
}

void Sidebar::showExplorerSidebar() {
    this->setSelectedTab(0);
    if (!this->sidebarPanelVisible && this->control) {
        this->control->setShowSidebar(true);
    }
}

void Sidebar::refreshExplorer() {
    if (this->projectsPage) {
        this->projectsPage->refreshTree();
    }
}

void Sidebar::showExtensionsSidebar() {
    if (this->extensionsTabIdx < this->tabs.size()) {
        this->setSelectedTab(this->extensionsTabIdx);
        if (!this->sidebarPanelVisible && this->control) {
            this->control->setShowSidebar(true);
        }
    }
}

void Sidebar::onActivityBtnClicked(GtkButton* button, Sidebar* sb) {
    if (!sb || sb->syncingActivityBtns) {
        return;
    }
    const bool clickedExplorer = (GTK_WIDGET(button) == sb->actExplorerBtn);
    const bool clickedExtensions = (GTK_WIDGET(button) == sb->actExtensionsBtn);
    const bool currentlyExplorer = (sb->currentTabIdx == 0);
    const bool currentlyExtensions = (sb->currentTabIdx == sb->extensionsTabIdx);

    if (clickedExplorer) {
        if (sb->sidebarPanelVisible && currentlyExplorer) {
            sb->control->setShowSidebar(false);
        } else {
            sb->setSelectedTab(0);
            if (!sb->sidebarPanelVisible) {
                sb->control->setShowSidebar(true);
            }
        }
    } else if (clickedExtensions) {
        if (sb->sidebarPanelVisible && currentlyExtensions) {
            sb->control->setShowSidebar(false);
        } else {
            sb->setSelectedTab(sb->extensionsTabIdx);
            if (!sb->sidebarPanelVisible) {
                sb->control->setShowSidebar(true);
            }
        }
    } else {
        if (sb->sidebarPanelVisible && !currentlyExplorer && !currentlyExtensions) {
            sb->control->setShowSidebar(false);
        } else {
            size_t target = sb->lastPagesTabIdx;
            if (target < 1 || target >= sb->extensionsTabIdx || !sb->tabs[target]->hasData()) {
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
    if (this->actExplorerBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->actExplorerBtn), visible && (this->currentTabIdx == 0));
    }
    if (this->actPagesBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->actPagesBtn),
                                     visible && (this->currentTabIdx >= 1 && this->currentTabIdx < this->extensionsTabIdx));
    }
    if (this->actExtensionsBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->actExtensionsBtn),
                                     visible && (this->currentTabIdx == this->extensionsTabIdx));
    }
    this->syncingActivityBtns = false;

    if (this->currentTabIdx < this->tabs.size()) {
        if (visible) {
            this->tabs[this->currentTabIdx]->enableSidebar();
        } else {
            this->tabs[this->currentTabIdx]->disableSidebar();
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
            if (i >= 1 && i < this->extensionsTabIdx) {
                this->lastPagesTabIdx = i;
            }
            if (this->sidebarPanelVisible) {
                t->enableSidebar();
            } else {
                t->disableSidebar();
            }
        } else {
            t->disableSidebar();
            gtk_widget_hide(t->getWidget());
            if (t->tabButton) {
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(t->tabButton), FALSE);
            }
        }

        i++;
    }

    // Show top sub-tabs row (Pages / Index / Calques / Aperçu) only when Pages view is active
    if (this->tbSelectTab) {
        if (GtkWidget* topRow = gtk_widget_get_parent(GTK_WIDGET(this->tbSelectTab))) {
            const gboolean showSubTabs = (tab >= 1 && tab < this->extensionsTabIdx) ? TRUE : FALSE;
            gtk_widget_set_no_show_all(topRow, showSubTabs ? FALSE : TRUE);
            gtk_widget_set_visible(topRow, showSubTabs);
        }
    }

    if (this->actExplorerBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->actExplorerBtn),
                                     this->sidebarPanelVisible && (tab == 0));
    }
    if (this->actPagesBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->actPagesBtn),
                                     this->sidebarPanelVisible && (tab >= 1 && tab < this->extensionsTabIdx));
    }
    if (this->actExtensionsBtn) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(this->actExtensionsBtn),
                                     this->sidebarPanelVisible && (tab == this->extensionsTabIdx));
    }

    this->syncingActivityBtns = false;
    if (this->visibleTab && this->sidebarPanelVisible) {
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
        this->sidebarPanelVisible = this->control && this->control->getSettings() ?
                                        this->control->getSettings()->isSidebarVisible() :
                                        true;
    updateVisibleTabs();
    }
}

SidebarTabButton::SidebarTabButton(Sidebar* sidebar, size_t index, AbstractSidebarPage* page):
        sidebar(sidebar), index(index), page(page) {}

void Sidebar::layout() {
    if (!this->sidebarPanelVisible) {
        return;
    }
    if (this->currentTabIdx < this->tabs.size()) {
        this->tabs[this->currentTabIdx]->layout();
    }
}
