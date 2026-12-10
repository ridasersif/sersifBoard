/*
 * Sersif Board
 *
 * Asynchronous update check service
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <atomic>
#include <functional>
#include <memory>

#include "util/UpdateCheck.h"

class UpdateCheckService {
public:
    UpdateCheckService();
    ~UpdateCheckService();

    UpdateCheckService(const UpdateCheckService&) = delete;
    UpdateCheckService& operator=(const UpdateCheckService&) = delete;
    UpdateCheckService(UpdateCheckService&&) = delete;
    UpdateCheckService& operator=(UpdateCheckService&&) = delete;

    void checkAsync(bool userInitiated, std::function<void(srb::update::UpdateCheckResult)> onUiResult);
    void invalidate();
    std::shared_ptr<std::atomic<bool>> getAliveToken() const { return aliveToken; }

private:
    std::shared_ptr<std::atomic<bool>> aliveToken;
    std::shared_ptr<std::atomic<bool>> inFlight;
};
