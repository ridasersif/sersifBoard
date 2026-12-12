/*
 * Sersif Board
 *
 * Class storing information about an audio device
 *
 * Copyright (C) 2026 Rida Sersif (see copyright.txt for upstream attribution)
 */
#pragma once

#include <string>  // for string

#include "config-features.h"

#ifdef ENABLE_AUDIO
#include <portaudiocpp/PortAudioCpp.hxx>  // for PaDeviceIndex


class DeviceInfo {
public:
    DeviceInfo(portaudio::Device* device, bool selected);

public:
    const std::string& getDeviceName() const;
    PaDeviceIndex getIndex() const;
    bool getSelected() const;

private:
    const std::string deviceName;
    const PaDeviceIndex index{};
    const bool selected{};
    const int inputChannels{};
    const int outputChannels{};
};
#endif
