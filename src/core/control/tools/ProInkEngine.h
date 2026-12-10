/*
 * Sersif Board
 *
 * Pro Ink Engine: adaptive One-Euro smoothing, non-destructive predictive tail,
 * calligraphy entry/exit tapering, and directional stylus tilt width modulation.
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "model/Point.h"

class Stroke;

namespace ProInkEngine {

struct SmoothingConfig {
    double minCutoff = 4.5;
    double beta = 0.06;
    double dCutoff = 1.0;
    double pressureCutoff = 12.0;
};

struct TaperConfig {
    double entryMinFactor = 0.65;
    double exitEndFactor = 0.50;
    double entryMaxLengthFactor = 2.2;
    double exitMaxLengthFactor = 3.0;
    double exitSpeedBoost = 1.0;
};

struct PredictedTail {
    std::array<Point, 4> pts{};
    size_t count = 0;
};

/**
 * @brief Zero-allocation velocity-adaptive One-Euro filter for (x, y, pressure) in page coordinates.
 */
class OneEuroFilter final {
public:
    OneEuroFilter() = default;
    explicit OneEuroFilter(const SmoothingConfig& cfg) noexcept: config(cfg) {}

    void setConfig(const SmoothingConfig& cfg) noexcept { this->config = cfg; }
    [[nodiscard]] const SmoothingConfig& getConfig() const noexcept { return this->config; }

    void reset() noexcept;
    void reset(double x, double y, double pressure, uint32_t timestampMs) noexcept;

    [[nodiscard]] Point filter(double x, double y, double pressure, uint32_t timestampMs) noexcept;

    [[nodiscard]] bool isInitialized() const noexcept { return this->initialized; }
    [[nodiscard]] double getLastRawX() const noexcept { return this->lastRawX; }
    [[nodiscard]] double getLastRawY() const noexcept { return this->lastRawY; }
    [[nodiscard]] double getLastRawPressure() const noexcept { return this->lastRawPressure; }

private:
    [[nodiscard]] static double computeAlpha(double dtSeconds, double cutoffHz) noexcept;

    SmoothingConfig config{};
    bool initialized = false;

    double xHat = 0.0;
    double yHat = 0.0;
    double pHat = Point::NO_PRESSURE;

    double dxHat = 0.0;
    double dyHat = 0.0;

    double lastRawX = 0.0;
    double lastRawY = 0.0;
    double lastRawPressure = Point::NO_PRESSURE;
    uint32_t lastTimestampMs = 0;
};

/**
 * @brief Computes a directional chisel/nib width multiplier from stylus tilt and stroke tangent.
 */
[[nodiscard]] double computeTiltWidthFactor(double tiltX, double tiltY, double strokeDirX, double strokeDirY,
                                            bool hasTilt) noexcept;

/**
 * @brief Extrapolates 2-3 damped lookahead points ahead of pCurr without modifying the committed stroke.
 */
[[nodiscard]] PredictedTail predictTail(const Point& pPrev, const Point& pCurr, double dtSeconds, double zoom,
                                        bool hasPressure) noexcept;

/**
 * @brief Applies smooth entry and exit calligraphy pressure tapering to completed Pen strokes.
 * @return true if the stroke was modified.
 */
bool applyCalligraphyTaper(Stroke& stroke, double baseWidth, const TaperConfig& cfg = {});

}  // namespace ProInkEngine
