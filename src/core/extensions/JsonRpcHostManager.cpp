#include "JsonRpcHostManager.h"

#include <algorithm>
#include <array>
#include <cctype>
#include <charconv>
#include <cstring>

#ifdef _WIN32
#include <windows.h>
#else
#include <fcntl.h>
#include <signal.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#ifdef __APPLE__
#include <pthread.h>
#include <spawn.h>
extern char** environ;
#endif
#ifdef __linux__
#include <sys/prctl.h>
#endif
#endif

namespace srb::ext {

namespace {

bool parseContentLengthHeader(std::string_view headersBlock, size_t& outLength) noexcept {
    size_t pos = 0;
    bool found = false;
    while (pos < headersBlock.size()) {
        size_t eol = headersBlock.find("\r\n", pos);
        const std::string_view line =
                (eol == std::string_view::npos) ? headersBlock.substr(pos) : headersBlock.substr(pos, eol - pos);
        const size_t colon = line.find(':');
        if (colon != std::string_view::npos) {
            std::string key(line.substr(0, colon));
            for (char& c: key) {
                c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
            }
            if (key == "content-length") {
                std::string_view val = line.substr(colon + 1);
                while (!val.empty() && (val.front() == ' ' || val.front() == '\t')) {
                    val.remove_prefix(1);
                }
                while (!val.empty() && (val.back() == ' ' || val.back() == '\t')) {
                    val.remove_suffix(1);
                }
                size_t len = 0;
                const auto [ptr, ec] = std::from_chars(val.data(), val.data() + val.size(), len);
                if (ec != std::errc{} || ptr != val.data() + val.size()) {
                    return false;
                }
                outLength = len;
                found = true;
            }
        }
        if (eol == std::string_view::npos) {
            break;
        }
        pos = eol + 2;
    }
    return found;
}

#ifdef _WIN32
std::wstring utf8ToWide(std::string_view sv) {
    if (sv.empty()) {
        return {};
    }
    const int needed = MultiByteToWideChar(CP_UTF8, 0, sv.data(), static_cast<int>(sv.size()), nullptr, 0);
    if (needed <= 0) {
        return {};
    }
    std::wstring out(static_cast<size_t>(needed), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, sv.data(), static_cast<int>(sv.size()), out.data(), needed);
    return out;
}

std::wstring quoteWindowsArg(std::wstring_view arg) {
    if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring_view::npos) {
        return std::wstring(arg);
    }
    std::wstring out = L"\"";
    size_t backslashes = 0;
    for (wchar_t c: arg) {
        if (c == L'\\') {
            ++backslashes;
        } else if (c == L'"') {
            out.append(backslashes * 2 + 1, L'\\');
            out.push_back(L'"');
            backslashes = 0;
        } else {
            out.append(backslashes, L'\\');
            out.push_back(c);
            backslashes = 0;
        }
    }
    out.append(backslashes * 2, L'\\');
    out.push_back(L'"');
    return out;
}
#endif

}  // namespace

std::string encodeRpcFrame(const srb::json::JsonValue& message) {
    const std::string dumped = message.dump(-1);
    return encodeRpcFrame(std::string_view(dumped));
}

std::string encodeRpcFrame(std::string_view jsonUtf8) {
    std::string frame;
    frame.reserve(jsonUtf8.size() + 48);
    frame += "Content-Length: ";
    frame += std::to_string(jsonUtf8.size());
    frame += "\r\n\r\n";
    frame.append(jsonUtf8.data(), jsonUtf8.size());
    return frame;
}

RpcFrameParser::FeedStatus RpcFrameParser::feed(std::string_view bytes,
                                                const std::function<void(std::string_view)>& onFrame) {
    buffer.append(bytes.data(), bytes.size());

    for (;;) {
        if (!readingBody) {
            const size_t sep = buffer.find("\r\n\r\n");
            if (sep == std::string::npos) {
                if (buffer.size() > 8192) {
                    reset();
                    return FeedStatus::MalformedHeader;
                }
                return FeedStatus::Ok;
            }
            size_t len = 0;
            if (!parseContentLengthHeader(std::string_view(buffer).substr(0, sep), len)) {
                reset();
                return FeedStatus::MalformedHeader;
            }
            if (len > MAX_RPC_CONTENT_LENGTH) {
                reset();
                return FeedStatus::FrameTooLarge;
            }
            buffer.erase(0, sep + 4);
            expectedLength = len;
            readingBody = true;
        }

        if (buffer.size() < expectedLength) {
            return FeedStatus::Ok;
        }

        std::string payload = buffer.substr(0, expectedLength);
        buffer.erase(0, expectedLength);
        readingBody = false;
        expectedLength = 0;
        if (onFrame) {
            onFrame(payload);
        }
    }
}

void RpcFrameParser::reset() noexcept {
    buffer.clear();
    readingBody = false;
    expectedLength = 0;
}

struct JsonRpcHostProcess::Impl {
#ifdef _WIN32
    HANDLE hProcess = nullptr;
    HANDLE hJob = nullptr;
    HANDLE hStdinWrite = nullptr;
    HANDLE hStdoutRead = nullptr;
#else
    pid_t pid = -1;
    int stdinWriteFd = -1;
    int stdoutReadFd = -1;
#ifdef __APPLE__
    pthread_t readerPthread{};
    bool readerPthreadActive = false;
#endif
#endif

    void closePipes() noexcept {
#ifdef _WIN32
        if (hStdinWrite) {
            CloseHandle(hStdinWrite);
            hStdinWrite = nullptr;
        }
        if (hStdoutRead) {
            CloseHandle(hStdoutRead);
            hStdoutRead = nullptr;
        }
#else
        if (stdinWriteFd >= 0) {
            ::close(stdinWriteFd);
            stdinWriteFd = -1;
        }
        if (stdoutReadFd >= 0) {
            ::close(stdoutReadFd);
            stdoutReadFd = -1;
        }
#endif
    }

    void closeProcessHandles() noexcept {
#ifdef _WIN32
        if (hJob) {
            CloseHandle(hJob);
            hJob = nullptr;
        }
        if (hProcess) {
            CloseHandle(hProcess);
            hProcess = nullptr;
        }
#else
        pid = -1;
#endif
    }
};

JsonRpcHostProcess::JsonRpcHostProcess(std::string extensionId, std::string command, std::vector<std::string> args,
                                       fs::path workDir):
        extensionId(std::move(extensionId)),
        command(std::move(command)),
        args(std::move(args)),
        workDir(std::move(workDir)),
        impl(std::make_unique<Impl>()) {}

JsonRpcHostProcess::~JsonRpcHostProcess() { stop(500); }

void JsonRpcHostProcess::setInboundRequestHandler(InboundRequestHandler handler) {
    std::lock_guard lock(cbMtx);
    inboundRequestHandler = std::move(handler);
}

void JsonRpcHostProcess::setInboundNotificationHandler(InboundNotificationHandler handler) {
    std::lock_guard lock(cbMtx);
    inboundNotificationHandler = std::move(handler);
}

void JsonRpcHostProcess::setStateCallback(HostStateCallback cb) {
    std::lock_guard lock(cbMtx);
    stateCallback = std::move(cb);
}

void JsonRpcHostProcess::setState(HostResponsiveState s) {
    const auto prev = state.exchange(s);
    if (prev != s) {
        HostStateCallback cb;
        {
            std::lock_guard lock(cbMtx);
            cb = stateCallback;
        }
        if (cb) {
            cb(s);
        }
    }
}

bool JsonRpcHostProcess::isRunning() const noexcept {
    const auto s = state.load();
    return s == HostResponsiveState::Starting || s == HostResponsiveState::Responsive ||
           s == HostResponsiveState::Unresponsive;
}

void JsonRpcHostProcess::resetCrashHistory() {
    std::lock_guard lock(crashMtx);
    crashTimestamps.clear();
    if (state.load() == HostResponsiveState::DisabledAfterCrash) {
        setState(HostResponsiveState::Stopped);
    }
}

bool JsonRpcHostProcess::start(std::string& errorOut) {
    if (isDisabledAfterCrash()) {
        errorOut = "Extension host disabled after repeated crashes";
        return false;
    }
    if (isRunning()) {
        return true;
    }
    if (readerThread.joinable()) {
        readerThread.join();
    }
#ifdef __APPLE__
    if (impl->readerPthreadActive) {
        ::pthread_join(impl->readerPthread, nullptr);
        impl->readerPthreadActive = false;
    }
#endif
    stopRequested.store(false);
    setState(HostResponsiveState::Starting);

#ifdef _WIN32
    SECURITY_ATTRIBUTES sa{};
    sa.nLength = sizeof(sa);
    sa.bInheritHandle = TRUE;

    HANDLE childStdinRead = nullptr;
    HANDLE childStdinWrite = nullptr;
    HANDLE childStdoutRead = nullptr;
    HANDLE childStdoutWrite = nullptr;

    if (!CreatePipe(&childStdinRead, &childStdinWrite, &sa, 0) ||
        !CreatePipe(&childStdoutRead, &childStdoutWrite, &sa, 0)) {
        errorOut = "Failed to create IPC pipes";
        setState(HostResponsiveState::Stopped);
        return false;
    }
    SetHandleInformation(childStdinWrite, HANDLE_FLAG_INHERIT, 0);
    SetHandleInformation(childStdoutRead, HANDLE_FLAG_INHERIT, 0);

    std::wstring cmdLine = quoteWindowsArg(utf8ToWide(command));
    for (const auto& a: args) {
        cmdLine.push_back(L' ');
        cmdLine += quoteWindowsArg(utf8ToWide(a));
    }

    STARTUPINFOW si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESTDHANDLES;
    si.hStdInput = childStdinRead;
    si.hStdOutput = childStdoutWrite;
    si.hStdError = GetStdHandle(STD_ERROR_HANDLE);

    PROCESS_INFORMATION pi{};
    const std::wstring wWorkDir = workDir.empty() ? L"" : workDir.wstring();
    const BOOL ok = CreateProcessW(nullptr, cmdLine.data(), nullptr, nullptr, TRUE,
                                   CREATE_NO_WINDOW | CREATE_SUSPENDED, nullptr,
                                   wWorkDir.empty() ? nullptr : wWorkDir.c_str(), &si, &pi);

    CloseHandle(childStdinRead);
    CloseHandle(childStdoutWrite);

    if (!ok) {
        CloseHandle(childStdinWrite);
        CloseHandle(childStdoutRead);
        errorOut = "CreateProcessW failed (" + std::to_string(GetLastError()) + ")";
        setState(HostResponsiveState::Stopped);
        return false;
    }

    // Bind child process tree to a Job Object that kills all descendants on close
    HANDLE job = CreateJobObjectW(nullptr, nullptr);
    if (job) {
        JOBOBJECT_EXTENDED_LIMIT_INFORMATION jeli{};
        jeli.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
        SetInformationJobObject(job, JobObjectExtendedLimitInformation, &jeli, sizeof(jeli));
        AssignProcessToJobObject(job, pi.hProcess);
    }
    ResumeThread(pi.hThread);
    CloseHandle(pi.hThread);

    impl->hProcess = pi.hProcess;
    impl->hJob = job;
    impl->hStdinWrite = childStdinWrite;
    impl->hStdoutRead = childStdoutRead;

#else
    int stdinPipe[2] = {-1, -1};
    int stdoutPipe[2] = {-1, -1};
    if (::pipe(stdinPipe) != 0 || ::pipe(stdoutPipe) != 0) {
        if (stdinPipe[0] >= 0) {
            ::close(stdinPipe[0]);
            ::close(stdinPipe[1]);
        }
        errorOut = "pipe() failed";
        setState(HostResponsiveState::Stopped);
        return false;
    }

    // Prepare working directory & argv BEFORE spawning (zero heap allocs after fork / posix_spawn)
    std::string wd;
    if (!workDir.empty()) {
        const auto u8 = workDir.u8string();
        wd.assign(reinterpret_cast<const char*>(u8.data()), u8.size());
    }
    std::vector<char*> argv;
    argv.reserve(args.size() + 2);
    argv.push_back(const_cast<char*>(command.c_str()));
    for (const auto& a: args) {
        argv.push_back(const_cast<char*>(a.c_str()));
    }
    argv.push_back(nullptr);

    pid_t pid = -1;
#ifdef __APPLE__
    // Use posix_spawn on macOS to avoid multi-threaded fork() hazards with GLib/CoreFoundation
    posix_spawn_file_actions_t actions;
    posix_spawn_file_actions_init(&actions);
    posix_spawn_file_actions_adddup2(&actions, stdinPipe[0], STDIN_FILENO);
    posix_spawn_file_actions_adddup2(&actions, stdoutPipe[1], STDOUT_FILENO);
    posix_spawn_file_actions_addclose(&actions, stdinPipe[0]);
    posix_spawn_file_actions_addclose(&actions, stdinPipe[1]);
    posix_spawn_file_actions_addclose(&actions, stdoutPipe[0]);
    posix_spawn_file_actions_addclose(&actions, stdoutPipe[1]);
    if (!wd.empty()) {
        posix_spawn_file_actions_addchdir_np(&actions, wd.c_str());
    }
    posix_spawnattr_t attr;
    posix_spawnattr_init(&attr);
    posix_spawnattr_setflags(&attr, POSIX_SPAWN_SETPGROUP);
    posix_spawnattr_setpgroup(&attr, 0);

    const int spawnRc = ::posix_spawnp(&pid, command.c_str(), &actions, &attr, argv.data(), environ);
    posix_spawnattr_destroy(&attr);
    posix_spawn_file_actions_destroy(&actions);
    if (spawnRc != 0) {
        ::close(stdinPipe[0]);
        ::close(stdinPipe[1]);
        ::close(stdoutPipe[0]);
        ::close(stdoutPipe[1]);
        errorOut = "posix_spawnp() failed (" + std::to_string(spawnRc) + ")";
        setState(HostResponsiveState::Stopped);
        return false;
    }
    (void)::fcntl(stdinPipe[1], F_SETNOSIGPIPE, 1);
#else
    pid = ::fork();
    if (pid < 0) {
        ::close(stdinPipe[0]);
        ::close(stdinPipe[1]);
        ::close(stdoutPipe[0]);
        ::close(stdoutPipe[1]);
        errorOut = "fork() failed";
        setState(HostResponsiveState::Stopped);
        return false;
    }

    if (pid == 0) {
        // Child process: async-signal-safe syscalls only
        ::setsid();
#ifdef __linux__
        ::prctl(PR_SET_PDEATHSIG, SIGKILL);
#endif
        ::dup2(stdinPipe[0], STDIN_FILENO);
        ::dup2(stdoutPipe[1], STDOUT_FILENO);
        ::close(stdinPipe[0]);
        ::close(stdinPipe[1]);
        ::close(stdoutPipe[0]);
        ::close(stdoutPipe[1]);

        if (!wd.empty()) {
            (void)::chdir(wd.c_str());
        }
        ::execvp(command.c_str(), argv.data());
        ::_exit(127);
    }
#endif

    ::close(stdinPipe[0]);
    ::close(stdoutPipe[1]);
    impl->pid = pid;
    impl->stdinWriteFd = stdinPipe[1];
    impl->stdoutReadFd = stdoutPipe[0];
#endif

    setState(HostResponsiveState::Responsive);
#ifdef __APPLE__
    // macOS defaults std::thread stacks to 512 KiB, which can overflow in Debug builds on nested JSON/RPC frames
    pthread_attr_t threadAttr;
    pthread_attr_init(&threadAttr);
    pthread_attr_setstacksize(&threadAttr, 4U * 1024U * 1024U);
    auto entry = +[](void* arg) -> void* {
        static_cast<JsonRpcHostProcess*>(arg)->readerLoop();
        return nullptr;
    };
    if (::pthread_create(&impl->readerPthread, &threadAttr, entry, this) == 0) {
        impl->readerPthreadActive = true;
    } else {
        readerThread = std::thread([this]() { readerLoop(); });
    }
    pthread_attr_destroy(&threadAttr);
#else
    readerThread = std::thread([this]() { readerLoop(); });
#endif
    return true;
}

void JsonRpcHostProcess::stop(int gracefulTimeoutMs) {
    const bool wasRunning = isRunning();
    stopRequested.store(true);

    if (wasRunning && gracefulTimeoutMs > 0) {
        (void)sendRequest("shutdown", srb::json::JsonValue::object(), std::min(gracefulTimeoutMs, 1000));
        (void)sendNotification("exit", srb::json::JsonValue::object());
    }

    {
        std::lock_guard lock(writeMtx);
        impl->closePipes();
    }

#ifdef _WIN32
    if (impl->hProcess) {
        if (WaitForSingleObject(impl->hProcess, static_cast<DWORD>(std::max(0, gracefulTimeoutMs))) != WAIT_OBJECT_0) {
            if (impl->hJob) {
                TerminateJobObject(impl->hJob, 1);
            } else {
                TerminateProcess(impl->hProcess, 1);
            }
        }
    }
#else
    if (impl->pid > 0) {
        int status = 0;
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(gracefulTimeoutMs);
        bool exited = false;
        while (std::chrono::steady_clock::now() < deadline) {
            if (::waitpid(impl->pid, &status, WNOHANG) == impl->pid) {
                exited = true;
                break;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
        }
        if (!exited) {
            ::kill(-impl->pid, SIGKILL);
            ::waitpid(impl->pid, &status, 0);
        }
    }
#endif

    if (readerThread.joinable()) {
        readerThread.join();
    }
#ifdef __APPLE__
    if (impl->readerPthreadActive) {
        ::pthread_join(impl->readerPthread, nullptr);
        impl->readerPthreadActive = false;
    }
#endif
    impl->closeProcessHandles();

    // Unblock any waiting callers
    {
        std::lock_guard lock(pendingMtx);
        for (auto& [id, pending]: pendingCalls) {
            std::lock_guard plock(pending->mtx);
            pending->done = true;
            pending->response.ok = false;
            pending->response.errorMessage = "Extension host stopped";
            pending->cv.notify_all();
        }
        pendingCalls.clear();
    }

    if (state.load() != HostResponsiveState::DisabledAfterCrash) {
        setState(HostResponsiveState::Stopped);
    }
}

bool JsonRpcHostProcess::writeRawFrame(std::string_view frame) {
    std::lock_guard lock(writeMtx);
#ifdef _WIN32
    if (!impl->hStdinWrite) {
        return false;
    }
    size_t total = 0;
    while (total < frame.size()) {
        DWORD written = 0;
        const DWORD chunk = static_cast<DWORD>(std::min<size_t>(frame.size() - total, 65536));
        if (!WriteFile(impl->hStdinWrite, frame.data() + total, chunk, &written, nullptr) || written == 0) {
            return false;
        }
        total += static_cast<size_t>(written);
    }
    return true;
#else
    if (impl->stdinWriteFd < 0) {
        return false;
    }
    size_t total = 0;
    while (total < frame.size()) {
        const ssize_t n = ::write(impl->stdinWriteFd, frame.data() + total, frame.size() - total);
        if (n <= 0) {
            return false;
        }
        total += static_cast<size_t>(n);
    }
    return true;
#endif
}

RpcCallResult JsonRpcHostProcess::sendRequest(std::string_view method, const srb::json::JsonValue& params,
                                              int timeoutMs) {
    RpcCallResult res;
    if (!isRunning()) {
        res.errorMessage = "Extension host is not running";
        return res;
    }

    const int64_t id = nextRequestId.fetch_add(1);
    auto pending = std::make_shared<PendingCall>();
    {
        std::lock_guard lock(pendingMtx);
        pendingCalls[id] = pending;
    }

    srb::json::JsonValue req = srb::json::JsonValue::object();
    req["jsonrpc"] = "2.0";
    req["id"] = id;
    req["method"] = std::string(method);
    req["params"] = params;

    if (!writeRawFrame(encodeRpcFrame(req))) {
        std::lock_guard lock(pendingMtx);
        pendingCalls.erase(id);
        res.errorMessage = "Failed to write JSON-RPC request";
        return res;
    }

    std::unique_lock plock(pending->mtx);
    const bool got =
            pending->cv.wait_for(plock, std::chrono::milliseconds(timeoutMs), [&]() { return pending->done; });
    if (!got) {
        {
            std::lock_guard lock(pendingMtx);
            pendingCalls.erase(id);
        }
        res.timedOut = true;
        res.errorMessage = "JSON-RPC request timed out";
        if (timeoutMs >= UNRESPONSIVE_TIME_MS && isRunning()) {
            setState(HostResponsiveState::Unresponsive);
        }
        return res;
    }

    if (state.load() == HostResponsiveState::Unresponsive) {
        setState(HostResponsiveState::Responsive);
    }
    return pending->response;
}

bool JsonRpcHostProcess::sendNotification(std::string_view method, const srb::json::JsonValue& params) {
    if (!isRunning()) {
        return false;
    }
    srb::json::JsonValue notif = srb::json::JsonValue::object();
    notif["jsonrpc"] = "2.0";
    notif["method"] = std::string(method);
    notif["params"] = params;
    return writeRawFrame(encodeRpcFrame(notif));
}

bool JsonRpcHostProcess::checkHeartbeat(int timeoutMs) {
    const auto res = sendRequest("$/heartbeat", srb::json::JsonValue::object(), timeoutMs);
    if (res.timedOut) {
        setState(HostResponsiveState::Unresponsive);
        return false;
    }
    return res.ok;
}

void JsonRpcHostProcess::readerLoop() {
    RpcFrameParser parser;
    std::vector<char> buf(16384);

    for (;;) {
        size_t bytesRead = 0;
#ifdef _WIN32
        DWORD n = 0;
        if (!impl->hStdoutRead ||
            !ReadFile(impl->hStdoutRead, buf.data(), static_cast<DWORD>(buf.size()), &n, nullptr) || n == 0) {
            break;
        }
        bytesRead = static_cast<size_t>(n);
#else
        if (impl->stdoutReadFd < 0) {
            break;
        }
        const ssize_t n = ::read(impl->stdoutReadFd, buf.data(), buf.size());
        if (n <= 0) {
            break;
        }
        bytesRead = static_cast<size_t>(n);
#endif

        const auto feedStatus = parser.feed(std::string_view(buf.data(), bytesRead), [this](std::string_view payload) {
            auto parsed = srb::json::parse(payload);
            if (parsed.ok() && parsed.value->isObject()) {
                handleInboundMessage(std::move(*parsed.value));
            }
        });
        if (feedStatus != RpcFrameParser::FeedStatus::Ok) {
            // Protocol violation or frame > 32 MiB: sever connection immediately
            break;
        }
    }

    // Wake any pending requests
    {
        std::lock_guard lock(pendingMtx);
        for (auto& [id, pending]: pendingCalls) {
            std::lock_guard plock(pending->mtx);
            pending->done = true;
            pending->response.ok = false;
            pending->response.errorMessage = "Extension host disconnected";
            pending->cv.notify_all();
        }
        pendingCalls.clear();
    }

    if (!stopRequested.load()) {
        recordCrashAndUpdateState();
    }
}

void JsonRpcHostProcess::handleInboundMessage(srb::json::JsonValue msg) {
    const auto* methodVal = msg.find("method");
    const auto* idVal = msg.find("id");

    // 1. Response to one of our outgoing requests
    if (!methodVal && idVal && idVal->isNumber()) {
        const int64_t id = idVal->asInt();
        std::shared_ptr<PendingCall> pending;
        {
            std::lock_guard lock(pendingMtx);
            if (auto it = pendingCalls.find(id); it != pendingCalls.end()) {
                pending = it->second;
                pendingCalls.erase(it);
            }
        }
        if (pending) {
            std::lock_guard plock(pending->mtx);
            if (const auto* err = msg.find("error"); err && err->isObject()) {
                pending->response.ok = false;
                pending->response.errorCode = static_cast<int>(err->getInt("code", -32000));
                pending->response.errorMessage = err->getString("message", "RPC error");
            } else {
                pending->response.ok = true;
                if (msg.isObject()) {
                    auto& obj = msg.asObjectMut();
                    if (auto rit = obj.find("result"); rit != obj.end()) {
                        pending->response.result = std::move(rit->second);
                    }
                }
            }
            pending->done = true;
            pending->cv.notify_all();
        }
        return;
    }

    if (!methodVal || !methodVal->isString()) {
        return;
    }
    const std::string& method = methodVal->asString();
    static const srb::json::JsonValue emptyParams = srb::json::JsonValue::object();
    const srb::json::JsonValue* paramsPtr = msg.find("params");
    const srb::json::JsonValue& params = paramsPtr ? *paramsPtr : emptyParams;

    // 2. Inbound Request from Extension -> Core
    if (idVal && !idVal->isNull()) {
        InboundRequestHandler handler;
        {
            std::lock_guard lock(cbMtx);
            handler = inboundRequestHandler;
        }
        srb::json::JsonValue resp = srb::json::JsonValue::object();
        resp["jsonrpc"] = "2.0";
        resp["id"] = *idVal;
        if (handler) {
            bool handled = false;
            int errCode = -32601;
            std::string errMsg = "Method not found";
            auto resultVal = handler(method, params, handled, errCode, errMsg);
            if (handled) {
                resp["result"] = std::move(resultVal);
            } else {
                srb::json::JsonValue errObj = srb::json::JsonValue::object();
                errObj["code"] = errCode;
                errObj["message"] = errMsg;
                resp["error"] = std::move(errObj);
            }
        } else {
            srb::json::JsonValue errObj = srb::json::JsonValue::object();
            errObj["code"] = -32601;
            errObj["message"] = "No handler registered";
            resp["error"] = std::move(errObj);
        }
        (void)writeRawFrame(encodeRpcFrame(resp));
        return;
    }

    // 3. Inbound Notification from Extension -> Core
    InboundNotificationHandler notifHandler;
    {
        std::lock_guard lock(cbMtx);
        notifHandler = inboundNotificationHandler;
    }
    if (notifHandler) {
        notifHandler(method, params);
    }
}

void JsonRpcHostProcess::recordCrashAndUpdateState() {
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard lock(crashMtx);
    crashTimestamps.push_back(now);
    const auto windowStart = now - std::chrono::seconds(CRASH_WINDOW_SECONDS);
    while (!crashTimestamps.empty() && crashTimestamps.front() < windowStart) {
        crashTimestamps.pop_front();
    }
    if (crashTimestamps.size() >= MAX_CRASHES_IN_WINDOW) {
        setState(HostResponsiveState::DisabledAfterCrash);
    } else {
        setState(HostResponsiveState::Stopped);
    }
}

}  // namespace srb::ext
