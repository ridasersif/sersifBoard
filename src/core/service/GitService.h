/*
 * Sersif Board
 *
 * Asynchronous Background Git Service Layer (UI-decoupled)
 *
 * Executes all git commands on a dedicated background worker thread so the
 * whiteboard and main GTK loop remain completely responsive at all times.
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace sersif::service {

struct GitFileChange {
    std::string path;      ///< Path relative to repo root (UTF-8, forward slashes)
    std::string origPath;  ///< Original path when renamed ('R')
    char indexStatus = ' ';
    char worktreeStatus = ' ';

    bool isStaged() const { return indexStatus != ' ' && indexStatus != '?'; }
    bool hasWorktreeChange() const { return worktreeStatus != ' '; }
    bool isUntracked() const { return indexStatus == '?' && worktreeStatus == '?'; }
    bool isConflict() const {
        return indexStatus == 'U' || worktreeStatus == 'U' || (indexStatus == 'A' && worktreeStatus == 'A') ||
               (indexStatus == 'D' && worktreeStatus == 'D');
    }
};

struct GitCommitEntry {
    std::string hash;
    std::string shortHash;
    std::vector<std::string> parents;
    std::string refs;
    std::string subject;
    std::string author;
    std::string relDate;

    // Precomputed graph topology for instant Cairo rendering
    int lane = 0;
    std::vector<int> passThroughLanes;  ///< Vertical lanes passing cleanly through this row
    std::vector<int> mergeFromLanes;    ///< Other lanes converging into this commit's lane
    std::vector<int> branchToLanes;     ///< Parent lanes forked out from this commit's lane
    int maxLaneWidth = 1;
};

struct GitRepoSnapshot {
    bool gitAvailable = false;
    bool isRepo = false;
    std::string workspacePath;
    std::string repoRoot;
    std::string branch;
    std::string upstream;
    int ahead = 0;
    int behind = 0;
    std::vector<GitFileChange> stagedChanges;
    std::vector<GitFileChange> unstagedChanges;
    std::vector<GitCommitEntry> commits;
    std::vector<std::string> branches;
    std::string errorMessage;

    size_t totalChanges() const { return stagedChanges.size() + unstagedChanges.size(); }
};

struct GitOpResult {
    bool ok = false;
    std::string summary;
    std::string output;
};

/**
 * Decoupled asynchronous Git service.
 * All public methods return immediately and invoke callbacks on the GLib main loop.
 */
class GitService {
public:
    using StatusCallback = std::function<void(GitRepoSnapshot)>;
    using OpCallback = std::function<void(GitOpResult)>;

    GitService();
    ~GitService();

    GitService(const GitService&) = delete;
    GitService& operator=(const GitService&) = delete;

    /// Queue a background repository status + graph refresh (coalesces redundant requests).
    void refreshAsync(std::string workspacePath, StatusCallback cb);

    /// Stage specific files relative to repoRoot.
    void stageFilesAsync(std::string repoRoot, std::vector<std::string> relPaths, OpCallback cb);

    /// Unstage specific files relative to repoRoot.
    void unstageFilesAsync(std::string repoRoot, std::vector<std::string> relPaths, OpCallback cb);

    /// Stage all changes (including untracked files).
    void stageAllAsync(std::string repoRoot, OpCallback cb);

    /// Unstage all staged changes.
    void unstageAllAsync(std::string repoRoot, OpCallback cb);

    /// Discard working-tree changes; untracked entries are deleted via git clean.
    void discardFilesAsync(std::string repoRoot, std::vector<std::pair<std::string, bool>> filesWithUntracked,
                           OpCallback cb);

    /// Commit staged changes using message passed safely over stdin.
    void commitAsync(std::string repoRoot, std::string message, OpCallback cb);

    /// Push current branch to remote.
    void pushAsync(std::string repoRoot, OpCallback cb);

    /// Pull changes from remote.
    void pullAsync(std::string repoRoot, OpCallback cb);

    /// Fetch from all remotes.
    void fetchAsync(std::string repoRoot, OpCallback cb);

    /// Initialize a new Git repository in folderPath.
    void initRepoAsync(std::string folderPath, OpCallback cb);

    /// Switch to an existing branch or create & switch to a new branch.
    void checkoutBranchAsync(std::string repoRoot, std::string branch, bool createNew, OpCallback cb);

    /// Load diff preview text for a file asynchronously.
    void getFileDiffAsync(std::string repoRoot, std::string relPath, bool staged, bool untracked, OpCallback cb);

private:
    struct Impl;
    std::unique_ptr<Impl> impl;

    void enqueueOp(std::function<void()> task);
    void dispatchToMainLoop(std::function<void()> fn);
};

}  // namespace sersif::service
