#pragma once

#include <juce_audio_basics/juce_audio_basics.h>

#include <array>
#include <cmath>
#include <vector>

namespace mod
{
/** Verbindet einen DSP-Kern mit fester Blockgroesse und Samplerate (z. B. 48 kHz, Block 12) mit
    der Host-Samplerate: Eingaenge werden auf die Kernrate gewandelt, Ausgaenge zurueck. */
class RateAdapter
{
public:
    static constexpr int kMaxCh = 4;
    static constexpr int kMaxBlock = 128;

    void prepare (double hostSr, double innerSr, int numIn, int numOut, int blockSize)
    {
        host = hostSr;
        inner = innerSr;
        nIn = numIn;
        nOut = numOut;
        B = blockSize;
        ratioIn = host / inner;      // Host-Samples pro Kern-Sample
        ratioOut = inner / host;     // Kern-Samples pro Host-Sample
        for (int c = 0; c < kMaxCh; ++c)
        {
            inFifo[(size_t) c].reserve (16384);
            innerFifo[(size_t) c].reserve (16384);
            outFifo[(size_t) c].reserve (16384);
        }
        tmp.reserve (2048);
        reset();
    }

    void reset()
    {
        for (int c = 0; c < kMaxCh; ++c)
        {
            inFifo[(size_t) c].clear();
            innerFifo[(size_t) c].clear();
            outFifo[(size_t) c].clear();
            inInterp[(size_t) c].reset();
            outInterp[(size_t) c].reset();
        }
        inHead = innerHead = outHead = 0;
    }

    /** Liefert n Host-Samples. inHost[c] darf nullptr sein (dann Stille). render(innerIn, innerOut) wird
        pro Kernblock aufgerufen (B Samples je Kanal). */
    template <class Render>
    void run (int n, const float* const* inHost, float* const* outHost, Render&& render)
    {
        for (int c = 0; c < nIn; ++c)
        {
            auto& f = inFifo[(size_t) c];
            for (int i = 0; i < n; ++i)
                f.push_back (inHost != nullptr && inHost[c] != nullptr ? inHost[c][i] : 0.0f);
        }

        while (available() < n)
        {
            float* inPtrs[kMaxCh] = {};
            float* outPtrs[kMaxCh] = {};
            for (int c = 0; c < kMaxCh; ++c) { inPtrs[c] = innerIn[(size_t) c].data(); outPtrs[c] = innerOut[(size_t) c].data(); }

            if (nIn > 0)
            {
                const int need = (int) std::ceil ((double) B * ratioIn) + 8;
                int used = 0;
                for (int c = 0; c < nIn; ++c)
                {
                    auto& f = inFifo[(size_t) c];
                    while ((int) f.size() - inHead < need) f.push_back (0.0f);   // Unterlauf: Stille
                    used = inInterp[(size_t) c].process (ratioIn, f.data() + inHead, inPtrs[c], B);
                }
                inHead += used;
                if (inHead > 4096)
                    for (int c = 0; c < nIn; ++c)
                    {
                        auto& f = inFifo[(size_t) c];
                        f.erase (f.begin(), f.begin() + inHead);
                    }
                if (inHead > 4096) inHead = 0;
            }

            render (inPtrs, outPtrs);

            for (int c = 0; c < nOut; ++c)
                innerFifo[(size_t) c].insert (innerFifo[(size_t) c].end(), outPtrs[c], outPtrs[c] + B);

            const int avail = (int) innerFifo[0].size() - innerHead;
            const int possible = (int) std::floor (((double) avail - 8.0) / ratioOut);
            if (possible > 0)
            {
                int used = 0;
                for (int c = 0; c < nOut; ++c)
                {
                    tmp.resize ((size_t) possible);
                    used = outInterp[(size_t) c].process (ratioOut, innerFifo[(size_t) c].data() + innerHead, tmp.data(), possible);
                    outFifo[(size_t) c].insert (outFifo[(size_t) c].end(), tmp.begin(), tmp.end());
                }
                innerHead += used;
                if (innerHead > 4096)
                {
                    for (int c = 0; c < nOut; ++c)
                        innerFifo[(size_t) c].erase (innerFifo[(size_t) c].begin(), innerFifo[(size_t) c].begin() + innerHead);
                    innerHead = 0;
                }
            }
        }

        for (int c = 0; c < nOut; ++c)
        {
            auto& f = outFifo[(size_t) c];
            for (int i = 0; i < n; ++i) outHost[c][i] = f[(size_t) (outHead + i)];
        }
        outHead += n;
        if (outHead > 4096)
        {
            for (int c = 0; c < nOut; ++c)
                outFifo[(size_t) c].erase (outFifo[(size_t) c].begin(), outFifo[(size_t) c].begin() + outHead);
            outHead = 0;
        }
    }

private:
    int available() const { return nOut > 0 ? (int) outFifo[0].size() - outHead : 0; }

    double host = 44100.0, inner = 48000.0, ratioIn = 1.0, ratioOut = 1.0;
    int nIn = 0, nOut = 1, B = 12;
    int inHead = 0, innerHead = 0, outHead = 0;
    std::array<std::vector<float>, kMaxCh> inFifo, innerFifo, outFifo;
    std::array<juce::LagrangeInterpolator, kMaxCh> inInterp, outInterp;
    std::array<std::array<float, kMaxBlock>, kMaxCh> innerIn {}, innerOut {};
    std::vector<float> tmp;
};
} // namespace mod
