#include "Patch.h"
#include "ModuleFactory.h"

#include <algorithm>
#include <cmath>

namespace mod
{
Patch::Patch() = default;

void Patch::prepare (double sr)
{
    const juce::ScopedLock sl (lock);
    sampleRate = sr;
    for (auto& m : modules)
    {
        m->prepare (sr);
        m->reset();
        m->snapParams = true;
        m->recoverWait = 0;
    }
    for (auto& t : taps) { t->ring = {}; t->out = {}; t->pos = 0; }
    dcIn[0] = dcIn[1] = dcOut[0] = dcOut[1] = 0.0f;
}

// Nur bei Rueckkopplungen: Gleichspannung entfernen und Spitzen weich begrenzen
void Patch::protectOutput (float* left, float* right, int n)
{
    const float r = 1.0f - 31.4f / (float) sampleRate;          // Hochpass bei ca. 5 Hz
    float* ch[2] = { left, right };
    for (int c = 0; c < 2; ++c)
        for (int s = 0; s < n; ++s)
        {
            const float x = std::isfinite (ch[c][s]) ? juce::jlimit (-24.0f, 24.0f, ch[c][s]) : 0.0f;
            const float y = x - dcIn[c] + r * dcOut[c];
            dcIn[c] = x;
            dcOut[c] = y;
            const float a = std::abs (y);
            ch[c][s] = a <= 0.7f ? y : std::copysign (0.7f + 0.2f * std::tanh ((a - 0.7f) * 5.0f), y);
        }
}

// ---------------------------------------------------------------------------
// Audio
// ---------------------------------------------------------------------------
bool Patch::process (const ProcessContext& host, int numSamples)
{
    const juce::ScopedTryLock sl (lock);
    if (! sl.isLocked())
        return false;

    const int chunk = taps.empty() ? kBlock : kFeedback;
    int done = 0;
    while (done < numSamples)
    {
        const int n = std::min (chunk, numSamples - done);

        ProcessContext c = host;
        c.blockStart = host.blockStart + done;
        c.inL  = host.inL  != nullptr ? host.inL  + done : nullptr;
        c.inR  = host.inR  != nullptr ? host.inR  + done : nullptr;
        c.outL = host.outL + done;
        c.outR = host.outR + done;
        c.sampleRate = sampleRate;
        c.ppq = host.ppq + (double) done * host.bpm / (60.0 * sampleRate);

        std::fill (c.outL, c.outL + n, 0.0f);
        std::fill (c.outR, c.outR + n, 0.0f);

        // Rueckkopplungen: Werte von vor kFeedback Samples bereitstellen, dazu ein leises
        // Grundrauschen wie in analogen Schaltungen (ohne das schwingt eine stille Schleife nie an)
        for (auto& t : taps)
            for (int s = 0; s < n; ++s)
                t->out[(size_t) s] = t->ring[(size_t) ((t->pos + s) % kFeedback)] + (floorNoise.nextFloat() - 0.5f) * 2.0e-4f;

        for (auto* m : order)
        {
            m->ctx = &c;

            const auto numIn = m->inPorts.size();
            for (size_t i = 0; i < numIn; ++i)
            {
                auto& l = m->links[i];
                if (l.size() > 1)
                {
                    float* dst = m->inScratch[i].data();
                    for (int s = 0; s < n; ++s) dst[s] = l[0].data[s];
                    for (size_t k = 1; k < l.size(); ++k)
                        for (int s = 0; s < n; ++s) dst[s] += l[k].data[s];
                    for (int s = 0; s < n; ++s) dst[s] = juce::jlimit (-12.0f, 12.0f, dst[s]);
                }
            }

            m->updateParams (n);
            m->process (n);

            // Ausgaenge wie an den Versorgungsschienen begrenzen und ungueltige Werte verwerfen
            bool fault = false;
            for (auto& buf : m->outBuf)
                for (int s = 0; s < n; ++s)
                {
                    const float v = buf[(size_t) s];
                    if (std::isfinite (v))
                        buf[(size_t) s] = juce::jlimit (-12.0f, 12.0f, v);
                    else
                    {
                        buf[(size_t) s] = 0.0f;
                        fault = true;
                    }
                }

            // Ungueltige Werte bleiben sonst in Filtern und Verzoegerungen haengen: Modul neu starten
            m->recoverWait = std::max (0, m->recoverWait - n);
            if (fault)
            {
                m->faults.fetch_add (1, std::memory_order_relaxed);
                if (m->recoverWait == 0)
                {
                    m->reset();
                    m->recoverWait = (int) (0.25 * sampleRate);
                }
            }
        }

        for (auto& t : taps)
        {
            const auto& src = t->source->outBuf[(size_t) t->port];
            for (int s = 0; s < n; ++s)
                t->ring[(size_t) ((t->pos + s) % kFeedback)] = src[(size_t) s];
            t->pos = (t->pos + n) % kFeedback;
        }

        // Schutz vor NaN/Inf, die sonst Lautsprecher und Hoerer gefaehrden
        for (int s = 0; s < n; ++s)
        {
            if (! std::isfinite (c.outL[s])) c.outL[s] = 0.0f;
            if (! std::isfinite (c.outR[s])) c.outR[s] = 0.0f;
        }
        if (! taps.empty())
            protectOutput (c.outL, c.outR, n);

        done += n;
    }

    return true;
}

// ---------------------------------------------------------------------------
// Aufbau
// ---------------------------------------------------------------------------
int Patch::addModule (const juce::String& typeId, float x, float y, int forcedId)
{
    auto m = createModule (typeId);
    if (m == nullptr)
        return -1;

    const juce::ScopedLock sl (lock);

    if (forcedId > 0 && getModule (forcedId) == nullptr)
        m->id = forcedId;
    else
        m->id = nextModuleId;

    nextModuleId = std::max (nextModuleId, m->id + 1);
    m->x = x;
    m->y = y;
    m->prepare (sampleRate);
    m->reset();

    const int newId = m->id;
    modules.push_back (std::move (m));
    rebuild();
    return newId;
}

void Patch::removeModule (int moduleId)
{
    const juce::ScopedLock sl (lock);

    cables.erase (std::remove_if (cables.begin(), cables.end(),
                                  [=] (const Cable& c) { return c.srcModule == moduleId || c.dstModule == moduleId; }),
                  cables.end());

    for (auto it = modules.begin(); it != modules.end();)
        if ((*it)->id == moduleId)
        {
            retired.push_back (std::move (*it));
            it = modules.erase (it);
        }
        else
            ++it;
    rebuild();
}

int Patch::connect (int srcModule, int srcPort, int dstModule, int dstPort)
{
    const juce::ScopedLock sl (lock);

    auto* s = getModule (srcModule);
    auto* d = getModule (dstModule);
    if (s == nullptr || d == nullptr) return -1;
    if (srcPort < 0 || srcPort >= (int) s->outPorts.size()) return -1;
    if (dstPort < 0 || dstPort >= (int) d->inPorts.size()) return -1;

    for (auto& c : cables)
        if (c.srcModule == srcModule && c.srcPort == srcPort && c.dstModule == dstModule && c.dstPort == dstPort)
            return c.id;

    Cable c;
    c.id = nextCableId++;
    c.srcModule = srcModule; c.srcPort = srcPort;
    c.dstModule = dstModule; c.dstPort = dstPort;
    cables.push_back (c);
    rebuild();
    return c.id;
}

int Patch::connect (int srcModule, const juce::String& srcPortId, int dstModule, const juce::String& dstPortId)
{
    auto* s = getModule (srcModule);
    auto* d = getModule (dstModule);
    if (s == nullptr || d == nullptr) return -1;
    return connect (srcModule, s->findOutput (srcPortId), dstModule, d->findInput (dstPortId));
}

void Patch::disconnect (int cableId)
{
    const juce::ScopedLock sl (lock);
    cables.erase (std::remove_if (cables.begin(), cables.end(),
                                  [=] (const Cable& c) { return c.id == cableId; }),
                  cables.end());
    rebuild();
}

void Patch::clear()
{
    const juce::ScopedLock sl (lock);
    cables.clear();
    for (auto& m : modules)
        retired.push_back (std::move (m));
    modules.clear();
    order.clear();
    taps.clear();
    nextModuleId = 1;
    nextCableId = 1;
    rackConfig = {};
}

void Patch::purgeRetired()
{
    std::vector<std::unique_ptr<Module>> dead;
    {
        const juce::ScopedLock sl (lock);
        dead.swap (retired);
    }
}

Module* Patch::getModule (int moduleId) const
{
    for (auto& m : modules)
        if (m->id == moduleId) return m.get();
    return nullptr;
}

int Patch::findCableToInput (int moduleId, int inputPort) const
{
    for (int i = (int) cables.size() - 1; i >= 0; --i)
        if (cables[(size_t) i].dstModule == moduleId && cables[(size_t) i].dstPort == inputPort)
            return cables[(size_t) i].id;
    return -1;
}

void Patch::setParam (int moduleId, const juce::String& paramId, float value)
{
    if (auto* m = getModule (moduleId))
    {
        const int idx = m->findParam (paramId);
        if (idx >= 0) m->setParam (idx, value);
    }
}

void Patch::visit (Module* m, std::vector<int>& state, std::vector<Module*>& result)
{
    size_t idx = 0;
    while (modules[idx].get() != m) ++idx;

    if (state[idx] != 0)
        return;

    state[idx] = 1;
    for (auto& l : m->links)
        for (auto& src : l)
        {
            size_t from = 0;
            while (modules[from].get() != src.module) ++from;

            if (state[from] != 1)
            {
                visit (src.module, state, result);
                continue;
            }
            // Quelle ist gerade selbst im Besuch: dieses Kabel schliesst eine Schleife
            Tap* tap = nullptr;
            for (auto& t : taps)
                if (t->source == src.module && t->port == src.port) tap = t.get();
            if (tap == nullptr)
            {
                taps.push_back (std::make_unique<Tap>());
                tap = taps.back().get();
                tap->source = src.module;
                tap->port = src.port;
            }
            src.data = tap->out.data();
        }
    state[idx] = 2;
    result.push_back (m);
}

void Patch::rebuild()
{
    for (auto& m : modules)
    {
        m->links.assign (m->inPorts.size(), {});
        for (size_t i = 0; i < m->inPorts.size(); ++i)
        {
            m->inScratch[i].fill (m->inPorts[i].def);
            m->inPtr[i] = m->inScratch[i].data();
        }
    }

    for (auto& c : cables)
    {
        auto* s = getModule (c.srcModule);
        auto* d = getModule (c.dstModule);
        if (s != nullptr && d != nullptr)
            d->links[(size_t) c.dstPort].push_back ({ s, c.srcPort, s->outBuf[(size_t) c.srcPort].data() });
    }

    taps.clear();
    std::vector<int> state (modules.size(), 0);
    std::vector<Module*> result;
    result.reserve (modules.size());
    for (auto& m : modules)
        visit (m.get(), state, result);
    order = std::move (result);

    for (auto& m : modules)
        for (size_t i = 0; i < m->inPorts.size(); ++i)
            if (m->links[i].size() == 1)
                m->inPtr[i] = m->links[i][0].data;
}

// ---------------------------------------------------------------------------
// Serialisierung
// ---------------------------------------------------------------------------
namespace
{
rack::Config readRack (const juce::var& v)
{
    rack::Config c;
    const auto r = v.getProperty ("rack", {});
    if (auto* rows = r.getProperty ("rows", {}).getArray())
    {
        c.hp = juce::jlimit (0, 600, (int) r.getProperty ("hp", 0));
        for (auto& u : *rows)
            if (c.rows.size() < 32)
                c.rows.push_back ((int) u <= 1 ? 1 : ((int) u >= 5 ? 5 : ((int) u == rack::k500 ? rack::k500 : 3)));
    }
    return c;
}
} // namespace

juce::var Patch::toVar() const
{
    const juce::ScopedLock sl (lock);

    auto* root = new juce::DynamicObject();
    root->setProperty ("format", "modular-patch");
    root->setProperty ("version", 1);

    juce::Array<juce::var> mods;
    for (auto& m : modules)
    {
        auto* o = new juce::DynamicObject();
        o->setProperty ("id", m->id);
        o->setProperty ("type", m->typeId);
        o->setProperty ("x", m->x);
        o->setProperty ("y", m->y);

        auto* po = new juce::DynamicObject();
        for (int i = 0; i < m->numParams(); ++i)
            po->setProperty (m->paramInfo (i).id, m->getParam (i));
        o->setProperty ("params", juce::var (po));
        const auto extra = m->getExtraState();
        if (extra.isNotEmpty())
            o->setProperty ("state", extra);
        mods.add (juce::var (o));
    }
    root->setProperty ("modules", mods);

    if (! rackConfig.rows.empty())
    {
        auto* r = new juce::DynamicObject();
        r->setProperty ("hp", rackConfig.hp);
        juce::Array<juce::var> rows;
        for (int u : rackConfig.rows) rows.add (u);
        r->setProperty ("rows", rows);
        root->setProperty ("rack", juce::var (r));
    }

    juce::Array<juce::var> cs;
    for (auto& c : cables)
    {
        auto* s = getModule (c.srcModule);
        auto* d = getModule (c.dstModule);
        if (s == nullptr || d == nullptr) continue;

        auto* o = new juce::DynamicObject();
        o->setProperty ("src", c.srcModule);
        o->setProperty ("srcPort", s->outPorts[(size_t) c.srcPort].id);
        o->setProperty ("dst", c.dstModule);
        o->setProperty ("dstPort", d->inPorts[(size_t) c.dstPort].id);
        cs.add (juce::var (o));
    }
    root->setProperty ("cables", cs);

    return juce::var (root);
}

bool Patch::fromVar (const juce::var& v)
{
    if (! v.isObject() || ! v.getProperty ("modules", {}).isArray())
        return false;

    const juce::ScopedLock sl (lock);
    clear();

    for (auto& mv : *v["modules"].getArray())
    {
        const int newId = addModule (mv.getProperty ("type", {}).toString(),
                                     (float) (double) mv.getProperty ("x", 0.0),
                                     (float) (double) mv.getProperty ("y", 0.0),
                                     (int) mv.getProperty ("id", -1));
        if (newId < 0) continue;

        if (auto* m = getModule (newId))
        {
            const auto extra = mv.getProperty ("state", {}).toString();
            if (extra.isNotEmpty())
                m->setExtraState (extra);
        }

        if (auto* m = getModule (newId))
            if (auto* po = mv.getProperty ("params", {}).getDynamicObject())
                for (auto& prop : po->getProperties())
                {
                    const int idx = m->findParam (prop.name.toString());
                    if (idx >= 0) m->setParam (idx, (float) (double) prop.value);
                }
    }

    rackConfig = readRack (v);

    if (auto* cs = v.getProperty ("cables", {}).getArray())
        for (auto& cv : *cs)
            connect ((int) cv.getProperty ("src", -1), cv.getProperty ("srcPort", {}).toString(),
                     (int) cv.getProperty ("dst", -1), cv.getProperty ("dstPort", {}).toString());

    return true;
}

void Patch::applyVar (const juce::var& v)
{
    if (! v.isObject() || ! v.getProperty ("modules", {}).isArray())
        return;

    const juce::ScopedLock sl (lock);
    const auto& list = *v["modules"].getArray();

    // Module entfernen, die es im Ziel nicht (oder mit anderem Typ) gibt
    std::vector<int> gone;
    for (auto& m : modules)
    {
        bool keep = false;
        for (auto& mv : list)
            keep |= (int) mv.getProperty ("id", -1) == m->id && mv.getProperty ("type", {}).toString() == m->typeId;
        if (! keep) gone.push_back (m->id);
    }
    for (int id : gone) removeModule (id);

    for (auto& mv : list)
    {
        const int id = mv.getProperty ("id", -1);
        auto* m = getModule (id);
        if (m == nullptr)
            m = getModule (addModule (mv.getProperty ("type", {}).toString(), 0.0f, 0.0f, id));
        if (m == nullptr) continue;

        m->x = (float) (double) mv.getProperty ("x", 0.0);
        m->y = (float) (double) mv.getProperty ("y", 0.0);
        const auto extra = mv.getProperty ("state", {}).toString();
        if (extra != m->getExtraState())
            m->setExtraState (extra);
        if (auto* po = mv.getProperty ("params", {}).getDynamicObject())
            for (auto& prop : po->getProperties())
            {
                const int idx = m->findParam (prop.name.toString());
                if (idx >= 0) m->setParam (idx, (float) (double) prop.value);
            }
    }

    rackConfig = readRack (v);

    while (! cables.empty())
        disconnect (cables.back().id);
    if (auto* cs = v.getProperty ("cables", {}).getArray())
        for (auto& cv : *cs)
            connect ((int) cv.getProperty ("src", -1), cv.getProperty ("srcPort", {}).toString(),
                     (int) cv.getProperty ("dst", -1), cv.getProperty ("dstPort", {}).toString());
}

juce::String Patch::fingerprint() const
{
    juce::StringArray parts;
    for (auto& m : modules)
    {
        juce::String s;
        s << "m" << m->id << m->typeId << "," << m->x << "," << m->y << "," << m->getStateVersion();
        for (int i = 0; i < m->numParams(); ++i)
            s << "," << m->getParam (i);
        parts.add (s);
    }
    for (auto& c : cables)
        parts.add ("c" + juce::String (c.srcModule) + ":" + juce::String (c.srcPort) + ">"
                   + juce::String (c.dstModule) + ":" + juce::String (c.dstPort));
    juce::String r = "r" + juce::String (rackConfig.hp);
    for (int u : rackConfig.rows) r << "," << u;
    parts.add (r);
    parts.sort (false);
    return parts.joinIntoString ("|");
}

juce::String Patch::toJson() const
{
    return juce::JSON::toString (toVar(), false);
}

bool Patch::fromJson (const juce::String& json)
{
    return fromVar (juce::JSON::parse (json));
}
} // namespace mod
