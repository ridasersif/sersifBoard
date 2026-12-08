/*
 * Sersif Board
 *
 * Clean VS Code-style Projects & Folders Explorer Sidebar Page
 */

#pragma once

#include <set>
#include <string>

#include <gtk/gtk.h>

#include "gui/sidebar/AbstractSidebarPage.h"
#include "model/DocumentChangeType.h"

#include "filesystem.h"

class Control;

class SersifProjectsSidebarPage: public AbstractSidebarPage {
public:
    explicit SersifProjectsSidebarPage(Control* control);
    ~SersifProjectsSidebarPage() override;

public:
    void enableSidebar() override;
    void disableSidebar() override;
    void layout() override;

    std::string getName() override;
    std::string getIconName() override;
    bool hasData() override;
    GtkWidget* getWidget() override;

    void documentChanged(DocumentChangeType type) override;

    void refreshTree();

private:
    enum class InlineMode { NONE, NEW_FILE, NEW_FOLDER, RENAME };

    void populateDirectory(GtkTreeIter* parentIter, const fs::path& dirPath, const fs::path& activePath);
    void restoreExpandedRows(GtkTreeIter* parentIter);
    fs::path getSelectedTargetDirectory() const;
    void toggleProjectsSection();

    void beginInlineInput(InlineMode mode, const fs::path& targetDir, const fs::path& renameItemPath);
    void commitInlineInput();
    void cancelInlineInput();

    void promptNewProject();
    void promptNewFolder();
    void promptOpenWorkspaceFolder();
    void promptRenameItem(const fs::path& itemPath);
    void promptDeleteItem(const fs::path& itemPath, bool isDir);
    void copyItem(const fs::path& itemPath, bool isDir);
    void pasteIntoDirectory(const fs::path& destDir);
    void moveItemToDirectory(const fs::path& srcPath, const fs::path& destDir);

    static void onRowActivated(GtkTreeView* tv, GtkTreePath* path, GtkTreeViewColumn* col, gpointer selfPtr);
    static void onRowExpanded(GtkTreeView* tv, GtkTreeIter* iter, GtkTreePath* path, gpointer selfPtr);
    static void onRowCollapsed(GtkTreeView* tv, GtkTreeIter* iter, GtkTreePath* path, gpointer selfPtr);
    static gboolean onTreeButtonPress(GtkWidget* widget, GdkEventButton* event, gpointer selfPtr);
    static gboolean onTreeButtonRelease(GtkWidget* widget, GdkEventButton* event, gpointer selfPtr);
    static gboolean onTreeKeyPress(GtkWidget* widget, GdkEventKey* event, gpointer selfPtr);
    static void onTreeDragBegin(GtkWidget* widget, GdkDragContext* context, gpointer selfPtr);
    static void onTreeDragDataGet(GtkWidget* widget, GdkDragContext* context, GtkSelectionData* data, guint info,
                                  guint time, gpointer selfPtr);
    static gboolean onTreeDragMotion(GtkWidget* widget, GdkDragContext* context, gint x, gint y, guint time,
                                     gpointer selfPtr);
    static void onTreeDragLeave(GtkWidget* widget, GdkDragContext* context, guint time, gpointer selfPtr);
    static gboolean onTreeDragDrop(GtkWidget* widget, GdkDragContext* context, gint x, gint y, guint time,
                                   gpointer selfPtr);
    static void onTreeDragDataReceived(GtkWidget* widget, GdkDragContext* context, gint x, gint y,
                                       GtkSelectionData* data, guint info, guint time, gpointer selfPtr);

private:
    GtkWidget* rootBox = nullptr;
    GtkWidget* projChevronLbl = nullptr;
    GtkWidget* projFolderLbl = nullptr;
    GtkWidget* inlineCreateRow = nullptr;
    GtkWidget* inlineIcon = nullptr;
    GtkWidget* inlinePrefixLbl = nullptr;
    GtkWidget* inlineEntry = nullptr;
    GtkWidget* projScroll = nullptr;
    GtkWidget* treeView = nullptr;
    GtkTreeStore* treeStore = nullptr;
    InlineMode inlineMode = InlineMode::NONE;
    fs::path inlineTargetDir;
    fs::path inlineRenamePath;
    fs::path clipboardPath;
    bool clipboardIsDir = false;
    bool inlineCommitting = false;
    bool projExpanded = true;
    std::set<std::string> expandedFolderPaths;
    bool restoringExpansion = false;
    bool pressOnRow = false;
    bool pressWasExpanded = false;
    std::string pressRowPathStr;
};
