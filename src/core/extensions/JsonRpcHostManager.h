/*
 * Sersif Board
 *
 * Out-of-process language-agnostic JSON-RPC 2.0 Extension Host Manager.
 * Uses Content-Length wire framing (LSP-compatible) with 32 MiB frame cap,
 * OS child-process tree cleanup (Windows Job Objects / Unix PR_SET_PDEATHSIG),
 * heartbeat responsiveness detection (3000 ms), and crash-loop protection.
 *
 * Copyright (C) 2026 Rida Sersif
 */

#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include "filesystem.h"
#include "util/JsonValue.h"

namespace srb::ext {

constexpr size_t MAX_RPC_CONTENT_LENGTH = 32U * 1024U * 1024U;  // 32 MiB hard frame cap
constexpr int UNRESPONSIVE_TIME_MS = 3000;                      // VS Code standard 3000 ms threshold
constexpr size_t MAX_CRASHES_IN_WINDOW = 3;
constexpr int CRASH_WINDOW_SECONDS = 300;                       // 5 minutes

enum class HostResponsiveState : uint8_t {
    Stopped = 0,
    Starting,
    Responsive,
    Unresponsive,
    DisabledAfterCrash,
};

/**
 * Encode a JSON value into an LSP/JSON-RPC 2.0 Content-Length wire frame.
 */
[[nodiscard]] std::string encodeRpcFrame(const srb::json::JsonValue& message);
[[nodiscard]] std::string encodeRpcFrame(std::string_view jsonUtf8);

/**
 * Incremental Content-Length stream parser enforcing MAX_RPC_CONTENT_LENGTH before allocation.
 */
class RpcFrameParser {
public:
    enum class FeedStatus : uint8_t {
        Ok = 0,
        FrameTooLarge,
        MalformedHeader,
    };

    /**
     * Append raw bytes from pipe/socket and invoke `onFrame` for each complete JSON payload.
     */
    FeedStatus feed(std::string_view bytes, const std::function<void(std::string_view)>& onFrame);

    void reset() noexcept;

private:
    std::string buffer;
    bool readingBody = false;
    size_t expectedLength = 0;
};

struct RpcCallResult {
    bool ok = false;
    bool timedOut = false;
    int errorCode = 0;
    std::string errorMessage;
    srb::json::JsonValue result;
};

using InboundRequestHandler = std::function<srb::json::JsonValue(std::string_view method, const srb::json::JsonValue& params,
                                                                 bool& handled, int& errCode, std::string& errMsg)>;
using InboundNotificationHandler = std::function<void(std::string_view method, const srb::json::JsonValue& params)>;
using HostStateCallback = std::function<void(HostResponsiveState newState)>;

/**
 * Manages a single isolated out-of-process extension host over stdio JSON-RPC 2.0.
 */
class JsonRpcHostProcess {
public:
    JsonRpcHostProcess(std::string extensionId, std::string command, std::vector<std::string> args, fs::path workDir);
    ~JsonRpcHostProcess();

    JsonRpcHostProcess(const JsonRpcHostProcess&) = delete;
    JsonRpcHostProcess& operator=(const JsonRpcHostProcess&) = delete;

    void setInboundRequestHandler(InboundRequestHandler handler);
    void setInboundNotificationHandler(InboundNotificationHandler handler);
    void setStateCallback(HostStateCallback cb);

    /**
     * Spawn child process and start background reader thread.
     * Respects crash-loop guard (max 3 crashes in 5 min).
     */
    bool start(std::string& errorOut);

    /**
     * Gracefully request `shutdown` + `exit`, then force-kill if still alive after timeoutMs.
     */
    void stop(int gracefulTimeoutMs = 1500);

    /**
     * Send a JSON-RPC 2.0 request and wait up to `timeoutMs` for the matching response.
     */
    RpcCallResult sendRequest(std::string_view method, const srb::json::JsonValue& params,
                              int timeoutMs = UNRESPONSIVE_TIME_MS);

    /**
     * Send a one-way JSON-RPC 2.0 notification.
     */
    bool sendNotification(std::string_view method, const srb::json::JsonValue& params);

    /**
     * Send $/heartbeat and update responsive state.
     */
    bool checkHeartbeat(int timeoutMs = UNRESPONSIVE_TIME_MS);

    [[nodiscard]] HostResponsiveState getState() const noexcept { return state.load(); }
    [[nodiscard]] bool isRunning() const noexcept;
    [[nodiscard]] bool isDisabledAfterCrash() const noexcept {
        return state.load() == HostResponsiveState::DisabledAfterCrash;
    }
    void resetCrashHistory();

private:
    struct Impl;
    struct PendingCall {
        std::mutex mtx;
        std::condition_variable cv;
        bool done = false;
        RpcCallResult response;
    };

    bool writeRawFrame(std::string_view frame);
    void readerLoop();
    void handleInboundMessage(const srb::json::JsonValue& msg);
    void recordCrashAndUpdateState();
    void setState(HostResponsiveState s);

    std::string extensionId;
    std::string command;
    std::vector<std::string> args;
    fs::path workDir;

    std::unique_ptr<Impl> impl;
    std::thread readerThread;
    std::atomic<bool> stopRequested{false};
    std::atomic<HostResponsiveState> state{HostResponsiveState::Stopped};
    std::atomic<int64_t> nextRequestId{1};

    std::mutex writeMtx;
    std::mutex pendingMtx;
    std::map<int64_t, std::shared_ptr<PendingCall>> pendingCalls;

    std::mutex cbMtx;
    InboundRequestHandler inboundRequestHandler;
    InboundNotificationHandler inboundNotificationHandler;
    HostStateCallback stateCallback;

    std::mutex crashMtx;
    std::deque<std::chrono::steady_clock::time_point> crashTimestamps;
};

}  // namespace srb::ext
