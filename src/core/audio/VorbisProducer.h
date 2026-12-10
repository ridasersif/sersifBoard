/*
 * Sersif Board
 *
 * Class to read audio data from an mp3 file
 *
 * @author Original open-source contributors (see AUTHORS)
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 *
 * @license GNU GPLv2 or later
 */

#pragma once

#include <atomic>  // for atomic
#include <thread>  // for thread

#include "filesystem.h"  // for path

template <typename T>
class AudioQueue;

class VorbisProducer final {
public:
    explicit VorbisProducer(AudioQueue<float>& audioQueue): audioQueue(audioQueue) {}

    bool start(fs::path const& file, unsigned int timestamp);
    void abort();
    void stop();
    void seek(int seconds);

private:
    AudioQueue<float>& audioQueue;
    std::thread producerThread{};

    std::atomic<bool> stopProducer{false};
    std::atomic<int> seekSeconds{0};
};
