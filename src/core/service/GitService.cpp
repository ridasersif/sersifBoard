#include "GitService.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <sstream>
#include <string_view>
#include <utility>

#include <glib.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <cstdio>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace sersif::service {
namespace {

struct CmdResult {
    int exitCode = -1;
    std::string stdoutData;
    std::string stderrData;
    bool launched = false;
};

#ifdef _WIN32
std::wstring utf8ToWide(std::string_view s) {
    if (s.empty()) {
        return {};
    }
    int len = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    if (len <= 0) {
        return {};
    }
    std::wstring out(static_cast<size_t>(len), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), len);
    return out;
}

std::string wideToUtf8(std::wstring_view w) {
    if (w.empty()) {
        return {};
    }
    int len = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (len <= 0) {
        return {};
    }
    std::string out(static_cast<size_t>(len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), len, nullptr, nullptr);
    return out;
}

std::wstring quoteWinArg(const std::wstring& arg) {
    if (arg.empty()) {
        return L"\"\"";
    }
    const bool needsQuotes = arg.find_first_of(L" \t\n\v\"") != std::wstring::npos;
    if (!needsQuotes) {
        return arg;
    }
    std::wstring out = L"\"";
    size_t backslashes = 0;
    for (wchar_t ch: arg) {
        if (ch == L'\\') {
            ++backslashes;
        } else if (ch == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
            backslashes = 0;
        } else {
            out.append(backslashes, L'\\');
            backslashes = 0;
            out.push_back(ch);
        }
    }
    out.append(backslashes * 2, L'\\');
    out.push_back(L'"');
    return out;
}

std::wstring findGitExecutableWin() {
    wchar_t buf[MAX_PATH]{};
    DWORD n = SearchPathW(nullptr, L"git.exe", nullptr, MAX_PATH, buf, nullptr);
    if (n > 0 && n < MAX_PATH) {
        return std::wstring(buf, n);
    }
    static constexpr const wchar_t* kCandidates[] = {
            L"C:\\Program Files\\Git\\cmd\\git.exe",
            L"C:\\Program Files\\Git\\bin\\git.exe",
            L"C:\\Program Files (x86)\\Git\\cmd\\git.exe",
            L"C:\\msys64\\usr\\bin\\git.exe",
    };
    for (const wchar_t* c: kCandidates) {
        DWORD attr = GetFileAttributesW(c);
        if (attr != INVALID_FILE_ATTRIBUTES && !(attr & FILE_ATTRIBUTE_DIRECTORY)) {
            return std::wstring(c);
        }
    }
    return {};
}

std::string readAllFromPipe(HANDLE pipe) {
    std::string data;
    std::array<char, 4096> buf{};
    DWORD bytesRead = 0;
    while (ReadFile(pipe, buf.data(), static_cast<DWORD>(buf.size()), &bytesRead, nullptr) && bytesRead > 0) {
        data.append(buf.data(), bytesRead);
    }
    return data;
}

CmdResult runGitProcessWin(const std::wstring& gitExe, const std::string& workingDir,
                           const std::vector<std::string>& args, const std::string& stdinData = {}) {
    CmdResult res;
    if (gitExe.empty()) {
        return res;
    }

    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE inRead = nullptr, inWrite = nullptr;
    HANDLE outRead = nullptr, outWrite = nullptr;
    HANDLE errRead = nullptr, errWrite = nullptr;

    if (!CreatePipe(&inRead, &inWrite, &sa, 0) || !CreatePipe(&outRead, &outWrite, &sa, 0) ||
        !CreatePipe(&errRead, &errWrite, &sa, 0)) {
        if (inRead) CloseHandle(inRead);
        if (inWrite) CloseHandle(inWrite);
        if (outRead) CloseHandle(outRead);
        if (outWrite) CloseHandle(outWrite);
        if (errRead) CloseHandle(errRead);
        if (errWrite) CloseHandle(errWrite);
        return res;
    }

    SetHandleInformation(inWrite, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(outRead, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(errRead, HANDLE_FLAG_INHERIT, 0);

    std::wstring cmdLine = quoteWinArg(gitExe);
    cmdLine += L" -c core.quotePath=false";
    for (const auto& a: args) {
        cmdLine.push_back(L' ');
        cmdLine += quoteWinArg(utf8ToWide(a));
    }

    // Build child environment preserving existing env + setting GIT_TERMINAL_PROMPT=0
    std::wstring envBlock;
    if (LPWCH rawEnv = GetEnvironmentStringsW()) {
        const wchar_t* cur = rawEnv;
        bool hasPromptVar = false;
        while (*cur != L'\0') {
            std::wstring entry(cur);
            cur += entry.size() + 1;
            if (entry.rfind(L"GIT_TERMINAL_PROMPT=", 0) == 0) {
                hasPromptVar = true;
                envBlock.append(L"GIT_TERMINAL_PROMPT=0");
            } else {
                envBlock.append(entry);
            }
            envBlock.push_back(L'\0');
        }
        if (!hasPromptVar) {
            envBlock.append(L"GIT_TERMINAL_PROMPT=0");
            envBlock.push_back(L'\0');
        }
        envBlock.push_back(L'\0');
        FreeEnvironmentStringsW(rawEnv);
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    si.hStdInput = inRead;
    si.hStdOutput = outWrite;
    si.hStdError = errWrite;

    PROCESS_INFORMATION pi{};
    std::wstring cwdWide = utf8ToWide(workingDir);
    LPCWSTR cwdPtr = cwdWide.empty() ? nullptr : cwdWide.c_str();

    BOOL created = CreateProcessW(gitExe.c_str(), cmdLine.data(), nullptr, nullptr, TRUE,
                                  CREATE_NO_WINDOW | CREATE_UNICODE_ENVIRONMENT,
                                  envBlock.empty() ? nullptr : envBlock.data(), cwdPtr, &si, &pi);

    CloseHandle(inRead);
    CloseHandle(outWrite);
    CloseHandle(errWrite);

    if (!created) {
        CloseHandle(inWrite);
        CloseHandle(outRead);
        CloseHandle(errRead);
        return res;
    }

    res.launched = true;

    if (!stdinData.empty()) {
        size_t offset = 0;
        while (offset < stdinData.size()) {
            DWORD written = 0;
            DWORD chunk = static_cast<DWORD>(std::min<size_t>(stdinData.size() - offset, 8192));
            if (!WriteFile(inWrite, stdinData.data() + offset, chunk, &written, nullptr) || written == 0) {
                break;
            }
            offset += written;
        }
    }
    CloseHandle(inWrite);

    // Drain stderr on helper thread to prevent pipe buffer deadlocks
    std::thread errThread([errRead, &res]() { res.stderrData = readAllFromPipe(errRead); });
    res.stdoutData = readAllFromPipe(outRead);
    errThread.join();

    CloseHandle(outRead);
    CloseHandle(errRead);

    WaitForSingleObject(pi.hProcess, 45000);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    res.exitCode = static_cast<int>(exitCode);

    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return res;
}
#endif

std::string trimAscii(std::string s) {
    auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
    s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
    return s;
}

void parseBranchHeader(const std::string& header, GitRepoSnapshot& snap) {
    // Format examples:
    // "## No commits yet on main"
    // "## Initial commit on main"
    // "## HEAD (no branch)"
    // "## main...origin/main [ahead 2, behind 1]"
    // "## main"
    std::string body = header.size() >= 3 && header.rfind("## ", 0) == 0 ? header.substr(3) : header;
    static constexpr const char* kNoCommits = "No commits yet on ";
    static constexpr const char* kInitCommit = "Initial commit on ";
    if (body.rfind(kNoCommits, 0) == 0) {
        snap.branch = body.substr(std::char_traits<char>::length(kNoCommits));
        return;
    }
    if (body.rfind(kInitCommit, 0) == 0) {
        snap.branch = body.substr(std::char_traits<char>::length(kInitCommit));
        return;
    }

    size_t bracketPos = body.find(" [");
    std::string refPart = bracketPos == std::string::npos ? body : body.substr(0, bracketPos);
    std::string metaPart = bracketPos == std::string::npos ? "" : body.substr(bracketPos + 2);
    if (!metaPart.empty() && metaPart.back() == ']') {
        metaPart.pop_back();
    }

    size_t dots = refPart.find("...");
    if (dots != std::string::npos) {
        snap.branch = refPart.substr(0, dots);
        snap.upstream = refPart.substr(dots + 3);
    } else {
        snap.branch = refPart;
    }

    if (!metaPart.empty()) {
        auto parseCount = [&metaPart](const char* key) -> int {
            size_t p = metaPart.find(key);
            if (p == std::string::npos) {
                return 0;
            }
            p += std::char_traits<char>::length(key);
            int val = 0;
            while (p < metaPart.size() && std::isdigit(static_cast<unsigned char>(metaPart[p]))) {
                val = val * 10 + (metaPart[p] - '0');
                ++p;
            }
            return val;
        };
        snap.ahead = parseCount("ahead ");
        snap.behind = parseCount("behind ");
    }
}

void parsePorcelainZ(const std::string& raw, GitRepoSnapshot& snap) {
    std::vector<std::string> tokens;
    size_t start = 0;
    while (start < raw.size()) {
        size_t nul = raw.find('\0', start);
        if (nul == std::string::npos) {
            tokens.emplace_back(raw.substr(start));
            break;
        }
        tokens.emplace_back(raw.substr(start, nul - start));
        start = nul + 1;
    }

    size_t idx = 0;
    if (idx < tokens.size() && tokens[idx].rfind("## ", 0) == 0) {
        parseBranchHeader(tokens[idx], snap);
        ++idx;
    }

    while (idx < tokens.size()) {
        const std::string& tok = tokens[idx++];
        if (tok.size() < 4 || tok[2] != ' ') {
            continue;
        }
        GitFileChange ch;
        ch.indexStatus = tok[0];
        ch.worktreeStatus = tok[1];
        ch.path = tok.substr(3);
        if ((ch.indexStatus == 'R' || ch.indexStatus == 'C' || ch.worktreeStatus == 'R' || ch.worktreeStatus == 'C') &&
            idx < tokens.size()) {
            ch.origPath = tokens[idx++];
        }

        if (ch.isUntracked()) {
            snap.unstagedChanges.push_back(ch);
        } else {
            if (ch.isStaged()) {
                snap.stagedChanges.push_back(ch);
            }
            if (ch.hasWorktreeChange()) {
                snap.unstagedChanges.push_back(ch);
            }
        }
    }
}

void computeGraphLanes(std::vector<GitCommitEntry>& commits) {
    std::vector<std::string> activeHeads;
    for (auto& c: commits) {
        // Record lanes entering this row
        int myLane = -1;
        std::vector<int> mergingFrom;
        for (int i = 0; i < static_cast<int>(activeHeads.size()); ++i) {
            if (activeHeads[i] == c.hash) {
                if (myLane == -1) {
                    myLane = i;
                } else {
                    mergingFrom.push_back(i);
                    activeHeads[i].clear();
                }
            }
        }
        if (myLane == -1) {
            for (int i = 0; i < static_cast<int>(activeHeads.size()); ++i) {
                if (activeHeads[i].empty()) {
                    myLane = i;
                    activeHeads[i] = c.hash;
                    break;
                }
            }
            if (myLane == -1) {
                myLane = static_cast<int>(activeHeads.size());
                activeHeads.push_back(c.hash);
            }
        }

        c.lane = myLane;
        c.mergeFromLanes = std::move(mergingFrom);

        for (int i = 0; i < static_cast<int>(activeHeads.size()); ++i) {
            if (!activeHeads[i].empty() && i != myLane) {
                c.passThroughLanes.push_back(i);
            }
        }

        // Advance lane(s) toward parents
        if (c.parents.empty()) {
            activeHeads[myLane].clear();
        } else {
            activeHeads[myLane] = c.parents[0];
            c.branchToLanes.push_back(myLane);

            for (size_t p = 1; p < c.parents.size(); ++p) {
                const std::string& ph = c.parents[p];
                int pLane = -1;
                for (int i = 0; i < static_cast<int>(activeHeads.size()); ++i) {
                    if (activeHeads[i] == ph) {
                        pLane = i;
                        break;
                    }
                }
                if (pLane == -1) {
                    for (int i = 0; i < static_cast<int>(activeHeads.size()); ++i) {
                        if (activeHeads[i].empty()) {
                            pLane = i;
                            activeHeads[i] = ph;
                            break;
                        }
                    }
                    if (pLane == -1) {
                        pLane = static_cast<int>(activeHeads.size());
                        activeHeads.push_back(ph);
                    }
                }
                c.branchToLanes.push_back(pLane);
            }
        }

        while (!activeHeads.empty() && activeHeads.back().empty()) {
            activeHeads.pop_back();
        }
        c.maxLaneWidth = std::max(1, static_cast<int>(activeHeads.size()));
        c.maxLaneWidth = std::max(c.maxLaneWidth, myLane + 1);
        for (int l: c.passThroughLanes) {
            c.maxLaneWidth = std::max(c.maxLaneWidth, l + 1);
        }
        for (int l: c.mergeFromLanes) {
            c.maxLaneWidth = std::max(c.maxLaneWidth, l + 1);
        }
        for (int l: c.branchToLanes) {
            c.maxLaneWidth = std::max(c.maxLaneWidth, l + 1);
        }
    }
}

void parseCommitLog(const std::string& raw, std::vector<GitCommitEntry>& out) {
    size_t pos = 0;
    while (pos < raw.size()) {
        size_t recEnd = raw.find('\x1e', pos);
        std::string rec = recEnd == std::string::npos ? raw.substr(pos) : raw.substr(pos, recEnd - pos);
        pos = recEnd == std::string::npos ? raw.size() : recEnd + 1;

        rec = trimAscii(rec);
        if (rec.empty()) {
            continue;
        }

        std::vector<std::string> fields;
        size_t fStart = 0;
        while (true) {
            size_t fSep = rec.find('\x1f', fStart);
            if (fSep == std::string::npos) {
                fields.push_back(rec.substr(fStart));
                break;
            }
            fields.push_back(rec.substr(fStart, fSep - fStart));
            fStart = fSep + 1;
        }
        if (fields.size() < 6) {
            continue;
        }

        GitCommitEntry e;
        e.hash = trimAscii(fields[0]);
        e.shortHash = e.hash.size() >= 7 ? e.hash.substr(0, 7) : e.hash;

        std::istringstream pss(fields[1]);
        std::string p;
        while (pss >> p) {
            e.parents.push_back(p);
        }

        e.refs = trimAscii(fields[2]);
        e.subject = trimAscii(fields[3]);
        e.author = trimAscii(fields[4]);
        e.relDate = trimAscii(fields[5]);
        out.push_back(std::move(e));
    }

    computeGraphLanes(out);
}

}  // namespace

struct GitService::Impl {
    std::mutex mutex;
    std::condition_variable cv;
    std::deque<std::function<void()>> opQueue;

    bool pendingRefresh = false;
    std::string pendingRefreshPath;
    StatusCallback pendingRefreshCb;

    bool started = false;
    bool stopRequested = false;
    std::thread worker;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);

#ifdef _WIN32
    std::wstring gitExe;
    bool gitSearched = false;
#endif

    void ensureStarted(GitService* owner) {
        if (started) {
            return;
        }
        started = true;
        worker = std::thread([this, owner]() { runLoop(owner); });
    }

    CmdResult runGit(const std::string& cwd, const std::vector<std::string>& args, const std::string& stdinData = {}) {
#ifdef _WIN32
        if (!gitSearched) {
            gitExe = findGitExecutableWin();
            gitSearched = true;
        }
        return runGitProcessWin(gitExe, cwd, args, stdinData);
#else
        (void)cwd;
        (void)args;
        (void)stdinData;
        return {};
#endif
    }

    bool hasGitBinary() {
#ifdef _WIN32
        if (!gitSearched) {
            gitExe = findGitExecutableWin();
            gitSearched = true;
        }
        return !gitExe.empty();
#else
        return false;
#endif
    }

    GitRepoSnapshot collectSnapshot(const std::string& workspacePath) {
        GitRepoSnapshot snap;
        snap.workspacePath = workspacePath;
        snap.gitAvailable = hasGitBinary();
        if (!snap.gitAvailable) {
            snap.errorMessage = "Git introuvable sur le système";
            return snap;
        }
        if (workspacePath.empty()) {
            return snap;
        }

        CmdResult top = runGit(workspacePath, {"rev-parse", "--show-toplevel"});
        if (!top.launched || top.exitCode != 0) {
            snap.isRepo = false;
            return snap;
        }
        snap.isRepo = true;
        snap.repoRoot = trimAscii(top.stdoutData);
        if (snap.repoRoot.empty()) {
            snap.repoRoot = workspacePath;
        }

        CmdResult st = runGit(snap.repoRoot, {"status", "--porcelain=v1", "-b", "-uall", "-z"});
        if (st.exitCode == 0) {
            parsePorcelainZ(st.stdoutData, snap);
        } else {
            snap.errorMessage = trimAscii(st.stderrData);
        }

        CmdResult br = runGit(snap.repoRoot, {"for-each-ref", "--format=%(refname:short)", "refs/heads"});
        if (br.exitCode == 0) {
            std::istringstream bss(br.stdoutData);
            std::string line;
            while (std::getline(bss, line)) {
                line = trimAscii(line);
                if (!line.empty()) {
                    snap.branches.push_back(std::move(line));
                }
            }
        }

        CmdResult lg = runGit(snap.repoRoot, {"log", "-n", "45", "--date-order",
                                             "--format=%H%x1f%P%x1f%D%x1f%s%x1f%an%x1f%ar%x1e"});
        if (lg.exitCode == 0) {
            parseCommitLog(lg.stdoutData, snap.commits);
        }

        return snap;
    }

    void runLoop(GitService* owner) {
        while (true) {
            std::function<void()> task;
            bool doRefresh = false;
            std::string refreshPath;
            StatusCallback refreshCb;

            {
                std::unique_lock<std::mutex> lock(mutex);
                cv.wait(lock, [this]() { return stopRequested || !opQueue.empty() || pendingRefresh; });
                if (stopRequested) {
                    return;
                }
                if (!opQueue.empty()) {
                    task = std::move(opQueue.front());
                    opQueue.pop_front();
                } else if (pendingRefresh) {
                    doRefresh = true;
                    pendingRefresh = false;
                    refreshPath = std::move(pendingRefreshPath);
                    refreshCb = std::move(pendingRefreshCb);
                }
            }

            if (task) {
                task();
            } else if (doRefresh && refreshCb) {
                GitRepoSnapshot snap = collectSnapshot(refreshPath);
                owner->dispatchToMainLoop(
                        [cb = std::move(refreshCb), snap = std::move(snap)]() mutable { cb(std::move(snap)); });
            }
        }
    }
};

GitService::GitService(): impl(std::make_unique<Impl>()) {}

GitService::~GitService() {
    if (this->impl) {
        this->impl->alive->store(false);
        std::thread toJoin;
        {
            std::lock_guard<std::mutex> lock(this->impl->mutex);
            this->impl->stopRequested = true;
            this->impl->opQueue.clear();
            this->impl->pendingRefresh = false;
            toJoin = std::move(this->impl->worker);
        }
        this->impl->cv.notify_all();
        if (toJoin.joinable()) {
            toJoin.join();
        }
    }
}

void GitService::dispatchToMainLoop(std::function<void()> fn) {
    struct IdlePayload {
        std::weak_ptr<std::atomic<bool>> alive;
        std::function<void()> fn;
    };
    auto* payload = new IdlePayload{this->impl->alive, std::move(fn)};
    g_idle_add(
            [](gpointer data) -> gboolean {
                auto* p = static_cast<IdlePayload*>(data);
                if (auto flag = p->alive.lock()) {
                    if (flag->load() && p->fn) {
                        p->fn();
                    }
                }
                delete p;
                return G_SOURCE_REMOVE;
            },
            payload);
}

void GitService::enqueueOp(std::function<void()> task) {
    std::lock_guard<std::mutex> lock(this->impl->mutex);
    if (this->impl->stopRequested) {
        return;
    }
    this->impl->ensureStarted(this);
    this->impl->opQueue.push_back(std::move(task));
    this->impl->cv.notify_one();
}

void GitService::refreshAsync(std::string workspacePath, StatusCallback cb) {
    std::lock_guard<std::mutex> lock(this->impl->mutex);
    if (this->impl->stopRequested) {
        return;
    }
    this->impl->ensureStarted(this);
    this->impl->pendingRefresh = true;
    this->impl->pendingRefreshPath = std::move(workspacePath);
    this->impl->pendingRefreshCb = std::move(cb);
    this->impl->cv.notify_one();
}

void GitService::stageFilesAsync(std::string repoRoot, std::vector<std::string> relPaths, OpCallback cb) {
    enqueueOp([this, repoRoot = std::move(repoRoot), relPaths = std::move(relPaths), cb = std::move(cb)]() mutable {
        GitOpResult res;
        if (relPaths.empty()) {
            res.ok = true;
        } else {
            std::vector<std::string> args = {"add", "--"};
            for (const auto& p: relPaths) {
                args.push_back(p);
            }
            CmdResult cmd = this->impl->runGit(repoRoot, args);
            res.ok = cmd.launched && cmd.exitCode == 0;
            res.output = trimAscii(cmd.stderrData.empty() ? cmd.stdoutData : cmd.stderrData);
            res.summary = res.ok ? "Fichier(s) indexé(s)" : "Échec de l'indexation";
        }
        if (cb) {
            dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
        }
    });
}

void GitService::unstageFilesAsync(std::string repoRoot, std::vector<std::string> relPaths, OpCallback cb) {
    enqueueOp([this, repoRoot = std::move(repoRoot), relPaths = std::move(relPaths), cb = std::move(cb)]() mutable {
        GitOpResult res;
        if (relPaths.empty()) {
            res.ok = true;
        } else {
            // Works both when HEAD exists and on initial unborn branch
            CmdResult hasHead = this->impl->runGit(repoRoot, {"rev-parse", "--verify", "HEAD"});
            std::vector<std::string> args = (hasHead.exitCode == 0)
                                                    ? std::vector<std::string>{"reset", "HEAD", "--"}
                                                    : std::vector<std::string>{"rm", "--cached", "-q", "--"};
            for (const auto& p: relPaths) {
                args.push_back(p);
            }
            CmdResult cmd = this->impl->runGit(repoRoot, args);
            res.ok = cmd.launched && cmd.exitCode == 0;
            res.output = trimAscii(cmd.stderrData.empty() ? cmd.stdoutData : cmd.stderrData);
            res.summary = res.ok ? "Fichier(s) désindexé(s)" : "Échec de la désindexation";
        }
        if (cb) {
            dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
        }
    });
}

void GitService::stageAllAsync(std::string repoRoot, OpCallback cb) {
    enqueueOp([this, repoRoot = std::move(repoRoot), cb = std::move(cb)]() mutable {
        CmdResult cmd = this->impl->runGit(repoRoot, {"add", "-A"});
        GitOpResult res;
        res.ok = cmd.launched && cmd.exitCode == 0;
        res.output = trimAscii(cmd.stderrData.empty() ? cmd.stdoutData : cmd.stderrData);
        res.summary = res.ok ? "Toutes les modifications indexées" : "Échec de l'indexation globale";
        if (cb) {
            dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
        }
    });
}

void GitService::unstageAllAsync(std::string repoRoot, OpCallback cb) {
    enqueueOp([this, repoRoot = std::move(repoRoot), cb = std::move(cb)]() mutable {
        CmdResult hasHead = this->impl->runGit(repoRoot, {"rev-parse", "--verify", "HEAD"});
        CmdResult cmd = (hasHead.exitCode == 0) ? this->impl->runGit(repoRoot, {"reset", "HEAD"})
                                              : this->impl->runGit(repoRoot, {"rm", "-r", "--cached", "-q", "."});
        GitOpResult res;
        res.ok = cmd.launched && cmd.exitCode == 0;
        res.output = trimAscii(cmd.stderrData.empty() ? cmd.stdoutData : cmd.stderrData);
        res.summary = res.ok ? "Tout a été désindexé" : "Échec de la désindexation";
        if (cb) {
            dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
        }
    });
}

void GitService::discardFilesAsync(std::string repoRoot, std::vector<std::pair<std::string, bool>> filesWithUntracked,
                                   OpCallback cb) {
    enqueueOp([this, repoRoot = std::move(repoRoot), filesWithUntracked = std::move(filesWithUntracked),
               cb = std::move(cb)]() mutable {
        GitOpResult res;
        res.ok = true;
        std::vector<std::string> tracked;
        std::vector<std::string> untracked;
        for (const auto& [path, isUntracked]: filesWithUntracked) {
            if (isUntracked) {
                untracked.push_back(path);
            } else {
                tracked.push_back(path);
            }
        }
        if (!tracked.empty()) {
            std::vector<std::string> args = {"restore", "--worktree", "--"};
            for (const auto& p: tracked) {
                args.push_back(p);
            }
            CmdResult cmd = this->impl->runGit(repoRoot, args);
            if (!cmd.launched || cmd.exitCode != 0) {
                res.ok = false;
                res.output = trimAscii(cmd.stderrData);
            }
        }
        if (res.ok && !untracked.empty()) {
            std::vector<std::string> args = {"clean", "-fd", "--"};
            for (const auto& p: untracked) {
                args.push_back(p);
            }
            CmdResult cmd = this->impl->runGit(repoRoot, args);
            if (!cmd.launched || cmd.exitCode != 0) {
                res.ok = false;
                res.output = trimAscii(cmd.stderrData);
            }
        }
        res.summary = res.ok ? "Modifications annulées" : "Échec de l'annulation";
        if (cb) {
            dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
        }
    });
}

void GitService::commitAsync(std::string repoRoot, std::string message, OpCallback cb) {
    enqueueOp([this, repoRoot = std::move(repoRoot), message = std::move(message), cb = std::move(cb)]() mutable {
        CmdResult cmd = this->impl->runGit(repoRoot, {"commit", "-F", "-"}, message);
        GitOpResult res;
        res.ok = cmd.launched && cmd.exitCode == 0;
        res.output = trimAscii(cmd.stderrData.empty() ? cmd.stdoutData : cmd.stderrData);
        res.summary = res.ok ? "Commit créé avec succès" : "Échec du commit";
        if (cb) {
            dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
        }
    });
}

void GitService::pushAsync(std::string repoRoot, OpCallback cb) {
    enqueueOp([this, repoRoot = std::move(repoRoot), cb = std::move(cb)]() mutable {
        CmdResult cmd = this->impl->runGit(repoRoot, {"push"});
        GitOpResult res;
        res.ok = cmd.launched && cmd.exitCode == 0;
        res.output = trimAscii(cmd.stderrData.empty() ? cmd.stdoutData : cmd.stderrData);
        res.summary = res.ok ? "Push terminé" : "Échec du push";
        if (cb) {
            dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
        }
    });
}

void GitService::pullAsync(std::string repoRoot, OpCallback cb) {
    enqueueOp([this, repoRoot = std::move(repoRoot), cb = std::move(cb)]() mutable {
        CmdResult cmd = this->impl->runGit(repoRoot, {"pull"});
        GitOpResult res;
        res.ok = cmd.launched && cmd.exitCode == 0;
        res.output = trimAscii(cmd.stdoutData.empty() ? cmd.stderrData : cmd.stderrData + "\n" + cmd.stdoutData);
        res.summary = res.ok ? "Pull terminé" : "Échec du pull";
        if (cb) {
            dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
        }
    });
}

void GitService::fetchAsync(std::string repoRoot, OpCallback cb) {
    enqueueOp([this, repoRoot = std::move(repoRoot), cb = std::move(cb)]() mutable {
        CmdResult cmd = this->impl->runGit(repoRoot, {"fetch", "--all", "--prune"});
        GitOpResult res;
        res.ok = cmd.launched && cmd.exitCode == 0;
        res.output = trimAscii(cmd.stderrData.empty() ? cmd.stdoutData : cmd.stderrData);
        res.summary = res.ok ? "Fetch terminé" : "Échec du fetch";
        if (cb) {
            dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
        }
    });
}

void GitService::initRepoAsync(std::string folderPath, OpCallback cb) {
    enqueueOp([this, folderPath = std::move(folderPath), cb = std::move(cb)]() mutable {
        CmdResult cmd = this->impl->runGit(folderPath, {"init"});
        GitOpResult res;
        res.ok = cmd.launched && cmd.exitCode == 0;
        res.output = trimAscii(cmd.stderrData.empty() ? cmd.stdoutData : cmd.stderrData);
        res.summary = res.ok ? "Dépôt Git initialisé" : "Échec de git init";
        if (cb) {
            dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
        }
    });
}

void GitService::checkoutBranchAsync(std::string repoRoot, std::string branch, bool createNew, OpCallback cb) {
    enqueueOp([this, repoRoot = std::move(repoRoot), branch = std::move(branch), createNew,
               cb = std::move(cb)]() mutable {
        std::vector<std::string> args =
                createNew ? std::vector<std::string>{"checkout", "-b", branch}
                          : std::vector<std::string>{"checkout", branch};
        CmdResult cmd = this->impl->runGit(repoRoot, args);
        GitOpResult res;
        res.ok = cmd.launched && cmd.exitCode == 0;
        res.output = trimAscii(cmd.stderrData.empty() ? cmd.stdoutData : cmd.stderrData);
        res.summary = res.ok ? ("Branche active: " + branch) : "Échec du changement de branche";
        if (cb) {
            dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
        }
    });
}

void GitService::getFileDiffAsync(std::string repoRoot, std::string relPath, bool staged, bool untracked, OpCallback cb) {
    enqueueOp([this, repoRoot = std::move(repoRoot), relPath = std::move(relPath), staged, untracked,
               cb = std::move(cb)]() mutable {
        GitOpResult res;
        if (untracked) {
            res.ok = true;
            res.summary = relPath + " (Nouveau fichier)";
            res.output = "Fichier non suivi dans Git.\nIndexez-le (+) pour l'inclure dans le prochain commit.";
        } else {
            std::vector<std::string> args = {"diff"};
            if (staged) {
                args.push_back("--cached");
            }
            args.push_back("--");
            args.push_back(relPath);
            CmdResult cmd = this->impl->runGit(repoRoot, args);
            res.ok = cmd.launched && cmd.exitCode == 0;
            res.summary = relPath;
            res.output = cmd.stdoutData.empty() ? "(Aucune différence textuelle ou fichier binaire)" : cmd.stdoutData;
        }
        if (cb) {
            dispatchToMainLoop([cb = std::move(cb), res = std::move(res)]() mutable { cb(std::move(res)); });
        }
    });
}

}  // namespace sersif::service
