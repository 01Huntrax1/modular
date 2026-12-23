#include "Module.h"

namespace mod
{
int Module::addInput (juce::String portId, juce::String name, float def)
{
    inPorts.push_back ({ std::move (portId), std::move (name), def });
    inScratch.emplace_back();
    inScratch.back().fill (def);
    inPtr.push_back (inScratch.back().data());
    links.emplace_back();
    // inScratch kann beim Wachsen umziehen, daher Zeiger neu setzen
    for (size_t i = 0; i < inScratch.size(); ++i)
        inPtr[i] = inScratch[i].data();
    return (int) inPorts.size() - 1;
}

int Module::addOutput (juce::String portId, juce::String name)
{
    outPorts.push_back ({ std::move (portId), std::move (name), 0.0f });
    outBuf.emplace_back();
    outBuf.back().fill (0.0f);
    return (int) outPorts.size() - 1;
}

int Module::addParam (ParamInfo info)
{
    auto slot = std::make_unique<ParamSlot>();
    slot->value.store (info.def);
    slot->smoothed = info.def;
    slot->info = std::move (info);
    params.push_back (std::move (slot));
    return (int) params.size() - 1;
}

void Module::setParam (int i, float v)
{
    auto& s = *params[(size_t) i];
    v = juce::jlimit (s.info.min, s.info.max, v);
    if (s.info.type != ParamInfo::Type::Knob)
        v = std::round (v);
    else if (s.info.step > 0.0f)
        v = s.info.min + std::round ((v - s.info.min) / s.info.step) * s.info.step;
    s.value.store (v, std::memory_order_relaxed);
}

int Module::findParam (const juce::String& pid) const
{
    for (size_t i = 0; i < params.size(); ++i)
        if (params[i]->info.id == pid) return (int) i;
    return -1;
}

int Module::findInput (const juce::String& pid) const
{
    for (size_t i = 0; i < inPorts.size(); ++i)
        if (inPorts[i].id == pid) return (int) i;
    return -1;
}

int Module::findOutput (const juce::String& pid) const
{
    for (size_t i = 0; i < outPorts.size(); ++i)
        if (outPorts[i].id == pid) return (int) i;
    return -1;
}
} // namespace mod
