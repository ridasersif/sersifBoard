#include "ProInkEngine.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

#include "model/Stroke.h"

namespace ProInkEngine {

namespace {
constexpr double DEFAULT_SYNTHETIC_DT_SEC = 0.008;
constexpr double MIN_DT_SEC = 0.002;
constexpr double MAX_DT_SEC = 0.1;
constexpr double LOOKAHEAD_TIME_SEC = 0.014;
constexpr double MAX_LOOKAHEAD_SCREEN_PX = 16.0;
}  // namespace

double OneEuroFilter::computeAlpha(double dtSeconds, double cutoffHz) noexcept {
    if (cutoffHz <= 0.0 || dtSeconds <= 0.0) {
        return 1.0;
    }
    const double omega = 2.0 * std::numbers::pi * cutoffHz * dtSeconds;
    return omega / (1.0 + omega);
}

void OneEuroFilter::reset() noexcept {
    this->initialized = false;
    this->xHat = 0.0;
    this->yHat = 0.0;
    this->pHat = Point::NO_PRESSURE;
    this->dxHat = 0.0;
    this->dyHat = 0.0;
    this->lastRawX = 0.0;
    this->lastRawY = 0.0;
    this->lastRawPressure = Point::NO_PRESSURE;
    this->lastTimestampMs = 0;
}

void OneEuroFilter::reset(double x, double y, double pressure, uint32_t timestampMs) noexcept {
    if (!std::isfinite(x) || !std::isfinite(y)) {
        this->reset();
        return;
    }
    const double safePressure = std::isfinite(pressure) ? pressure : Point::NO_PRESSURE;
    this->initialized = true;
    this->xHat = x;
    this->yHat = y;
    this->pHat = safePressure;
    this->dxHat = 0.0;
    this->dyHat = 0.0;
    this->lastRawX = x;
    this->lastRawY = y;
    this->lastRawPressure = safePressure;
    this->lastTimestampMs = timestampMs;
}

Point OneEuroFilter::filter(double x, double y, double pressure, uint32_t timestampMs) noexcept {
    if (!std::isfinite(x) || !std::isfinite(y)) {
        if (this->initialized) {
            return Point(this->xHat, this->yHat, this->pHat);
        }
        return Point(0.0, 0.0, Point::NO_PRESSURE);
    }

    const double safePressure =
            std::isfinite(pressure) ? pressure : (this->initialized ? this->lastRawPressure : Point::NO_PRESSURE);

    if (!this->initialized) {
        this->reset(x, y, safePressure, timestampMs);
        return Point(x, y, safePressure);
    }

    const double rawDt = (timestampMs > this->lastTimestampMs)
                                 ? static_cast<double>(timestampMs - this->lastTimestampMs) * 0.001
                                 : DEFAULT_SYNTHETIC_DT_SEC;
    const double dt = std::clamp(rawDt, MIN_DT_SEC, MAX_DT_SEC);

    const double dx = (x - this->xHat) / dt;
    const double dy = (y - this->yHat) / dt;
    const double alphaD = computeAlpha(dt, this->config.dCutoff);
    this->dxHat = alphaD * dx + (1.0 - alphaD) * this->dxHat;
    this->dyHat = alphaD * dy + (1.0 - alphaD) * this->dyHat;

    const double speed = std::hypot(this->dxHat, this->dyHat);
    const double cutoff = this->config.minCutoff + this->config.beta * speed;
    const double alpha = computeAlpha(dt, cutoff);

    this->xHat = alpha * x + (1.0 - alpha) * this->xHat;
    this->yHat = alpha * y + (1.0 - alpha) * this->yHat;

    if (safePressure != Point::NO_PRESSURE) {
        if (this->pHat == Point::NO_PRESSURE) {
            this->pHat = safePressure;
        } else {
            const double alphaP = computeAlpha(dt, this->config.pressureCutoff);
            this->pHat = alphaP * safePressure + (1.0 - alphaP) * this->pHat;
        }
    } else {
        this->pHat = Point::NO_PRESSURE;
    }

    this->lastRawX = x;
    this->lastRawY = y;
    this->lastRawPressure = safePressure;
    this->lastTimestampMs = timestampMs;

    return Point(this->xHat, this->yHat, this->pHat);
}

double computeTiltWidthFactor(double tiltX, double tiltY, double strokeDirX, double strokeDirY, bool hasTilt) noexcept {
    if (!hasTilt || !std::isfinite(tiltX) || !std::isfinite(tiltY)) {
        return 1.0;
    }

    const double rawMag = std::hypot(tiltX, tiltY);
    const double m = std::clamp(rawMag, 0.0, 1.0);
    if (m <= 1e-9 || !std::isfinite(m)) {
        return 1.0;
    }

    const bool validDir = std::isfinite(strokeDirX) && std::isfinite(strokeDirY);
    const double dirLen = validDir ? std::hypot(strokeDirX, strokeDirY) : 0.0;
    if (m > 0.05 && dirLen > 1e-6 && std::isfinite(dirLen)) {
        // Perpendicular to tilt vector: t_perp = (-tiltY, tiltX) / rawMag
        const double perpX = -tiltY / rawMag;
        const double perpY = tiltX / rawMag;
        const double ux = strokeDirX / dirLen;
        const double uy = strokeDirY / dirLen;
        const double alignment = std::clamp(std::abs(ux * perpX + uy * perpY), 0.0, 1.0);
        return 1.0 + 0.35 * m * (0.4 + 0.6 * alignment);
    }

    return 1.0 + 0.25 * m;
}

PredictedTail predictTail(const Point& pPrev, const Point& pCurr, double dtSeconds, double zoom,
                          bool hasPressure) noexcept {
    PredictedTail result{};
    if (!(dtSeconds > 0.0) || !(zoom > 0.0) || !std::isfinite(dtSeconds) || !std::isfinite(zoom) ||
        !std::isfinite(pPrev.x) || !std::isfinite(pPrev.y) || !std::isfinite(pCurr.x) || !std::isfinite(pCurr.y)) {
        return result;
    }

    const double dx = pCurr.x - pPrev.x;
    const double dy = pCurr.y - pPrev.y;
    const double dist = std::hypot(dx, dy);
    if (!(dist >= 0.25) || !std::isfinite(dist)) {
        return result;
    }

    const double dt = std::clamp(dtSeconds, MIN_DT_SEC, MAX_DT_SEC);
    const double speed = dist / dt;
    const double maxLen = MAX_LOOKAHEAD_SCREEN_PX / std::max(zoom, 0.1);
    const double totalLen = std::min(speed * LOOKAHEAD_TIME_SEC, maxLen);
    if (!(totalLen >= 0.25) || !std::isfinite(totalLen)) {
        return result;
    }

    const double ux = dx / dist;
    const double uy = dy / dist;

    auto makePoint = [&](double frac) noexcept {
        const double step = totalLen * frac;
        double z = Point::NO_PRESSURE;
        if (hasPressure && pCurr.z != Point::NO_PRESSURE && std::isfinite(pCurr.z) && pCurr.z > 0.0) {
            const double minTipZ = std::min(pCurr.z, std::max(0.15, pCurr.z * 0.65));
            z = std::max(minTipZ, pCurr.z * (1.0 - 0.18 * frac));
        }
        return Point(pCurr.x + ux * step, pCurr.y + uy * step, z);
    };

    if (totalLen < 1.5 / std::max(zoom, 0.1)) {
        result.pts[0] = makePoint(0.55);
        result.pts[1] = makePoint(1.00);
        result.count = 2;
    } else {
        result.pts[0] = makePoint(0.40);
        result.pts[1] = makePoint(0.75);
        result.pts[2] = makePoint(1.00);
        result.count = 3;
    }
    return result;
}

bool applyCalligraphyTaper(Stroke& stroke, double baseWidth, const TaperConfig& cfg) {
    // Skip short strokes (e.g. tight Arabic letters, dots, math symbols) so ends are never cut off
    if (stroke.getToolType() != StrokeTool::PEN || stroke.getPointCount() < 6 || !(baseWidth > 0.0) ||
        !std::isfinite(baseWidth)) {
        return false;
    }

    std::vector<Point> pts = stroke.getPointVector();
    const size_t n = pts.size();

    std::vector<double> cumDist(n, 0.0);
    for (size_t i = 1; i < n; ++i) {
        cumDist[i] = cumDist[i - 1] + pts[i].lineLengthTo(pts[i - 1]);
    }
    const double totalLen = cumDist.back();
    if (!std::isfinite(totalLen) || totalLen < 28.0) {
        return false;
    }

    const bool hadPressure = stroke.hasPressure();
    if (!hadPressure) {
        for (auto& p: pts) {
            p.z = baseWidth;
        }
    }

    const double entryMin = std::clamp(cfg.entryMinFactor, 0.45, 1.0);
    const double exitEnd = std::clamp(cfg.exitEndFactor, 0.40, 1.0);
    const double speedBoost = std::clamp(cfg.exitSpeedBoost, 0.8, 1.4);

    const double entryLen = std::min(totalLen * 0.12, std::max(3.5, baseWidth * cfg.entryMaxLengthFactor));
    const double exitLen = std::min(totalLen * 0.18, std::max(4.5, baseWidth * cfg.exitMaxLengthFactor) * speedBoost);
    const double minZ = std::min(baseWidth, std::max(0.35, 0.48 * baseWidth));

    auto smoothstep = [](double u) noexcept {
        const double t = std::clamp(u, 0.0, 1.0);
        return t * t * (3.0 - 2.0 * t);
    };

    for (size_t i = 0; i < n; ++i) {
        double factorIn = 1.0;
        if (entryLen > 1e-6 && cumDist[i] < entryLen) {
            factorIn = entryMin + (1.0 - entryMin) * smoothstep(cumDist[i] / entryLen);
        }

        double factorOut = 1.0;
        const double distFromEnd = totalLen - cumDist[i];
        if (exitLen > 1e-6 && distFromEnd < exitLen) {
            factorOut = exitEnd + (1.0 - exitEnd) * smoothstep(distFromEnd / exitLen);
        }

        const double baseZ = (std::isfinite(pts[i].z) && pts[i].z > 0.0) ? pts[i].z : baseWidth;
        const double factor = std::min(factorIn, factorOut);
        pts[i].z = std::max(std::min(baseZ, minZ), baseZ * factor);
    }

    stroke.setPointVector(std::move(pts));
    return true;
}

}  // namespace ProInkEngine
