/*
 * Sersif Board
 *
 * Class to save audio data in an opus file
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */

#pragma once

#include <atomic>  // for atomic
#include <thread>  // for thread

#include "filesystem.h"  // for path

class Settings;
template <typename T>
class AudioQueue;

class VorbisConsumer final {
public:
    explicit VorbisConsumer(const Settings& settings, AudioQueue<float>& audioQueue):
            settings(settings), audioQueue(audioQueue) {}

public:
    bool start(fs::path const& file);
    void join();
    void stop();

private:
    const Settings& settings;
    AudioQueue<float>& audioQueue;

    std::thread consumerThread{};
    std::atomic<bool> stopConsumer{false};
};
