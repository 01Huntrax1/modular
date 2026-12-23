#pragma once

#include "Patch.h"

#include <deque>

namespace mod
{
/** Rueckgaengig/Wiederholen: haelt Schnappschuesse des Patches.
    commit() merkt sich eine Aenderung nur, wenn sich der Fingerabdruck geaendert hat. */
class History
{
public:
    static constexpr size_t kMax = 60;

    void commit (const Patch& patch)
    {
        const auto print = patch.fingerprint();
        if (print == currentPrint) return;
        if (! current.isVoid())
        {
            past.push_back (current);
            if (past.size() > kMax) past.pop_front();
            future.clear();
        }
        current = patch.toVar();
        currentPrint = print;
    }

    bool undo (Patch& patch) { commit (patch); return step (patch, past, future); }
    bool redo (Patch& patch) { commit (patch); return step (patch, future, past); }
    bool canUndo() const { return ! past.empty(); }
    bool canRedo() const { return ! future.empty(); }

private:
    bool step (Patch& patch, std::deque<juce::var>& from, std::deque<juce::var>& to)
    {
        if (from.empty()) return false;
        to.push_back (current);
        current = from.back();
        from.pop_back();
        patch.applyVar (current);
        currentPrint = patch.fingerprint();
        return true;
    }

    std::deque<juce::var> past, future;
    juce::var current;
    juce::String currentPrint;
};
} // namespace mod
