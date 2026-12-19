#pragma once

#include "Patch.h"

#include <functional>

namespace mod
{
struct FactoryPreset
{
    juce::String name;
    std::function<void (Patch&)> build;
};

const std::vector<FactoryPreset>& factoryPresets();
} // namespace mod
