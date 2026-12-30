#include "SersifProjectsSidebarPage.h"

#include <algorithm>
#include <cctype>
#include <cstring>
#include <system_error>
#include <thread>
#include <vector>

#include <gio/gio.h>
#include <pango/pango.h>

#include "control/Control.h"
#include "control/settings/Settings.h"
#include "model/Document.h"
#include "util/GtkUtil.h"
#include "util/Util.h"
#include "util/SrbMsgBox.h"
#include "util/gtk4_helper.h"
#include "util/i18n.h"

namespace {
enum {
    COL_ICON = 0,
    COL_NAME,
    COL_PATH,
    COL_IS_DIR,
    COL_WEIGHT,
    COL_COLOR,
    NUM_COLS
};

std::string toUtf8(const fs::path& p) {
    auto u8 = p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.data()), u8.size());
}

fs::path fromUtf8(const std::string& s) {
    return fs::path(std::u8string_view(reinterpret_cast<const char8_t*>(s.data()), s.size()));
}

std::string toLowerAscii(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}

bool hasSrbExtension(const fs::path& p) {
    std::string ext = toLowerAscii(p.extension().string());
    return ext == ".srb";
}

std::string normalizePathKey(const fs::path& p) {
    std::string s = toUtf8(p.lexically_normal());
    std::replace(s.begin(), s.end(), '\\', '/');
    while (s.size() > 1 && s.back() == '/') {
        s.pop_back();
    }
    return toLowerAscii(s);
}

bool isPathEqualOrInside(const fs::path& candidate, const fs::path& base) {
    if (candidate.empty() || base.empty()) {
        return false;
    }
    std::error_code ec;
    if (fs::equivalent(candidate, base, ec)) {
        return true;
    }
    std::string ck = normalizePathKey(candidate);
    std::string bk = normalizePathKey(base);
    if (ck == bk) {
        return true;
    }
    return ck.size() > bk.size() && ck.compare(0, bk.size(), bk) == 0 && ck[bk.size()] == '/';
}

GtkWidget* makeTinyIconBtn(const char* iconName, const char* tooltip, auto&& fn) {
    GtkWidget* b = gtk_button_new();
    gtk_widget_add_css_class(b, "sersif-vs-ico-btn");
    gtk_widget_set_tooltip_text(b, tooltip);
    gtk_widget_set_can_focus(b, FALSE);
    gtk_button_set_relief(GTK_BUTTON(b), GTK_RELIEF_NONE);
    GtkWidget* img = gtk_image_new_from_icon_name(iconName, GTK_ICON_SIZE_LARGE_TOOLBAR);
    gtk_image_set_pixel_size(GTK_IMAGE(img), 18);
    gtk_button_set_image(GTK_BUTTON(b), img);

    using FnType = std::decay_t<decltype(fn)>;
    auto* heapFn = new FnType(std::forward<decltype(fn)>(fn));
    g_signal_connect_data(
            b, "clicked", G_CALLBACK(+[](GtkButton*, gpointer d) { (*static_cast<FnType*>(d))(); }), heapFn,
            +[](gpointer d, GClosure*) { delete static_cast<FnType*>(d); }, GConnectFlags(0));
    return b;
}
}  // namespace

SersifProjectsSidebarPage::SersifProjectsSidebarPage(Control* control): AbstractSidebarPage(control) {
    this->rootBox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_name(this->rootBox, "sersifVsSidebarRoot");
    gtk_widget_add_css_class(this->rootBox, "sersif-vs-sidebar");
    gtk_widget_set_size_request(this->rootBox, 160, -1);

    // Subtle top VS Code section title row ("Explorer")
    GtkWidget* topTitleRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    gtk_widget_add_css_class(topTitleRow, "sersif-vs-view-titlebar");
    GtkWidget* topLbl = gtk_label_new(_("Explorer"));
    gtk_widget_set_halign(topLbl, GTK_ALIGN_START);
    gtk_widget_set_hexpand(topLbl, TRUE);
    gtk_widget_add_css_class(topLbl, "sersif-vs-view-title");
    gtk_box_append(GTK_BOX(topTitleRow), topLbl);
    gtk_box_append(GTK_BOX(this->rootBox), topTitleRow);

    // Collapsible Workspace Header: ▾ SERSIF BOARD + 4 crisp action icons
    GtkWidget* projHdr = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 2);
    gtk_widget_add_css_class(projHdr, "sersif-vs-acc-hdr");

    GtkWidget* toggleBtn = gtk_button_new();
    gtk_widget_set_can_focus(toggleBtn, FALSE);
    gtk_widget_set_hexpand(toggleBtn, TRUE);
    gtk_button_set_relief(GTK_BUTTON(toggleBtn), GTK_RELIEF_NONE);
    gtk_widget_add_css_class(toggleBtn, "sersif-vs-acc-toggle");

    GtkWidget* toggleInner = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    this->projChevronLbl = gtk_label_new("▾");
    gtk_widget_add_css_class(this->projChevronLbl, "sersif-vs-chevron");
    this->projFolderLbl = gtk_label_new("SERSIF BOARD");
    gtk_widget_set_halign(this->projFolderLbl, GTK_ALIGN_START);
    gtk_label_set_ellipsize(GTK_LABEL(this->projFolderLbl), PANGO_ELLIPSIZE_END);
    gtk_widget_add_css_class(this->projFolderLbl, "sersif-vs-acc-title");
    gtk_box_append(GTK_BOX(toggleInner), this->projChevronLbl);
    gtk_box_append(GTK_BOX(toggleInner), this->projFolderLbl);
    gtk_button_set_child(GTK_BUTTON(toggleBtn), toggleInner);
    g_signal_connect_swapped(toggleBtn, "clicked",
                             G_CALLBACK(+[](SersifProjectsSidebarPage* self) { self->toggleProjectsSection(); }),
                             this);
    gtk_box_append(GTK_BOX(projHdr), toggleBtn);

    gtk_box_append(GTK_BOX(projHdr), makeTinyIconBtn("sersif-explorer-new", _("New board (.srb)"),
                                                     [this]() { this->promptNewProject(); }));
    gtk_box_append(GTK_BOX(projHdr), makeTinyIconBtn("sersif-explorer-folder-add", _("New Folder"),
                                                     [this]() { this->promptNewFolder(); }));
    gtk_box_append(GTK_BOX(projHdr),
                   makeTinyIconBtn("sersif-explorer-refresh", _("Refresh"), [this]() { this->refreshTree(); }));
    gtk_box_append(GTK_BOX(projHdr), makeTinyIconBtn("sersif-explorer-open", _("Open Folder"),
                                                     [this]() { this->promptOpenWorkspaceFolder(); }));

    gtk_box_append(GTK_BOX(this->rootBox), projHdr);

    // Inline VS Code-style input row (no modal dialog for creating files/folders/renaming)
    this->inlineCreateRow = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_widget_add_css_class(this->inlineCreateRow, "sersif-vs-inline-row");
    this->inlineIcon = gtk_image_new_from_icon_name("sersif-tab-doc", GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(this->inlineIcon), 18);
    this->inlinePrefixLbl = gtk_label_new("");
    gtk_widget_add_css_class(this->inlinePrefixLbl, "sersif-vs-inline-prefix");
    gtk_label_set_ellipsize(GTK_LABEL(this->inlinePrefixLbl), PANGO_ELLIPSIZE_START);
    gtk_widget_set_no_show_all(this->inlinePrefixLbl, TRUE);

    this->inlineEntry = gtk_entry_new();
    gtk_widget_add_css_class(this->inlineEntry, "sersif-vs-inline-entry");
    gtk_widget_set_hexpand(this->inlineEntry, TRUE);
    gtk_entry_set_has_frame(GTK_ENTRY(this->inlineEntry), TRUE);
    g_signal_connect_swapped(this->inlineEntry, "activate",
                             G_CALLBACK(+[](SersifProjectsSidebarPage* self) { self->commitInlineInput(); }),
                             this);
    g_signal_connect(this->inlineEntry, "key-press-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEventKey* ev, gpointer selfPtr) -> gboolean {
                         if (ev && ev->keyval == GDK_KEY_Escape) {
                             static_cast<SersifProjectsSidebarPage*>(selfPtr)->cancelInlineInput();
                             return TRUE;
                         }
                         return FALSE;
                     }),
                     this);
    g_signal_connect(this->inlineEntry, "focus-out-event",
                     G_CALLBACK(+[](GtkWidget*, GdkEventFocus*, gpointer selfPtr) -> gboolean {
                         auto* self = static_cast<SersifProjectsSidebarPage*>(selfPtr);
                         if (!self->inlineCommitting && self->inlineMode != InlineMode::NONE) {
                             self->cancelInlineInput();
                         }
                         return FALSE;
                     }),
                     this);

    gtk_box_append(GTK_BOX(this->inlineCreateRow), this->inlineIcon);
    gtk_box_append(GTK_BOX(this->inlineCreateRow), this->inlinePrefixLbl);
    gtk_box_append(GTK_BOX(this->inlineCreateRow), this->inlineEntry);
    gtk_widget_set_no_show_all(this->inlineCreateRow, TRUE);
    gtk_widget_hide(this->inlineCreateRow);
    gtk_box_append(GTK_BOX(this->rootBox), this->inlineCreateRow);

    // Clean VS Code TreeView
    this->treeStore = gtk_tree_store_new(NUM_COLS, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_STRING, G_TYPE_BOOLEAN,
                                         G_TYPE_INT, G_TYPE_STRING);
    this->treeView = gtk_tree_view_new_with_model(GTK_TREE_MODEL(this->treeStore));
    gtk_widget_add_css_class(this->treeView, "sersif-vs-tree");
    gtk_tree_view_set_headers_visible(GTK_TREE_VIEW(this->treeView), FALSE);
    gtk_tree_view_set_enable_tree_lines(GTK_TREE_VIEW(this->treeView), FALSE);
    gtk_tree_view_set_level_indentation(GTK_TREE_VIEW(this->treeView), 16);
    gtk_tree_view_set_show_expanders(GTK_TREE_VIEW(this->treeView), TRUE);
    gtk_tree_view_set_tooltip_column(GTK_TREE_VIEW(this->treeView), COL_NAME);

    GtkTreeViewColumn* col = gtk_tree_view_column_new();
    GtkCellRenderer* icoRend = gtk_cell_renderer_pixbuf_new();
    g_object_set(icoRend, "stock-size", GTK_ICON_SIZE_LARGE_TOOLBAR, "xpad", 5, "ypad", 0, nullptr);
    gtk_tree_view_column_pack_start(col, icoRend, FALSE);
    gtk_tree_view_column_add_attribute(col, icoRend, "icon-name", COL_ICON);

    GtkCellRenderer* txtRend = gtk_cell_renderer_text_new();
    g_object_set(txtRend, "ellipsize", PANGO_ELLIPSIZE_END, "ypad", 3, "xpad", 5, nullptr);
    gtk_tree_view_column_pack_start(col, txtRend, TRUE);
    gtk_tree_view_column_add_attribute(col, txtRend, "text", COL_NAME);
    gtk_tree_view_column_add_attribute(col, txtRend, "weight", COL_WEIGHT);
    gtk_tree_view_column_add_attribute(col, txtRend, "foreground", COL_COLOR);
    gtk_tree_view_append_column(GTK_TREE_VIEW(this->treeView), col);

    g_signal_connect(this->treeView, "row-activated", G_CALLBACK(onRowActivated), this);
    g_signal_connect(this->treeView, "row-expanded", G_CALLBACK(onRowExpanded), this);
    g_signal_connect(this->treeView, "row-collapsed", G_CALLBACK(onRowCollapsed), this);
    g_signal_connect(this->treeView, "button-press-event", G_CALLBACK(onTreeButtonPress), this);
    g_signal_connect_after(this->treeView, "button-release-event", G_CALLBACK(onTreeButtonRelease), this);
    g_signal_connect(this->treeView, "key-press-event", G_CALLBACK(onTreeKeyPress), this);

    static const GtkTargetEntry dndTargets[] = {
            {const_cast<gchar*>("SERSIF_EXPLORER_PATH"), GTK_TARGET_SAME_WIDGET, 0},
    };
    gtk_tree_view_enable_model_drag_source(GTK_TREE_VIEW(this->treeView), GDK_BUTTON1_MASK, dndTargets, 1,
                                           GDK_ACTION_MOVE);
    gtk_tree_view_enable_model_drag_dest(GTK_TREE_VIEW(this->treeView), dndTargets, 1, GDK_ACTION_MOVE);
    g_signal_connect(this->treeView, "drag-begin", G_CALLBACK(onTreeDragBegin), this);
    g_signal_connect(this->treeView, "drag-data-get", G_CALLBACK(onTreeDragDataGet), this);
    g_signal_connect(this->treeView, "drag-motion", G_CALLBACK(onTreeDragMotion), this);
    g_signal_connect(this->treeView, "drag-leave", G_CALLBACK(onTreeDragLeave), this);
    g_signal_connect(this->treeView, "drag-drop", G_CALLBACK(onTreeDragDrop), this);
    g_signal_connect(this->treeView, "drag-data-received", G_CALLBACK(onTreeDragDataReceived), this);

    this->projScroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(this->projScroll), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_width(GTK_SCROLLED_WINDOW(this->projScroll), FALSE);
    gtk_widget_set_vexpand(this->projScroll, TRUE);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(this->projScroll), this->treeView);
    gtk_box_append(GTK_BOX(this->rootBox), this->projScroll);

    gtk_widget_show_all(this->rootBox);
    if (this->control && this->control->getSettings() && this->projFolderLbl) {
        if (this->control->getSettings()->hasSelectedWorkspace()) {
            fs::path wsPath = fromUtf8(this->control->getSettings()->getSersifWorkspaceFolder());
            std::string dispName = wsPath.filename().empty() ? toUtf8(wsPath) : toUtf8(wsPath.filename());
            if (gchar* upper = g_utf8_strup(dispName.c_str(), static_cast<gssize>(dispName.size()))) {
                dispName = upper;
                g_free(upper);
            }
            gtk_label_set_text(GTK_LABEL(this->projFolderLbl), dispName.c_str());
            gtk_widget_set_tooltip_text(this->projFolderLbl, toUtf8(wsPath).c_str());
        } else {
            gtk_label_set_text(GTK_LABEL(this->projFolderLbl), _("NO FOLDER OPENED"));
            gtk_widget_set_tooltip_text(this->projFolderLbl,
                                        _("Open a workspace folder to organize your boards"));
        }
    }
    this->pendingRefresh = true;
    registerListener(control);
}

SersifProjectsSidebarPage::~SersifProjectsSidebarPage() {
    *this->aliveToken = false;
    this->refreshGeneration->fetch_add(1, std::memory_order_relaxed);
}

void SersifProjectsSidebarPage::enableSidebar() {
    this->sidebarEnabled = true;
    if (this->pendingRefresh) {
        refreshTree();
    }
}
void SersifProjectsSidebarPage::disableSidebar() { this->sidebarEnabled = false; }
void SersifProjectsSidebarPage::layout() {
    if (this->sidebarEnabled && this->pendingRefresh) {
        refreshTree();
    }
}

std::string SersifProjectsSidebarPage::getName() { return _("Explorer"); }
std::string SersifProjectsSidebarPage::getIconName() { return "sersif-act-explorer"; }
bool SersifProjectsSidebarPage::hasData() { return true; }
GtkWidget* SersifProjectsSidebarPage::getWidget() { return this->rootBox; }

void SersifProjectsSidebarPage::documentChanged(DocumentChangeType type) {
    if (type == DOCUMENT_CHANGE_PDF_BOOKMARKS) {
        return;
    }
    if (!this->sidebarEnabled) {
        this->pendingRefresh = true;
        return;
    }
    refreshTree();
}

void SersifProjectsSidebarPage::toggleProjectsSection() {
    this->projExpanded = !this->projExpanded;
    gtk_label_set_text(GTK_LABEL(this->projChevronLbl), this->projExpanded ? "▾" : "▸");
    gtk_widget_set_visible(this->projScroll, this->projExpanded);
}

struct SersifProjectsSidebarPage::TreeNodeSnapshot {
    std::string name;
    std::string pathUtf8;
    bool isDir = false;
    bool isExpanded = false;
    bool isActive = false;
    std::vector<TreeNodeSnapshot> children;
};

struct SersifProjectsSidebarPage::TreeSnapshot {
    fs::path wsPath;
    std::string dispName;
    std::string activeFileColor;
    std::set<std::string> autoExpandedFolders;
    std::vector<TreeNodeSnapshot> roots;
};

void SersifProjectsSidebarPage::collectDirectorySnapshot(const fs::path& dirPath, const fs::path& activePath,
                                                         const std::set<std::string>& expandedFolders,
                                                         std::vector<TreeNodeSnapshot>& outNodes,
                                                         const std::shared_ptr<std::atomic_bool>& alive,
                                                         const std::shared_ptr<std::atomic<uint64_t>>& genPtr,
                                                         uint64_t myGen) {
    if (!alive->load(std::memory_order_acquire) || genPtr->load(std::memory_order_acquire) != myGen) {
        return;
    }
    std::error_code ec;
    std::vector<fs::path> subdirs;
    std::vector<fs::path> files;

    for (const auto& entry: fs::directory_iterator(dirPath, fs::directory_options::skip_permission_denied, ec)) {
        std::string fname = toUtf8(entry.path().filename());
        if (fname.empty() || fname[0] == '.') {
            continue;
        }
        if (entry.is_directory(ec)) {
            if (fname == "build" || fname == "node_modules" || fname == "__pycache__" || fname == "target" ||
                fname == "dist") {
                continue;
            }
            subdirs.push_back(entry.path());
        } else if (entry.is_regular_file(ec) && hasSrbExtension(entry.path())) {
            files.push_back(entry.path());
        }
    }

    auto alphaCmp = [](const fs::path& a, const fs::path& b) {
        return toLowerAscii(toUtf8(a.filename())) < toLowerAscii(toUtf8(b.filename()));
    };
    std::sort(subdirs.begin(), subdirs.end(), alphaCmp);
    std::sort(files.begin(), files.end(), alphaCmp);

    outNodes.reserve(subdirs.size() + files.size());
    for (const auto& d: subdirs) {
        if (!alive->load(std::memory_order_acquire) || genPtr->load(std::memory_order_acquire) != myGen) {
            return;
        }
        TreeNodeSnapshot node;
        node.name = toUtf8(d.filename());
        node.pathUtf8 = toUtf8(d);
        node.isDir = true;
        node.isExpanded = expandedFolders.count(node.pathUtf8) > 0;
        collectDirectorySnapshot(d, activePath, expandedFolders, node.children, alive, genPtr, myGen);
        outNodes.push_back(std::move(node));
    }

    for (const auto& f: files) {
        if (!alive->load(std::memory_order_acquire) || genPtr->load(std::memory_order_acquire) != myGen) {
            return;
        }
        TreeNodeSnapshot node;
        node.name = toUtf8(f.stem());
        node.pathUtf8 = toUtf8(f);
        node.isDir = false;
        node.isActive = !activePath.empty() && fs::equivalent(f, activePath, ec);
        outNodes.push_back(std::move(node));
    }
}

void SersifProjectsSidebarPage::refreshTree() {
    if (!this->treeStore || !this->control || !this->control->getSettings()) {
        return;
    }
    if (!this->control->getSettings()->hasSelectedWorkspace()) {
        this->refreshGeneration->fetch_add(1, std::memory_order_acq_rel);
        this->pendingRefresh = false;
        cancelInlineInput();
        this->expandedFolderPaths.clear();
        gtk_tree_store_clear(this->treeStore);
        if (this->projFolderLbl) {
            gtk_label_set_text(GTK_LABEL(this->projFolderLbl), _("NO FOLDER OPENED"));
            gtk_widget_set_tooltip_text(this->projFolderLbl,
                                        _("Open a workspace folder to organize your boards"));
        }
        return;
    }
    if (!this->sidebarEnabled) {
        this->pendingRefresh = true;
        return;
    }
    this->pendingRefresh = false;

    const std::string& wsStr = this->control->getSettings()->getSersifWorkspaceFolder();
    fs::path wsPath = fromUtf8(wsStr);
    std::string dispName = wsPath.filename().empty() ? toUtf8(wsPath) : toUtf8(wsPath.filename());
    if (gchar* upper = g_utf8_strup(dispName.c_str(), static_cast<gssize>(dispName.size()))) {
        dispName = upper;
        g_free(upper);
    }
    if (this->projFolderLbl) {
        gtk_label_set_text(GTK_LABEL(this->projFolderLbl), dispName.c_str());
        gtk_widget_set_tooltip_text(this->projFolderLbl, toUtf8(wsPath).c_str());
    }

    fs::path activePath = this->control->getEffectiveProjectPath();
    std::set<std::string> expandedCopy = this->expandedFolderPaths;

    const std::string themeId = normalizeSersifTheme(this->control->getSettings()->getSersifTheme());
    std::string activeFileColor = "#0189F9";
    if (themeId == "light") {
        activeFileColor = "#038AFF";
    } else if (themeId == "ocean") {
        activeFileColor = "#0098F8";
    } else if (themeId == "forest") {
        activeFileColor = "#04AF49";
    } else if (themeId == "sand") {
        activeFileColor = "#A1642D";
    } else if (themeId == "lavender") {
        activeFileColor = "#7856E0";
    }

    const uint64_t myGen = this->refreshGeneration->fetch_add(1, std::memory_order_acq_rel) + 1;
    auto alive = this->aliveToken;
    auto genPtr = this->refreshGeneration;

    std::thread([this, alive, genPtr, myGen, wsPath = std::move(wsPath), activePath = std::move(activePath),
                 expandedCopy = std::move(expandedCopy), dispName = std::move(dispName),
                 activeFileColor = std::move(activeFileColor)]() mutable {
        if (!alive->load(std::memory_order_acquire) || genPtr->load(std::memory_order_acquire) != myGen) {
            return;
        }
        std::error_code ec;

        TreeSnapshot snapshot;
        snapshot.wsPath = wsPath;
        snapshot.dispName = std::move(dispName);
        snapshot.activeFileColor = std::move(activeFileColor);

        if (!activePath.empty() && !wsPath.empty()) {
            for (fs::path p = activePath.parent_path(); !p.empty() && p != p.parent_path(); p = p.parent_path()) {
                std::string pUtf8 = toUtf8(p);
                snapshot.autoExpandedFolders.insert(pUtf8);
                expandedCopy.insert(std::move(pUtf8));
                if (fs::equivalent(p, wsPath, ec)) {
                    break;
                }
            }
        }

        if (!wsPath.empty() && fs::exists(wsPath, ec) && fs::is_directory(wsPath, ec)) {
            collectDirectorySnapshot(wsPath, activePath, expandedCopy, snapshot.roots, alive, genPtr, myGen);
        }

        if (!alive->load(std::memory_order_acquire) || genPtr->load(std::memory_order_acquire) != myGen) {
            return;
        }

        Util::execInUiThread([this, alive, genPtr, myGen, snapshot = std::move(snapshot)]() {
            if (!alive->load(std::memory_order_acquire) || genPtr->load(std::memory_order_acquire) != myGen) {
                return;
            }
            this->applyTreeSnapshot(snapshot);
        });
    }).detach();
}

void SersifProjectsSidebarPage::applyTreeSnapshot(const TreeSnapshot& snapshot) {
    if (!this->treeStore || !this->treeView) {
        return;
    }

    for (const auto& exp: snapshot.autoExpandedFolders) {
        this->expandedFolderPaths.insert(exp);
    }

    if (this->projFolderLbl) {
        gtk_label_set_text(GTK_LABEL(this->projFolderLbl), snapshot.dispName.c_str());
        gtk_widget_set_tooltip_text(this->projFolderLbl, toUtf8(snapshot.wsPath).c_str());
    }

    this->restoringExpansion = true;
    gtk_tree_store_clear(this->treeStore);
    appendSnapshotNodes(nullptr, snapshot.roots, snapshot.activeFileColor.c_str());
    GtkTreeIter rootIter;
    if (gtk_tree_model_get_iter_first(GTK_TREE_MODEL(this->treeStore), &rootIter)) {
        restoreExpandedRows(&rootIter);
    }
    this->restoringExpansion = false;
}

void SersifProjectsSidebarPage::appendSnapshotNodes(GtkTreeIter* parentIter,
                                                    const std::vector<TreeNodeSnapshot>& nodes,
                                                    const char* activeFileColor) {
    for (const auto& node: nodes) {
        GtkTreeIter iter;
        gtk_tree_store_append(this->treeStore, &iter, parentIter);
        if (node.isDir) {
            const bool isExp = node.isExpanded || this->expandedFolderPaths.count(node.pathUtf8) > 0;
            gtk_tree_store_set(this->treeStore, &iter, COL_ICON,
                               isExp ? "sersif-explorer-folder-open" : "sersif-explorer-folder", COL_NAME,
                               node.name.c_str(), COL_PATH, node.pathUtf8.c_str(), COL_IS_DIR, TRUE, COL_WEIGHT,
                               PANGO_WEIGHT_NORMAL, COL_COLOR, nullptr, -1);
            if (!node.children.empty()) {
                appendSnapshotNodes(&iter, node.children, activeFileColor);
            }
        } else {
            gtk_tree_store_set(this->treeStore, &iter, COL_ICON, "sersif-tab-doc", COL_NAME, node.name.c_str(),
                               COL_PATH, node.pathUtf8.c_str(), COL_IS_DIR, FALSE, COL_WEIGHT,
                               node.isActive ? PANGO_WEIGHT_SEMIBOLD : PANGO_WEIGHT_NORMAL, COL_COLOR,
                               node.isActive ? activeFileColor : nullptr, -1);
        }
    }
}

void SersifProjectsSidebarPage::restoreExpandedRows(GtkTreeIter* iter) {
    GtkTreeModel* model = GTK_TREE_MODEL(this->treeStore);
    do {
        gchar* rawPath = nullptr;
        gboolean isDir = FALSE;
        gtk_tree_model_get(model, iter, COL_PATH, &rawPath, COL_IS_DIR, &isDir, -1);
        if (rawPath) {
            std::string pStr(rawPath);
            g_free(rawPath);
            if (isDir && this->expandedFolderPaths.count(pStr) > 0) {
                if (GtkTreePath* tp = gtk_tree_model_get_path(model, iter)) {
                    gtk_tree_view_expand_row(GTK_TREE_VIEW(this->treeView), tp, FALSE);
                    gtk_tree_store_set(this->treeStore, iter, COL_ICON, "sersif-explorer-folder-open", -1);
                    gtk_tree_path_free(tp);
                }
                GtkTreeIter childIter;
                if (gtk_tree_model_iter_children(model, &childIter, iter)) {
                    restoreExpandedRows(&childIter);
                }
            }
        }
    } while (gtk_tree_model_iter_next(model, iter));
}

fs::path SersifProjectsSidebarPage::getSelectedTargetDirectory() const {
    fs::path ws = fromUtf8(this->control->getSettings()->getSersifWorkspaceFolder());
    GtkTreeSelection* sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(this->treeView));
    GtkTreeModel* model = nullptr;
    GtkTreeIter iter;
    if (sel && gtk_tree_selection_get_selected(sel, &model, &iter)) {
        gchar* rawPath = nullptr;
        gboolean isDir = FALSE;
        gtk_tree_model_get(model, &iter, COL_PATH, &rawPath, COL_IS_DIR, &isDir, -1);
        if (rawPath) {
            fs::path p = fromUtf8(rawPath);
            g_free(rawPath);
            return isDir ? p : p.parent_path();
        }
    }
    return ws;
}

void SersifProjectsSidebarPage::beginInlineInput(InlineMode mode, const fs::path& targetDir,
                                                 const fs::path& renameItemPath) {
    if (!this->inlineCreateRow || !this->inlineEntry) {
        return;
    }
    if (!this->projExpanded) {
        toggleProjectsSection();
    }

    this->inlineMode = mode;
    this->inlineTargetDir = targetDir;
    this->inlineRenamePath = renameItemPath;

    bool isFolderIcon = (mode == InlineMode::NEW_FOLDER);
    std::error_code ec;
    if (mode == InlineMode::RENAME && fs::is_directory(renameItemPath, ec)) {
        isFolderIcon = true;
    }
    gtk_image_set_from_icon_name(GTK_IMAGE(this->inlineIcon),
                                 isFolderIcon ? "sersif-explorer-folder" : "sersif-tab-doc", GTK_ICON_SIZE_MENU);
    gtk_image_set_pixel_size(GTK_IMAGE(this->inlineIcon), 18);

    // Show subtle folder context prefix when creating inside a nested subfolder
    fs::path ws = fromUtf8(this->control->getSettings()->getSersifWorkspaceFolder());
    std::string prefix;
    if (mode != InlineMode::RENAME && !ws.empty() && !targetDir.empty()) {
        fs::path rel = fs::relative(targetDir, ws, ec);
        if (!ec && !rel.empty() && rel != ".") {
            prefix = toUtf8(rel) + "/";
        }
    }
    if (!prefix.empty()) {
        gtk_label_set_text(GTK_LABEL(this->inlinePrefixLbl), prefix.c_str());
        gtk_widget_show(this->inlinePrefixLbl);
    } else {
        gtk_widget_hide(this->inlinePrefixLbl);
    }

    if (mode == InlineMode::RENAME) {
        std::string curStem = toUtf8(renameItemPath.stem());
        gtk_entry_set_placeholder_text(GTK_ENTRY(this->inlineEntry), _("New name..."));
        gtk_entry_set_text(GTK_ENTRY(this->inlineEntry), curStem.c_str());
    } else {
        gtk_entry_set_placeholder_text(GTK_ENTRY(this->inlineEntry),
                                       mode == InlineMode::NEW_FOLDER ? _("Folder name...") : _("Board name..."));
        gtk_entry_set_text(GTK_ENTRY(this->inlineEntry), "");
    }

    gtk_widget_show(this->inlineCreateRow);
    gtk_widget_show(this->inlineIcon);
    gtk_widget_show(this->inlineEntry);
    gtk_widget_grab_focus(this->inlineEntry);
    if (mode == InlineMode::RENAME) {
        gtk_editable_select_region(GTK_EDITABLE(this->inlineEntry), 0, -1);
    }
}

void SersifProjectsSidebarPage::cancelInlineInput() {
    this->inlineMode = InlineMode::NONE;
    this->inlineTargetDir.clear();
    this->inlineRenamePath.clear();
    if (this->inlineCreateRow) {
        gtk_widget_hide(this->inlineCreateRow);
    }
}

void SersifProjectsSidebarPage::commitInlineInput() {
    if (this->inlineCommitting || this->inlineMode == InlineMode::NONE || !this->inlineEntry) {
        return;
    }
    this->inlineCommitting = true;

    std::string name = gtk_entry_get_text(GTK_ENTRY(this->inlineEntry)) ?
                               gtk_entry_get_text(GTK_ENTRY(this->inlineEntry)) :
                               "";
    while (!name.empty() && (name.front() == ' ' || name.front() == '\t')) {
        name.erase(name.begin());
    }
    while (!name.empty() && (name.back() == ' ' || name.back() == '\t')) {
        name.pop_back();
    }

    const InlineMode mode = this->inlineMode;
    const fs::path dir = this->inlineTargetDir;
    const fs::path oldPath = this->inlineRenamePath;

    cancelInlineInput();
    this->inlineCommitting = false;

    if (name.empty()) {
        return;
    }

    std::error_code ec;
    if (mode == InlineMode::NEW_FILE) {
        fs::create_directories(dir, ec);
        this->expandedFolderPaths.insert(toUtf8(dir));
        fs::path target = dir / fromUtf8(name);
        if (!hasSrbExtension(target)) {
            target += ".srb";
        }
        if (fs::exists(target, ec)) {
            this->control->openProjectTab(target);
        } else {
            this->control->createNewProjectTab(target);
        }
        refreshTree();
    } else if (mode == InlineMode::NEW_FOLDER) {
        this->expandedFolderPaths.insert(toUtf8(dir));
        fs::path newDir = dir / fromUtf8(name);
        fs::create_directories(newDir, ec);
        this->expandedFolderPaths.insert(toUtf8(newDir));
        refreshTree();
    } else if (mode == InlineMode::RENAME) {
        std::string curStem = toUtf8(oldPath.stem());
        if (name == curStem) {
            return;
        }
        const bool isDir = fs::is_directory(oldPath, ec);
        fs::path newPath = oldPath.parent_path() / fromUtf8(name);
        if (!isDir && !hasSrbExtension(newPath)) {
            newPath += oldPath.extension();
        }
        if (fs::exists(newPath, ec)) {
            SrbMsgBox::showErrorToUser(this->control->getGtkWindow(), _("An item with this name already exists."));
            return;
        }
        fs::path eff = this->control->getEffectiveProjectPath();
        if (!eff.empty() && isPathEqualOrInside(eff, oldPath)) {
            this->control->flushCurrentWorkspaceSaveSync();
        }
        fs::rename(oldPath, newPath, ec);
        if (ec) {
            SrbMsgBox::showErrorToUser(this->control->getGtkWindow(), FS(_F("Unable to rename: {1}") % ec.message()));
            return;
        }
        if (isDir) {
            std::set<std::string> nextExpanded;
            std::string oldKey = normalizePathKey(oldPath);
            for (const auto& exp: this->expandedFolderPaths) {
                fs::path expandedPath = fromUtf8(exp);
                if (isPathEqualOrInside(expandedPath, oldPath)) {
                    std::string s = toUtf8(expandedPath.lexically_normal());
                    std::replace(s.begin(), s.end(), '\\', '/');
                    fs::path mapped = (normalizePathKey(expandedPath) == oldKey) ?
                                              newPath :
                                              (newPath / fromUtf8(s.substr(oldKey.size() + 1)));
                    nextExpanded.insert(toUtf8(mapped));
                } else {
                    nextExpanded.insert(exp);
                }
            }
            this->expandedFolderPaths = std::move(nextExpanded);
        }
        if (!this->clipboardPath.empty() && isPathEqualOrInside(this->clipboardPath, oldPath)) {
            this->clipboardPath.clear();
        }
        this->control->remapMovedProjectPaths(oldPath, newPath);
        refreshTree();
    }
}

void SersifProjectsSidebarPage::promptNewProject() {
    if (!this->control || !this->control->getSettings()) {
        return;
    }
    if (!this->control->getSettings()->hasSelectedWorkspace()) {
        this->control->startQuickBoard();
        return;
    }
    beginInlineInput(InlineMode::NEW_FILE, getSelectedTargetDirectory(), {});
}

void SersifProjectsSidebarPage::promptNewFolder() {
    if (!this->control || !this->control->getSettings()) {
        return;
    }
    if (!this->control->getSettings()->hasSelectedWorkspace()) {
        this->control->askToOpenWorkspaceFolder();
        return;
    }
    beginInlineInput(InlineMode::NEW_FOLDER, getSelectedTargetDirectory(), {});
}

void SersifProjectsSidebarPage::promptOpenWorkspaceFolder() {
    if (this->control) {
        this->expandedFolderPaths.clear();
        this->control->askToOpenWorkspaceFolder();
    }
}

void SersifProjectsSidebarPage::promptRenameItem(const fs::path& itemPath) {
    beginInlineInput(InlineMode::RENAME, itemPath.parent_path(), itemPath);
}

void SersifProjectsSidebarPage::promptDeleteItem(const fs::path& itemPath, bool isDir) {
    std::string msg = FS(_F("Permanently delete \"{1}\"?") % toUtf8(itemPath.filename()));
    enum { DEL = 1, CANCEL };
    SrbMsgBox::askQuestion(this->control->getGtkWindow(), _("Confirm"), msg,
                           {{_("Delete"), DEL}, {_("Cancel"), CANCEL}},
                           [this, itemPath, isDir](int resp) {
                               if (resp != DEL) {
                                   return;
                               }
                               // First close any open tabs pointing to or inside the deleted file/folder without saving
                               this->control->closeProjectTabsUnderPath(itemPath);

                               std::error_code ec;
                               if (isDir) {
                                   fs::remove_all(itemPath, ec);
                               } else {
                                   fs::remove(itemPath, ec);
                               }
                               if (ec) {
                                   SrbMsgBox::showErrorToUser(this->control->getGtkWindow(),
                                                              FS(_F("Unable to delete: {1}") % ec.message()));
                                   return;
                               }

                               std::set<std::string> remainingExp;
                               for (const auto& exp: this->expandedFolderPaths) {
                                   if (!isPathEqualOrInside(fromUtf8(exp), itemPath)) {
                                       remainingExp.insert(exp);
                                   }
                               }
                               this->expandedFolderPaths = std::move(remainingExp);

                               if (!this->clipboardPath.empty() && isPathEqualOrInside(this->clipboardPath, itemPath)) {
                                   this->clipboardPath.clear();
                               }
                               this->refreshTree();
                           });
}

void SersifProjectsSidebarPage::copyItem(const fs::path& itemPath, bool isDir) {
    this->clipboardPath = itemPath;
    this->clipboardIsDir = isDir;
}

void SersifProjectsSidebarPage::pasteIntoDirectory(const fs::path& destDir) {
    if (!this->control || !this->control->getSettings() ||
        !this->control->getSettings()->hasSelectedWorkspace()) {
        if (this->control) {
            this->control->askToOpenWorkspaceFolder();
        }
        return;
    }
    std::error_code ec;
    if (this->clipboardPath.empty() || !fs::exists(this->clipboardPath, ec)) {
        return;
    }
    if (this->clipboardIsDir && isPathEqualOrInside(destDir, this->clipboardPath)) {
        SrbMsgBox::showErrorToUser(this->control->getGtkWindow(),
                                   _("Unable to paste a folder inside itself."));
        return;
    }

    fs::path eff = this->control->getEffectiveProjectPath();
    if (!eff.empty() && isPathEqualOrInside(eff, this->clipboardPath)) {
        this->control->flushCurrentWorkspaceSaveSync();
    }

    fs::create_directories(destDir, ec);
    fs::path dst = destDir / this->clipboardPath.filename();
    if (fs::exists(dst, ec)) {
        std::string stem = this->clipboardIsDir ? toUtf8(this->clipboardPath.filename()) :
                                                  toUtf8(this->clipboardPath.stem());
        std::string ext = this->clipboardIsDir ? "" : this->clipboardPath.extension().string();
        for (int idx = 1; idx <= 999; ++idx) {
            std::string candName =
                    (idx == 1) ? (stem + "_copy" + ext) : (stem + "_copy_" + std::to_string(idx) + ext);
            fs::path cand = destDir / fromUtf8(candName);
            if (!fs::exists(cand, ec)) {
                dst = cand;
                break;
            }
        }
    }

    if (this->clipboardIsDir) {
        fs::copy(this->clipboardPath, dst, fs::copy_options::recursive, ec);
    } else {
        fs::copy_file(this->clipboardPath, dst, fs::copy_options::none, ec);
    }
    if (ec) {
        SrbMsgBox::showErrorToUser(this->control->getGtkWindow(), FS(_F("Unable to paste: {1}") % ec.message()));
        return;
    }

    this->expandedFolderPaths.insert(toUtf8(destDir));
    if (!this->projExpanded) {
        toggleProjectsSection();
    }
    refreshTree();
}

void SersifProjectsSidebarPage::moveItemToDirectory(const fs::path& srcPath, const fs::path& destDir) {
    std::error_code ec;
    if (srcPath.empty() || destDir.empty() || !fs::exists(srcPath, ec) || !fs::is_directory(destDir, ec)) {
        return;
    }
    if (fs::equivalent(srcPath.parent_path(), destDir, ec)) {
        return;
    }
    const bool srcIsDir = fs::is_directory(srcPath, ec);
    if (srcIsDir && isPathEqualOrInside(destDir, srcPath)) {
        return;
    }

    fs::path dstPath = destDir / srcPath.filename();
    if (fs::exists(dstPath, ec)) {
        SrbMsgBox::showErrorToUser(this->control->getGtkWindow(),
                                   FS(_F("An item named \"{1}\" already exists in this folder.") %
                                      toUtf8(srcPath.filename())));
        return;
    }

    fs::path eff = this->control->getEffectiveProjectPath();
    if (!eff.empty() && isPathEqualOrInside(eff, srcPath)) {
        this->control->flushCurrentWorkspaceSaveSync();
    }

    fs::rename(srcPath, dstPath, ec);
    if (ec) {
        SrbMsgBox::showErrorToUser(this->control->getGtkWindow(), FS(_F("Unable to move: {1}") % ec.message()));
        return;
    }

    if (srcIsDir) {
        std::set<std::string> nextExpanded;
        std::string oldKey = normalizePathKey(srcPath);
        for (const auto& exp: this->expandedFolderPaths) {
            fs::path expandedPath = fromUtf8(exp);
            if (isPathEqualOrInside(expandedPath, srcPath)) {
                std::string s = toUtf8(expandedPath.lexically_normal());
                std::replace(s.begin(), s.end(), '\\', '/');
                fs::path mapped = (normalizePathKey(expandedPath) == oldKey) ?
                                          dstPath :
                                          (dstPath / fromUtf8(s.substr(oldKey.size() + 1)));
                nextExpanded.insert(toUtf8(mapped));
            } else {
                nextExpanded.insert(exp);
            }
        }
        this->expandedFolderPaths = std::move(nextExpanded);
    }
    this->expandedFolderPaths.insert(toUtf8(destDir));

    if (!this->clipboardPath.empty() && isPathEqualOrInside(this->clipboardPath, srcPath)) {
        this->clipboardPath.clear();
    }

    this->control->remapMovedProjectPaths(srcPath, dstPath);
    refreshTree();
}

void SersifProjectsSidebarPage::onRowExpanded(GtkTreeView*, GtkTreeIter* iter, GtkTreePath*, gpointer selfPtr) {
    auto* self = static_cast<SersifProjectsSidebarPage*>(selfPtr);
    if (self->restoringExpansion) {
        return;
    }
    gchar* rawPath = nullptr;
    gtk_tree_model_get(GTK_TREE_MODEL(self->treeStore), iter, COL_PATH, &rawPath, -1);
    if (rawPath) {
        self->expandedFolderPaths.insert(rawPath);
        g_free(rawPath);
        gtk_tree_store_set(self->treeStore, iter, COL_ICON, "sersif-explorer-folder-open", -1);
    }
}

void SersifProjectsSidebarPage::onRowCollapsed(GtkTreeView*, GtkTreeIter* iter, GtkTreePath*, gpointer selfPtr) {
    auto* self = static_cast<SersifProjectsSidebarPage*>(selfPtr);
    if (self->restoringExpansion) {
        return;
    }
    gchar* rawPath = nullptr;
    gtk_tree_model_get(GTK_TREE_MODEL(self->treeStore), iter, COL_PATH, &rawPath, -1);
    if (rawPath) {
        self->expandedFolderPaths.erase(rawPath);
        g_free(rawPath);
        gtk_tree_store_set(self->treeStore, iter, COL_ICON, "sersif-explorer-folder", -1);
    }
}

void SersifProjectsSidebarPage::onRowActivated(GtkTreeView* tv, GtkTreePath* path, GtkTreeViewColumn*,
                                               gpointer selfPtr) {
    auto* self = static_cast<SersifProjectsSidebarPage*>(selfPtr);
    GtkTreeModel* model = gtk_tree_view_get_model(tv);
    GtkTreeIter iter;
    if (!gtk_tree_model_get_iter(model, &iter, path)) {
        return;
    }
    gchar* rawPath = nullptr;
    gboolean isDir = FALSE;
    gtk_tree_model_get(model, &iter, COL_PATH, &rawPath, COL_IS_DIR, &isDir, -1);
    if (rawPath) {
        fs::path target = fromUtf8(rawPath);
        g_free(rawPath);
        if (!isDir) {
            self->control->openProjectTab(target);
        }
    }
}

gboolean SersifProjectsSidebarPage::onTreeButtonRelease(GtkWidget* widget, GdkEventButton* event, gpointer selfPtr) {
    if (!event || event->button != 1) {
        return FALSE;
    }
    auto* self = static_cast<SersifProjectsSidebarPage*>(selfPtr);
    if (!self->pressOnRow) {
        return FALSE;
    }
    self->pressOnRow = false;

    GtkTreeView* tv = GTK_TREE_VIEW(widget);
    GtkTreePath* path = nullptr;
    if (gtk_tree_view_get_path_at_pos(tv, static_cast<gint>(event->x), static_cast<gint>(event->y), &path, nullptr,
                                      nullptr, nullptr)) {
        gchar* tpStr = gtk_tree_path_to_string(path);
        const bool sameRow = tpStr && self->pressRowPathStr == tpStr;
        if (tpStr) {
            g_free(tpStr);
        }
        if (sameRow) {
            GtkTreeModel* model = gtk_tree_view_get_model(tv);
            GtkTreeIter iter;
            if (gtk_tree_model_get_iter(model, &iter, path)) {
                gchar* rawPath = nullptr;
                gboolean isDir = FALSE;
                gtk_tree_model_get(model, &iter, COL_PATH, &rawPath, COL_IS_DIR, &isDir, -1);
                if (rawPath) {
                    fs::path target = fromUtf8(rawPath);
                    g_free(rawPath);
                    if (!isDir) {
                        self->control->openProjectTab(target);
                    } else {
                        // Only toggle folder if GTK's built-in chevron click did NOT already toggle it
                        const bool curExp = gtk_tree_view_row_expanded(tv, path) != FALSE;
                        if (curExp == self->pressWasExpanded) {
                            if (curExp) {
                                gtk_tree_view_collapse_row(tv, path);
                            } else {
                                gtk_tree_view_expand_row(tv, path, FALSE);
                            }
                        }
                    }
                }
            }
        }
        gtk_tree_path_free(path);
    }
    return FALSE;
}

gboolean SersifProjectsSidebarPage::onTreeButtonPress(GtkWidget* widget, GdkEventButton* event, gpointer selfPtr) {
    auto* self = static_cast<SersifProjectsSidebarPage*>(selfPtr);
    GtkTreeView* tv = GTK_TREE_VIEW(widget);
    self->pressOnRow = false;
    self->pressRowPathStr.clear();

    if (event && event->button == 1) {
        GtkTreePath* p = nullptr;
        if (gtk_tree_view_get_path_at_pos(tv, static_cast<gint>(event->x), static_cast<gint>(event->y), &p, nullptr,
                                          nullptr, nullptr)) {
            self->pressOnRow = true;
            self->pressWasExpanded = gtk_tree_view_row_expanded(tv, p) != FALSE;
            if (gchar* s = gtk_tree_path_to_string(p)) {
                self->pressRowPathStr = s;
                g_free(s);
            }
            gtk_tree_path_free(p);
        }
        return FALSE;
    }

    if (!event || event->button != 3) {
        return FALSE;
    }

    GtkWidget* menu = gtk_menu_new();
    auto addItem = [&](const char* label, auto&& fn) {
        GtkWidget* mi = gtk_menu_item_new_with_label(label);
        using FnType = std::decay_t<decltype(fn)>;
        auto* heapFn = new FnType(std::forward<decltype(fn)>(fn));
        g_signal_connect_data(
                mi, "activate", G_CALLBACK(+[](GtkMenuItem*, gpointer d) { (*static_cast<FnType*>(d))(); }), heapFn,
                +[](gpointer d, GClosure*) { delete static_cast<FnType*>(d); }, GConnectFlags(0));
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), mi);
    };

    std::error_code ec;
    const bool canPaste = !self->clipboardPath.empty() && fs::exists(self->clipboardPath, ec);
    fs::path wsRoot = fromUtf8(self->control->getSettings()->getSersifWorkspaceFolder());

    GtkTreePath* path = nullptr;
    if (!gtk_tree_view_get_path_at_pos(tv, static_cast<gint>(event->x), static_cast<gint>(event->y), &path, nullptr,
                                       nullptr, nullptr)) {
        // Right-clicked empty workspace space
        const bool hasWs = self->control->getSettings()->hasSelectedWorkspace();
        if (hasWs) {
            addItem(_("New Board..."), [self, wsRoot]() { self->beginInlineInput(InlineMode::NEW_FILE, wsRoot, {}); });
            addItem(_("New Folder..."),
                    [self, wsRoot]() { self->beginInlineInput(InlineMode::NEW_FOLDER, wsRoot, {}); });
            if (canPaste) {
                addItem(_("Paste"), [self, wsRoot]() { self->pasteIntoDirectory(wsRoot); });
            }
        } else {
            addItem(_("New Board..."), [self]() { self->control->startQuickBoard(); });
            addItem(_("New Folder..."), [self]() { self->control->askToOpenWorkspaceFolder(); });
            addItem(_("Open Folder..."), [self]() { self->control->askToOpenWorkspaceFolder(); });
        }
        gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
        addItem(_("Refresh"), [self]() { self->refreshTree(); });
        gtk_widget_show_all(menu);
        gtk_menu_popup_at_pointer(GTK_MENU(menu), reinterpret_cast<GdkEvent*>(event));
        return TRUE;
    }

    GtkTreeSelection* sel = gtk_tree_view_get_selection(tv);
    gtk_tree_selection_select_path(sel, path);

    GtkTreeModel* model = gtk_tree_view_get_model(tv);
    GtkTreeIter iter;
    gchar* rawPath = nullptr;
    gboolean isDir = FALSE;
    if (gtk_tree_model_get_iter(model, &iter, path)) {
        gtk_tree_model_get(model, &iter, COL_PATH, &rawPath, COL_IS_DIR, &isDir, -1);
    }
    gtk_tree_path_free(path);
    if (!rawPath) {
        gtk_widget_destroy(menu);
        return FALSE;
    }
    fs::path itemPath = fromUtf8(rawPath);
    g_free(rawPath);
    fs::path targetDir = isDir ? itemPath : itemPath.parent_path();

    if (!isDir) {
        addItem(_("Open"), [self, itemPath]() { self->control->openProjectTab(itemPath); });
    } else {
        addItem(_("New Board Here..."), [self]() { self->promptNewProject(); });
        addItem(_("New Folder Here..."), [self]() { self->promptNewFolder(); });
    }
    addItem(_("Copy"), [self, itemPath, isDir]() { self->copyItem(itemPath, isDir != FALSE); });
    if (canPaste) {
        addItem(_("Paste"), [self, targetDir]() { self->pasteIntoDirectory(targetDir); });
    }
    addItem(_("Rename..."), [self, itemPath]() { self->promptRenameItem(itemPath); });
    addItem(_("Reveal in File Explorer"), [itemPath, isDir]() {
        fs::path folder = isDir ? itemPath : itemPath.parent_path();
        if (gchar* uri = g_filename_to_uri(toUtf8(folder).c_str(), nullptr, nullptr)) {
            g_app_info_launch_default_for_uri(uri, nullptr, nullptr);
            g_free(uri);
        }
    });
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), gtk_separator_menu_item_new());
    addItem(_("Delete"), [self, itemPath, isDir]() { self->promptDeleteItem(itemPath, isDir != FALSE); });

    gtk_widget_show_all(menu);
    gtk_menu_popup_at_pointer(GTK_MENU(menu), reinterpret_cast<GdkEvent*>(event));
    return TRUE;
}

gboolean SersifProjectsSidebarPage::onTreeKeyPress(GtkWidget* widget, GdkEventKey* event, gpointer selfPtr) {
    if (!event) {
        return FALSE;
    }
    auto* self = static_cast<SersifProjectsSidebarPage*>(selfPtr);
    GtkTreeSelection* sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(widget));
    GtkTreeModel* model = nullptr;
    GtkTreeIter iter;
    const bool hasSel = sel && gtk_tree_selection_get_selected(sel, &model, &iter);

    fs::path itemPath;
    gboolean isDir = FALSE;
    if (hasSel) {
        gchar* rawPath = nullptr;
        gtk_tree_model_get(model, &iter, COL_PATH, &rawPath, COL_IS_DIR, &isDir, -1);
        if (rawPath) {
            itemPath = fromUtf8(rawPath);
            g_free(rawPath);
        }
    }

    const bool ctrl = (event->state & GDK_CONTROL_MASK) != 0;
    if (ctrl && (event->keyval == GDK_KEY_c || event->keyval == GDK_KEY_C) && !itemPath.empty()) {
        self->copyItem(itemPath, isDir != FALSE);
        return TRUE;
    }
    if (ctrl && (event->keyval == GDK_KEY_v || event->keyval == GDK_KEY_V)) {
        fs::path destDir = self->getSelectedTargetDirectory();
        self->pasteIntoDirectory(destDir);
        return TRUE;
    }
    if (event->keyval == GDK_KEY_F2 && !itemPath.empty()) {
        self->promptRenameItem(itemPath);
        return TRUE;
    }
    if (event->keyval == GDK_KEY_Delete && !itemPath.empty()) {
        self->promptDeleteItem(itemPath, isDir != FALSE);
        return TRUE;
    }
    return FALSE;
}

void SersifProjectsSidebarPage::onTreeDragBegin(GtkWidget*, GdkDragContext*, gpointer selfPtr) {
    static_cast<SersifProjectsSidebarPage*>(selfPtr)->pressOnRow = false;
}

void SersifProjectsSidebarPage::onTreeDragDataGet(GtkWidget* widget, GdkDragContext*, GtkSelectionData* data, guint,
                                                  guint, gpointer selfPtr) {
    auto* self = static_cast<SersifProjectsSidebarPage*>(selfPtr);
    GtkTreeView* tv = GTK_TREE_VIEW(widget);
    GtkTreeModel* model = gtk_tree_view_get_model(tv);
    GtkTreeIter iter;
    bool found = false;

    if (!self->pressRowPathStr.empty()) {
        if (GtkTreePath* tp = gtk_tree_path_new_from_string(self->pressRowPathStr.c_str())) {
            found = gtk_tree_model_get_iter(model, &iter, tp) != FALSE;
            gtk_tree_path_free(tp);
        }
    }
    if (!found) {
        GtkTreeSelection* sel = gtk_tree_view_get_selection(tv);
        found = sel && gtk_tree_selection_get_selected(sel, nullptr, &iter) != FALSE;
    }

    if (found) {
        gchar* rawPath = nullptr;
        gtk_tree_model_get(model, &iter, COL_PATH, &rawPath, -1);
        if (rawPath) {
            gtk_selection_data_set(data, gdk_atom_intern_static_string("SERSIF_EXPLORER_PATH"), 8,
                                   reinterpret_cast<const guchar*>(rawPath), static_cast<gint>(std::strlen(rawPath)));
            g_free(rawPath);
        }
    }
    g_signal_stop_emission_by_name(widget, "drag-data-get");
}

gboolean SersifProjectsSidebarPage::onTreeDragMotion(GtkWidget* widget, GdkDragContext* context, gint x, gint y,
                                                     guint time, gpointer) {
    GtkTreeView* tv = GTK_TREE_VIEW(widget);
    GtkTreePath* destPath = nullptr;
    GtkTreeViewDropPosition pos = GTK_TREE_VIEW_DROP_INTO_OR_AFTER;
    if (gtk_tree_view_get_dest_row_at_pos(tv, x, y, &destPath, &pos)) {
        GtkTreeModel* model = gtk_tree_view_get_model(tv);
        GtkTreeIter iter;
        gboolean isDir = FALSE;
        if (gtk_tree_model_get_iter(model, &iter, destPath)) {
            gtk_tree_model_get(model, &iter, COL_IS_DIR, &isDir, -1);
        }
        if (isDir) {
            gtk_tree_view_set_drag_dest_row(tv, destPath, GTK_TREE_VIEW_DROP_INTO_OR_AFTER);
        } else if (gtk_tree_path_up(destPath) && gtk_tree_path_get_depth(destPath) > 0) {
            gtk_tree_view_set_drag_dest_row(tv, destPath, GTK_TREE_VIEW_DROP_INTO_OR_AFTER);
        } else {
            gtk_tree_view_set_drag_dest_row(tv, nullptr, GTK_TREE_VIEW_DROP_AFTER);
        }
        gtk_tree_path_free(destPath);
    } else {
        gtk_tree_view_set_drag_dest_row(tv, nullptr, GTK_TREE_VIEW_DROP_AFTER);
    }
    gdk_drag_status(context, GDK_ACTION_MOVE, time);
    return TRUE;
}

void SersifProjectsSidebarPage::onTreeDragLeave(GtkWidget* widget, GdkDragContext*, guint, gpointer) {
    gtk_tree_view_set_drag_dest_row(GTK_TREE_VIEW(widget), nullptr, GTK_TREE_VIEW_DROP_AFTER);
}

gboolean SersifProjectsSidebarPage::onTreeDragDrop(GtkWidget* widget, GdkDragContext* context, gint, gint, guint time,
                                                   gpointer) {
    gtk_drag_get_data(widget, context, gdk_atom_intern_static_string("SERSIF_EXPLORER_PATH"), time);
    return TRUE;
}

void SersifProjectsSidebarPage::onTreeDragDataReceived(GtkWidget* widget, GdkDragContext* context, gint x, gint y,
                                                       GtkSelectionData* data, guint, guint time, gpointer selfPtr) {
    auto* self = static_cast<SersifProjectsSidebarPage*>(selfPtr);
    GtkTreeView* tv = GTK_TREE_VIEW(widget);
    gtk_tree_view_set_drag_dest_row(tv, nullptr, GTK_TREE_VIEW_DROP_AFTER);
    g_signal_stop_emission_by_name(widget, "drag-data-received");

    if (!self->control || !self->control->getSettings() ||
        !self->control->getSettings()->hasSelectedWorkspace()) {
        gtk_drag_finish(context, FALSE, FALSE, time);
        if (self->control) {
            self->control->askToOpenWorkspaceFolder();
        }
        return;
    }

    const gint len = gtk_selection_data_get_length(data);
    const guchar* bytes = gtk_selection_data_get_data(data);
    if (!bytes || len <= 0) {
        gtk_drag_finish(context, FALSE, FALSE, time);
        return;
    }

    fs::path srcPath = fromUtf8(std::string(reinterpret_cast<const char*>(bytes), static_cast<size_t>(len)));
    fs::path destDir = fromUtf8(self->control->getSettings()->getSersifWorkspaceFolder());

    GtkTreePath* destPath = nullptr;
    if (gtk_tree_view_get_dest_row_at_pos(tv, x, y, &destPath, nullptr)) {
        GtkTreeModel* model = gtk_tree_view_get_model(tv);
        GtkTreeIter iter;
        if (gtk_tree_model_get_iter(model, &iter, destPath)) {
            gchar* rawPath = nullptr;
            gboolean isDir = FALSE;
            gtk_tree_model_get(model, &iter, COL_PATH, &rawPath, COL_IS_DIR, &isDir, -1);
            if (rawPath) {
                fs::path hovered = fromUtf8(rawPath);
                g_free(rawPath);
                destDir = isDir ? hovered : hovered.parent_path();
            }
        }
        gtk_tree_path_free(destPath);
    }

    self->moveItemToDirectory(srcPath, destDir);
    gtk_drag_finish(context, TRUE, FALSE, time);
}
