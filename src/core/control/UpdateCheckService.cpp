#include "UpdateCheckService.h"

#include <thread>
#include <utility>

#include "util/Util.h"

#include "config.h"

UpdateCheckService::UpdateCheckService():
        aliveToken(std::make_shared<std::atomic<bool>>(true)),
        inFlight(std::make_shared<std::atomic<bool>>(false)) {}

UpdateCheckService::~UpdateCheckService() { invalidate(); }

void UpdateCheckService::invalidate() {
    if (aliveToken) {
        aliveToken->store(false);
    }
}

void UpdateCheckService::checkAsync(bool /*userInitiated*/,
                                    std::function<void(srb::update::UpdateCheckResult)> onUiResult) {
    if (!aliveToken || !aliveToken->load() || !inFlight) {
        return;
    }
    if (inFlight->exchange(true)) {
        return;
    }

    auto token = aliveToken;
    auto busy = inFlight;

    std::thread([token, busy, cb = std::move(onUiResult)]() mutable {
        if (!token->load()) {
            busy->store(false);
            return;
        }

        srb::update::UpdateCheckResult result = srb::update::fetchLatestReleaseResult(PROJECT_VERSION);

        if (!token->load()) {
            busy->store(false);
            return;
        }

        Util::execInUiThread([token, busy, res = std::move(result), fn = std::move(cb)]() mutable {
            busy->store(false);
            if (!token->load()) {
                return;
            }
            if (fn) {
                fn(std::move(res));
            }
        });
    }).detach();
}
