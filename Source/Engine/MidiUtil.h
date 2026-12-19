#pragma once

#include "Module.h"

namespace mod
{
struct MidiEv { int pos = 0; uint8_t status = 0, d1 = 0, d2 = 0; };

/** Sammelt die Kanal-Nachrichten, die in den aktuellen Chunk fallen (ohne Allokation). */
template <size_t N>
inline int collectMidi (const ProcessContext* ctx, int numSamples, std::array<MidiEv, N>& out)
{
    int count = 0;
    if (ctx == nullptr || ctx->midi == nullptr)
        return 0;

    for (const auto meta : *ctx->midi)
    {
        const int pos = meta.samplePosition - ctx->blockStart;
        if (pos < 0 || pos >= numSamples || meta.numBytes < 2 || count >= (int) N)
            continue;
        out[(size_t) count++] = { pos, meta.data[0], meta.data[1], meta.numBytes > 2 ? meta.data[2] : (uint8_t) 0 };
    }
    return count;
}
} // namespace mod
